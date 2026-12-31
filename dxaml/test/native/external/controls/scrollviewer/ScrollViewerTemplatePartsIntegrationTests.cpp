// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerTemplatePartsIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <ControlHelper.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <collection.h>
#include <vector>
#include <chrono>
#include <roapi.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.ui.viewmanagement.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace RuntimeFeatureBehavior;
namespace sh = ::Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        const std::wstring c_ns = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";

        // Must run on the UI thread: the named VisualStateGroup of the ScrollViewer's template root.
        xaml::VisualStateGroup^ FindStateGroup(xaml_controls::ScrollViewer^ scrollViewer, Platform::String^ groupName)
        {
            auto root = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(scrollViewer, 0));
            if (root)
            {
                for (auto group : xaml::VisualStateManager::GetVisualStateGroups(root))
                {
                    if (group->Name == groupName)
                    {
                        return group;
                    }
                }
            }
            return nullptr;
        }

        std::wstring CurrentStateName(xaml_controls::ScrollViewer^ scrollViewer, Platform::String^ groupName)
        {
            std::wstring name = L"<none>";
            RunOnUIThread([&]()
            {
                auto group = FindStateGroup(scrollViewer, groupName);
                if (group && group->CurrentState)
                {
                    name = group->CurrentState->Name->Data();
                }
            });
            LOG_OUTPUT(L"%s.CurrentState = %s.", groupName->Data(), name.c_str());
            return name;
        }

        struct IndicatorLog
        {
            std::vector<std::wstring> states;
            int noIndicatorCompleted = 0;
        };

        // Polls (bounded) for `state` at an index >= from in the recorded state sequence; returns its index or -1.
        int WaitForState(const std::shared_ptr<IndicatorLog>& log, int from, const wchar_t* state, int timeoutMs = 6000)
        {
            for (int elapsed = 0; elapsed <= timeoutMs; elapsed += 100)
            {
                int found = -1;
                RunOnUIThread([&]()
                {
                    for (int i = from; i < static_cast<int>(log->states.size()) && found < 0; ++i)
                    {
                        found = log->states[i] == state ? i : -1;
                    }
                });
                if (found >= 0)
                {
                    return found;
                }
                Sleep(100);
            }
            LOG_OUTPUT(L"State %s not reached after index %d.", state, from);
            return -1;
        }

        int ReadCompleted(const std::shared_ptr<IndicatorLog>& log)
        {
            int count = 0;
            RunOnUIThread([&]() { count = log->noIndicatorCompleted; });
            return count;
        }

        // ABI::Windows::UI::ViewManagement::IUISettings5 (UniversalApiContract 8), which this project's contract version
        // does not declare; only the first method is used.
        struct __declspec(uuid("5349d588-0cb5-5f05-bd34-706b3231f0bd")) __declspec(novtable) IUISettings5AutoHide : public IInspectable
        {
            virtual HRESULT STDMETHODCALLTYPE get_AutoHideScrollBars(boolean* value) = 0;
        };

        // The setting DXamlCore::ShouldUseDynamicScrollbars reads: UISettings.AutoHideScrollBars, or the DynamicScrollbars
        // registry value (default on) where IUISettings5 is not available.
        bool AreScrollBarsAutoHidden()
        {
            ::Microsoft::WRL::ComPtr<IInspectable> inspectable;
            VERIFY_SUCCEEDED(::RoActivateInstance(::Microsoft::WRL::Wrappers::HStringReference(RuntimeClass_Windows_UI_ViewManagement_UISettings).Get(), &inspectable));
            ::Microsoft::WRL::ComPtr<IUISettings5AutoHide> settings5;
            if (inspectable && SUCCEEDED(inspectable.As(&settings5)))
            {
                boolean autoHide = TRUE;
                VERIFY_SUCCEEDED(settings5->get_AutoHideScrollBars(&autoHide));
                return !!autoHide;
            }
            DWORD value = 0;
            DWORD size = sizeof(value);
            return ::RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Accessibility", L"DynamicScrollbars", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS || value != 0;
        }
    }

    bool ScrollViewerTemplatePartsIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerTemplatePartsIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerTemplatePartsIntegrationTests::ValidateCanContentRenderOutsideBoundsAppliedAtTemplateTime()
    {
        TestCleanupWrapper cleanup;
        const std::wstring markup = L"<StackPanel" + c_ns + L"Orientation='Horizontal'>"
            L"<ScrollViewer x:Name='outside' CanContentRenderOutsideBounds='True' Width='100' Height='100'><Rectangle Width='200' Height='200' Fill='Red'/></ScrollViewer>"
            L"<ScrollViewer x:Name='inside' Width='100' Height='100'><Rectangle Width='200' Height='200' Fill='Blue'/></ScrollViewer></StackPanel>";
        auto root = sh::LoadContent<xaml_controls::StackPanel>(ref new Platform::String(markup.c_str()));
        VERIFY_IS_NOT_NULL(root);
        if (!root)
        {
            return;
        }

        const wchar_t* names[] = { L"outside", L"inside" };
        const bool expected[] = { true, false };
        for (int i = 0; i < 2; ++i)
        {
            bool found = false, viewerValue = !expected[i], presenterValue = !expected[i];
            RunOnUIThread([&]()
            {
                auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->FindName(ref new Platform::String(names[i])));
                auto presenter = scrollViewer ? TreeHelper::GetVisualChildByType<xaml_controls::ScrollContentPresenter>(scrollViewer) : nullptr;
                found = presenter != nullptr;
                if (found)
                {
                    viewerValue = scrollViewer->CanContentRenderOutsideBounds;
                    presenterValue = presenter->CanContentRenderOutsideBounds;
                }
            });
            VERIFY_IS_TRUE(found);
            VERIFY_ARE_EQUAL(expected[i], viewerValue);
            VERIFY_ARE_EQUAL(expected[i], presenterValue);
        }
    }

    void ScrollViewerTemplatePartsIntegrationTests::ValidateIndicatorStateStoryboardsInCustomTemplate()
    {
        // With Windows' "Always show scrollbars" (AutoHideScrollBars off) ScrollViewer::ChangeVisualState shows the indicators
        // instead of returning to NoIndicator, so the auto-hide cycle checked below does not exist on that host.
        const bool autoHideScrollBars = AreScrollBarsAutoHidden();
        if (!autoHideScrollBars)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Windows 'Always show scrollbars' is enabled (UISettings.AutoHideScrollBars is false); the scrolling indicators never auto-hide.");
            return;
        }

        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        sh::EnsureForegroundWindow();
        TestServices::InputHelper->MoveMouse(wf::Point(350, 350));

        // Every ScrollingIndicatorStates state has a storyboard (animating 'Marker'); a second group follows.
        auto state = [](const wchar_t* name, const wchar_t* width)
        {
            return std::wstring(L"<VisualState x:Name='") + name + L"'><Storyboard><DoubleAnimation Storyboard.TargetName='Marker' Storyboard.TargetProperty='Width' "
                L"EnableDependentAnimation='True' Duration='0:0:0.05' To='" + width + L"'/></Storyboard></VisualState>";
        };
        const std::wstring markup = L"<ScrollViewer" + c_ns + L"Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' IsTabStop='True' "
            L"HorizontalScrollBarVisibility='Visible' VerticalScrollBarVisibility='Visible'><ScrollViewer.Template><ControlTemplate TargetType='ScrollViewer'><Grid>"
            L"<VisualStateManager.VisualStateGroups><VisualStateGroup x:Name='ScrollingIndicatorStates'>" + state(L"NoIndicator", L"1") +
            state(L"TouchIndicator", L"2") + state(L"MouseIndicator", L"3") + state(L"MouseIndicatorFull", L"4") +
            L"</VisualStateGroup><VisualStateGroup x:Name='OtherStates'><VisualState x:Name='Other'/></VisualStateGroup></VisualStateManager.VisualStateGroups>"
            L"<ScrollContentPresenter x:Name='ScrollContentPresenter'/>"
            L"<ScrollBar x:Name='VerticalScrollBar' Orientation='Vertical' HorizontalAlignment='Right' Maximum='{TemplateBinding ScrollableHeight}' "
            L"ViewportSize='{TemplateBinding ViewportHeight}' Value='{TemplateBinding VerticalOffset}' Visibility='{TemplateBinding ComputedVerticalScrollBarVisibility}'/>"
            L"<ScrollBar x:Name='HorizontalScrollBar' Orientation='Horizontal' VerticalAlignment='Bottom' Maximum='{TemplateBinding ScrollableWidth}' "
            L"ViewportSize='{TemplateBinding ViewportWidth}' Value='{TemplateBinding HorizontalOffset}' Visibility='{TemplateBinding ComputedHorizontalScrollBarVisibility}'/>"
            L"<Border x:Name='Marker' Width='0' Height='1' HorizontalAlignment='Left' VerticalAlignment='Top'/></Grid></ControlTemplate></ScrollViewer.Template>"
            L"<Rectangle Width='400' Height='400' Fill='Red'/></ScrollViewer>";
        auto scrollViewer = sh::LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String(markup.c_str()));
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }
        VERIFY_ARE_EQUAL(std::wstring(L"NoIndicator"), CurrentStateName(scrollViewer, L"ScrollingIndicatorStates"));

        auto log = std::make_shared<IndicatorLog>();
        auto stateRegistration = CreateSafeEventRegistration(xaml::VisualStateGroup, CurrentStateChanged);
        auto completedRegistration = CreateSafeEventRegistration(xaml_animation::Storyboard, Completed);
        xaml::VisualStateGroup^ group = nullptr;
        xaml_animation::Storyboard^ noIndicatorStoryboard = nullptr;
        wf::Rect bounds = {};
        RunOnUIThread([&]()
        {
            group = FindStateGroup(scrollViewer, L"ScrollingIndicatorStates");
            if (group)
            {
                for (auto visualState : group->States)
                {
                    if (visualState->Name == L"NoIndicator")
                    {
                        noIndicatorStoryboard = visualState->Storyboard;
                    }
                }
            }
            bounds = ControlHelper::GetBounds(scrollViewer);
        });
        VERIFY_IS_NOT_NULL(noIndicatorStoryboard);
        if (!noIndicatorStoryboard)
        {
            return;
        }
        stateRegistration.Attach(group, ref new xaml::VisualStateChangedEventHandler([log](Platform::Object^, xaml::VisualStateChangedEventArgs^ args)
        {
            log->states.push_back(args->NewState ? args->NewState->Name->Data() : L"");
        }));
        completedRegistration.Attach(noIndicatorStoryboard, ref new wf::EventHandler<Platform::Object^>([log](Platform::Object^, Platform::Object^)
        {
            ++log->noIndicatorCompleted;
        }));

        // Each mouse move inside the content area shows the mouse indicators, which then fall back to NoIndicator.
        const wf::Point points[] = { wf::Point(bounds.X + 100, bounds.Y + 100), wf::Point(bounds.X + 60, bounds.Y + 70) };
        int from = 0;
        for (int pass = 0; pass < 2; ++pass)
        {
            TestServices::InputHelper->MoveMouse(points[pass]);
            if (pass == 1)
            {
                // Keyboard focus for the keyboard scroll below; focus after a mouse move keeps the mouse indicators.
                RunOnUIThread([&]() { scrollViewer->Focus(xaml::FocusState::Pointer); });
            }
            const int shown = WaitForState(log, from, L"MouseIndicator");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(shown, from);
            const int hidden = WaitForState(log, shown + 1, L"NoIndicator");
            VERIFY_IS_GREATER_THAN(hidden, shown);
            if (shown < from || hidden <= shown)
            {
                return;
            }
            from = hidden + 1;
            for (int elapsed = 0; ReadCompleted(log) <= pass && elapsed < 3000; elapsed += 100)
            {
                Sleep(100);
            }
            VERIFY_IS_GREATER_THAN(ReadCompleted(log), pass);
        }
        TestServices::WindowHelper->WaitForIdle();
        double markerWidth = 0;
        RunOnUIThread([&]()
        {
            auto marker = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(scrollViewer, L"Marker"));
            markerWidth = marker != nullptr ? marker->Width : -1.0;
        });
        VERIFY_ARE_EQUAL(1.0, markerWidth);
        // Once the mouse indicators are hidden, a keyboard scroll (no mouse input) shows the panning indicators.
        TestServices::KeyboardHelper->Down();
        const int panning = WaitForState(log, from, L"TouchIndicator");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(panning, from);
        VERIFY_IS_GREATER_THAN(sh::ReadView(scrollViewer).verticalOffset, 0.0);
        stateRegistration.Detach();
        completedRegistration.Detach();

        // Default template with OS animations off: hovering the vertical bar (both bars visible) shows the separator without animation.
        RuntimeEnabledFeatureOverride disableAnimations(RuntimeEnabledFeature::DisableGlobalAnimations, true);
        TestServices::InputHelper->MoveMouse(wf::Point(350, 350));
        auto plain = sh::LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String((L"<ScrollViewer" + c_ns +
            L"Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' HorizontalScrollBarVisibility='Visible' "
            L"VerticalScrollBarVisibility='Visible'><Rectangle Width='400' Height='400' Fill='Red'/></ScrollViewer>").c_str()));
        VERIFY_IS_NOT_NULL(plain);
        if (!plain)
        {
            return;
        }
        bool hasBar = false;
        RunOnUIThread([&]()
        {
            auto bar = TreeHelper::GetVisualChildByName(plain, L"VerticalScrollBar");
            hasBar = bar != nullptr;
            if (hasBar) { bounds = ControlHelper::GetBounds(bar); }
        });
        VERIFY_IS_TRUE(hasBar);
        if (!hasBar)
        {
            return;
        }
        TestServices::InputHelper->MoveMouse(wf::Point(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2));
        TestServices::InputHelper->MoveMouse(wf::Point(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2 + 10));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(std::wstring(L"MouseIndicatorFull"), CurrentStateName(plain, L"ScrollingIndicatorStates"));
        VERIFY_ARE_EQUAL(std::wstring(L"ScrollBarSeparatorExpandedWithoutAnimation"), CurrentStateName(plain, L"ScrollBarSeparatorStates"));

        // Disabled: an offset change shows the indicators again but keeps the separator collapsed.
        RunOnUIThread([&]() { plain->IsEnabled = false; });
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(plain, nullptr, ref new Platform::Box<double>(20.0), nullptr, true));
        VERIFY_ARE_EQUAL(20.0, sh::ReadView(plain).verticalOffset);
        VERIFY_ARE_EQUAL(std::wstring(L"ScrollBarSeparatorCollapsed"), CurrentStateName(plain, L"ScrollBarSeparatorStates"));
        TestServices::InputHelper->MoveMouse(wf::Point(350, 350));
    }

    void ScrollViewerTemplatePartsIntegrationTests::ValidateAutoScrollBarsInNonOverlayTemplate()
    {
        TestCleanupWrapper cleanup;
        // 2x2 template: the bars take 20 px of layout space each instead of overlaying the content.
        const std::wstring markup = L"<Grid" + c_ns + L"Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'><Grid.Resources>"
            L"<ControlTemplate x:Key='t' TargetType='ScrollViewer'><Grid><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>"
            L"<Grid.RowDefinitions><RowDefinition/><RowDefinition Height='Auto'/></Grid.RowDefinitions><ScrollContentPresenter x:Name='ScrollContentPresenter'/>"
            L"<ScrollBar x:Name='VerticalScrollBar' Grid.Column='1' Width='20' Orientation='Vertical' Visibility='{TemplateBinding ComputedVerticalScrollBarVisibility}'/>"
            L"<ScrollBar x:Name='HorizontalScrollBar' Grid.Row='1' Height='20' Orientation='Horizontal' Visibility='{TemplateBinding ComputedHorizontalScrollBarVisibility}'/>"
            L"</Grid></ControlTemplate><ControlTemplate x:Key='ic' TargetType='ItemsControl'><ScrollViewer Template='{StaticResource t}' HorizontalScrollBarVisibility='Auto' "
            L"VerticalScrollBarVisibility='Auto'><ItemsPresenter/></ScrollViewer></ControlTemplate><ItemsPanelTemplate x:Key='p'><VirtualizingStackPanel/></ItemsPanelTemplate>"
            L"<DataTemplate x:Key='d'><Border Width='190' Height='20'/></DataTemplate><ItemsPanelTemplate x:Key='ph'><VirtualizingStackPanel Orientation='Horizontal'/></ItemsPanelTemplate>"
            L"<DataTemplate x:Key='dh'><Border Width='20' Height='190'/></DataTemplate></Grid.Resources><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>"
            L"<Grid.RowDefinitions><RowDefinition/><RowDefinition/></Grid.RowDefinitions></Grid>";
        auto root = sh::LoadContent<xaml_controls::Grid>(ref new Platform::String(markup.c_str()));
        VERIFY_IS_NOT_NULL(root);
        if (!root)
        {
            return;
        }

        struct BarCase { int width; int height; bool horizontalVisible; bool verticalVisible; };
        // 190x250 / 250x190: the first bar shrinks the viewport to 180, so the second bar appears; 150x250 / 250x150 still fit.
        const BarCase cases[] = { { 190, 250, true, true }, { 250, 190, true, true }, { 150, 250, false, true }, { 250, 150, true, false } };
        std::vector<xaml_controls::ScrollViewer^> viewers;
        xaml_controls::ItemsControl^ logicalList = nullptr;
        xaml_controls::ItemsControl^ horizontalLogicalList = nullptr;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 4; ++i)
            {
                auto content = ref new xaml_shapes::Rectangle();
                content->Width = cases[i].width;
                content->Height = cases[i].height;
                auto scrollViewer = ref new xaml_controls::ScrollViewer();
                scrollViewer->Template = safe_cast<xaml_controls::ControlTemplate^>(root->Resources->Lookup(ref new Platform::String(L"t")));
                scrollViewer->Width = 200;
                scrollViewer->Height = 200;
                scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
                scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
                scrollViewer->Content = content;
                xaml_controls::Grid::SetColumn(scrollViewer, i % 2);
                xaml_controls::Grid::SetRow(scrollViewer, i / 2);
                root->Children->Append(scrollViewer);
                viewers.push_back(scrollViewer);
            }
            auto resource = [&](const wchar_t* key) { return root->Resources->Lookup(ref new Platform::String(key)); };
            auto makeList = [&](const wchar_t* panelKey, const wchar_t* templateKey)
            {
                auto list = ref new xaml_controls::ItemsControl();
                list->Template = safe_cast<xaml_controls::ControlTemplate^>(resource(L"ic"));
                list->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(resource(panelKey));
                list->ItemTemplate = safe_cast<xaml::DataTemplate^>(resource(templateKey));
                list->Width = 200;
                list->Height = 200;
                list->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                list->VerticalAlignment = xaml::VerticalAlignment::Top;
                auto items = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int i = 0; i < 30; ++i)
                {
                    items->Append(i);
                }
                list->ItemsSource = items;
                root->Children->Append(list);
                return list;
            };
            logicalList = makeList(L"p", L"d");
            horizontalLogicalList = makeList(L"ph", L"dh");
            xaml_controls::Grid::SetColumn(horizontalLogicalList, 1);
            xaml_controls::Grid::SetRow(horizontalLogicalList, 1);
        });
        TestServices::WindowHelper->WaitForIdle();

        for (int i = 0; i < 4; ++i)
        {
            const auto& barCase = cases[i];
            xaml::Visibility horizontal = xaml::Visibility::Collapsed, vertical = xaml::Visibility::Collapsed;
            double viewportWidth = 0, viewportHeight = 0, extentWidth = 0, extentHeight = 0;
            RunOnUIThread([&]()
            {
                horizontal = viewers[i]->ComputedHorizontalScrollBarVisibility;
                vertical = viewers[i]->ComputedVerticalScrollBarVisibility;
                viewportWidth = viewers[i]->ViewportWidth;
                viewportHeight = viewers[i]->ViewportHeight;
                extentWidth = viewers[i]->ExtentWidth;
                extentHeight = viewers[i]->ExtentHeight;
            });
            LOG_OUTPUT(L"Content %dx%d: bars (%d, %d), viewport %fx%f, extent %fx%f.", barCase.width, barCase.height,
                static_cast<int>(horizontal), static_cast<int>(vertical), viewportWidth, viewportHeight, extentWidth, extentHeight);
            VERIFY_ARE_EQUAL(barCase.horizontalVisible ? xaml::Visibility::Visible : xaml::Visibility::Collapsed, horizontal);
            VERIFY_ARE_EQUAL(barCase.verticalVisible ? xaml::Visibility::Visible : xaml::Visibility::Collapsed, vertical);
            VERIFY_ARE_EQUAL(barCase.verticalVisible ? 180.0 : 200.0, viewportWidth);
            VERIFY_ARE_EQUAL(barCase.horizontalVisible ? 180.0 : 200.0, viewportHeight);
            VERIFY_ARE_EQUAL(static_cast<double>(barCase.width), extentWidth);
            VERIFY_ARE_EQUAL(static_cast<double>(barCase.height), extentHeight);
        }

        // Logical scrolling (VirtualizingStackPanel, viewport follows the measure constraint), 30 items of 190x20: the vertical
        // bar appears, the viewport shrinks to 180 < 190, so the horizontal bar must appear too.
        xaml::Visibility horizontal = xaml::Visibility::Collapsed, vertical = xaml::Visibility::Collapsed;
        double viewportWidth = 0, extentWidth = 0, extentHeight = -1;
        RunOnUIThread([&]()
        {
            auto sv = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(logicalList);
            if (sv)
            {
                horizontal = sv->ComputedHorizontalScrollBarVisibility;
                vertical = sv->ComputedVerticalScrollBarVisibility;
                viewportWidth = sv->ViewportWidth;
                extentWidth = sv->ExtentWidth;
                extentHeight = sv->ExtentHeight;
            }
        });
        LOG_OUTPUT(L"Logical list: bars (%d, %d), viewport width %f, extent %fx%f.", static_cast<int>(horizontal), static_cast<int>(vertical), viewportWidth, extentWidth, extentHeight);
        VERIFY_IS_LESS_THAN(extentHeight, 100.0);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(extentHeight, 30.0);
        VERIFY_ARE_EQUAL(190.0, extentWidth);
        VERIFY_ARE_EQUAL(180.0, viewportWidth);
        VERIFY_ARE_EQUAL(xaml::Visibility::Visible, vertical);
        VERIFY_ARE_EQUAL(xaml::Visibility::Visible, horizontal);

        // Mirror case: a horizontal VirtualizingStackPanel (logical horizontal offsets) with 30 items of 20x190: the horizontal
        // bar appears, the viewport height shrinks to 180 < 190, so the vertical bar must appear too.
        double viewportHeight = 0;
        extentWidth = -1;
        extentHeight = -1;
        horizontal = xaml::Visibility::Collapsed;
        vertical = xaml::Visibility::Collapsed;
        RunOnUIThread([&]()
        {
            auto sv = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(horizontalLogicalList);
            if (sv)
            {
                horizontal = sv->ComputedHorizontalScrollBarVisibility;
                vertical = sv->ComputedVerticalScrollBarVisibility;
                viewportHeight = sv->ViewportHeight;
                extentWidth = sv->ExtentWidth;
                extentHeight = sv->ExtentHeight;
            }
        });
        LOG_OUTPUT(L"Horizontal logical list: bars (%d, %d), viewport height %f, extent %fx%f.", static_cast<int>(horizontal), static_cast<int>(vertical), viewportHeight, extentWidth, extentHeight);
        // Logical horizontal extent (item count, far below the 600px pixel width of 30 items), pixel vertical extent.
        VERIFY_IS_LESS_THAN(extentWidth, 100.0);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(extentWidth, 30.0);
        VERIFY_ARE_EQUAL(190.0, extentHeight);
        VERIFY_ARE_EQUAL(180.0, viewportHeight);
        VERIFY_ARE_EQUAL(xaml::Visibility::Visible, horizontal);
        VERIFY_ARE_EQUAL(xaml::Visibility::Visible, vertical);
    }

    void ScrollViewerTemplatePartsIntegrationTests::ValidateIndicatorsHideAfterRetemplating()
    {
        if (!AreScrollBarsAutoHidden())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Windows 'Always show scrollbars' is enabled (UISettings.AutoHideScrollBars is false); the scrolling indicators never auto-hide.");
            return;
        }

        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        TestServices::InputHelper->MoveMouse(wf::Point(390, 390));

        auto indicatorFrame = [](const wchar_t* time, const wchar_t* mode)
        {
            return std::wstring(L"<ObjectAnimationUsingKeyFrames Storyboard.TargetName='VerticalScrollBar' Storyboard.TargetProperty='IndicatorMode'>"
                L"<DiscreteObjectKeyFrame KeyTime='") + time + L"'><DiscreteObjectKeyFrame.Value><ScrollingIndicatorMode>" + mode +
                L"</ScrollingIndicatorMode></DiscreteObjectKeyFrame.Value></DiscreteObjectKeyFrame></ObjectAnimationUsingKeyFrames>";
        };
        const std::wstring markup = L"<Grid" + c_ns + L"Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<Grid.Resources><ControlTemplate x:Key='custom' TargetType='ScrollViewer'><Grid>"
            L"<VisualStateManager.VisualStateGroups><VisualStateGroup x:Name='ScrollingIndicatorStates'><VisualStateGroup.Transitions>"
            L"<VisualTransition From='TouchIndicator' To='NoIndicator'><Storyboard>" + indicatorFrame(L"0:0:0.3", L"None") + L"</Storyboard></VisualTransition>"
            L"<VisualTransition From='MouseIndicator' To='NoIndicator'><Storyboard>" + indicatorFrame(L"0:0:0.3", L"None") + L"</Storyboard></VisualTransition>"
            L"</VisualStateGroup.Transitions><VisualState x:Name='NoIndicator'/>"
            L"<VisualState x:Name='TouchIndicator'><Storyboard>" + indicatorFrame(L"0", L"TouchIndicator") + L"</Storyboard></VisualState>"
            L"<VisualState x:Name='MouseIndicator'><Storyboard>" + indicatorFrame(L"0", L"MouseIndicator") + L"</Storyboard></VisualState>"
            L"<VisualState x:Name='MouseIndicatorFull'/></VisualStateGroup></VisualStateManager.VisualStateGroups>"
            L"<ScrollContentPresenter x:Name='ScrollContentPresenter'/>"
            L"<ScrollBar x:Name='VerticalScrollBar' Orientation='Vertical' HorizontalAlignment='Right' Maximum='{TemplateBinding ScrollableHeight}' "
            L"ViewportSize='{TemplateBinding ViewportHeight}' Value='{TemplateBinding VerticalOffset}' Visibility='{TemplateBinding ComputedVerticalScrollBarVisibility}'/>"
            L"</Grid></ControlTemplate></Grid.Resources>"
            L"<ScrollViewer x:Name='viewer'><Rectangle Width='100' Height='2000' Fill='Red'/></ScrollViewer></Grid>";
        auto root = sh::LoadContent<xaml_controls::Grid>(ref new Platform::String(markup.c_str()));
        VERIFY_IS_NOT_NULL(root);
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        if (root)
        {
            RunOnUIThread([&]() { scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->FindName(L"viewer")); });
        }
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        // Changes the ScrollViewer's template while it is out of the tree.
        auto retemplate = [&](const std::function<void()>& change)
        {
            RunOnUIThread([&]() { root->Children->Clear(); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                change();
                root->Children->Append(scrollViewer);
            });
            TestServices::WindowHelper->WaitForIdle();
        };

        // Scrolls to 'offset', then polls (bounded) the vertical ScrollBar until its indicator has shown and hidden again;
        // returns for how long the indicator was seen.
        auto verifyIndicatorShowsAndHides = [&](double offset)
        {
            RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(offset), nullptr, true); });
            bool shown = false;
            bool hidden = false;
            std::chrono::steady_clock::time_point shownAt = {};
            std::chrono::milliseconds visible(0);
            for (int elapsed = 0; elapsed < 6000 && !hidden; elapsed += 50)
            {
                auto mode = xaml_primitives::ScrollingIndicatorMode::None;
                RunOnUIThread([&]()
                {
                    if (auto bar = dynamic_cast<xaml_primitives::ScrollBar^>(TreeHelper::GetVisualChildByName(scrollViewer, L"VerticalScrollBar")))
                    {
                        mode = bar->IndicatorMode;
                    }
                });
                const auto now = std::chrono::steady_clock::now();
                if (!shown && mode != xaml_primitives::ScrollingIndicatorMode::None)
                {
                    shown = true;
                    shownAt = now;
                }
                else if (shown && mode == xaml_primitives::ScrollingIndicatorMode::None)
                {
                    hidden = true;
                    visible = std::chrono::duration_cast<std::chrono::milliseconds>(now - shownAt);
                }
                if (!hidden)
                {
                    Sleep(50);
                }
            }
            LOG_OUTPUT(L"Scrolled to %f: indicator shown %d, hidden again %d after about %d ms.", offset, shown, hidden, static_cast<int>(visible.count()));
            VERIFY_IS_TRUE(shown);
            VERIFY_IS_TRUE(hidden);
            return visible;
        };

        LOG_OUTPUT(L"Default template.");
        verifyIndicatorShowsAndHides(300);
        verifyIndicatorShowsAndHides(600);

        LOG_OUTPUT(L"Custom template with indicator states.");
        retemplate([&]() { scrollViewer->Template = safe_cast<xaml_controls::ControlTemplate^>(root->Resources->Lookup(ref new Platform::String(L"custom"))); });
        verifyIndicatorShowsAndHides(900);

        LOG_OUTPUT(L"Default template again.");
        retemplate([&]() { scrollViewer->ClearValue(xaml_controls::Control::TemplateProperty); });
        verifyIndicatorShowsAndHides(1200);

        // The default template hides the touch indicator after a 0.5 s VisualTransition that ScrollViewer marks as essential,
        // so it also runs with animations disabled; otherwise the indicator would hide right away.
        LOG_OUTPUT(L"With animations disabled, a newly applied default template still hides the indicator only after its delay.");
        RuntimeEnabledFeatureOverride disableAnimations(RuntimeEnabledFeature::DisableGlobalAnimations, true);
        retemplate([&]() { scrollViewer->Template = safe_cast<xaml_controls::ControlTemplate^>(root->Resources->Lookup(ref new Platform::String(L"custom"))); });
        retemplate([&]() { scrollViewer->ClearValue(xaml_controls::Control::TemplateProperty); });
        for (double offset : { 1500.0, 1800.0 })
        {
            VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<int>(verifyIndicatorShowsAndHides(offset).count()), 350);
        }
    }

} } } } } }
