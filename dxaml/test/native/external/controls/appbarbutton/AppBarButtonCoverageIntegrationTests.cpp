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
            int awaitedCopies = 1;
            std::shared_ptr<Event> awaitedArrived = std::make_shared<Event>();

            // Forgets earlier notifications and waits for the given value from now on.
            void Await(xaml_automation::ExpandCollapseState value)
            {
                std::lock_guard<std::mutex> guard(lock);
                newValues.clear();
                awaitedValue = static_cast<int>(value);
                awaitedCopies = 1;
                awaitedArrived->Reset();
            }

            // Waits until the given value has arrived this many times, counting the ones recorded already.
            void AwaitCopies(xaml_automation::ExpandCollapseState value, int copies)
            {
                std::lock_guard<std::mutex> guard(lock);
                awaitedValue = static_cast<int>(value);
                awaitedCopies = copies;
                awaitedArrived->Reset();
                SetIfArrived();
            }

            // The caller holds the lock.
            void SetIfArrived()
            {
                if (std::count(newValues.begin(), newValues.end(), awaitedValue) >= awaitedCopies)
                {
                    awaitedArrived->Set();
                }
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
                    m_notifications->SetIfArrived();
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

    namespace
    {
        // A UIA client that counts how often it is told that a button is Expanded or Collapsed. Use one for each count.
        class ExpandCollapseCounter
        {
        public:
            struct Told
            {
                int expanded;
                int collapsed;
            };

            explicit ExpandCollapseCounter(xaml_controls::AppBarButton^ button)
                : m_button(button)
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([this]()
                {
                    auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
                    m_recorder.Attach(new ExpandCollapseStateRecorder(manager, m_notifications));
                    m_recorder->AttachEventHandler();
                });
                VERIFY_IS_NOT_NULL(m_recorder.Get());
            }

            ~ExpandCollapseCounter()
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

            // Runs the action and returns what the client was told until the window was idle again. The test marks the start
            // and the end with states that no AppBarButton has. A client in this process can get every notification more than
            // once, so the copies of the first mark show how many of them stand for one, and all copies of the last mark have
            // to arrive before anything is counted.
            Told CountDuring(const std::function<void()>& action)
            {
                const auto start = xaml_automation::ExpandCollapseState::LeafNode;
                const auto end = xaml_automation::ExpandCollapseState::PartiallyExpanded;
                m_notifications->Await(end);
                RaiseMark(start);
                action();
                TestServices::WindowHelper->WaitForIdle();
                RaiseMark(end);
                WaitForMark();

                const auto countCopies = [](const std::vector<int>& values, xaml_automation::ExpandCollapseState state)
                {
                    return static_cast<int>(std::count(values.begin(), values.end(), static_cast<int>(state)));
                };
                const int copiesOfOne = countCopies(m_notifications->Snapshot(), start);
                VERIFY_IS_GREATER_THAN(copiesOfOne, 0);
                m_notifications->AwaitCopies(end, copiesOfOne);
                WaitForMark();

                const auto values = m_notifications->Snapshot();
                const auto count = [&](xaml_automation::ExpandCollapseState state)
                {
                    const int copies = countCopies(values, state);
                    VERIFY_ARE_EQUAL(0, copies % copiesOfOne, L"Every notification should arrive as often as the first mark.");
                    return copies / copiesOfOne;
                };
                return { count(xaml_automation::ExpandCollapseState::Expanded), count(xaml_automation::ExpandCollapseState::Collapsed) };
            }

        private:
            void WaitForMark()
            {
                VERIFY_IS_TRUE(m_notifications->awaitedArrived->WaitForNoThrow(std::chrono::milliseconds(5000)), L"The client should get the mark that the test raised.");
            }

            void RaiseMark(xaml_automation::ExpandCollapseState state)
            {
                RunOnUIThread([&]()
                {
                    auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(m_button);
                    peer->RaisePropertyChangedEvent(
                        xaml_automation::ExpandCollapsePatternIdentifiers::ExpandCollapseStateProperty,
                        static_cast<Platform::Object^>(xaml_automation::ExpandCollapseState::Collapsed),
                        static_cast<Platform::Object^>(state));
                });
            }

            xaml_controls::AppBarButton^ m_button;
            std::shared_ptr<ExpandCollapseNotifications> m_notifications = std::make_shared<ExpandCollapseNotifications>();
            wrl::ComPtr<ExpandCollapseStateRecorder> m_recorder;
        };

        // A CommandBar with one button, which has a Flyout, and the pattern that a client uses to expand it.
        struct PrimaryButtonScene
        {
            xaml_controls::CommandBar^ commandBar = nullptr;
            xaml_controls::AppBarButton^ button = nullptr;
            xaml_controls::Flyout^ flyout = nullptr;
            xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        };

        // UI thread only.
        xaml_controls::Flyout^ CreateCheckBoxFlyout()
        {
            auto flyout = ref new xaml_controls::Flyout();
            flyout->AreOpenCloseAnimationsEnabled = false;
            flyout->Content = ref new xaml_controls::CheckBox();
            return flyout;
        }

        void LoadPrimaryButton(PrimaryButtonScene& scene)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(900, 600));
            RunOnUIThread([&]()
            {
                scene.flyout = CreateCheckBoxFlyout();
                scene.flyout->Placement = xaml_primitives::FlyoutPlacementMode::Bottom;
                scene.button = ref new xaml_controls::AppBarButton();
                scene.button->Label = L"Options";
                scene.button->Flyout = scene.flyout;

                scene.commandBar = ref new xaml_controls::CommandBar();
                scene.commandBar->IsDynamicOverflowEnabled = false;
                scene.commandBar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene.commandBar->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.commandBar->Width = 300;
                scene.commandBar->PrimaryCommands->Append(scene.button);
                auto root = ref new xaml_controls::Grid();
                root->Children->Append(scene.commandBar);
                TestServices::WindowHelper->WindowContent = root;

                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.button);
                scene.expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_NOT_NULL(scene.expandCollapse);
        }
    }

    void AppBarButtonCoverageIntegrationTests::VerifyPrimaryAppBarButtonPeerExpandOpensFlyoutLikeTap()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        xaml_controls::AppBarButton^ neighbor = nullptr;
        xaml_controls::AppBarButton^ button = nullptr;
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(900, 600));
        RunOnUIThread([&]()
        {
            menu = CreateSubMenu();
            openedRegistration.Attach(menu, [opened]() { opened->Set(); });
            closedRegistration.Attach(menu, [closed]() { closed->Set(); });
            neighbor = ref new xaml_controls::AppBarButton();
            neighbor->Label = L"Plain";
            button = ref new xaml_controls::AppBarButton();
            button->Label = L"Options";
            button->Flyout = menu;

            auto commandBar = ref new xaml_controls::CommandBar();
            commandBar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            commandBar->VerticalAlignment = xaml::VerticalAlignment::Top;
            commandBar->Width = 300;
            commandBar->PrimaryCommands->Append(neighbor);
            commandBar->PrimaryCommands->Append(button);
            root = ref new xaml_controls::Grid();
            root->Children->Append(commandBar);
            TestServices::WindowHelper->WindowContent = root;

            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
            expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(expandCollapse);
        auto hideOnExit = wil::scope_exit([menu]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menu); });

        auto getMenuPosition = [&]()
        {
            wf::Point position = {};
            RunOnUIThread([&]()
            {
                position = menu->Items->GetAt(0)->TransformToVisual(button)->TransformPoint(wf::Point(0, 0));
                LOG_OUTPUT(L"Position of the first menu item, relative to the button: %f, %f", position.X, position.Y);
            });
            return position;
        };

        LOG_OUTPUT(L"A tap opens the flyout, and a tap on the other button closes it.");
        TestServices::InputHelper->Tap(button);
        opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        const wf::Point positionAfterTap = getMenuPosition();
        TestServices::InputHelper->Tap(neighbor);
        closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        ExpandCollapseCounter client(button);
        LOG_OUTPUT(L"Expand does the same. An assert here means that it opens the flyout as a submenu, as if the button were in the overflow.");
        const auto told = client.CountDuring([&]()
        {
            RunOnUIThread([&]() { expandCollapse->Expand(); });
            opened->WaitForDefault();
        });
        const wf::Point positionAfterExpand = getMenuPosition();
        VERIFY_ARE_EQUAL(positionAfterTap.X, positionAfterExpand.X, L"Expand should open the flyout in the same place as a tap.");
        VERIFY_ARE_EQUAL(positionAfterTap.Y, positionAfterExpand.Y, L"Expand should open the flyout in the same place as a tap.");
        VERIFY_ARE_EQUAL(1, told.expanded, L"After Expand, UI Automation clients should be told once that the button is Expanded.");

        // The other button doesn't take focus, so the flyout can't close just because it lost focus.
        TestServices::InputHelper->Tap(neighbor);
        VERIFY_IS_TRUE(closed->WaitForNoThrow(), L"A tap on the other button should close the flyout that Expand opened.");
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Expand leaves the flyout where the app has opened it.");
        RunOnUIThread([&]() { menu->ShowAt(root, wf::Point(400, 300)); });
        opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        const wf::Point positionFromApp = getMenuPosition();
        RunOnUIThread([&]() { expandCollapse->Expand(); });
        TestServices::WindowHelper->WaitForIdle();
        const wf::Point positionAfterSecondExpand = getMenuPosition();
        VERIFY_ARE_EQUAL(positionFromApp.X, positionAfterSecondExpand.X, L"Expand shouldn't move a flyout that is open already.");
        VERIFY_ARE_EQUAL(positionFromApp.Y, positionAfterSecondExpand.Y, L"Expand shouldn't move a flyout that is open already.");

        RunOnUIThread([&]() { expandCollapse = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyPrimaryAppBarButtonPeerExpandOpensFlyoutAfterMouseOver()
    {
        TestCleanupWrapper cleanup;

        PrimaryButtonScene scene;
        LoadPrimaryButton(scene);
        auto hideOnExit = wil::scope_exit([&scene]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(scene.flyout); });
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);

        // Away from the button, so that the mouse has to move when the flyout is open.
        const wf::Point awayFromButton(600, 400);
        TestServices::InputHelper->MoveMouse(awayFromButton);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The mouse moves over the button while its flyout is open. The app lets it through the light dismiss layer.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.button->IsPointerOver, L"Precondition: the mouse starts away from the button.");
            openedRegistration.Attach(scene.flyout, [opened]() { opened->Set(); });
            closedRegistration.Attach(scene.flyout, [closed]() { closed->Set(); });
            scene.flyout->ShouldConstrainToRootBounds = true;
            scene.flyout->OverlayInputPassThroughElement = scene.button;
            scene.flyout->ShowAt(scene.button);
        });
        opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(scene.button);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A client closes the flyout, and the mouse stays over the button.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene.flyout->IsOpen && scene.button->IsPointerOver, L"Precondition: the mouse reached the button while the flyout was open.");
            scene.expandCollapse->Collapse();
        });
        closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        ExpandCollapseCounter client(scene.button);
        LOG_OUTPUT(L"Expand opens the flyout again. An assert here means that it opens it as a submenu, as if the button were in the overflow.");
        const auto told = client.CountDuring([&]()
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(scene.button->IsPointerOver, L"Precondition: the mouse has not left the button since then.");
                scene.expandCollapse->Expand();
                VERIFY_IS_TRUE(scene.flyout->IsOpen, L"Expand should open the flyout, also after the mouse was over the button while it was open.");
            });
            opened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(1, told.expanded, L"After Expand, UI Automation clients should be told once that the button is Expanded.");

        TestServices::InputHelper->MoveMouse(awayFromButton);
        RunOnUIThread([&]() { scene.expandCollapse = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyPrimaryAppBarButtonPeerExpandTellsNothingAboutCanceledOpening()
    {
        TestCleanupWrapper cleanup;

        PrimaryButtonScene scene;
        LoadPrimaryButton(scene);
        auto hideOnExit = wil::scope_exit([&scene]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(scene.flyout); });
        bool cancelOpening = true;
        bool wasCanceled = false;
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto commandBarOpened = std::make_shared<Event>();
        auto openingRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opening);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);
        auto commandBarOpenedRegistration = CreateSafeEventRegistration(xaml_controls::AppBar, Opened);
        RunOnUIThread([&]()
        {
            openingRegistration.Attach(scene.flyout, [&]()
            {
                if (cancelOpening)
                {
                    scene.flyout->Hide();
                    wasCanceled = true;
                }
            });
            openedRegistration.Attach(scene.flyout, [opened]() { opened->Set(); });
            closedRegistration.Attach(scene.flyout, [closed]() { closed->Set(); });
            commandBarOpenedRegistration.Attach(scene.commandBar, [commandBarOpened]() { commandBarOpened->Set(); });
        });

        // Each count has a client of its own, because a late copy of a notification from the first one must not end the second one.
        LOG_OUTPUT(L"The app cancels the opening. An assert here means that Expand opens the flyout as a submenu, as if the button were in the overflow.");
        const auto toldWhenCanceled = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]()
            {
                scene.expandCollapse->Expand();
                VERIFY_IS_TRUE(wasCanceled && !scene.flyout->IsOpen, L"Precondition: the app kept the flyout from opening.");
            });
        });
        VERIFY_ARE_EQUAL(0, toldWhenCanceled.expanded, L"The app canceled the opening, so UI Automation clients should not be told that the button is Expanded.");
        VERIFY_ARE_EQUAL(0, toldWhenCanceled.collapsed, L"The button was Collapsed all the time, so UI Automation clients should not be told that it is Collapsed now.");

        LOG_OUTPUT(L"The app opens the flyout itself later. Expand didn't ask for this opening.");
        const auto toldWhenAppOpened = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]()
            {
                cancelOpening = false;
                scene.flyout->ShowAt(scene.button);
            });
            opened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(0, toldWhenAppOpened.expanded, L"UI Automation clients should not be told that the button is Expanded when the app opens the flyout after a canceled Expand.");
        RunOnUIThread([&]() { scene.flyout->Hide(); });
        closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The next Expand opens the flyout.");
        const auto toldWhenOpened = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]() { scene.expandCollapse->Expand(); });
            opened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(1, toldWhenOpened.expanded, L"After Expand, UI Automation clients should be told once that the button is Expanded.");
        RunOnUIThread([&]() { scene.flyout->Hide(); });
        closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The app cancels an opening again, and the button moves to the overflow.");
        OverflowScene overflow;
        overflow.commandBar = scene.commandBar;
        auto closeCommandBarOnExit = wil::scope_exit([&overflow]() { CloseOverflowSceneNoThrow(overflow); });
        RunOnUIThread([&]()
        {
            cancelOpening = true;
            scene.expandCollapse->Expand();
            cancelOpening = false;
            scene.commandBar->PrimaryCommands->Clear();
            scene.commandBar->SecondaryCommands->Append(scene.button);
            scene.commandBar->IsOpen = true;
        });
        commandBarOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        const auto toldInOverflow = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]() { scene.expandCollapse->Expand(); });
            opened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(1, toldInOverflow.expanded, L"After Expand in the overflow, UI Automation clients should be told once that the button is Expanded.");

        RunOnUIThread([&]() { scene.expandCollapse = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyPrimaryAppBarButtonPeerExpandTellsWhenDelayedFlyoutOpens()
    {
        TestCleanupWrapper cleanup;

        PrimaryButtonScene scene;
        LoadPrimaryButton(scene);
        xaml_controls::Flyout^ other = nullptr;
        auto opened = std::make_shared<Event>();
        auto otherOpened = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto otherOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        RunOnUIThread([&]()
        {
            other = ref new xaml_controls::Flyout();
            other->AreOpenCloseAnimationsEnabled = false;
            other->Content = ref new xaml_controls::CheckBox();
            openedRegistration.Attach(scene.flyout, [opened]() { opened->Set(); });
            otherOpenedRegistration.Attach(other, [otherOpened]() { otherOpened->Set(); });
        });
        auto hideOnExit = wil::scope_exit([&]()
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(scene.flyout);
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(other);
        });

        const auto told = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]() { other->ShowAt(scene.button); });
            otherOpened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Expand while another flyout is open. The button's flyout opens when that one has closed.");
            RunOnUIThread([&]()
            {
                scene.expandCollapse->Expand();
                VERIFY_IS_FALSE(scene.flyout->IsOpen, L"Precondition: the other flyout has to close first.");
            });
            opened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(1, told.expanded, L"When the flyout has opened after Expand, UI Automation clients should be told once that the button is Expanded.");

        RunOnUIThread([&]() { scene.expandCollapse = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyPrimaryAppBarButtonPeerExpandTellsNothingAboutLaterOpening()
    {
        TestCleanupWrapper cleanup;

        PrimaryButtonScene scene;
        LoadPrimaryButton(scene);
        xaml_controls::Flyout^ other = nullptr;
        xaml_controls::Flyout^ replacement = nullptr;
        bool cancelOpening = false;
        auto canceled = std::make_shared<Event>();
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto otherOpened = std::make_shared<Event>();
        auto replacementOpened = std::make_shared<Event>();
        auto openingRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opening);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);
        auto otherOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto replacementOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        RunOnUIThread([&]()
        {
            other = CreateCheckBoxFlyout();
            replacement = CreateCheckBoxFlyout();
            openingRegistration.Attach(scene.flyout, [&]()
            {
                if (cancelOpening)
                {
                    scene.flyout->Hide();
                    canceled->Set();
                }
            });
            openedRegistration.Attach(scene.flyout, [opened]() { opened->Set(); });
            closedRegistration.Attach(scene.flyout, [closed]() { closed->Set(); });
            otherOpenedRegistration.Attach(other, [otherOpened]() { otherOpened->Set(); });
            replacementOpenedRegistration.Attach(replacement, [replacementOpened]() { replacementOpened->Set(); });
        });
        auto hideOnExit = wil::scope_exit([&]()
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(scene.flyout);
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(replacement);
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(other);
        });

        RunOnUIThread([&]() { other->ShowAt(scene.button); });
        otherOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The app gives the button another flyout while Expand waits, and opens that one later.");
        const auto toldAboutReplacement = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]()
            {
                scene.expandCollapse->Expand();
                VERIFY_IS_FALSE(scene.flyout->IsOpen, L"Precondition: the other flyout has to close first.");
                scene.button->Flyout = replacement;
            });
            opened->WaitForDefault();
            RunOnUIThread([&]() { scene.flyout->Hide(); });
            closed->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { replacement->ShowAt(scene.button); });
            replacementOpened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(0, toldAboutReplacement.expanded, L"Expand didn't ask for the second flyout, so UI Automation clients should not be told that the button is Expanded.");

        RunOnUIThread([&]()
        {
            scene.button->Flyout = scene.flyout;
            other->ShowAt(scene.button);
        });
        otherOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The app cancels the delayed opening, and opens the flyout itself later.");
        const auto toldAfterCancel = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]()
            {
                cancelOpening = true;
                scene.expandCollapse->Expand();
            });
            canceled->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                cancelOpening = false;
                scene.flyout->ShowAt(scene.button);
            });
            opened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(0, toldAfterCancel.expanded, L"The app canceled the delayed opening, so UI Automation clients should not be told about a later one.");

        RunOnUIThread([&]() { scene.expandCollapse = nullptr; });
    }

    void AppBarButtonCoverageIntegrationTests::VerifyPrimaryAppBarButtonPeerExpandTellsWhenOpenedHandlerExpandsReplacement()
    {
        TestCleanupWrapper cleanup;

        PrimaryButtonScene scene;
        LoadPrimaryButton(scene);
        xaml_controls::Flyout^ replacement = nullptr;
        auto replacementOpened = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto replacementOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        RunOnUIThread([&]()
        {
            replacement = CreateCheckBoxFlyout();
            replacementOpenedRegistration.Attach(replacement, [replacementOpened]() { replacementOpened->Set(); });

            // The app's handler has to run before the button's, so the button gets the flyout after it.
            scene.button->Flyout = nullptr;
            openedRegistration.Attach(scene.flyout, [&]()
            {
                scene.button->Flyout = replacement;
                scene.expandCollapse->Expand();
            });
            scene.button->Flyout = scene.flyout;
        });
        auto hideOnExit = wil::scope_exit([&]()
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(scene.flyout);
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(replacement);
        });

        const auto told = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]() { scene.flyout->ShowAt(scene.button); });
            replacementOpened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(1, told.expanded, L"When the second flyout has opened after Expand, UI Automation clients should be told once that the button is Expanded.");

        // 2. If the replacement's Opening handler cancels it, the detached Opened handler must not report Expanded.
        PopupsAndMenusTestHelpers::HideFlyoutNoThrow(replacement);
        TestServices::WindowHelper->WaitForIdle();
        xaml_controls::Flyout^ canceledReplacement = nullptr;
        auto canceledReplacementOpening = std::make_shared<Event>();
        auto canceledOpeningRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opening);
        auto canceledOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        RunOnUIThread([&]()
        {
            canceledReplacement = CreateCheckBoxFlyout();
            canceledOpeningRegistration.Attach(canceledReplacement, [canceledReplacement, canceledReplacementOpening]()
            {
                canceledReplacement->Hide();
                canceledReplacementOpening->Set();
            });

            scene.button->Flyout = nullptr;
            canceledOpenedRegistration.Attach(replacement, [&]()
            {
                scene.button->Flyout = canceledReplacement;
                scene.expandCollapse->Expand();
            });
            scene.button->Flyout = replacement;
        });
        const auto toldWhenReplacementCanceled = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]() { replacement->ShowAt(scene.button); });
            canceledReplacementOpening->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        });
        VERIFY_ARE_EQUAL(0, toldWhenReplacementCanceled.expanded, L"If the replacement flyout cancels its opening, UI Automation clients must not be told Expanded.");
        PopupsAndMenusTestHelpers::HideFlyoutNoThrow(replacement);
        TestServices::WindowHelper->WaitForIdle();

        // 3. If an Opening handler cancels the current flyout, replaces Flyout and calls Expand(), Expanded is raised once.
        xaml_controls::Flyout^ reentrantFirst = nullptr;
        xaml_controls::Flyout^ reentrantSecond = nullptr;
        auto reentrantSecondOpened = std::make_shared<Event>();
        auto reentrantOpeningRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opening);
        auto reentrantOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        RunOnUIThread([&]()
        {
            reentrantFirst = CreateCheckBoxFlyout();
            reentrantSecond = CreateCheckBoxFlyout();
            reentrantOpenedRegistration.Attach(reentrantSecond, [reentrantSecondOpened]() { reentrantSecondOpened->Set(); });
            reentrantOpeningRegistration.Attach(reentrantFirst, [reentrantFirst, reentrantSecond, &scene]()
            {
                reentrantFirst->Hide();
                scene.button->Flyout = reentrantSecond;
                scene.expandCollapse->Expand();
            });
            scene.button->Flyout = reentrantFirst;
        });
        auto hideReentrantOnExit = wil::scope_exit([&]()
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(reentrantFirst);
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(reentrantSecond);
        });
        const auto toldReentrant = ExpandCollapseCounter(scene.button).CountDuring([&]()
        {
            RunOnUIThread([&]() { scene.expandCollapse->Expand(); });
            reentrantSecondOpened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(1, toldReentrant.expanded, L"Re-entrant Opening replacement that calls Expand() must raise Expanded once, not twice.");

        // 4. Expand() before the button has a XamlRoot must not leave m_expandShowRequest armed for a later ShowAt().
        xaml_controls::AppBarButton^ detachedButton = nullptr;
        xaml_controls::Flyout^ detachedFlyout = nullptr;
        auto detachedOpened = std::make_shared<Event>();
        auto detachedOpenedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        RunOnUIThread([&]()
        {
            detachedButton = ref new xaml_controls::AppBarButton();
            detachedFlyout = CreateCheckBoxFlyout();
            detachedOpenedRegistration.Attach(detachedFlyout, [detachedOpened]() { detachedOpened->Set(); });
            detachedButton->Flyout = detachedFlyout;
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(detachedButton);
            auto expandCollapse = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(
                peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            bool expandThrew = false;
            try
            {
                expandCollapse->Expand();
            }
            catch (Platform::Exception^)
            {
                expandThrew = true;
            }
            VERIFY_IS_TRUE(expandThrew, L"Expand() without a XamlRoot fails in ShowAt and must clear m_expandShowRequest.");

            auto hostPanel = safe_cast<xaml_controls::Panel^>(TestServices::WindowHelper->WindowContent);
            hostPanel->Children->Append(detachedButton);
        });
        auto hideDetachedOnExit = wil::scope_exit([&]()
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(detachedFlyout);
        });
        TestServices::WindowHelper->WaitForIdle();
        const auto toldAfterNoXamlRoot = ExpandCollapseCounter(detachedButton).CountDuring([&]()
        {
            RunOnUIThread([&]() { detachedFlyout->ShowAt(detachedButton); });
            detachedOpened->WaitForDefault();
        });
        VERIFY_ARE_EQUAL(0, toldAfterNoXamlRoot.expanded, L"Expand() before XamlRoot must not cause a later unrelated ShowAt() to raise Expanded.");

        RunOnUIThread([&]() { scene.expandCollapse = nullptr; });
    }

} } } } } }
