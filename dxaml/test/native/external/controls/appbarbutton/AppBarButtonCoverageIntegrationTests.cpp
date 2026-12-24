// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "AppBarButtonCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <mutex>
#include <algorithm>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>
#include <UIAutomationHelper.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <FocusTestHelper.h>
#include <PopupsAndMenusTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {

    namespace
    {
        // ExpandCollapseState values that UIA clients were notified of. Written on the UIA event thread, read on the test thread.
        struct ExpandCollapseNotifications
        {
            std::mutex lock;
            std::vector<int> newValues;
            int awaitedValue = -1;
            std::shared_ptr<Event> awaitedArrived = std::make_shared<Event>();

            // Forgets earlier notifications and waits for the given value from now on.
            void Await(xaml_automation::ExpandCollapseState value)
            {
                std::lock_guard<std::mutex> guard(lock);
                newValues.clear();
                awaitedValue = static_cast<int>(value);
                awaitedArrived->Reset();
            }

            std::vector<int> Snapshot()
            {
                std::lock_guard<std::mutex> guard(lock);
                return newValues;
            }
        };

        // A UIA property changed handler that records the new value of every ExpandCollapseState notification.
        class ExpandCollapseStateRecorder : public AutomationClient::AutomationEventHandlerBase<IUIAutomationPropertyChangedEventHandler>
        {
        public:
            ExpandCollapseStateRecorder(std::shared_ptr<AutomationClient::AutomationClientManager> manager, std::shared_ptr<ExpandCollapseNotifications> notifications)
                : AutomationEventHandlerBase(manager, notifications->awaitedArrived, TreeScope_Subtree)
                , m_notifications(notifications)
            {
            }

            HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(
                __RPC__in_opt IUIAutomationElement* /*sender*/,
                PROPERTYID propertyId,
                VARIANT newValue) override
            {
                if (propertyId != UIA_ExpandCollapseExpandCollapseStatePropertyId)
                {
                    return S_OK;
                }

                // A value that is not an integer is recorded as -1 so that it can never satisfy an expectation.
                int value = -1;
                VARIANT converted;
                ::VariantInit(&converted);
                if (SUCCEEDED(::VariantChangeType(&converted, &newValue, 0, VT_I4)))
                {
                    value = converted.lVal;
                }
                ::VariantClear(&converted);

                std::lock_guard<std::mutex> guard(m_notifications->lock);
                m_notifications->newValues.push_back(value);
                if (value == m_notifications->awaitedValue)
                {
                    m_notifications->awaitedArrived->Set();
                }
                return S_OK;
            }

            void AttachEventHandler() override
            {
                wrl::ComPtr<IUIAutomation> automation;
                wrl::ComPtr<IUIAutomationCacheRequest> cacheRequest;
                m_spAClientManager->GetAutomation(&automation);
                m_spAClientManager->GetCurrentUIAutomationElement(&m_spUIAutomationElement);
                m_spAClientManager->GetCurrentCacheRequest(&cacheRequest);
                PROPERTYID propertyId = UIA_ExpandCollapseExpandCollapseStatePropertyId;
                VERIFY_SUCCEEDED(automation->AddPropertyChangedEventHandlerNativeArray(m_spUIAutomationElement.Get(), m_treeScope, cacheRequest.Get(), this, &propertyId, 1));
                m_attached = true;
            }

            void RemoveEventHandler() override
            {
                if (m_attached)
                {
                    wrl::ComPtr<IUIAutomation> automation;
                    m_spAClientManager->GetAutomation(&automation);
                    m_attached = false;
                    VERIFY_SUCCEEDED(automation->RemovePropertyChangedEventHandler(m_spUIAutomationElement.Get(), this));
                }
            }

        private:
            std::shared_ptr<ExpandCollapseNotifications> m_notifications;
            bool m_attached = false;
        };

        bool Contains(const std::vector<int>& values, xaml_automation::ExpandCollapseState value)
        {
            return std::find(values.begin(), values.end(), static_cast<int>(value)) != values.end();
        }

        const wchar_t* GetStateName(xaml_automation::ExpandCollapseState state)
        {
            return state == xaml_automation::ExpandCollapseState::Expanded ? L"Expanded" : L"Collapsed";
        }

        // A UIA client that listens for ExpandCollapseState changes anywhere in the window for as long as it exists.
        class ExpandCollapseClient
        {
        public:
            ExpandCollapseClient()
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([this]()
                {
                    auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
                    m_recorder.Attach(new ExpandCollapseStateRecorder(manager, m_notifications));
                    m_recorder->AttachEventHandler();
                });
                VERIFY_IS_NOT_NULL(m_recorder.Get());
            }

            ~ExpandCollapseClient()
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([this]() { m_recorder->RemoveEventHandler(); });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: removing the property changed handler failed.");
                }
            }

            void Await(xaml_automation::ExpandCollapseState state)
            {
                m_notifications->Await(state);
            }

            void VerifyTold(const wchar_t* trigger, xaml_automation::ExpandCollapseState state)
            {
                VERIFY_IS_TRUE(m_notifications->awaitedArrived->WaitForNoThrow(std::chrono::milliseconds(5000)),
                    WEX::Common::String().Format(L"After %s, UI Automation clients should be told that the button is %s.", trigger, GetStateName(state)));
            }

            bool WasTold(xaml_automation::ExpandCollapseState state)
            {
                return Contains(m_notifications->Snapshot(), state);
            }

        private:
            std::shared_ptr<ExpandCollapseNotifications> m_notifications = std::make_shared<ExpandCollapseNotifications>();
            wrl::ComPtr<ExpandCollapseStateRecorder> m_recorder;
        };

        // Something that opens or closes the flyout, the state that the button gets from it, and the flyout's event that follows.
        struct FlyoutChange
        {
            const wchar_t* trigger;
            xaml_automation::ExpandCollapseState newState;
            std::shared_ptr<Event> flyoutEvent;
            std::function<void()> action;
        };

        // Makes the first change on the UI thread and has a UIA client listen from then on. The client must be told about the
        // second change, but not about the first one: that was told before, and the flyout's event must not tell it again.
        void VerifyOnlySecondChangeIsTold(const FlyoutChange& first, const FlyoutChange& second)
        {
            std::unique_ptr<ExpandCollapseClient> client;
            RunOnUIThread([&]()
            {
                first.action();
                client = std::make_unique<ExpandCollapseClient>();
                client->Await(second.newState);
            });
            VERIFY_IS_NOT_NULL(client.get());
            first.flyoutEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            second.action();
            second.flyoutEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            client->VerifyTold(second.trigger, second.newState);
            VERIFY_IS_FALSE(client->WasTold(first.newState),
                WEX::Common::String().Format(L"UI Automation clients should be told only once, with %s, that the button is %s.", first.trigger, GetStateName(first.newState)));
        }

        xaml_controls::MenuFlyout^ CreateSubMenu()
        {
            auto menu = ref new xaml_controls::MenuFlyout();
            menu->AreOpenCloseAnimationsEnabled = false;
            auto first = ref new xaml_controls::MenuFlyoutItem();
            first->Text = L"Sub one";
            auto second = ref new xaml_controls::MenuFlyoutItem();
            second->Text = L"Sub two";
            menu->Items->Append(first);
            menu->Items->Append(second);
            return menu;
        }

        struct OverflowScene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::CommandBar^ commandBar = nullptr;
            xaml_controls::AppBarButton^ menuButton = nullptr;
            xaml_controls::AppBarButton^ plainButton = nullptr;
            xaml_controls::MenuFlyout^ subMenu = nullptr;
        };

        // A closed-by-default CommandBar whose overflow holds an AppBarButton with a MenuFlyout and a plain AppBarButton;
        // the CommandBar is opened so both buttons are realized in the overflow. withIcon gives the menu button an icon, which
        // makes the overflow use its menu-icon visual states. Fills the caller's scene as it goes, so a cleanup guard armed
        // before the call also closes a CommandBar whose open wait failed.
        void LoadOpenOverflowCommandBar(OverflowScene& scene, bool withIcon = false)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(900, 600));
            auto opened = std::make_shared<Event>();
            auto openedRegistration = CreateSafeEventRegistration(xaml_controls::AppBar, Opened);

            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                scene.root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                scene.commandBar = ref new xaml_controls::CommandBar();
                scene.commandBar->IsDynamicOverflowEnabled = false;
                scene.commandBar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene.commandBar->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.commandBar->Width = 300;

                scene.menuButton = ref new xaml_controls::AppBarButton();
                scene.menuButton->Label = L"More actions";
                if (withIcon)
                {
                    scene.menuButton->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::More);
                }
                scene.subMenu = CreateSubMenu();
                scene.menuButton->Flyout = scene.subMenu;
                scene.plainButton = ref new xaml_controls::AppBarButton();
                scene.plainButton->Label = L"Plain";
                scene.commandBar->SecondaryCommands->Append(scene.menuButton);
                scene.commandBar->SecondaryCommands->Append(scene.plainButton);

                openedRegistration.Attach(scene.commandBar, [opened]() { opened->Set(); });
                scene.root->Children->Append(scene.commandBar);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]() { scene.commandBar->IsOpen = true; });
            opened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        // The current state of the visual state group of the button's template that contains "OverflowSubMenuOpened"
        // (null if there is no such group or no current state). UI thread only.
        Platform::String^ GetOverflowCommonStateName(xaml_controls::AppBarButton^ button)
        {
            if (xaml_media::VisualTreeHelper::GetChildrenCount(button) == 0)
            {
                return nullptr;
            }
            auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(button, 0));
            if (!templateRoot)
            {
                return nullptr;
            }
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int i = 0; i < groups->Size; ++i)
            {
                auto group = groups->GetAt(i);
                for (unsigned int j = 0; j < group->States->Size; ++j)
                {
                    if (Platform::String::CompareOrdinal(L"OverflowSubMenuOpened", group->States->GetAt(j)->Name) == 0)
                    {
                        return group->CurrentState ? group->CurrentState->Name : nullptr;
                    }
                }
            }
            return nullptr;
        }

        // Hides the sub menu and closes the CommandBar. Never throws (used from scope_exit).
        void CloseOverflowSceneNoThrow(const OverflowScene& scene)
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(scene.subMenu);
            try
            {
                auto commandBar = scene.commandBar;
                RunOnUIThread([commandBar]()
                {
                    if (commandBar)
                    {
                        commandBar->IsOpen = false;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the CommandBar failed.");
            }
        }
    }

    bool AppBarButtonCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool AppBarButtonCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool AppBarButtonCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void AppBarButtonCoverageIntegrationTests::VerifyStandaloneAppBarButtonPeerAcceleratorKeyFocusAndState()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::AppBarButton^ plainButton = nullptr;
        xaml_controls::AppBarButton^ flyoutButton = nullptr;
        xaml_controls::MenuFlyout^ flyout = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            plainButton = ref new xaml_controls::AppBarButton();
            plainButton->Label = L"Save";
            plainButton->KeyboardAcceleratorTextOverride = L"Ctrl+Q   ";
            flyoutButton = ref new xaml_controls::AppBarButton();
            flyoutButton->Label = L"Options";
            flyout = CreateSubMenu();
            flyoutButton->Flyout = flyout;
            root->Children->Append(plainButton);
            root->Children->Append(flyoutButton);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto hideOnExit = wil::scope_exit([flyout]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(flyout); });

        xaml_automation_peers::AutomationPeer^ flyoutButtonPeer = nullptr;
        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(plainButton);
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Microsoft.UI.Xaml.Automation.Peers.AppBarButtonAutomationPeer", PopupsAndMenusTestHelpers::GetRuntimeClassName(peer)));

            LOG_OUTPUT(L"Without AutomationProperties.AcceleratorKey, the trimmed KeyboardAcceleratorTextOverride is reported.");
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Ctrl+Q", peer->GetAcceleratorKey()));
            plainButton->KeyboardAcceleratorTextOverride = L"   ";
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"", peer->GetAcceleratorKey()));
            plainButton->KeyboardAcceleratorTextOverride = L"Ctrl+R";

            LOG_OUTPUT(L"AutomationProperties.AcceleratorKey takes precedence; clearing it restores the override.");
            xaml_automation::AutomationProperties::SetAcceleratorKey(plainButton, L"Alt+S");
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Alt+S", peer->GetAcceleratorKey()));
            plainButton->ClearValue(xaml_automation::AutomationProperties::AcceleratorKeyProperty);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Ctrl+R", peer->GetAcceleratorKey()));

            LOG_OUTPUT(L"Outside a CommandBar the button is keyboard focusable only while enabled.");
            VERIFY_IS_TRUE(peer->IsKeyboardFocusable());
            plainButton->IsEnabled = false;
            VERIFY_IS_FALSE(peer->IsKeyboardFocusable());
            plainButton->IsEnabled = true;
            VERIFY_IS_TRUE(peer->IsKeyboardFocusable());

            LOG_OUTPUT(L"A button without a flyout offers no ExpandCollapse pattern.");
            VERIFY_IS_NULL(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(peer, __uuidof(xaml_automation::Provider::IExpandCollapseProvider^));
            PopupsAndMenusTestHelpers::VerifyItemStatusRoundTripsOnPeer(peer);

            LOG_OUTPUT(L"A button with a closed flyout offers ExpandCollapse and reports Collapsed.");
            flyoutButtonPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(flyoutButton);
            expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(flyoutButtonPeer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_IS_NOT_NULL(expandCollapse);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapse->ExpandCollapseState);
        });

        FlyoutHelper::OpenFlyout(flyout, flyoutButton, FlyoutOpenMethod::Programmatic_ShowAt);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"While the flyout is open the button reports Expanded.");
            VERIFY_IS_TRUE(flyout->IsOpen);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Expanded, expandCollapse->ExpandCollapseState);
        });

        FlyoutHelper::HideFlyout(flyout);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapse->ExpandCollapseState);
            expandCollapse = nullptr;
            flyoutButtonPeer = nullptr;
        });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyOverflowAppBarButtonPeerExpandCollapse()
    {
        TestCleanupWrapper cleanup;

        OverflowScene scene;
        auto closeOnExit = wil::scope_exit([&scene]() { CloseOverflowSceneNoThrow(scene); });
        LoadOpenOverflowCommandBar(scene);

        auto subMenuOpened = std::make_shared<Event>();
        auto subMenuClosed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        RunOnUIThread([&]()
        {
            openedRegistration.Attach(scene.subMenu, [subMenuOpened]() { subMenuOpened->Set(); });
            closedRegistration.Attach(scene.subMenu, [subMenuClosed]() { subMenuClosed->Set(); });
        });

        // A UIA client listening for ExpandCollapseState changes anywhere in the window; it records the reported new values.
        auto notifications = std::make_shared<ExpandCollapseNotifications>();
        wrl::ComPtr<ExpandCollapseStateRecorder> recorder;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
            recorder.Attach(new ExpandCollapseStateRecorder(manager, notifications));
            recorder->AttachEventHandler();
        });
        VERIFY_IS_NOT_NULL(recorder.Get());
        auto removeHandlerOnExit = wil::scope_exit([&recorder]()
        {
            try
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { recorder->RemoveEventHandler(); });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the property changed handler failed.");
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        notifications->Await(xaml_automation::ExpandCollapseState::Expanded);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene.menuButton->IsInOverflow);
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.menuButton);
            expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_IS_NOT_NULL(expandCollapse);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapse->ExpandCollapseState);

            LOG_OUTPUT(L"Expand opens the overflow sub menu.");
            expandCollapse->Expand();
        });
        subMenuOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The UIA client is notified that the button expanded, and not that it collapsed.");
        VERIFY_IS_TRUE(notifications->awaitedArrived->WaitForNoThrow(std::chrono::milliseconds(5000)));
        {
            auto values = notifications->Snapshot();
            VERIFY_IS_TRUE(Contains(values, xaml_automation::ExpandCollapseState::Expanded));
            VERIFY_IS_FALSE(Contains(values, xaml_automation::ExpandCollapseState::Collapsed));
        }

        // Earlier (Expanded) notifications are forgotten; only a Collapsed notification can end the next wait.
        notifications->Await(xaml_automation::ExpandCollapseState::Collapsed);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene.subMenu->IsOpen);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Expanded, expandCollapse->ExpandCollapseState);

            LOG_OUTPUT(L"Collapse closes the overflow sub menu.");
            expandCollapse->Collapse();
        });
        subMenuClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The UIA client is notified that the button collapsed, and that is the last state it reports.");
        VERIFY_IS_TRUE(notifications->awaitedArrived->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        {
            auto values = notifications->Snapshot();
            VERIFY_IS_TRUE(Contains(values, xaml_automation::ExpandCollapseState::Collapsed));
            VERIFY_IS_FALSE(values.empty());
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_automation::ExpandCollapseState::Collapsed), values.back());
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.subMenu->IsOpen);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapse->ExpandCollapseState);
            VERIFY_IS_TRUE(scene.commandBar->IsOpen);
            expandCollapse = nullptr;
        });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyClientsAreToldWhenFlyoutOpensAndCloses()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::AppBarButton^ button = nullptr;
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutItemBase^ menuItem = nullptr;
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(900, 600));
        RunOnUIThread([&]()
        {
            menu = CreateSubMenu();
            menuItem = menu->Items->GetAt(0);
            openedRegistration.Attach(menu, [opened]() { opened->Set(); });
            closedRegistration.Attach(menu, [closed]() { closed->Set(); });
            button = ref new xaml_controls::AppBarButton();
            button->Label = L"Options";
            button->Flyout = menu;

            auto commandBar = ref new xaml_controls::CommandBar();
            commandBar->VerticalAlignment = xaml::VerticalAlignment::Top;
            commandBar->PrimaryCommands->Append(button);
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(commandBar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto hideOnExit = wil::scope_exit([menu]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menu); });

        const auto expanded = xaml_automation::ExpandCollapseState::Expanded;
        const auto collapsed = xaml_automation::ExpandCollapseState::Collapsed;
        ExpandCollapseClient client;
        auto verifyTold = [&](const wchar_t* trigger, xaml_automation::ExpandCollapseState newState, const std::function<void()>& action)
        {
            client.Await(newState);
            action();
            (newState == expanded ? opened : closed)->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            client.VerifyTold(trigger, newState);
        };

        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        verifyTold(L"Enter", expanded, []() { TestServices::KeyboardHelper->Enter(); });
        verifyTold(L"Escape", collapsed, []() { TestServices::KeyboardHelper->Escape(); });
        verifyTold(L"the app showed the flyout", expanded, [&]() { RunOnUIThread([&]() { menu->ShowAt(button); }); });
        verifyTold(L"a tap on an item", collapsed, [&]() { TestServices::InputHelper->Tap(menuItem); });
        verifyTold(L"a tap", expanded, [&]() { TestServices::InputHelper->Tap(button); });
        verifyTold(L"a tap outside of the flyout", collapsed, []() { TestServices::InputHelper->Tap({ 300, 300 }); });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyClientsAreToldOnceThatFlyoutOpened()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Flyout^ flyout = nullptr;
        xaml_automation::Provider::IInvokeProvider^ invoke = nullptr;
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);

        RunOnUIThread([&]()
        {
            flyout = ref new xaml_controls::Flyout();
            flyout->Content = ref new xaml_controls::CheckBox();
            openedRegistration.Attach(flyout, [opened]() { opened->Set(); });
            closedRegistration.Attach(flyout, [closed]() { closed->Set(); });
            auto button = ref new xaml_controls::AppBarButton();
            button->Label = L"Options";
            button->Flyout = flyout;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;

            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
            invoke = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(invoke);
        auto hideOnExit = wil::scope_exit([flyout]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(flyout); });

        VerifyOnlySecondChangeIsTold(
            { L"a click", xaml_automation::ExpandCollapseState::Expanded, opened, [&]() { invoke->Invoke(); } },
            { L"the app hid the flyout", xaml_automation::ExpandCollapseState::Collapsed, closed, [&]() { RunOnUIThread([&]() { flyout->Hide(); }); } });

        RunOnUIThread([&]() { invoke = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyClientsAreToldOnceWhenOverflowSubMenuOpensAndCloses()
    {
        TestCleanupWrapper cleanup;

        OverflowScene scene;
        auto closeOnExit = wil::scope_exit([&scene]() { CloseOverflowSceneNoThrow(scene); });
        LoadOpenOverflowCommandBar(scene);

        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        RunOnUIThread([&]()
        {
            openedRegistration.Attach(scene.subMenu, [opened]() { opened->Set(); });
            closedRegistration.Attach(scene.subMenu, [closed]() { closed->Set(); });
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.menuButton);
            expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
        });
        VERIFY_IS_NOT_NULL(expandCollapse);
        FocusTestHelper::EnsureFocus(scene.menuButton, xaml::FocusState::Keyboard);

        VerifyOnlySecondChangeIsTold(
            { L"Expand", xaml_automation::ExpandCollapseState::Expanded, opened, [&]() { expandCollapse->Expand(); } },
            { L"Left", xaml_automation::ExpandCollapseState::Collapsed, closed, []() { TestServices::KeyboardHelper->Left(); } });

        TestServices::KeyboardHelper->Right();
        opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VerifyOnlySecondChangeIsTold(
            { L"Collapse", xaml_automation::ExpandCollapseState::Collapsed, closed, [&]() { expandCollapse->Collapse(); } },
            { L"Right", xaml_automation::ExpandCollapseState::Expanded, opened, [&]()
            {
                // The sub menu is closed already, so this changes nothing.
                RunOnUIThread([&]() { expandCollapse->Collapse(); });
                TestServices::KeyboardHelper->Right();
            } });

        RunOnUIThread([&]() { expandCollapse = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyClientsAreToldWhenOpenFlyoutIsReplaced()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::AppBarButton^ button = nullptr;
        xaml_controls::MenuFlyout^ menu = nullptr;
        RunOnUIThread([&]()
        {
            menu = CreateSubMenu();
            button = ref new xaml_controls::AppBarButton();
            button->Label = L"Options";
            button->Flyout = menu;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto hideOnExit = wil::scope_exit([menu]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menu); });
        FlyoutHelper::OpenFlyout(menu, button, FlyoutOpenMethod::Programmatic_ShowAt);

        ExpandCollapseClient client;
        client.Await(xaml_automation::ExpandCollapseState::Collapsed);
        RunOnUIThread([&]() { button->Flyout = CreateSubMenu(); });
        client.VerifyTold(L"the app replaced the open flyout", xaml_automation::ExpandCollapseState::Collapsed);
    }

    void AppBarButtonCoverageIntegrationTests::VerifySubMenuOwnerRoleOfOverflowAppBarButton()
    {
        // PositionSubMenu is not covered: on an AppBarButton it closes the sub menu and does not reliably reopen it (no
        // reopen after the sub menu was opened through Expand, and no open at all before the sub menu was first prepared),
        // so there is no stable position contract to assert.
        TestCleanupWrapper cleanup;

        // The menu button has an icon, so its overflow visual states include the sub-menu-open state.
        OverflowScene scene;
        auto closeOnExit = wil::scope_exit([&scene]() { CloseOverflowSceneNoThrow(scene); });
        LoadOpenOverflowCommandBar(scene, true /* withIcon */);

        struct MenuLog
        {
            int opened = 0;
            int closed = 0;
        };
        auto log = std::make_shared<MenuLog>();
        auto subMenuOpened = std::make_shared<Event>();
        auto subMenuClosed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        xaml_controls::ISubMenuOwner^ owner = nullptr;
        unsigned int popupsBeforeSubMenu = 0;

        RunOnUIThread([&]()
        {
            openedRegistration.Attach(scene.subMenu, [log, subMenuOpened]() { ++log->opened; subMenuOpened->Set(); });
            closedRegistration.Attach(scene.subMenu, [log, subMenuClosed]() { ++log->closed; subMenuClosed->Set(); });

            owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.menuButton);
            VERIFY_IS_NOT_NULL(owner);
            VERIFY_IS_FALSE(owner->IsSubMenuOpen);
            popupsBeforeSubMenu = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(scene.root->XamlRoot)->Size;

            LOG_OUTPUT(L"Without a flyout, preparing the sub menu opens nothing.");
            auto plainOwner = dynamic_cast<xaml_controls::ISubMenuOwner^>(scene.plainButton);
            VERIFY_IS_NOT_NULL(plainOwner);
            plainOwner->PrepareSubMenu();
            VERIFY_IS_FALSE(plainOwner->IsSubMenuOpen);
            VERIFY_ARE_EQUAL(popupsBeforeSubMenu, xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(scene.root->XamlRoot)->Size);

            LOG_OUTPUT(L"An AppBarButton has no parent sub-menu owner and cannot get one.");
            VERIFY_IS_NULL(owner->ParentOwner);
            HRESULT parentResult = S_OK;
            try
            {
                owner->ParentOwner = plainOwner;
            }
            catch (Platform::Exception^ e)
            {
                parentResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_NOTIMPL, parentResult);
            VERIFY_IS_NULL(owner->ParentOwner);

            LOG_OUTPUT(L"Expanding the button through its peer opens the sub menu.");
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.menuButton);
            auto expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_IS_NOT_NULL(expandCollapse);
            expandCollapse->Expand();
        });
        subMenuOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(owner->IsSubMenuOpen);
            VERIFY_ARE_EQUAL(1, log->opened);
            VERIFY_ARE_EQUAL(0, log->closed);

            LOG_OUTPUT(L"Changing the sub-menu direction neither closes nor reopens an AppBarButton sub menu.");
            owner->SetSubMenuDirection(true);
            owner->SetSubMenuDirection(false);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(owner->IsSubMenuOpen);
            VERIFY_IS_TRUE(scene.subMenu->IsOpen);
            VERIFY_ARE_EQUAL(1, log->opened);
            VERIFY_ARE_EQUAL(0, log->closed);

            LOG_OUTPUT(L"The open sub menu holds keyboard focus and the button shows its sub-menu-open state.");
            auto focusedBeforeClose = PopupsAndMenusTestHelpers::GetFocusedElement(scene.root);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::MenuFlyoutItem^>(focusedBeforeClose));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(scene.menuButton, focusedBeforeClose));
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"OverflowSubMenuOpened", GetOverflowCommonStateName(scene.menuButton)));

            LOG_OUTPUT(L"CloseSubMenu moves keyboard focus to the button and leaves the sub-menu-open state at once.");
            owner->CloseSubMenu();
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(scene.menuButton, PopupsAndMenusTestHelpers::GetFocusedElement(scene.root)));
            auto stateAfterClose = GetOverflowCommonStateName(scene.menuButton);
            LOG_OUTPUT(L"Visual state right after CloseSubMenu: %s", stateAfterClose ? stateAfterClose->Data() : L"(none)");
            VERIFY_IS_NOT_NULL(stateAfterClose);
            VERIFY_ARE_NOT_EQUAL(0, Platform::String::CompareOrdinal(L"OverflowSubMenuOpened", stateAfterClose));
        });
        subMenuClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(owner->IsSubMenuOpen);
            VERIFY_ARE_EQUAL(1, log->opened);
            VERIFY_ARE_EQUAL(1, log->closed);
            VERIFY_IS_TRUE(scene.commandBar->IsOpen);
            owner = nullptr;
        });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyLabeledElementReportsLabelOnlyAtEffectivePosition()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto button = ref new xaml_controls::AppBarButton();
            button->Label = L"Share";
            auto labeledElement = safe_cast<xaml_controls::ICommandBarLabeledElement^>(button);

            LOG_OUTPUT(L"The default label position is Bottom.");
            VERIFY_IS_TRUE(labeledElement->GetHasBottomLabel());
            VERIFY_IS_FALSE(labeledElement->GetHasRightLabel());

            LOG_OUTPUT(L"With the Right default label position, only the right label is reported.");
            labeledElement->SetDefaultLabelPosition(xaml_controls::CommandBarDefaultLabelPosition::Right);
            VERIFY_IS_FALSE(labeledElement->GetHasBottomLabel());
            VERIFY_IS_TRUE(labeledElement->GetHasRightLabel());

            LOG_OUTPUT(L"LabelPosition=Collapsed hides the label at the Right and Bottom default positions.");
            button->LabelPosition = xaml_controls::CommandBarLabelPosition::Collapsed;
            VERIFY_IS_FALSE(labeledElement->GetHasRightLabel());
            VERIFY_IS_FALSE(labeledElement->GetHasBottomLabel());
            labeledElement->SetDefaultLabelPosition(xaml_controls::CommandBarDefaultLabelPosition::Bottom);
            VERIFY_IS_FALSE(labeledElement->GetHasBottomLabel());
            VERIFY_IS_FALSE(labeledElement->GetHasRightLabel());

            LOG_OUTPUT(L"LabelPosition=Default restores the Bottom label.");
            button->LabelPosition = xaml_controls::CommandBarLabelPosition::Default;
            VERIFY_IS_TRUE(labeledElement->GetHasBottomLabel());
            VERIFY_IS_FALSE(labeledElement->GetHasRightLabel());

            LOG_OUTPUT(L"An empty label is never reported, even at the effective position.");
            button->Label = L"";
            VERIFY_IS_FALSE(labeledElement->GetHasBottomLabel());
            VERIFY_IS_FALSE(labeledElement->GetHasRightLabel());
        });
    }

} } } } } }
