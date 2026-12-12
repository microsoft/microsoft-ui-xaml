// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
//
// App.xaml.cpp
// Implementation of the App class.
//

#include "pch.h"
#include "windows.h"
#include "winrt/Windows.ApplicationModel.Activation.h"
#include "winrt/Microsoft.UI.Xaml.Navigation.h"
#include "winrt/Microsoft.UI.Xaml.Media.h"
#include "winrt/Microsoft.UI.Dispatching.h"

#include "App.h"
#include "MainPage.h"
#include "ListAndTemplateTests.h"
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <chrono>

namespace winrt::BindTestbed::implementation
{
    namespace
    {
        wuxc::TextBlock FindTextBlock(wux::DependencyObject const& root, wchar_t const* name = nullptr)
        {
            if (auto text = root.try_as<wuxc::TextBlock>(); text && (name == nullptr || text.Name() == name))
            {
                return text;
            }
            for (int index = 0; index < wux::Media::VisualTreeHelper::GetChildrenCount(root); index++)
            {
                if (auto text = FindTextBlock(wux::Media::VisualTreeHelper::GetChild(root, index), name))
                {
                    return text;
                }
            }
            return nullptr;
        }

        void VerifyPhasedTemplateBindings(wux::ResourceDictionary const& resources)
        {
            auto dataTemplate = resources.Lookup(box_value(L"StaticPhasedBindingTemplate")).as<wux::DataTemplate>();
            auto root = dataTemplate.LoadContent().as<wuxc::StackPanel>();
            auto itemTarget = root.Children().GetAt(0).as<wuxc::TextBlock>();
            auto staticTarget = root.Children().GetAt(1).as<wuxc::TextBlock>();
            auto functionTarget = root.Children().GetAt(2).as<wuxc::TextBlock>();
            auto component = wux::Markup::XamlBindingHelper::GetDataTemplateComponent(root);
            auto settings = BindTestbedModel::FakeSettings::Instance();
            settings.BoolSetting(false);
            int nextPhase = -1;

            // IDataTemplateComponent.ProcessBindings owns item delivery and phase scheduling.
            // Phase 0 unsubscribes DataContextChanged, so mutating root.DataContext before phase 1
            // must not replace the item delivered to ProcessBindings.
            component.ProcessBindings(settings, 0, 0, nextPhase);
            if (nextPhase != 1 || itemTarget.Tag() || unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"Phase zero did not defer the item binding to phase one.");
            }
            auto unrelated = BindTestbedModel::FakeSettings();
            unrelated.BoolSetting(true);
            root.DataContext(unrelated);
            component.ProcessBindings(settings, 0, 1, nextPhase);
            if (nextPhase != -1 || unbox_value<bool>(itemTarget.Tag()) ||
                functionTarget.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())
            {
                throw hresult_error(E_FAIL, L"Phase one did not complete the component's item/static function bindings.");
            }

