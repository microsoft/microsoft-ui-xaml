// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SplitMenuFlyoutItemCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace SplitMenuFlyoutItemCoverageTestTypes {

    // Read and written on the UI thread only.
    struct KeyUpProbe
    {
        bool preHandleEnter = false;
        int enterKeyUps = 0;
        bool handledOnArrival = false;
        bool handledAfterBase = false;
    };

    // Records each Enter KeyUp that reaches the item's OnKeyUp, optionally marks it handled first, and records Handled after the base call.
    ref class KeyUpProbeSplitMenuFlyoutItem sealed : public xaml_controls::SplitMenuFlyoutItem
    {
    internal:
        KeyUpProbeSplitMenuFlyoutItem(std::shared_ptr<KeyUpProbe> probe)
            : m_probe(std::move(probe))
        {}

    protected:
        virtual void OnKeyUp(xaml_input::KeyRoutedEventArgs^ args) override
        {
            const bool isEnter = args->Key == ::Windows::System::VirtualKey::Enter;
            if (isEnter)
            {
                ++m_probe->enterKeyUps;
                m_probe->handledOnArrival = args->Handled;
                if (m_probe->preHandleEnter)
                {
                    args->Handled = true;
                }
            }
            xaml_controls::SplitMenuFlyoutItem::OnKeyUp(args);
            if (isEnter)
            {
                m_probe->handledAfterBase = args->Handled;
            }
        }

    private:
        std::shared_ptr<KeyUpProbe> m_probe;
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    namespace
    {
        using Peer = xaml_automation_peers::FrameworkElementAutomationPeer;
        using Pattern = xaml_automation_peers::PatternInterface;
        using AP = xaml_automation::AutomationProperties;
        using VK = ::Windows::System::VirtualKey;

        // Read and written on the UI thread only.
        struct ItemLog
        {
            int clicks = 0;
            int oldPrimaryClicks = 0;
            int suppressedKeyDowns = 0;
            int acceptKeyUps = 0;
            bool lastAcceptKeyUpHandled = false;
            bool swallowPrimaryEnterUp = false;
        };

        struct SplitScene
        {
            xaml_controls::Canvas^ root = nullptr;
            xaml_controls::Button^ target = nullptr;
            xaml_controls::MenuFlyout^ flyout = nullptr;
            xaml_controls::SplitMenuFlyoutItem^ split = nullptr;
            std::shared_ptr<ItemLog> log = std::make_shared<ItemLog>();
            std::shared_ptr<Event> opened = std::make_shared<Event>();
            std::shared_ptr<Event> closed = std::make_shared<Event>();
        };

        // A 600x400 canvas with a placement target and a mouse parking spot far from the menu; menu item 1 is the split item
        // (from splitMarkup, or customSplit when splitMarkup is empty).
        template <typename TClick, typename TOpened, typename TClosed>
        void LoadScene(SplitScene& scene, Platform::String^ splitMarkup, TClick& clickRegistration, TOpened& openedRegistration, TClosed& closedRegistration,
            xaml_controls::SplitMenuFlyoutItem^ customSplit = nullptr)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 400));
            auto log = scene.log;
            auto opened = scene.opened;
            auto closed = scene.closed;
            RunOnUIThread([&]()
            {
                scene.root = safe_cast<xaml_controls::Canvas^>(xaml_markup::XamlReader::Load(
                    L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='White'>"
                    L"<Button Content='Target' Width='100' Height='50' Canvas.Left='40' Canvas.Top='30'/>"
                    L"<Border Background='Gray' Width='40' Height='40' Canvas.Left='540' Canvas.Top='340'/></Canvas>"));
                scene.target = safe_cast<xaml_controls::Button^>(scene.root->Children->GetAt(0));
                Platform::String^ menuMarkup =
                    L"<MenuFlyout xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<MenuFlyoutItem Text='First'/>" + splitMarkup + L"</MenuFlyout>";
                scene.flyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(menuMarkup));
                if (customSplit)
                {
                    scene.flyout->Items->Append(customSplit);
                }
                scene.split = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(scene.flyout->Items->GetAt(1));
                clickRegistration.Attach(scene.split, [log]() { ++log->clicks; });
                openedRegistration.Attach(scene.flyout, [opened]() { opened->Set(); });
                closedRegistration.Attach(scene.flyout, [closed]() { closed->Set(); });
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void ShowMenu(const SplitScene& scene)
        {
            scene.opened->Reset();
            scene.closed->Reset();
            RunOnUIThread([&]()
            {
                scene.flyout->XamlRoot = scene.root->XamlRoot;
                scene.flyout->ShowAt(scene.target);
            });
            scene.opened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        // Never throws (used from scope_exit).
        void HideMenuNoThrow(xaml_controls::MenuFlyout^ flyout)
        {
            try
            {
                RunOnUIThread([flyout]() { if (flyout->IsOpen) { flyout->Hide(); } });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: hiding the MenuFlyout failed.");
            }
        }

        // Detaches the scene's event registrations, then releases the scene's XAML objects on the UI thread so that their final
        // release happens there (SafeEventRegistration and the hideOnExit guard drop their own references on the test thread
        // first). Never throws (used from scope_exit).
        template <typename... TRegistrations>
        void ReleaseSceneNoThrow(SplitScene& scene, TRegistrations&... registrations)
        {
            try
            {
                int detached[] = { 0, (registrations.IsAttached() ? (registrations.Detach(), 1) : 0)... };
                (void)detached;
                RunOnUIThread([&]()
                {
                    scene.split = nullptr;
                    scene.flyout = nullptr;
                    scene.target = nullptr;
                    scene.root = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the scene failed.");
            }
        }

        // Polls a UI-thread condition for up to 5 seconds.
        template <typename TPredicate>
        bool WaitUntil(TPredicate predicate)
        {
            for (int attempt = 0; attempt < 50; ++attempt)
            {
                bool done = false;
                RunOnUIThread([&]() { done = predicate(); });
                if (done)
                {
                    return true;
                }
                Sleep(100);
            }
            return false;
        }

        // The helpers below run on the UI thread.
        xaml_controls::Button^ GetPart(xaml_controls::SplitMenuFlyoutItem^ split, Platform::String^ name)
        {
            return dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(split, name));
        }

        unsigned int OpenPopupCount(const SplitScene& scene)
        {
            return xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(scene.root->XamlRoot)->Size;
        }

        bool Contains(Platform::String^ text, const wchar_t* part)
        {
            return text != nullptr && wcsstr(text->Data(), part) != nullptr;
        }

        bool IsFocused(const SplitScene& scene, xaml::DependencyObject^ element)
        {
            return element && ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot), element);
        }

        Platform::String^ CommonState(xaml_controls::Control^ control)
        {
            auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0));
            auto group = templateRoot ? dynamic_cast<xaml::VisualStateGroup^>(templateRoot->FindName(L"CommonStates")) : nullptr;
            return (group && group->CurrentState) ? group->CurrentState->Name : L"<none>";
        }

        HRESULT InvokeThroughPeer(xaml::UIElement^ element)
        {
            try
            {
                auto peer = Peer::CreatePeerForElement(element);
                auto invoke = peer ? dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(Pattern::Invoke)) : nullptr;
                if (!invoke)
                {
                    return E_NOINTERFACE;
                }
                invoke->Invoke();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }

        xaml_automation::Provider::IExpandCollapseProvider^ ExpandCollapseOf(xaml::UIElement^ element)
        {
            auto peer = Peer::CreatePeerForElement(element);
            return peer ? dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(Pattern::ExpandCollapse)) : nullptr;
        }
    }

    bool SplitMenuFlyoutItemCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SplitMenuFlyoutItemCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SplitMenuFlyoutItemCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SplitMenuFlyoutItemCoverageIntegrationTests::VerifySplitMenuFlyoutItemTemplatePartsAutomationAndRetemplate()
    {
        TestCleanupWrapper cleanup;

        SplitScene scene;
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::SplitMenuFlyoutItem, Click);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        auto oldPrimaryClickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
        LoadScene(scene,
            L"<SplitMenuFlyoutItem Text='Alpha'><SplitMenuFlyoutItem.Template><ControlTemplate TargetType='SplitMenuFlyoutItem'><Grid Width='220' Height='32'>"
            L"<Button x:Name='PrimaryButton' AutomationProperties.Name='PrimaryPartName' Content='P' Width='170' HorizontalAlignment='Left'/>"
            L"<Button x:Name='SecondaryButton' AutomationProperties.Name='CustomMore' Content='S' Width='40' HorizontalAlignment='Right'/>"
            L"</Grid></ControlTemplate></SplitMenuFlyoutItem.Template><MenuFlyoutItem Text='Sub1'/><MenuFlyoutItem Text='Sub2'/></SplitMenuFlyoutItem>",
            clickRegistration, openedRegistration, closedRegistration);
        ShowMenu(scene);
        // Declared before hideOnExit so that it runs after the menu is hidden.
        auto releaseScene = wil::scope_exit([&]() { ReleaseSceneNoThrow(scene, clickRegistration, openedRegistration, closedRegistration, oldPrimaryClickRegistration); });
        auto hideOnExit = wil::scope_exit([flyout = scene.flyout]() { HideMenuNoThrow(flyout); });

        auto log = scene.log;
        Platform::String^ itemName = nullptr;
        Platform::String^ secondaryNames[3] = {};
        bool primarySourceIsItemPeer = false;
        xaml_automation_peers::AutomationPeer^ itemPeer = nullptr;
        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        xaml_controls::ISubMenuOwner^ owner = nullptr;
        xaml_controls::Button^ oldPrimary = nullptr;
        RunOnUIThread([&]()
        {
            oldPrimary = GetPart(scene.split, L"PrimaryButton");
            itemPeer = Peer::CreatePeerForElement(scene.split);
            owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.split);
            expandCollapse = ExpandCollapseOf(scene.split);
            if (oldPrimary && itemPeer)
            {
                itemName = AP::GetName(scene.split);
                secondaryNames[0] = AP::GetName(GetPart(scene.split, L"SecondaryButton"));
                primarySourceIsItemPeer = ControlHelper::AreSameObject(Peer::CreatePeerForElement(oldPrimary)->EventsSource, itemPeer);
            }
        });
        VERIFY_IS_TRUE(oldPrimary && itemPeer && owner && expandCollapse);
        if (!oldPrimary || !itemPeer || !owner || !expandCollapse)
        {
            return;
        }

        LOG_OUTPUT(L"The custom primary name is promoted to the item; the custom secondary name survives expand/collapse.");
        RunOnUIThread([&]() { expandCollapse->Expand(); });
        VERIFY_IS_TRUE(WaitUntil([&]() { return owner->IsSubMenuOpen; }));
        RunOnUIThread([&]()
        {
            secondaryNames[1] = AP::GetName(GetPart(scene.split, L"SecondaryButton"));
            expandCollapse->Collapse();
        });
        VERIFY_IS_TRUE(WaitUntil([&]() { return !owner->IsSubMenuOpen; }));
        RunOnUIThread([&]() { secondaryNames[2] = AP::GetName(GetPart(scene.split, L"SecondaryButton")); });
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"PrimaryPartName", itemName));
        VERIFY_IS_TRUE(primarySourceIsItemPeer);
        for (auto name : secondaryNames)
        {
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"CustomMore", name));
        }

        xaml_automation_peers::AutomationPeer^ appSourcePeer = nullptr;
        RunOnUIThread([&]()
        {
            appSourcePeer = Peer::CreatePeerForElement(scene.target);
            itemPeer->EventsSource = appSourcePeer;
            oldPrimaryClickRegistration.Attach(oldPrimary, [log]() { ++log->oldPrimaryClicks; });
            scene.split->ClearValue(xaml_controls::Control::TemplateProperty);
        });
        VERIFY_IS_TRUE(WaitUntil([&]()
        {
            auto primary = GetPart(scene.split, L"PrimaryButton");
            return primary && !ControlHelper::AreSameObject(primary, oldPrimary);
        }));
        TestServices::WindowHelper->WaitForIdle();

        bool newSourceIsAppSource = false;
        Platform::String^ generatedName = nullptr;
        HRESULT oldPrimaryInvoke = E_UNEXPECTED;
        xaml_controls::Button^ newPrimary = nullptr;
        RunOnUIThread([&]()
        {
            newPrimary = GetPart(scene.split, L"PrimaryButton");
            auto newSecondary = GetPart(scene.split, L"SecondaryButton");
            if (newPrimary && newSecondary)
            {
                newSourceIsAppSource = ControlHelper::AreSameObject(Peer::CreatePeerForElement(newPrimary)->EventsSource, appSourcePeer);
                generatedName = AP::GetName(newSecondary);
                oldPrimaryInvoke = InvokeThroughPeer(oldPrimary);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        ItemLog afterOldInvoke;
        RunOnUIThread([&]() { afterOldInvoke = *log; });
        VERIFY_IS_NOT_NULL(newPrimary);
        if (!newPrimary)
        {
            return;
        }
        VERIFY_IS_TRUE(newSourceIsAppSource);
        LOG_OUTPUT(L"Generated secondary name: '%s'", generatedName ? generatedName->Data() : L"<null>");
        VERIFY_IS_TRUE(Contains(generatedName, L"PrimaryPartName"));
        VERIFY_IS_FALSE(Contains(generatedName, L"CustomMore"));
        VERIFY_ARE_EQUAL(S_OK, oldPrimaryInvoke);
        VERIFY_ARE_EQUAL(1, afterOldInvoke.oldPrimaryClicks);
        VERIFY_ARE_EQUAL(0, afterOldInvoke.clicks);
        // The Closed wait below must be satisfied by the new primary's invoke only.
        VERIFY_IS_FALSE(scene.closed->HasFired());

        Platform::String^ renamed = nullptr;
        RunOnUIThread([&]()
        {
            AP::SetName(scene.split, L"Renamed");
            renamed = AP::GetName(GetPart(scene.split, L"SecondaryButton"));
        });
        VERIFY_IS_TRUE(Contains(renamed, L"Renamed"));
        VERIFY_IS_FALSE(Contains(renamed, L"PrimaryPartName"));

        HRESULT newPrimaryInvoke = E_UNEXPECTED;
        RunOnUIThread([&]() { newPrimaryInvoke = InvokeThroughPeer(newPrimary); });
        VERIFY_ARE_EQUAL(S_OK, newPrimaryInvoke);
        scene.closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        ItemLog finalLog;
        RunOnUIThread([&]()
        {
            finalLog = *log;
            itemPeer = appSourcePeer = nullptr;
            oldPrimary = newPrimary = nullptr;
        });
        VERIFY_ARE_EQUAL(1, finalLog.clicks);
        VERIFY_ARE_EQUAL(1, finalLog.oldPrimaryClicks);
    }

    void SplitMenuFlyoutItemCoverageIntegrationTests::VerifySplitMenuFlyoutItemKeyUpActivatesFocusedPart()
    {
        TestCleanupWrapper cleanup;

        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        SplitScene scene;
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::SplitMenuFlyoutItem, Click);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        // A derived item whose OnKeyUp override reaches the base OnKeyUp directly (also for a KeyUp it marked handled itself).
        auto probe = std::make_shared<SplitMenuFlyoutItemCoverageTestTypes::KeyUpProbe>();
        xaml_controls::SplitMenuFlyoutItem^ probeItem = nullptr;
        RunOnUIThread([&]()
        {
            probeItem = ref new SplitMenuFlyoutItemCoverageTestTypes::KeyUpProbeSplitMenuFlyoutItem(probe);
            probeItem->Text = L"Split";
            for (auto text : { L"Sub1", L"Sub2" })
            {
                auto sub = ref new xaml_controls::MenuFlyoutItem();
                sub->Text = ref new Platform::String(text);
                probeItem->Items->Append(sub);
            }
        });
        LoadScene(scene, L"", clickRegistration, openedRegistration, closedRegistration, probeItem);
        // Declared before hideOnExit so that it runs after the menu is hidden.
        auto releaseScene = wil::scope_exit([&]() { ReleaseSceneNoThrow(scene, clickRegistration, openedRegistration, closedRegistration); });
        auto hideOnExit = wil::scope_exit([flyout = scene.flyout]() { HideMenuNoThrow(flyout); });
        // Hover-mode parts click when the pointer enters them: park the mouse far from the menu.
        xaml_controls::Border^ park = nullptr;
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]() { park = safe_cast<xaml_controls::Border^>(scene.root->Children->GetAt(1)); xamlRoot = scene.root->XamlRoot; });
        TestServices::InputHelper->MoveMouse(park);
        TestServices::WindowHelper->SetLastInputMethod(LastInputDeviceType::Keyboard, xamlRoot);
        ShowMenu(scene);
        RunOnUIThread([&]() { safe_cast<xaml_controls::Control^>(scene.flyout->Items->GetAt(0))->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Down();
        VERIFY_IS_TRUE(WaitUntil([&]() { return IsFocused(scene, GetPart(scene.split, L"PrimaryButton")); }));

        auto log = scene.log;
        auto keyDownHandler = ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (args->Key == VK::Space || args->Key == VK::Enter)
            {
                ++log->suppressedKeyDowns;
                args->Handled = true;
            }
        });
        auto primaryKeyUpHandler = ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (log->swallowPrimaryEnterUp && args->Key == VK::Enter)
            {
                args->Handled = true;
            }
        });
        auto itemKeyUpHandler = ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (args->Key == VK::Space || args->Key == VK::Enter)
            {
                ++log->acceptKeyUps;
                log->lastAcceptKeyUpHandled = args->Handled;
            }
        });
        xaml_controls::Button^ primary = nullptr;
        xaml_controls::Button^ secondary = nullptr;
        xaml_controls::ISubMenuOwner^ owner = nullptr;
        RunOnUIThread([&]()
        {
            primary = GetPart(scene.split, L"PrimaryButton");
            secondary = GetPart(scene.split, L"SecondaryButton");
            owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.split);
            if (primary && secondary)
            {
                // Parts in Hover click mode ignore Enter/Space; the app swallows their key-down so only the item's KeyUp can act.
                primary->ClickMode = xaml_controls::ClickMode::Hover;
                secondary->ClickMode = xaml_controls::ClickMode::Hover;
                primary->AddHandler(xaml::UIElement::KeyDownEvent, keyDownHandler, false);
                secondary->AddHandler(xaml::UIElement::KeyDownEvent, keyDownHandler, false);
                primary->AddHandler(xaml::UIElement::KeyUpEvent, primaryKeyUpHandler, false);
                scene.split->AddHandler(xaml::UIElement::KeyUpEvent, itemKeyUpHandler, true);
                log->swallowPrimaryEnterUp = true;
            }
        });
        auto removeHandlersOnExit = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (primary && secondary)
                    {
                        primary->RemoveHandler(xaml::UIElement::KeyDownEvent, keyDownHandler);
                        secondary->RemoveHandler(xaml::UIElement::KeyDownEvent, keyDownHandler);
                        primary->RemoveHandler(xaml::UIElement::KeyUpEvent, primaryKeyUpHandler);
                        scene.split->RemoveHandler(xaml::UIElement::KeyUpEvent, itemKeyUpHandler);
                    }
                    primary = secondary = nullptr;
                    owner = nullptr;
                    probeItem = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the key handlers failed.");
            }
        });
        VERIFY_IS_TRUE(primary && secondary && owner);
        if (!primary || !secondary || !owner)
        {
            return;
        }

        auto readLog = [&]()
        {
            ItemLog copy;
            RunOnUIThread([&]() { copy = *log; });
            return copy;
        };
        auto resetProbe = [&](bool preHandleEnter)
        {
            RunOnUIThread([&]() { *probe = SplitMenuFlyoutItemCoverageTestTypes::KeyUpProbe{}; probe->preHandleEnter = preHandleEnter; });
        };
        auto readProbe = [&]()
        {
            SplitMenuFlyoutItemCoverageTestTypes::KeyUpProbe copy;
            RunOnUIThread([&]() { copy = *probe; });
            return copy;
        };

        LOG_OUTPUT(L"Enter whose KeyUp the app handled on the primary part: the item ignores it.");
        TestServices::KeyboardHelper->Enter();
        TestServices::WindowHelper->WaitForIdle();
        auto ignored = readLog();
        VERIFY_ARE_EQUAL(1, ignored.suppressedKeyDowns);
        VERIFY_ARE_EQUAL(1, ignored.acceptKeyUps);
        VERIFY_IS_TRUE(ignored.lastAcceptKeyUpHandled);
        VERIFY_ARE_EQUAL(0, ignored.clicks);
        VERIFY_IS_FALSE(scene.closed->HasFired());
        RunOnUIThread([&]() { log->swallowPrimaryEnterUp = false; });

        LOG_OUTPUT(L"Enter on the primary part that a derived item's OnKeyUp marks handled before calling the base: the base ignores it.");
        resetProbe(true);
        TestServices::KeyboardHelper->Enter();
        TestServices::WindowHelper->WaitForIdle();
        auto preHandled = readProbe();
        auto preHandledLog = readLog();
        bool stillOpen = false;
        bool primaryStillFocused = false;
        RunOnUIThread([&]() { stillOpen = scene.flyout->IsOpen; primaryStillFocused = IsFocused(scene, primary); });
        LOG_OUTPUT(L"Derived OnKeyUp: Enter KeyUps=%d, handled on arrival=%d, handled after base=%d.",
            preHandled.enterKeyUps, preHandled.handledOnArrival, preHandled.handledAfterBase);
        // The KeyUp reached the item unhandled, so only the override's own Handled = true keeps the base from invoking the item.
        VERIFY_ARE_EQUAL(1, preHandled.enterKeyUps);
        VERIFY_IS_FALSE(preHandled.handledOnArrival);
        VERIFY_ARE_EQUAL(2, preHandledLog.suppressedKeyDowns);
        VERIFY_ARE_EQUAL(0, preHandledLog.clicks);
        VERIFY_IS_TRUE(stillOpen);
        VERIFY_IS_TRUE(primaryStillFocused);
        VERIFY_IS_FALSE(scene.closed->HasFired());
        resetProbe(false);

        TestServices::KeyboardHelper->Right();
        VERIFY_IS_TRUE(WaitUntil([&]() { return IsFocused(scene, secondary); }));
        LOG_OUTPUT(L"Space on the secondary part: the item's KeyUp opens the sub menu.");
        TestServices::KeyboardHelper->Space();
        VERIFY_IS_TRUE(WaitUntil([&]() { return owner->IsSubMenuOpen; }));
        TestServices::WindowHelper->WaitForIdle();
        auto opened = readLog();
        VERIFY_ARE_EQUAL(3, opened.acceptKeyUps);
        VERIFY_IS_TRUE(opened.lastAcceptKeyUpHandled);
        VERIFY_ARE_EQUAL(0, opened.clicks);
        VERIFY_IS_FALSE(scene.closed->HasFired());

        TestServices::KeyboardHelper->Left();
        VERIFY_IS_TRUE(WaitUntil([&]() { return !owner->IsSubMenuOpen && IsFocused(scene, secondary); }));
        TestServices::KeyboardHelper->Left();
        VERIFY_IS_TRUE(WaitUntil([&]() { return IsFocused(scene, primary); }));

        LOG_OUTPUT(L"Enter on the primary part: the item's KeyUp invokes the item and marks the KeyUp handled.");
        resetProbe(false);
        TestServices::KeyboardHelper->Enter();
        scene.closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        auto invoked = readLog();
        auto invokedProbe = readProbe();
        LOG_OUTPUT(L"Derived OnKeyUp: Enter KeyUps=%d, handled on arrival=%d, handled after base=%d.",
            invokedProbe.enterKeyUps, invokedProbe.handledOnArrival, invokedProbe.handledAfterBase);
        VERIFY_ARE_EQUAL(4, invoked.suppressedKeyDowns);
        VERIFY_ARE_EQUAL(1, invoked.clicks);
        // Handled is read right after the base OnKeyUp returns (the menu closes while the KeyUp is still being routed).
        VERIFY_ARE_EQUAL(1, invokedProbe.enterKeyUps);
        VERIFY_IS_FALSE(invokedProbe.handledOnArrival);
        VERIFY_IS_TRUE(invokedProbe.handledAfterBase);
    }

    void SplitMenuFlyoutItemCoverageIntegrationTests::VerifySplitMenuFlyoutItemMouseSubMenuToggleCloseTreeAndPrimaryPress()
    {
        TestCleanupWrapper cleanup;

        SplitScene scene;
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::SplitMenuFlyoutItem, Click);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        LoadScene(scene,
            L"<SplitMenuFlyoutItem Text='Split'><MenuFlyoutItem Text='Sub1'/>"
            L"<MenuFlyoutSubItem Text='Nested'><MenuFlyoutItem Text='Deep'/></MenuFlyoutSubItem></SplitMenuFlyoutItem>",
            clickRegistration, openedRegistration, closedRegistration);
        ShowMenu(scene);
        // Declared before hideOnExit so that it runs after the menu is hidden.
        auto releaseScene = wil::scope_exit([&]() { ReleaseSceneNoThrow(scene, clickRegistration, openedRegistration, closedRegistration); });
        auto hideOnExit = wil::scope_exit([flyout = scene.flyout]() { HideMenuNoThrow(flyout); });

        xaml_controls::Button^ primary = nullptr;
        xaml_controls::Button^ secondary = nullptr;
        xaml_controls::ISubMenuOwner^ owner = nullptr;
        xaml_controls::ISubMenuOwner^ nestedOwner = nullptr;
        unsigned int menuPopups = 0;
        RunOnUIThread([&]()
        {
            primary = GetPart(scene.split, L"PrimaryButton");
            secondary = GetPart(scene.split, L"SecondaryButton");
            owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.split);
            nestedOwner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.split->Items->GetAt(1));
            menuPopups = OpenPopupCount(scene);
        });
        VERIFY_IS_TRUE(primary && secondary && owner && nestedOwner);
        if (!primary || !secondary || !owner || !nestedOwner)
        {
            return;
        }

        struct MenuState
        {
            bool subMenuOpen = false;
            bool nestedOpen = false;
            unsigned int popups = 0;
            bool menuOpen = false;
        };
        auto readState = [&]()
        {
            MenuState state;
            RunOnUIThread([&]()
            {
                state.subMenuOpen = owner->IsSubMenuOpen;
                state.nestedOpen = nestedOwner->IsSubMenuOpen;
                state.popups = OpenPopupCount(scene);
                state.menuOpen = scene.flyout->IsOpen;
            });
            return state;
        };

        LOG_OUTPUT(L"Hover opens the sub menu; a click on the secondary part closes it.");
        TestServices::InputHelper->MoveMouse(secondary);
        VERIFY_IS_TRUE(WaitUntil([&]() { return owner->IsSubMenuOpen; }));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(menuPopups + 1, readState().popups);
        TestServices::InputHelper->LeftMouseClick(secondary);
        VERIFY_IS_TRUE(WaitUntil([&]() { return !owner->IsSubMenuOpen; }));
        TestServices::WindowHelper->WaitForIdle();
        auto toggledClosed = readState();
        VERIFY_IS_FALSE(toggledClosed.subMenuOpen);
        VERIFY_ARE_EQUAL(menuPopups, toggledClosed.popups);
        VERIFY_IS_TRUE(toggledClosed.menuOpen);

        TestServices::InputHelper->LeftMouseClick(secondary);
        VERIFY_IS_TRUE(WaitUntil([&]() { return owner->IsSubMenuOpen; }));
        RunOnUIThread([&]()
        {
            auto nestedExpand = ExpandCollapseOf(safe_cast<xaml::UIElement^>(scene.split->Items->GetAt(1)));
            if (nestedExpand)
            {
                nestedExpand->Expand();
            }
        });
        VERIFY_IS_TRUE(WaitUntil([&]() { return nestedOwner->IsSubMenuOpen; }));
        TestServices::WindowHelper->WaitForIdle();
        auto treeOpen = readState();
        VERIFY_IS_TRUE(treeOpen.subMenuOpen);
        VERIFY_ARE_EQUAL(menuPopups + 2, treeOpen.popups);

        LOG_OUTPUT(L"CloseSubMenuTree closes both sub menus; the menu stays open.");
        HRESULT closeTreeResult = E_UNEXPECTED;
        RunOnUIThread([&]()
        {
            try
            {
                owner->CloseSubMenuTree();
                closeTreeResult = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                closeTreeResult = e->HResult;
            }
        });
        VERIFY_ARE_EQUAL(S_OK, closeTreeResult);
        VERIFY_IS_TRUE(WaitUntil([&]() { return !owner->IsSubMenuOpen && !nestedOwner->IsSubMenuOpen; }));
        TestServices::WindowHelper->WaitForIdle();
        auto treeClosed = readState();
        VERIFY_ARE_EQUAL(menuPopups, treeClosed.popups);
        VERIFY_IS_TRUE(treeClosed.menuOpen);
        VERIFY_IS_FALSE(scene.closed->HasFired());

        LOG_OUTPUT(L"Pressing the primary part shows PrimaryPressed; releasing invokes the item.");
        TestServices::InputHelper->MoveMouse(primary);
        TestServices::WindowHelper->WaitForIdle();
        Platform::String^ stateBeforePress = nullptr;
        RunOnUIThread([&]() { stateBeforePress = CommonState(scene.split); });
        TestServices::InputHelper->MouseButtonDown(primary, 0, 0, MouseButton::Left);
        auto releaseMouse = wil::scope_exit([primary]()
        {
            try
            {
                TestServices::InputHelper->MouseButtonUp(primary, 0, 0, MouseButton::Left);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the mouse button failed.");
            }
        });
        bool pressedState = WaitUntil([&]() { return Platform::String::CompareOrdinal(L"PrimaryPressed", CommonState(scene.split)) == 0; });
        int clicksWhilePressed = -1;
        RunOnUIThread([&]() { clicksWhilePressed = scene.log->clicks; });
        releaseMouse.reset();
        scene.closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        int clicks = -1;
        RunOnUIThread([&]()
        {
            clicks = scene.log->clicks;
            owner = nestedOwner = nullptr;
            secondary = nullptr;
        });
        VERIFY_ARE_NOT_EQUAL(0, Platform::String::CompareOrdinal(L"PrimaryPressed", stateBeforePress));
        VERIFY_IS_TRUE(pressedState);
        VERIFY_ARE_EQUAL(0, clicksWhilePressed);
        VERIFY_ARE_EQUAL(1, clicks);
    }

    void SplitMenuFlyoutItemCoverageIntegrationTests::VerifySplitMenuFlyoutItemLoneEnterKeyUpOnPointerFocusedItemDoesNotInvoke()
    {
        TestCleanupWrapper cleanup;

        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        SplitScene scene;
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::SplitMenuFlyoutItem, Click);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        LoadScene(scene, L"<SplitMenuFlyoutItem Text='Split'><MenuFlyoutItem Text='Sub1'/><MenuFlyoutItem Text='Sub2'/></SplitMenuFlyoutItem>",
            clickRegistration, openedRegistration, closedRegistration);
        // Declared before hideOnExit so that it runs after the menu is hidden.
        auto releaseScene = wil::scope_exit([&]() { ReleaseSceneNoThrow(scene, clickRegistration, openedRegistration, closedRegistration); });
        auto hideOnExit = wil::scope_exit([flyout = scene.flyout]() { HideMenuNoThrow(flyout); });
        // Keep the mouse far from the menu so no hover opens the sub menu or moves focus.
        xaml_controls::Border^ park = nullptr;
        RunOnUIThread([&]() { park = safe_cast<xaml_controls::Border^>(scene.root->Children->GetAt(1)); });
        TestServices::InputHelper->MoveMouse(park);
        ShowMenu(scene);

        LOG_OUTPUT(L"Pointer focus on the item stays on the item; neither part is focused.");
        xaml_controls::Button^ primary = nullptr;
        xaml_controls::Button^ secondary = nullptr;
        xaml_controls::ISubMenuOwner^ owner = nullptr;
        bool focusAccepted = false;
        RunOnUIThread([&]()
        {
            primary = GetPart(scene.split, L"PrimaryButton");
            secondary = GetPart(scene.split, L"SecondaryButton");
            owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.split);
            focusAccepted = scene.split->Focus(xaml::FocusState::Pointer);
        });
        auto releaseOnExit = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { primary = secondary = nullptr; owner = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the parts failed.");
            }
        });
        VERIFY_IS_TRUE(primary && secondary && owner);
        if (!primary || !secondary || !owner)
        {
            return;
        }
        VERIFY_IS_TRUE(focusAccepted);
        TestServices::WindowHelper->WaitForIdle();
        bool itemFocused = false;
        bool partFocused = true;
        xaml::FocusState itemFocusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]()
        {
            itemFocused = IsFocused(scene, scene.split);
            partFocused = IsFocused(scene, primary) || IsFocused(scene, secondary);
            itemFocusState = scene.split->FocusState;
        });
        VERIFY_IS_TRUE(itemFocused);
        VERIFY_IS_FALSE(partFocused);
        VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, itemFocusState);
        VERIFY_IS_FALSE(scene.closed->HasFired());

        // A full Enter/Space/GamepadA press on the item opens its sub menu on key-down (cascading menu key handling), so the
        // item's own key-up fallback is observed with a lone Enter key-up: without the matching key-down the item is not
        // pressed, so the key-up must neither invoke the item nor open its sub menu.
        LOG_OUTPUT(L"A lone Enter key-up on the pointer-focused item neither invokes the item nor opens its sub menu.");
        auto keyUps = std::make_shared<int>(0);
        auto rootKeyUpHandler = ref new xaml_input::KeyEventHandler([keyUps](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (args->Key == VK::Enter)
            {
                ++*keyUps;
            }
        });
        RunOnUIThread([&]() { scene.root->AddHandler(xaml::UIElement::KeyUpEvent, rootKeyUpHandler, true); });
        auto removeRootHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { scene.root->RemoveHandler(xaml::UIElement::KeyUpEvent, rootKeyUpHandler); });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the key-up handler failed.");
            }
        });
        TestServices::KeyboardHelper->PressKeySequence(L"$u$_enter");
        // Positive control: the key-up reached the tree (handledEventsToo observer on the root).
        VERIFY_IS_TRUE(WaitUntil([&]() { return *keyUps > 0; }));
        TestServices::WindowHelper->WaitForIdle();
        int keyUpsSeen = -1;
        int clicks = -1;
        bool subMenuOpen = true;
        bool menuOpen = false;
        bool itemStillFocused = false;
        RunOnUIThread([&]()
        {
            keyUpsSeen = *keyUps;
            clicks = scene.log->clicks;
            subMenuOpen = owner->IsSubMenuOpen;
            menuOpen = scene.flyout->IsOpen;
            itemStillFocused = IsFocused(scene, scene.split);
        });
        VERIFY_ARE_EQUAL(1, keyUpsSeen);
        VERIFY_ARE_EQUAL(0, clicks);
        VERIFY_IS_FALSE(subMenuOpen);
        VERIFY_IS_TRUE(menuOpen);
        VERIFY_IS_TRUE(itemStillFocused);
        VERIFY_IS_FALSE(scene.closed->HasFired());
    }

    void SplitMenuFlyoutItemCoverageIntegrationTests::VerifySplitMenuFlyoutItemLongNameSecondaryButtonAutomationName()
    {
        TestCleanupWrapper cleanup;

        const std::wstring longText(1500, L'A');
        const std::wstring longCustomName(1500, L'B');

        SplitScene scene;
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::SplitMenuFlyoutItem, Click);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);

        xaml_controls::SplitMenuFlyoutItem^ customSplit = nullptr;
        RunOnUIThread([&]()
        {
            customSplit = ref new xaml_controls::SplitMenuFlyoutItem();
            customSplit->Text = ref new Platform::String(longText.c_str());
            auto subItem = ref new xaml_controls::MenuFlyoutItem();
            subItem->Text = L"Sub1";
            customSplit->Items->Append(subItem);
        });

        LoadScene(scene, nullptr, clickRegistration, openedRegistration, closedRegistration, customSplit);
        ShowMenu(scene);
        auto releaseScene = wil::scope_exit([&]() { ReleaseSceneNoThrow(scene, clickRegistration, openedRegistration, closedRegistration); });
        auto hideOnExit = wil::scope_exit([flyout = scene.flyout]() { HideMenuNoThrow(flyout); });

        Platform::String^ closedSecondaryName = nullptr;
        Platform::String^ openedSecondaryName = nullptr;
        Platform::String^ customSecondaryName = nullptr;
        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        xaml_controls::ISubMenuOwner^ owner = nullptr;

        RunOnUIThread([&]()
        {
            auto secondary = GetPart(scene.split, L"SecondaryButton");
            VERIFY_IS_NOT_NULL(secondary);
            closedSecondaryName = AP::GetName(secondary);
            owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.split);
            expandCollapse = ExpandCollapseOf(scene.split);
        });
        VERIFY_IS_TRUE(owner != nullptr && expandCollapse != nullptr);
        VERIFY_IS_TRUE(Contains(closedSecondaryName, longText.c_str()));

        RunOnUIThread([&]() { expandCollapse->Expand(); });
        VERIFY_IS_TRUE(WaitUntil([&]() { return owner->IsSubMenuOpen; }));
        RunOnUIThread([&]()
        {
            openedSecondaryName = AP::GetName(GetPart(scene.split, L"SecondaryButton"));
            expandCollapse->Collapse();
        });
        VERIFY_IS_TRUE(WaitUntil([&]() { return !owner->IsSubMenuOpen; }));
        VERIFY_IS_TRUE(Contains(openedSecondaryName, longText.c_str()));
        VERIFY_ARE_NOT_EQUAL(0, Platform::String::CompareOrdinal(closedSecondaryName, openedSecondaryName));

        // Also verify a long explicit AutomationProperties.Name (> 1024 chars) formats cleanly.
        RunOnUIThread([&]()
        {
            AP::SetName(scene.split, ref new Platform::String(longCustomName.c_str()));
            customSecondaryName = AP::GetName(GetPart(scene.split, L"SecondaryButton"));
        });
        VERIFY_IS_TRUE(Contains(customSecondaryName, longCustomName.c_str()));
    }

} } } } } }