            // Recycling must detach both aliased listener paths, then rebuild independent and new
            // item paths when the same template instance is assigned a different item.
            component.Recycle();
            settings.BoolSetting(true);
            if (unbox_value<bool>(itemTarget.Tag()) || unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"A recycled component still received source notifications.");
            }
            auto replacement = BindTestbedModel::FakeSettings();
            component.ProcessBindings(replacement, 1, 0, nextPhase);
            component.ProcessBindings(replacement, 1, 1, nextPhase);
            // Check restoration before the singleton returns to the target's old value.
            if (unbox_value<bool>(itemTarget.Tag()) || !unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"Reusing the component did not restore its static source's current value.");
            }
            replacement.BoolSetting(true);
            settings.BoolSetting(false);
            if (!unbox_value<bool>(itemTarget.Tag()) || unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"A recycled component did not reconnect independent and replacement-item listeners.");
            }

            component.Recycle();
        }

        void VerifyStaticTemplateBindings(wux::ResourceDictionary const& resources)
        {
            std::puts("Testing observable source notifications.");
            std::fflush(stdout);
            // Use the same observable object as both the item and a static source so notifications
            // after item removal can expose stale item paths without disabling the static paths.
            auto dataTemplate = resources.Lookup(box_value(L"StaticObservableBindingTemplate")).as<wux::DataTemplate>();
            auto root = dataTemplate.LoadContent().as<wuxc::StackPanel>();
            auto itemTarget = root.Children().GetAt(0).as<wuxc::TextBlock>();
            auto staticTarget = root.Children().GetAt(1).as<wuxc::TextBlock>();
            auto settings = BindTestbedModel::FakeSettings::Instance();
            settings.BoolSetting(false);
            root.DataContext(settings);
            settings.BoolSetting(true);
            std::puts("Observable source notifications initialized.");
            std::fflush(stdout);
            if (!unbox_value<bool>(itemTarget.Tag()) || !unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"The item and static bindings did not receive the initial notification.");
            }

            root.DataContext(nullptr);
            settings.BoolSetting(false);
            std::puts("Observable source null transition completed.");
            std::fflush(stdout);
            if (!unbox_value<bool>(itemTarget.Tag()) || unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"A static-source notification updated the removed item binding.");
            }

            // Force a target callback while the item is absent, then verify the static reverse path.
            itemTarget.Tag(box_value(false));
            itemTarget.Tag(box_value(true));
            if (settings.BoolSetting())
            {
                throw hresult_error(E_FAIL, L"A TwoWay target wrote to the removed item.");
            }

            staticTarget.Tag(box_value(true));
            if (!settings.BoolSetting())
            {
                throw hresult_error(E_FAIL, L"The independent static TwoWay binding stopped updating its source.");
            }

            // Supplying the item again must rebuild the listeners that removal detached.
            root.DataContext(settings);
            settings.BoolSetting(false);
            if (unbox_value<bool>(itemTarget.Tag()) || unbox_value<bool>(staticTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"The bindings did not reconnect when the item was restored.");
            }

            // Named sources belong to the template namescope, not its item. In C++/WinRT, listeners
            // stay active after item replacement and after DataContext = nullptr in both templates
            // (StaticNamedSourceTemplate detaches and restores them via UpdateStaticBindings;
            // legacy NamedSourceTemplate does not call ReleaseAllListeners in SetDataRoot(nullptr)).
            for (auto templateKey : { L"StaticNamedSourceTemplate", L"NamedSourceTemplate" })
            {
                std::printf("Testing named source template: %ls\n", templateKey);
                auto namedTemplate = resources.Lookup(box_value(hstring(templateKey))).as<wux::DataTemplate>();
                auto namedRoot = namedTemplate.LoadContent().as<wuxc::StackPanel>();
                auto deferredSource = namedRoot.FindName(L"deferredSource").as<wuxc::TextBlock>();
                auto namedTarget = namedRoot.FindName(L"namedTarget").as<wuxc::TextBlock>();
                namedRoot.DataContext(settings);
                deferredSource.Text(L"connected");
                if (namedTarget.Text() != L"connected")
                {
                    throw hresult_error(E_FAIL, L"The deferred named source did not connect.");
                }
                namedRoot.DataContext(BindTestbedModel::FakeSettings());
                deferredSource.Text(L"after replacement");
                if (namedTarget.Text() != L"after replacement")
                {
                    throw hresult_error(E_FAIL, L"The independent named-source listener was not restored after item replacement.");
                }
                namedRoot.DataContext(nullptr);
                deferredSource.Text(L"after null");
                if (namedTarget.Text() != L"after null")
                {
                    throw hresult_error(E_FAIL, L"The independent named-source listener was not restored after item removal.");
                }
            }

            for (auto templateKey : { L"StaticNamedRootTemplate", L"StaticUntypedNamedRootTemplate" })
            {
                auto namedTemplate = resources.Lookup(box_value(hstring(templateKey))).as<wux::DataTemplate>();
                auto namedRoot = namedTemplate.LoadContent().as<wuxc::StackPanel>();
                auto functionTarget = namedRoot.Children().GetAt(0).as<wuxc::TextBlock>();
                auto widthTarget = namedRoot.Children().GetAt(1).as<wuxc::TextBlock>();
                namedRoot.DataContext(box_value(L"item"));
                if (functionTarget.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs() ||
                    unbox_value<double>(widthTarget.Tag()) != 100.0)
                {
                    throw hresult_error(E_FAIL, L"The static binding and named visual-root binding did not initialize.");
                }
                namedRoot.Width(125.0);
                if (unbox_value<double>(widthTarget.Tag()) != 125.0)
                {
                    throw hresult_error(E_FAIL, L"The named visual-root binding did not receive a property notification.");
                }
                namedRoot.DataContext(nullptr);
                namedRoot.Width(150.0);
                if (unbox_value<double>(widthTarget.Tag()) != 150.0)
                {
                    throw hresult_error(E_FAIL, L"The named visual-root listener was not restored after item removal.");
                }

                auto component = wux::Markup::XamlBindingHelper::GetDataTemplateComponent(namedRoot);
                component.Recycle();
                namedRoot.Width(175.0);
                if (unbox_value<double>(widthTarget.Tag()) != 150.0)
                {
                    throw hresult_error(E_FAIL, L"A recycled component still listened to its named visual root.");
                }
                int nextPhase = -1;
                component.ProcessBindings(box_value(L"replacement"), 0, 0, nextPhase);
                if (nextPhase != -1 || unbox_value<double>(widthTarget.Tag()) != 175.0)
                {
                    throw hresult_error(E_FAIL, L"A reused component did not restore its named visual-root binding.");
                }
                component.Recycle();
            }

            auto valueTemplate = resources.Lookup(box_value(L"StaticValueBindingTemplate")).as<wux::DataTemplate>();
            auto valueTarget = valueTemplate.LoadContent().as<wuxc::TextBlock>();
            valueTarget.DataContext(box_value(42));
            if (valueTarget.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs() ||
                unbox_value<int32_t>(valueTarget.Tag()) != 42)
            {
                throw hresult_error(E_FAIL, L"StaticValueBindingTemplate did not bind its value-type item.");
            }
            valueTarget.DataContext(nullptr);
            if (valueTarget.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())
            {
                throw hresult_error(E_FAIL, L"StaticValueBindingTemplate lost its static binding on null DataContext.");
            }
        }

        void VerifyUnaffectedTemplateBindings(wuxc::StackPanel const& host, wux::ResourceDictionary const& resources)
        {
            // Templates without forward static bindings keep their legacy null-DataContext behavior
            // (retaining the previous dataRoot, source listeners, and reverse assignments).
            auto itemTemplate = resources.Lookup(box_value(L"InstanceOnlyBindingTemplate")).as<wux::DataTemplate>();
            auto itemTarget = itemTemplate.LoadContent().as<wuxc::TextBlock>();
            auto item = BindTestbedModel::FakeSettings();
            itemTarget.DataContext(item);
            item.BoolSetting(true);
            if (!unbox_value<bool>(itemTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"The ordinary item binding did not initialize.");
            }
            itemTarget.DataContext(nullptr);
            item.BoolSetting(false);
            if (unbox_value<bool>(itemTarget.Tag()))
            {
                throw hresult_error(E_FAIL, L"A non-static template changed its legacy null-context notification behavior.");
            }
            itemTarget.Tag(box_value(true));
            if (!item.BoolSetting())
            {
                throw hresult_error(E_FAIL, L"A non-static template changed its legacy reverse-assignment behavior.");
            }

            // Entering a live tree with no item must not initialize a template whose only independent source is a named element.
            auto namedTemplate = resources.Lookup(box_value(L"NamedSourceTemplate")).as<wux::DataTemplate>();
            auto namedRoot = namedTemplate.LoadContent().as<wuxc::StackPanel>();
            auto source = namedRoot.FindName(L"deferredSource").as<wuxc::TextBlock>();
            auto target = namedRoot.FindName(L"namedTarget").as<wuxc::TextBlock>();
            host.Children().Append(namedRoot);
            host.UpdateLayout();
            source.Text(L"before an item");
            if (!target.Text().empty())
            {
                throw hresult_error(E_FAIL, L"A named-only template gained initial null-item activation.");
            }
            namedRoot.DataContext(item);
            source.Text(L"after an item");
            if (target.Text() != L"after an item")
            {
                throw hresult_error(E_FAIL, L"The named-only template did not initialize after receiving an item.");
            }
            uint32_t namedRootIndex = 0;
            if (host.Children().IndexOf(namedRoot, namedRootIndex))
            {
                host.Children().RemoveAt(namedRootIndex);
            }
        }

        wf::IAsyncAction WaitForTemplateUpdate(wuxc::StackPanel host, wux::Window window)
        {
            // Observe after live-tree template connections and their dispatcher work complete.
            host.UpdateLayout();
            winrt::apartment_context ui;
            auto ready = std::make_shared<winrt::handle>(CreateEventW(nullptr, true, false, nullptr));
            winrt::check_bool(static_cast<bool>(*ready));
            winrt::check_bool(window.DispatcherQueue().TryEnqueue(
                winrt::Microsoft::UI::Dispatching::DispatcherQueuePriority::Low,
                [ready] { SetEvent(ready->get()); }));
            bool didUpdate = co_await winrt::resume_on_signal(ready->get(), std::chrono::seconds(10));
            co_await ui;
            if (!didUpdate)
            {
                throw hresult_error(E_FAIL, L"The template update observation timed out.");
            }
        }

        // Verifies that bindings referencing a named DataTemplate visual root hold only
        // winrt::weak_ref references so dropping the strong root local frees the visual without Recycle().
        wf::IAsyncAction VerifyNamedRootLifetime(wuxc::StackPanel host, wux::Window window, wux::ResourceDictionary resources)
        {
            for (auto key : { L"StaticBindingTemplate", L"StaticNamedRootTemplate", L"StaticUntypedNamedRootTemplate" })
            {
                std::printf("Testing template root lifetime: %ls\n", key);
                std::fflush(stdout);
                winrt::weak_ref<wux::FrameworkElement> rootReference;
                {
                    auto dataTemplate = resources.Lookup(box_value(hstring(key))).as<wux::DataTemplate>();
                    auto root = dataTemplate.LoadContent().as<wux::FrameworkElement>();
                    root.DataContext(box_value(L"item"));
                    auto text = FindTextBlock(root);
                    if (!text || text.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())
                    {
                        throw hresult_error(E_FAIL, L"The template must initialize before checking root teardown.");
                    }
                    rootReference = root;
                }
                co_await WaitForTemplateUpdate(host, window);
                if (rootReference.get())
                {
                    throw hresult_error(E_FAIL, L"A template retained its visual root without an explicit Recycle call.");
                }
            }
        }

        void AssertStaticBindBack(int calls, wchar_t const* value)
        {
            auto observed = BindTestbedModel::FakeSettings::StaticBindBackCalls();
            auto observedValue = BindTestbedModel::FakeSettings::StaticBindBackValue();
            std::printf("Static BindBack: expected=%d, observed=%d, value='%ls'.\n", calls, observed, observedValue.c_str());
            std::fflush(stdout);
            if (observed != calls || observedValue != value)
            {
                throw hresult_error(E_FAIL, L"Unexpected static BindBack calls or value.");
            }
        }

        wf::IAsyncAction VerifyTwoWayBindingInitialization(wuxc::StackPanel host, wux::Window window, wux::ResourceDictionary resources)
        {
            // Compare StaticInitializationBindBackTemplate (which initializes a static binding while
            // DataContext is null) against ItemInitializationBindBackTemplate (the legacy baseline).
            // Both must ignore target edits before the first item arrives, skip BindBack during the
            // first item-to-target update, and preserve the legacy BindBack callback sequence for
            // subsequent item updates, null removal (because SetFormattedTextStatic is static),
            // and Recycle()/ProcessBindings().
            for (auto key : { L"StaticInitializationBindBackTemplate", L"ItemInitializationBindBackTemplate" })
            {
                for (bool editBeforeItem : { true, false })
                {
                    std::printf("Testing TwoWay initialization %ls, initial edit=%d.\n", key, editBeforeItem);
                    wuxc::ContentControl control;
                    control.ContentTemplate(resources.Lookup(box_value(hstring(key))).as<wux::DataTemplate>());
                    host.Children().Append(control);
                    co_await WaitForTemplateUpdate(host, window);
                    auto target = FindTextBlock(control, L"itemInitializationValue");
                    auto staticValue = FindTextBlock(control, L"staticInitializationValue");
                    if (!target || control.Content() || target.DataContext() ||
                        (std::wcscmp(key, L"StaticInitializationBindBackTemplate") == 0 &&
                            (!staticValue || staticValue.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())))
                    {
                        throw hresult_error(E_FAIL, L"The TwoWay template did not initialize its null-item static binding.");
                    }
                    auto root = wux::Media::VisualTreeHelper::GetParent(target).as<wuxc::StackPanel>();

                    BindTestbedModel::FakeSettings::ResetStaticBindBack();
                    if (editBeforeItem)
                    {
                        target.Text(L"edited before an item");
                        AssertStaticBindBack(0, L"");
                    }
                    // Set DataContext directly on the existing template visual instead of replacing
                    // ContentControl.Content, which could re-instantiate the template and hide state
                    // carried over from initial static binding.
                    auto item = BindTestbedModel::FakeSettings();
                    item.BoolSetting(true);
                    root.DataContext(item);
                    if (target.Text() != L"setting: true")
                    {
                        throw hresult_error(E_FAIL, L"The first item did not update its TwoWay target.");
                    }
                    AssertStaticBindBack(0, L"");
                    target.Text(L"edited with an item");
                    AssertStaticBindBack(1, L"edited with an item");
                    root.DataContext(BindTestbedModel::FakeSettings());
                    AssertStaticBindBack(2, L"setting: false");
                    root.DataContext(nullptr);
                    target.Text(L"edited after removal");
                    AssertStaticBindBack(3, L"edited after removal");
                    auto component = wux::Markup::XamlBindingHelper::GetDataTemplateComponent(root);
                    component.Recycle();
                    auto recycled = BindTestbedModel::FakeSettings();
                    recycled.BoolSetting(true);
                    int nextPhase = -1;
                    component.ProcessBindings(recycled, 0, 0, nextPhase);
                    if (nextPhase != -1)
                    {
                        throw hresult_error(E_FAIL, L"The recycled TwoWay template did not complete phase zero.");
                    }
                    AssertStaticBindBack(4, L"setting: true");
                    target.Text(L"edited after recycling");
                    AssertStaticBindBack(5, L"edited after recycling");
                    component.Recycle();
                    host.Children().RemoveAt(host.Children().Size() - 1);
                }
            }

            wuxc::ContentControl independentControl;
            independentControl.ContentTemplate(resources.Lookup(box_value(L"IndependentStaticBindBackTemplate")).as<wux::DataTemplate>());
            host.Children().Append(independentControl);
            co_await WaitForTemplateUpdate(host, window);
            auto independent = FindTextBlock(independentControl);
            if (!independent || independent.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())
            {
                throw hresult_error(E_FAIL, L"The independent static TwoWay binding did not initialize without an item.");
            }
            BindTestbedModel::FakeSettings::ResetStaticBindBack();
            independent.Text(L"independent edit");
            AssertStaticBindBack(1, L"independent edit");

            wuxc::ContentControl namedControl;
            namedControl.ContentTemplate(resources.Lookup(box_value(L"IndependentNamedTwoWayTemplate")).as<wux::DataTemplate>());
            host.Children().Append(namedControl);
            co_await WaitForTemplateUpdate(host, window);
            auto source = FindTextBlock(namedControl, L"independentSource");
            auto namedTarget = FindTextBlock(namedControl, L"independentTarget");
            if (!source || !namedTarget)
            {
                throw hresult_error(E_FAIL, L"The independent named TwoWay sources did not connect.");
            }
            namedTarget.Tag(box_value(L"named edit"));
            if (namedTarget.DataContext() || source.Text() != L"named edit")
            {
                throw hresult_error(E_FAIL, L"The independent named TwoWay binding did not write without an item.");
            }
        }

        wf::IAsyncAction VerifyUntypedTemplateContexts(wuxc::StackPanel host, wux::Window window, wux::ResourceDictionary resources, wuxc::ContentControl transitionControl)
        {
            auto dataTemplate = resources.Lookup(box_value(L"StaticUntypedBindingTemplate")).as<wux::DataTemplate>();
            auto expected = BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs();
            wuxc::ContentControl contentControl;
            contentControl.ContentTemplate(dataTemplate);
            contentControl.Content(box_value(L"ordinary item"));
            wuxc::ContentControl inheritedControl;
            inheritedControl.ContentTemplate(dataTemplate);
            wuxc::StackPanel inheritedHost;
            inheritedHost.DataContext(BindTestbedModel::FakeSettings::Instance());
            inheritedHost.Children().Append(inheritedControl);
            host.Children().Append(contentControl);
            host.Children().Append(inheritedHost);
            // Exercise ContentPresenter with both direct Content and inherited DataContext. Because
            // StaticUntypedBindingTemplate has no item-dependent paths, neither path may attempt to
            // unbox the item into the synthetic DataTemplate fallback type.
            co_await WaitForTemplateUpdate(host, window);
            auto contentText = FindTextBlock(contentControl);
            if (!contentText || contentText.Text() != expected)
            {
                throw hresult_error(E_FAIL, L"An untyped static template failed with non-null Content.");
            }
            auto inheritedText = FindTextBlock(inheritedControl);
            if (inheritedControl.Content() || !inheritedControl.DataContext() ||
                !inheritedText || inheritedText.Text() != expected)
            {
                throw hresult_error(E_FAIL, L"An untyped static template failed with inherited non-null context.");
            }
            for (auto const& item : { box_value(L"replacement item"), IInspectable{ nullptr } })
            {
                transitionControl.Content(item);
                co_await WaitForTemplateUpdate(host, window);
                auto text = FindTextBlock(transitionControl);
                if (!text || text.Text() != expected)
                {
                    throw hresult_error(E_FAIL, L"An untyped static template failed across null/item/null Content.");
                }
            }
            for (auto const& item : { IInspectable{ nullptr }, BindTestbedModel::FakeSettings().as<IInspectable>(), IInspectable{ nullptr } })
            {
                // Inheritance reuses this visual; changing its text prevents a skipped update
                // from passing merely because the previous function result is still displayed.
                inheritedText.Text(L"not updated");
                inheritedHost.DataContext(item);
                co_await WaitForTemplateUpdate(host, window);
                if (inheritedText.Text() != expected)
                {
                    throw hresult_error(E_FAIL, L"An untyped static template skipped a context transition.");
                }
            }
        }

        void VerifyUntypedTemplateComponents(wux::ResourceDictionary const& resources)
        {
            auto dataTemplate = resources.Lookup(box_value(L"StaticUntypedPhasedBindingTemplate")).as<wux::DataTemplate>();
            for (auto const& item : { IInspectable{ nullptr }, box_value(L"ordinary item"), BindTestbedModel::FakeSettings().as<IInspectable>() })
            {
                auto root = dataTemplate.LoadContent().as<wuxc::TextBlock>();
                auto component = wux::Markup::XamlBindingHelper::GetDataTemplateComponent(root);
                int nextPhase = -1;
                // Invoke IDataTemplateComponent.ProcessBindings directly so DataContextChanged cannot
                // mask a bad unbox_value<DataTemplate>(item), and verify phase 0 still defers the x:Phase="1" binding.
                component.ProcessBindings(item, 0, 0, nextPhase);
                if (nextPhase != 1 || !root.Text().empty())
                {
                    throw hresult_error(E_FAIL, L"The untyped component did not defer phase one.");
                }
                component.ProcessBindings(item, 0, 1, nextPhase);
                if (nextPhase != -1 || root.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())
                {
                    throw hresult_error(E_FAIL, L"The untyped component failed to update its independent binding.");
                }
                component.Recycle();
            }
        }

        bool IsStaticTemplateBindingTestRun()
        {
            return std::wcsstr(GetCommandLineW(), L"--test-static-template-bindings") != nullptr;
        }

        winrt::fire_and_forget RunStaticTemplateBindingTests(wux::Window testWindow)
        {
            try
            {
                auto owner = winrt::make<ListAndTemplateTests>();
                auto resources = owner.Resources();
                wuxc::StackPanel host;
                std::vector<std::pair<std::wstring, wuxc::ContentControl>> initialControls;
                wuxc::ContentControl untypedTransitionControl{ nullptr };
                for (auto key : { L"StaticUntypedBindingTemplate", L"StaticBindingTemplate",
                    L"StaticValueBindingTemplate", L"StaticNamedRootTemplate", L"StaticUntypedNamedRootTemplate" })
                {
                    wuxc::ContentControl control;
                    control.ContentTemplate(resources.Lookup(box_value(hstring(key))).as<wux::DataTemplate>());
                    if (std::wcscmp(key, L"StaticUntypedBindingTemplate") == 0)
                    {
                        untypedTransitionControl = control;
                    }
                    initialControls.emplace_back(key, control);
                    host.Children().Append(control);
                }

                // Attach the ContentControls to a live window with null Content and DataContext so
                // WinUI's real template activation path runs, including templates without x:DataType.
                winrt::apartment_context uiThread;
                auto loaded = std::make_shared<winrt::handle>(CreateEventW(nullptr, true, false, nullptr));
                winrt::check_bool(static_cast<bool>(*loaded));
                auto loadedRevoker = host.Loaded(winrt::auto_revoke,
                    [loaded](IInspectable const&, wux::RoutedEventArgs const&)
                    {
                        SetEvent(loaded->get());
                    });
                testWindow.Content(host);
                testWindow.Activate();
                bool didLoad = co_await winrt::resume_on_signal(loaded->get(), std::chrono::seconds(30));
                co_await uiThread;
                loadedRevoker.revoke();
                if (!didLoad)
                {
                    throw hresult_error(E_FAIL, L"The null-content template test window did not load.");
                }
                host.UpdateLayout();
                for (auto const& [key, control] : initialControls)
                {
                    auto text = FindTextBlock(control);
                    if (control.Content() || control.DataContext() || !text ||
                        text.Text() != BindTestbedModel::DataModel::StaticFunctionOnModelNoArgs())
                    {
                        throw hresult_error(E_FAIL,
                            L"An initially null-content static template did not display its function result.");
                    }
                    if (key == L"StaticValueBindingTemplate" && text.Tag())
                    {
                        throw hresult_error(E_FAIL,
                            L"StaticValueBindingTemplate initialized its value-type item binding while DataContext was null.");
                    }
                    if (key == L"StaticNamedRootTemplate" || key == L"StaticUntypedNamedRootTemplate")
                    {
                        auto panel = wux::Media::VisualTreeHelper::GetParent(text).try_as<wuxc::StackPanel>();
                        auto widthTarget = (panel && panel.Children().Size() > 1)
                            ? panel.Children().GetAt(1).try_as<wuxc::TextBlock>()
                            : nullptr;
                        if (!widthTarget || !widthTarget.Tag() || unbox_value<double>(widthTarget.Tag()) != 100.0)
                        {
                            throw hresult_error(E_FAIL,
                                L"A named-root template did not initialize its named visual-root Tag on null Content.");
                        }
                    }
                }
                std::puts("Initial null-content templates passed.");
                std::fflush(stdout);

                co_await VerifyTwoWayBindingInitialization(host, testWindow, resources);
                std::puts("TwoWay binding initialization passed.");
                std::fflush(stdout);
                co_await VerifyUntypedTemplateContexts(host, testWindow, resources, untypedTransitionControl);
                std::puts("Untyped template contexts and transitions passed.");
                std::fflush(stdout);
                VerifyUntypedTemplateComponents(resources);
                std::puts("Untyped template component entry points passed.");
                std::fflush(stdout);
                VerifyUnaffectedTemplateBindings(host, resources);
                std::puts("Unaffected template behavior passed.");
                std::fflush(stdout);
                VerifyStaticTemplateBindings(resources);
                VerifyPhasedTemplateBindings(resources);
                std::puts("ProcessBindings and recycling passed.");
                std::fflush(stdout);
                co_await VerifyNamedRootLifetime(host, testWindow, resources);
                std::puts("Named template root lifetimes passed.");
                std::fflush(stdout);
                std::puts("Static template binding tests passed.");
                std::fflush(stdout);
                std::_Exit(0);
            }
            catch (hresult_error const& error)
            {
                std::fwprintf(stderr, L"Static template binding test failed: %ls (0x%08X)\n",
                    error.message().c_str(), static_cast<uint32_t>(error.code()));
                std::fflush(stderr);
                std::_Exit(1);
            }
            catch (std::exception const& error)
            {
                std::fprintf(stderr, "Static template binding test failed: %s\n", error.what());
                std::fflush(stderr);
                std::_Exit(1);
            }
            catch (...)
            {
                std::fputs("Static template binding test failed with an unknown exception.\n", stderr);
                std::fflush(stderr);
                std::_Exit(1);
            }
        }
    }

    // The Blank Application template is documented at http://go.microsoft.com/fwlink/?LinkId=402347&clcid=0x409

    BindTestbedModel::DataModel App::Model = nullptr;
    BindTestbedModel::DOModel App::DOModel = nullptr;
    wux::Window window = nullptr;

    /// <summary>
    /// Initializes the singleton application object.  This is the first line of authored code
    /// executed, and as such is the logical equivalent of main() or WinMain().
    /// </summary>
    App::App() try
    {
        if (IsStaticTemplateBindingTestRun())
        {
            UnhandledException([](IInspectable const&, wux::UnhandledExceptionEventArgs const& error)
            {
                std::fwprintf(stderr, L"Unhandled static template binding test failure: %ls\n", error.Message().c_str());
                std::fflush(stderr);
                std::_Exit(1);
            });
            std::puts("Initializing static template binding test application.");
            std::fflush(stdout);
        }
        InitializeComponent();
        if (IsStaticTemplateBindingTestRun())
        {
            std::puts("Static template binding application XAML initialized.");
            std::fflush(stdout);
            // Skip constructing the interactive demo page's DataModel and DOModel during automated
            // static template tests, which only use ListAndTemplateTests resources and static sources.
            return;
        }

#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([this](IInspectable const&, wux::UnhandledExceptionEventArgs const& e)
            {
                if (IsDebuggerPresent())
                {
                    auto errorMessage = e.Message();
                    __debugbreak();
                }
            });
#endif

        Model = BindTestbedModel::DataModel();
        DOModel = BindTestbedModel::DOModel();
    }
    catch (hresult_error const& error)
    {
        if (IsStaticTemplateBindingTestRun())
        {
            std::fwprintf(stderr, L"Static template binding test initialization failed: %ls (0x%08X)\n",
                error.message().c_str(), static_cast<uint32_t>(error.code()));
            std::fflush(stderr);
            std::_Exit(1);
        }
        throw;
    }

    /// <summary>
    /// Invoked when the application is launched normally by the end user.	Other entry points
    /// will be used such as when the application is launched to open a specific file.
    /// </summary>
    /// <param name="e">Details about the launch request and process.</param>
    void App::OnLaunched(wux::LaunchActivatedEventArgs const& e)
    {
        if (IsStaticTemplateBindingTestRun())
        {
            window = wux::Window();
            RunStaticTemplateBindingTests(window);
            return;
        }

        wuxc::Frame rootFrame(nullptr);

        // Desktop (Win32) app model: the window is created by the app, not supplied by
        // the platform as Window::Current() did in the app-container model.
        window = wux::Window::Window();
        auto content = window.Content();
        rootFrame = content.try_as<wuxc::Frame>();
        // Do not repeat app initialization when the Window already has content,
        // just ensure that the window is active
        if (rootFrame == nullptr)
        {
            // Create a Frame to act as the navigation context and associate it with
            // a SuspensionManager key
            rootFrame = wuxc::Frame();
            auto launchedActivatedEventArgs = e.UWPLaunchActivatedEventArgs();

            rootFrame.NavigationFailed({ this, &App::OnNavigationFailed });

            if (launchedActivatedEventArgs.PreviousExecutionState() == wa::Activation::ApplicationExecutionState::Terminated)
            {
                // Restore the saved session state only when appropriate, scheduling the
                // final launch steps after the restore is complete

            }
            window.Content(rootFrame);
        }

        if (rootFrame.Content() == nullptr)
        {
            // When the navigation stack isn't restored navigate to the first page,
            // configuring the new page by passing required information as a navigation
            // parameter
            rootFrame.Navigate(xaml_typename<BindTestbed::MainPage>(), box_value(e.Arguments()));
        }
        // Ensure the current window is active
        window.Activate();

    }

    /// <summary>
    /// Invoked when Navigation to a certain page fails
    /// </summary>
    /// <param name="sender">The Frame which failed navigation</param>
    /// <param name="e">Details about the navigation failure</param>
    void App::OnNavigationFailed(IInspectable const&, wux::Navigation::NavigationFailedEventArgs const& e)
    {
        std::wstring message(L"Failed to load Page ");
        throw hresult_error(E_FAIL, message.append(e.SourcePageType().Name));
    }
}