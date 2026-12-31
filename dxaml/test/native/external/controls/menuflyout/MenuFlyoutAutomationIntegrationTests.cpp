// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "MenuFlyoutAutomationIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <AutomationClient\AutomationClientInitializer.h>
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>
#include "TestCleanupWrapper.h"
#include <FlyoutHelper.h>
#include <FocusTestHelper.h>
#include <PopupsAndMenusTestHelpers.h>
#include <TreeHelper.h>
#include <UIAutomationHelper.h>
#include <ControlHelper.h>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    bool MenuFlyoutAutomationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MenuFlyoutAutomationIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MenuFlyoutAutomationIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    xaml_controls::Canvas^ SetupRootPanelForSubMenuTest()
    {
        xaml_controls::Canvas^ rootPanel = nullptr;

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::Canvas^>(xaml_markup::XamlReader::Load(
                L"<Canvas Background='RoyalBlue' "
                L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"    <Button x:Name='button1' Content='Button' Width='100' Height='50' Canvas.Left='50' Canvas.Top='50' />"
                L"</Canvas>"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        return rootPanel;
    }

    xaml_controls::MenuFlyout^ CreateMenuFlyoutFromXaml()
    {
        xaml_controls::MenuFlyout^ menuFlyout = nullptr;

        RunOnUIThread([&]()
        {
            menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                L"<MenuFlyout x:Name='menuFlyout' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"    <MenuFlyoutItem>Menu item 1</MenuFlyoutItem>"
                L"    <MenuFlyoutItem>Menu item 2</MenuFlyoutItem>"
                L"    <MenuFlyoutSeparator/>"
                L"    <ToggleMenuFlyoutItem IsChecked='True'>Toggle item 3</ToggleMenuFlyoutItem>"
                L"    <MenuFlyoutSeparator/>"
                L"    <MenuFlyoutSubItem x:Name='subItem1' Text='Menu sub item 4'>"
                L"        <MenuFlyoutItem>Menu item 2.1</MenuFlyoutItem>"
                L"        <MenuFlyoutItem>Menu item 2.2</MenuFlyoutItem>"
                L"        <MenuFlyoutSeparator/>"
                L"        <ToggleMenuFlyoutItem IsChecked='True'>Toggle item 2.3</ToggleMenuFlyoutItem>"
                L"        <MenuFlyoutSeparator/>"
                L"        <MenuFlyoutSubItem  x:Name='subItem2' Text='Menu sub item 2.4'>"
                L"            <MenuFlyoutItem>Menu item 3.1</MenuFlyoutItem>"
                L"            <MenuFlyoutItem>Menu item 3.2</MenuFlyoutItem>"
                L"            <MenuFlyoutSeparator/>"
                L"            <ToggleMenuFlyoutItem IsChecked='True'>Toggle item 3.3</ToggleMenuFlyoutItem>"
                L"            <MenuFlyoutSeparator/>"
                L"        </MenuFlyoutSubItem>"
                L"    </MenuFlyoutSubItem>"
                L"    <MenuFlyoutSubItem x:Name='splitItem1' Text='Split menu item 5'>"
                L"        <MenuFlyoutItem>Split item 5.1</MenuFlyoutItem>"
                L"        <MenuFlyoutItem>Split item 5.2</MenuFlyoutItem>"
                L"        <ToggleMenuFlyoutItem IsChecked='True'>Toggle split item 5.3</ToggleMenuFlyoutItem>"
                L"    </MenuFlyoutSubItem>"
                L"    <MenuFlyoutItem>Menu item 6</MenuFlyoutItem>"
                L"</MenuFlyout>"));
        });

        return menuFlyout;
    }

    void ShowMenuFlyout(xaml_controls::MenuFlyout^ menuFlyout, xaml::UIElement^ relativeTo, float horizontalOffset, float verticalOffset)
    {
        auto openedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);

        RunOnUIThread([&]()
        {
            openedRegistration.Attach(menuFlyout, ref new wf::EventHandler<Platform::Object^>([openedEvent](Platform::Object^, Platform::Object^)
            {
                openedEvent->Set();
            }));

            menuFlyout->ShowAt(relativeTo, wf::Point(horizontalOffset, verticalOffset));
        });

        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyAutomationProperties()
    {
        TestCleanupWrapper cleanup;

        WCHAR automationName[] = L"TestMenuFlyoutName";
        WCHAR automationId[] = L"TestMenuFlyoutId";
        WCHAR automationItemStatus[] = L"TestMenuFlyout";
        CONTROLTYPEID automationTypeId = UIA_WindowControlTypeId;

        xaml_controls::Button^ button1 = nullptr;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutFromXaml();

        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetName(menuFlyout, ref new Platform::String(automationName));
            xaml_automation::AutomationProperties::SetAutomationId(menuFlyout, ref new Platform::String(automationId));
        });

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
        });

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);  
        }

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = automationName;
        uiaInfo.m_AutomationID = automationId;
        uiaInfo.m_ItemStatus = automationItemStatus;
        uiaInfo.m_cType = automationTypeId;

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
            wrl::ComPtr<IUIAutomation> spUIAutomation;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

            LOG_OUTPUT(L"Verifying that UIA client-side node for MenuFlyoutPresenter exists.");
            VERIFY_IS_NOT_NULL(spUIAutomationElement);

            AutoBSTR propertyValue;

            LOG_OUTPUT(L"Verifying the UIA name property from client-side node for MenuFlyoutPresenter.");
            spUIAutomationElement->get_CurrentName(propertyValue.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"NamePropertyId = '%s', Expected = '%s'.", propertyValue.Get(), automationName);
            VERIFY_IS_TRUE(!wcscmp(automationName, propertyValue));

            LOG_OUTPUT(L"Verifying the UIA class name property from client-side node for MenuFlyoutPresenter.");
            spUIAutomationElement->get_CurrentClassName(propertyValue.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"ClassNamePropertyId = '%s', Expected = '%s'.", propertyValue.Get(), L"MenuFlyout");
            VERIFY_IS_TRUE(!wcscmp(L"MenuFlyout", propertyValue));
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    //  Loads simple markup with MenuFlyout and verifies AutomationProperties are correct.
    void MenuFlyoutAutomationIntegrationTests::VerifyFlyoutMenuSubItemAutomation()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button1 = nullptr;
        wfc::IVector<xaml_controls::MenuFlyoutItemBase^>^ items = nullptr;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutFromXaml();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"Menu sub item 4";
        uiaInfo.m_AutomationID = L"subItem1";
        uiaInfo.m_cType = UIA_MenuItemControlTypeId;

        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomation> spAutomation;
        wrl::ComPtr<IUIAutomationExpandCollapsePattern> spExpandCollapsePattern;

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            items = menuFlyout->Items;
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);  
        }

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
            VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

            spAutomationClientManager->GetAutomation(&spAutomation);
            VERIFY_IS_NOT_NULL(spAutomation.Get());

            VERIFY_SUCCEEDED(spUIAutomationElement->GetCurrentPatternAs(UIA_ExpandCollapsePatternId, __uuidof(IUIAutomationExpandCollapsePattern), &spExpandCollapsePattern));
            VERIFY_IS_NOT_NULL(spExpandCollapsePattern);

            ExpandCollapseState retVal = ExpandCollapseState_Expanded;
            VERIFY_SUCCEEDED(spExpandCollapsePattern->get_CurrentExpandCollapseState(&retVal));
            VERIFY_ARE_EQUAL(retVal, ExpandCollapseState_Collapsed);

            Common::AutoVariant autoVar;
            spUIAutomationElement->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying PositionInSet is 4.");
            VERIFY_ARE_EQUAL(autoVar.Storage()->lVal, 4);

            spUIAutomationElement->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying SizeOfSet is 6.");
            VERIFY_ARE_EQUAL(autoVar.Storage()->lVal, 6);

            VERIFY_SUCCEEDED(spExpandCollapsePattern->Expand());
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            ExpandCollapseState retVal = ExpandCollapseState_Collapsed;
            VERIFY_SUCCEEDED(spExpandCollapsePattern->get_CurrentExpandCollapseState(&retVal));
            VERIFY_ARE_EQUAL(retVal, ExpandCollapseState_Expanded);

            VERIFY_SUCCEEDED(spExpandCollapsePattern->Collapse());
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            ExpandCollapseState retVal = ExpandCollapseState_Expanded;
            VERIFY_SUCCEEDED(spExpandCollapsePattern->get_CurrentExpandCollapseState(&retVal));
            VERIFY_ARE_EQUAL(retVal, ExpandCollapseState_Collapsed);
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    namespace
    {
        // A UIA property changed handler that keeps apart which ExpandCollapseState the client was told. It listens to
        // HelpText too, which only MenuItemClient::WaitForOneMoreEvent uses.
        class ExpandCollapseStateHandler : public AutomationClient::AutomationPropertyChangedHandler<2>
        {
        public:
            ExpandCollapseStateHandler(std::shared_ptr<AutomationClient::AutomationClientManager> clientManager)
                : AutomationPropertyChangedHandler(clientManager, nullptr, TreeScope_Element, { UIA_ExpandCollapseExpandCollapseStatePropertyId, UIA_HelpTextPropertyId })
            {
            }

            HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(
                __RPC__in_opt IUIAutomationElement* /*sender*/,
                PROPERTYID propertyId,
                VARIANT newValue) override
            {
                if (propertyId == UIA_HelpTextPropertyId)
                {
                    toldHelpText->Set();
                }
                else if (newValue.vt == VT_I4)
                {
                    (newValue.lVal == ExpandCollapseState_Expanded ? toldExpanded : toldCollapsed)->Set();
                }
                return S_OK;
            }

            std::shared_ptr<Event> toldExpanded = std::make_shared<Event>();
            std::shared_ptr<Event> toldCollapsed = std::make_shared<Event>();
            std::shared_ptr<Event> toldHelpText = std::make_shared<Event>();
        };

        // A UIA client that listens to one item of an open menu for as long as it exists.
        class MenuItemClient
        {
        public:
            MenuItemClient(xaml_controls::MenuFlyout^ openMenu, xaml::UIElement^ placementTarget, const WCHAR* itemName)
            {
                if (PopupHelper::AreWindowedPopupsEnabled())
                {
                    // Temporary fix for UiaEndpoint synchronization
                    AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(placementTarget);
                }

                AutomationClient::UIAElementInfo uiaInfo{};
                uiaInfo.m_Name = itemName;
                HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(openMenu);
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    auto clientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);
                    m_handler.Attach(new ExpandCollapseStateHandler(clientManager));
                    m_handler->AttachEventHandler();
                });
                VERIFY_IS_NOT_NULL(m_handler.Get());
            }

            ~MenuItemClient()
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([this]() { m_handler->RemoveEventHandler(); });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: removing the property changed handler failed.");
                }
            }

            // Runs the action and verifies that the client is told the new state of the item.
            void VerifyTold(ExpandCollapseState newState, const wchar_t* trigger, const std::function<void()>& action)
            {
                const bool isExpanded = newState == ExpandCollapseState_Expanded;
                auto told = isExpanded ? m_handler->toldExpanded : m_handler->toldCollapsed;
                told->Reset();
                action();
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(told->WaitForNoThrow(std::chrono::milliseconds(5000)),
                    WEX::Common::String().Format(L"After %s, UI Automation clients should be told that the submenu is %s.", trigger, isExpanded ? L"Expanded" : L"Collapsed"));
            }

            // Gives earlier events time to arrive: raises one more event and waits until the client has got that one.
            void WaitForOneMoreEvent(xaml_automation_peers::AutomationPeer^ peer)
            {
                RunOnUIThread([&]()
                {
                    peer->RaisePropertyChangedEvent(xaml_automation::AutomationElementIdentifiers::HelpTextProperty, L"Before", L"After");
                });
                VERIFY_IS_TRUE(m_handler->toldHelpText->WaitForNoThrow(std::chrono::milliseconds(5000)), L"The client should get the event that the test raises.");
            }

            bool WasToldExpanded()
            {
                return m_handler->toldExpanded->HasFired();
            }

            bool WasToldCollapsed()
            {
                return m_handler->toldCollapsed->HasFired();
            }

        private:
            wrl::ComPtr<ExpandCollapseStateHandler> m_handler;
        };

        // Opens the submenu of the focused item with Right and closes it in every way that a key can.
        void VerifyClientIsToldAboutSubMenu(MenuItemClient& client)
        {
            client.VerifyTold(ExpandCollapseState_Expanded, L"Right", []() { TestServices::KeyboardHelper->Right(); });
            client.VerifyTold(ExpandCollapseState_Collapsed, L"Left", []() { TestServices::KeyboardHelper->Left(); });
            client.VerifyTold(ExpandCollapseState_Expanded, L"Right", []() { TestServices::KeyboardHelper->Right(); });
            client.VerifyTold(ExpandCollapseState_Collapsed, L"Escape", []() { TestServices::KeyboardHelper->Escape(); });
            client.VerifyTold(ExpandCollapseState_Expanded, L"Right", []() { TestServices::KeyboardHelper->Right(); });
            client.VerifyTold(ExpandCollapseState_Collapsed, L"Enter on an item in it, which closes the whole menu", []() { TestServices::KeyboardHelper->Enter(); });
        }
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyClientsAreToldWhenSubMenuOpensAndCloses()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutFromXaml();
        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subItem = nullptr;
        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            subItem = safe_cast<xaml_controls::MenuFlyoutSubItem^>(menuFlyout->Items->GetAt(5));
        });
        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);
        auto hideOnExit = wil::scope_exit([menuFlyout]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menuFlyout); });
        FocusTestHelper::EnsureFocus(subItem, xaml::FocusState::Keyboard);

        MenuItemClient client(menuFlyout, button1, L"Menu sub item 4");
        VerifyClientIsToldAboutSubMenu(client);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyClientsAreNotToldWhenClosedSubMenuIsCollapsed()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutFromXaml();
        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subItem = nullptr;
        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            subItem = safe_cast<xaml_controls::MenuFlyoutSubItem^>(menuFlyout->Items->GetAt(5));
        });
        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);
        auto hideOnExit = wil::scope_exit([menuFlyout]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menuFlyout); });

        LOG_OUTPUT(L"Open the submenu and close it again before the client listens.");
        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(subItem);
            expandCollapse = safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            expandCollapse->Expand();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { expandCollapse->Collapse(); });
        TestServices::WindowHelper->WaitForIdle();

        MenuItemClient client(menuFlyout, button1, L"Menu sub item 4");
        client.VerifyTold(ExpandCollapseState_Expanded, L"Expand", [&]()
        {
            RunOnUIThread([&]()
            {
                expandCollapse->Collapse();
                expandCollapse->Expand();
            });
        });
        VERIFY_IS_FALSE(client.WasToldCollapsed(), L"Collapse on a closed submenu changes nothing, so UI Automation clients should not be told that it is Collapsed.");

        RunOnUIThread([&]() { expandCollapse = nullptr; });
    }

    //  Loads simple markup with MenuFlyout and verifies AutomationProperties are correct for Split Menu Items.
    void MenuFlyoutAutomationIntegrationTests::VerifyFlyoutMenuSplitItemAutomation()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button1 = nullptr;
        wfc::IVector<xaml_controls::MenuFlyoutItemBase^>^ items = nullptr;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutFromXaml();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"Split menu item 5";
        uiaInfo.m_AutomationID = L"splitItem1";
        uiaInfo.m_cType = UIA_MenuItemControlTypeId;

        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomation> spAutomation;
        wrl::ComPtr<IUIAutomationExpandCollapsePattern> spExpandCollapsePattern;
        wrl::ComPtr<IUIAutomationInvokePattern> spInvokePattern;

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            items = menuFlyout->Items;
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);  
        }

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
            VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

            spAutomationClientManager->GetAutomation(&spAutomation);
            VERIFY_IS_NOT_NULL(spAutomation.Get());

            VERIFY_SUCCEEDED(spUIAutomationElement->GetCurrentPatternAs(UIA_ExpandCollapsePatternId, __uuidof(IUIAutomationExpandCollapsePattern), &spExpandCollapsePattern));
            VERIFY_IS_NOT_NULL(spExpandCollapsePattern);

            ExpandCollapseState retVal = ExpandCollapseState_Expanded;
            VERIFY_SUCCEEDED(spExpandCollapsePattern->get_CurrentExpandCollapseState(&retVal));
            VERIFY_ARE_EQUAL(retVal, ExpandCollapseState_Collapsed);

            Common::AutoVariant autoVar;
            spUIAutomationElement->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying PositionInSet is 5.");
            VERIFY_ARE_EQUAL(autoVar.Storage()->lVal, 5);

            spUIAutomationElement->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, autoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Verifying SizeOfSet is 6.");
            VERIFY_ARE_EQUAL(autoVar.Storage()->lVal, 6);

            // Verify that the split item supports Invoke pattern
            // VERIFY_SUCCEEDED(spUIAutomationElement->GetCurrentPatternAs(UIA_InvokePatternId, __uuidof(IUIAutomationInvokePattern), &spInvokePattern));
            // VERIFY_IS_NOT_NULL(spInvokePattern);

            VERIFY_SUCCEEDED(spExpandCollapsePattern->Expand());
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            ExpandCollapseState retVal = ExpandCollapseState_Collapsed;
            VERIFY_SUCCEEDED(spExpandCollapsePattern->get_CurrentExpandCollapseState(&retVal));
            VERIFY_ARE_EQUAL(retVal, ExpandCollapseState_Expanded);

            VERIFY_SUCCEEDED(spExpandCollapsePattern->Collapse());
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            ExpandCollapseState retVal = ExpandCollapseState_Expanded;
            VERIFY_SUCCEEDED(spExpandCollapsePattern->get_CurrentExpandCollapseState(&retVal));
            VERIFY_ARE_EQUAL(retVal, ExpandCollapseState_Collapsed);
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyOverridingAutomationNameForSplitMenuItem()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        
        xaml_controls::MenuFlyout^ menuFlyout = nullptr;
        xaml_controls::SplitMenuFlyoutItem^ splitItem = nullptr;

        RunOnUIThread([&]()
        {
            menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                L"<MenuFlyout x:Name='menuFlyout' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"    <MenuFlyoutItem>Menu item 1</MenuFlyoutItem>"
                L"    <SplitMenuFlyoutItem x:Name='splitItem1' Text='Split Item' AutomationProperties.Name='Custom Split Item'>"
                L"        <MenuFlyoutItem>Split child 1</MenuFlyoutItem>"
                L"        <MenuFlyoutItem>Split child 2</MenuFlyoutItem>"
                L"    </SplitMenuFlyoutItem>"
                L"</MenuFlyout>"));

            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            splitItem = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(menuFlyout->Items->GetAt(1));
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);
        }

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"Custom Split Item";
            uiaInfo.m_AutomationID = L"splitItem1";
            uiaInfo.m_cType = UIA_MenuItemControlTypeId;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);

            wrl::ComPtr<IUIAutomation> spAutomation;
            spAutomationClientManager->GetAutomation(&spAutomation);

            wrl::ComPtr<IUIAutomationElement> spSplitItemElement;
            spAutomationClientManager->GetCurrentUIAutomationElement(&spSplitItemElement);
            VERIFY_IS_NOT_NULL(spSplitItemElement.Get());

            // Verify split item itself has the custom automation name
            AutoBSTR splitItemName;
            VERIFY_SUCCEEDED(spSplitItemElement->get_CurrentName(splitItemName.ReleaseAndGetAddressOf()));
            LOG_OUTPUT(L"Actual: '%s', Expected: 'Custom Split Item'", splitItemName.Get());
            VERIFY_IS_TRUE(!wcscmp(L"Custom Split Item", splitItemName));

            // Get tree walker to navigate siblings
            wrl::ComPtr<IUIAutomationTreeWalker> spTreeWalker;
            wrl::ComPtr<IUIAutomationCondition> spTrueCondition;
            LogThrow_IfFailedWithMessage(spAutomation->CreateTrueCondition(&spTrueCondition), L"Failed creating TrueCondition");
            LogThrow_IfFailedWithMessage(spAutomation->CreateTreeWalker(spTrueCondition.Get(), &spTreeWalker), L"Failed creating TreeWalker");

            // Get secondary button (first child of split menu item)
            // Since SplitMenuFlyoutItem's EventSource is the primary button, primary button is not included in
            // the children of SplitMenuFlyoutItem. So first child is secondary button.
            wrl::ComPtr<IUIAutomationElement> spSecondaryButton;
            LogThrow_IfFailedWithMessage(spTreeWalker->GetFirstChildElement(spSplitItemElement.Get(), &spSecondaryButton), L"Failed to get primary button");
            VERIFY_IS_NOT_NULL(spSecondaryButton.Get());

            // Verify secondary button automation name is overridden to "Custom Split Name, More options"
            AutoBSTR secondaryName;
            VERIFY_SUCCEEDED(spSecondaryButton->get_CurrentName(secondaryName.ReleaseAndGetAddressOf()));
            LOG_OUTPUT(L"Secondary button name: '%s', Expected: 'More options for Custom Split Item'", secondaryName.Get());
            VERIFY_IS_TRUE(!wcscmp(L"More options for Custom Split Item", secondaryName));
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifySplitMenuItemAutomationTreeStructure()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        
        xaml_controls::MenuFlyout^ menuFlyout = nullptr;

        RunOnUIThread([&]()
        {
            menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                L"<MenuFlyout x:Name='menuFlyout' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"    <MenuFlyoutItem>Menu item 1</MenuFlyoutItem>"
                L"    <SplitMenuFlyoutItem x:Name='splitItem1' Text='Split Item 2'>"
                L"        <MenuFlyoutItem>Split child 1</MenuFlyoutItem>"
                L"        <MenuFlyoutItem>Split child 2</MenuFlyoutItem>"
                L"    </SplitMenuFlyoutItem>"
                L"    <MenuFlyoutItem>Menu item 3</MenuFlyoutItem>"
                L"</MenuFlyout>"));

            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);
        }

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"Split Item 2";
            uiaInfo.m_AutomationID = L"splitItem1";
            uiaInfo.m_cType = UIA_MenuItemControlTypeId;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);

            wrl::ComPtr<IUIAutomation> spAutomation;
            spAutomationClientManager->GetAutomation(&spAutomation);

            wrl::ComPtr<IUIAutomationElement> spSplitItemElement;
            spAutomationClientManager->GetCurrentUIAutomationElement(&spSplitItemElement);
            VERIFY_IS_NOT_NULL(spSplitItemElement.Get());

            // Verify split item PositionInSet and SizeOfSet
            Common::AutoVariant splitItemAutoVar;
            spSplitItemElement->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, splitItemAutoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Split item PositionInSet: %d, Expected: 2", splitItemAutoVar.Storage()->lVal);
            VERIFY_ARE_EQUAL(2, splitItemAutoVar.Storage()->lVal);

            spSplitItemElement->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, splitItemAutoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Split item SizeOfSet: %d, Expected: 3", splitItemAutoVar.Storage()->lVal);
            VERIFY_ARE_EQUAL(3, splitItemAutoVar.Storage()->lVal);

            // Get tree walker to navigate siblings
            wrl::ComPtr<IUIAutomationTreeWalker> spTreeWalker;
            wrl::ComPtr<IUIAutomationCondition> spTrueCondition;
            LogThrow_IfFailedWithMessage(spAutomation->CreateTrueCondition(&spTrueCondition), L"Failed creating TrueCondition");
            LogThrow_IfFailedWithMessage(spAutomation->CreateTreeWalker(spTrueCondition.Get(), &spTreeWalker), L"Failed creating TreeWalker");

            // Get the first child of split item (should be secondary button, as primary button is filtered out)
            wrl::ComPtr<IUIAutomationElement> spSecondaryButton;
            LogThrow_IfFailedWithMessage(spTreeWalker->GetFirstChildElement(spSplitItemElement.Get(), &spSecondaryButton), L"Failed to get first child (secondary button)");
            VERIFY_IS_NOT_NULL(spSecondaryButton.Get());

            // Get next sibling after split item (should be Menu item 3)
            wrl::ComPtr<IUIAutomationElement> spNextMenuItem;
            LogThrow_IfFailedWithMessage(spTreeWalker->GetNextSiblingElement(spSplitItemElement.Get(), &spNextMenuItem), L"Failed to get next sibling");
            VERIFY_IS_NOT_NULL(spNextMenuItem.Get());

            // Verify next menu item name
            AutoBSTR nextItemName;
            VERIFY_SUCCEEDED(spNextMenuItem->get_CurrentName(nextItemName.ReleaseAndGetAddressOf()));
            LOG_OUTPUT(L"Next menu item name: '%s', Expected: 'Menu item 3'", nextItemName.Get());
            VERIFY_IS_TRUE(!wcscmp(L"Menu item 3", nextItemName));

            // Verify next menu item PositionInSet and SizeOfSet
            Common::AutoVariant nextItemAutoVar;
            spNextMenuItem->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, nextItemAutoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Next menu item PositionInSet: %d, Expected: 3", nextItemAutoVar.Storage()->lVal);
            VERIFY_ARE_EQUAL(3, nextItemAutoVar.Storage()->lVal);

            spNextMenuItem->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, nextItemAutoVar.ReleaseAndGetAddressOf());
            LOG_OUTPUT(L"Next menu item SizeOfSet: %d, Expected: 3", nextItemAutoVar.Storage()->lVal);
            VERIFY_ARE_EQUAL(3, nextItemAutoVar.Storage()->lVal);
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyItemIsNotReadWhenCollapsed()
    {
        TestCleanupWrapper cleanup;

        WCHAR automationName[] = L"TestMenuFlyoutName";
        WCHAR automationId[] = L"TestMenuFlyoutId";

        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();

        xaml_controls::MenuFlyout^ menuFlyout;
        xaml_controls::MenuFlyoutItem^ hiddenItem;
        xaml_controls::MenuFlyoutSubItem^ hiddenSubItem;
        xaml_controls::SplitMenuFlyoutItem^ hiddenSplitItem;

        RunOnUIThread([&]()
        {
            menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                L"<MenuFlyout x:Name='menuFlyout' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                L"    <MenuFlyoutItem>0</MenuFlyoutItem>"
                L"    <MenuFlyoutItem>1</MenuFlyoutItem>"
                L"    <MenuFlyoutItem x:Name='hiddenItem'>2</MenuFlyoutItem>"
                L"    <MenuFlyoutItem>3</MenuFlyoutItem>"
                L"    <MenuFlyoutSubItem x:Name='hiddenSubItem' Text='4'>"
                L"        <MenuFlyoutItem>4.1</MenuFlyoutItem>"
                L"    </MenuFlyoutSubItem>"
                L"    <MenuFlyoutSubItem Text='5'>"
                L"        <MenuFlyoutItem>5.1</MenuFlyoutItem>"
                L"    </MenuFlyoutSubItem>"
                L"    <SplitMenuFlyoutItem x:Name='hiddenSplitItem' Text='6'>"
                L"        <MenuFlyoutItem>6.1</MenuFlyoutItem>"
                L"    </SplitMenuFlyoutItem>"
                L"    <SplitMenuFlyoutItem Text='7'>"
                L"        <MenuFlyoutItem>7.1</MenuFlyoutItem>"
                L"    </SplitMenuFlyoutItem>"
                L"</MenuFlyout>"));
        });

        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetName(menuFlyout, ref new Platform::String(automationName));
            xaml_automation::AutomationProperties::SetAutomationId(menuFlyout, ref new Platform::String(automationId));

            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            hiddenItem = safe_cast<xaml_controls::MenuFlyoutItem^>(menuFlyout->Items->GetAt(2));
            hiddenSubItem = safe_cast<xaml_controls::MenuFlyoutSubItem^>(menuFlyout->Items->GetAt(4));
            hiddenSplitItem = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(menuFlyout->Items->GetAt(6));
        });

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);  
        }

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = automationName;
        uiaInfo.m_AutomationID = automationId;
        uiaInfo.m_cType = UIA_MenuItemControlTypeId;

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomation> spUIAutomation;

        wrl::ComPtr<IUIAutomationCondition> spUIAutomationTrueCondition;
        wrl::ComPtr<IUIAutomationTreeWalker> spUIAutomationTreeWalker;

        wrl::ComPtr<IUIAutomationElement> spNextSibling;
        wrl::ComPtr<IUIAutomationElement> spCurrentElement;
        Common::AutoVariant autoVar;

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTrueCondition(&spUIAutomationTrueCondition), L"Failed creating TrueCondition");
            LogThrow_IfFailedWithMessage(spUIAutomation->CreateTreeWalker(spUIAutomationTrueCondition.Get(), &spUIAutomationTreeWalker), L"Failed in creating TreeWalker.");

            // Verify that all items are returned
            VERIFY_SUCCEEDED(spUIAutomationTreeWalker->GetFirstChildElement(spUIAutomationElement.Get(), &spCurrentElement));
            for (int i = 0; i < 8; i++)
            {
                VERIFY_IS_NOT_NULL(spCurrentElement);

                VERIFY_SUCCEEDED(spCurrentElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf()));

                Platform::String^ expectedUIAName = i.ToString();
                Platform::String^ actualUIAName = ref new Platform::String((autoVar.Storage())->bstrVal);

                VERIFY_ARE_EQUAL(expectedUIAName, actualUIAName);

                spNextSibling = nullptr;
                VERIFY_SUCCEEDED(spUIAutomationTreeWalker->GetNextSiblingElement(spCurrentElement.Get(), &spNextSibling));
                spCurrentElement = spNextSibling;
            }
        });

        // Set the visibility of hitddenItem, hiddenSubItem and hiddenSplitItem to collapsed
        RunOnUIThread([&]()
        {
            hiddenItem->Visibility = xaml::Visibility::Collapsed;
            hiddenSubItem->Visibility = xaml::Visibility::Collapsed;
            hiddenSplitItem->Visibility = xaml::Visibility::Collapsed;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            // Verify that items 0, 1, 3, 5 and 7 are returned
            VERIFY_SUCCEEDED(spUIAutomationTreeWalker->GetFirstChildElement(spUIAutomationElement.Get(), &spCurrentElement));
            for (int i = 0; i < 8; i++)
            {
                if(i>0 && i%2 == 0)
                {
                    continue;
                }

                VERIFY_IS_NOT_NULL(spCurrentElement);

                VERIFY_SUCCEEDED(spCurrentElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf()));

                Platform::String^ expectedUIAName;
                Platform::String^ actualUIAName = ref new Platform::String((autoVar.Storage())->bstrVal);

                // Convert the int i to string expectedItemString if it is item 0 or 1
                expectedUIAName = i.ToString();
                VERIFY_ARE_EQUAL(expectedUIAName, actualUIAName);

                spNextSibling = nullptr;
                VERIFY_SUCCEEDED(spUIAutomationTreeWalker->GetNextSiblingElement(spCurrentElement.Get(), &spNextSibling));
                spCurrentElement = spNextSibling;
            }
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::DoesSizeOfSetAndPositionInSetExcludeSeparatorsAndCollapsedItems()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button = nullptr;
        xaml_controls::MenuFlyout^ menuFlyout = nullptr;

        wchar_t automationName[] = L"TestMenuFlyoutName";
        wchar_t automationId[] = L"TestMenuFlyoutId";

        RunOnUIThread([&]()
        {
            menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                LR"(<MenuFlyout xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation">
                        <MenuFlyoutItem Text="Collapsed" Visibility="Collapsed"/>
                        <MenuFlyoutItem Text="Item 1"/>
                        <MenuFlyoutSeparator/>
                        <ToggleMenuFlyoutItem Text="Item 2"/>
                        <MenuFlyoutSubItem Text="Item 3"/>
                        <MenuFlyoutSeparator/>
                        <MenuFlyoutSubItem Text="Collapsed Sub Item" Visibility="Collapsed">
                            <MenuFlyoutItem Text="Sub Item 1"/>
                        </MenuFlyoutSubItem>
                        <MenuFlyoutSubItem Text="Item 4">
                            <MenuFlyoutItem Text="Sub Item 2"/>
                        </MenuFlyoutSubItem>
                        <SplitMenuFlyoutItem Text="Collapsed Split Item" Visibility="Collapsed">
                            <MenuFlyoutItem Text="Split Item 1"/>
                        </SplitMenuFlyoutItem>
                        <SplitMenuFlyoutItem Text="Item 5">
                            <MenuFlyoutItem Text="Split Item 2"/>
                        </SplitMenuFlyoutItem>
                    </MenuFlyout>)"));

            xaml_automation::AutomationProperties::SetName(menuFlyout, ref new Platform::String(automationName));
            xaml_automation::AutomationProperties::SetAutomationId(menuFlyout, ref new Platform::String(automationId));

            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"Button!");
            button->Flyout = menuFlyout;

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(button);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button, 0, 0);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button);
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = automationName;
            uiaInfo.m_AutomationID = automationId;
            uiaInfo.m_cType = UIA_MenuItemControlTypeId;

            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout), uiaInfo);

            wrl::ComPtr<IUIAutomation> automation;
            automationClientManager->GetAutomation(&automation);

            wrl::ComPtr<IUIAutomationElement> automationElement;
            automationClientManager->GetCurrentUIAutomationElement(&automationElement);

            wrl::ComPtr<IUIAutomationCondition> automationTrueCondition;
            LogThrow_IfFailedWithMessage(automation->CreateTrueCondition(&automationTrueCondition), L"Failed creating TrueCondition");

            wrl::ComPtr<IUIAutomationTreeWalker> treeWalker;
            LogThrow_IfFailedWithMessage(automation->CreateTreeWalker(automationTrueCondition.Get(), &treeWalker), L"Failed in creating TreeWalker.");

            wrl::ComPtr<IUIAutomationElement> currentElement;
            LogThrow_IfFailedWithMessage(treeWalker->GetFirstChildElement(automationElement.Get(), &currentElement), L"Failed to get first child.");

            const LONG expectedSizeOfSet = 5;
            LONG expectedPositionInSet = 1;

            while (expectedPositionInSet <= expectedSizeOfSet)
            {
                Common::AutoVariant autoVar;

                LogThrow_IfFailed(currentElement->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, autoVar.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(expectedSizeOfSet, autoVar.Get().lVal);

                LogThrow_IfFailed(currentElement->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, autoVar.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(expectedPositionInSet, autoVar.Get().lVal);

                wrl::ComPtr<IUIAutomationElement> nextElement;
                LogThrow_IfFailedWithMessage(treeWalker->GetNextSiblingElement(currentElement.Get(), &nextElement), L"Failed to get next sibling");
                currentElement = nextElement;

                ++expectedPositionInSet;
            }
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyScrollItemPattern()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button1 = nullptr;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutFromXaml();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"Menu item 1";
        uiaInfo.m_AutomationID = L"MenuItem1";
        uiaInfo.m_cType = UIA_MenuItemControlTypeId;

        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomationScrollItemPattern> spScrollItemPattern;

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);
        }

        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
            VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

            VERIFY_SUCCEEDED(spUIAutomationElement->GetCurrentPatternAs(UIA_ScrollItemPatternId, __uuidof(IUIAutomationScrollItemPattern), &spScrollItemPattern));
            VERIFY_IS_NOT_NULL(spScrollItemPattern);
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifySizeAndPositionInSetCanBeOverridden()
    {
        TestCleanupWrapper cleanup;

        // Verify that the app author can set the PositionInSet and SizeOfSet AutomationProperties to override the
        // default values.

        xaml_controls::Button^ button = nullptr;
        xaml_controls::MenuFlyout^ menuFlyout = nullptr;

        wchar_t automationName[] = L"TestMenuFlyoutName";
        wchar_t automationId[] = L"TestMenuFlyoutId";

        RunOnUIThread([&]()
        {
            menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                LR"(<MenuFlyout xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation">
                        <MenuFlyoutItem Text="Item 1" AutomationProperties.PositionInSet="10" AutomationProperties.SizeOfSet="40" />
                        <ToggleMenuFlyoutItem Text="Item 2" AutomationProperties.PositionInSet="20" AutomationProperties.SizeOfSet="40" />
                        <MenuFlyoutSubItem Text="Item 3" AutomationProperties.PositionInSet="30" AutomationProperties.SizeOfSet="40" />
                        <SplitMenuFlyoutItem Text="Item 4" AutomationProperties.PositionInSet="40" AutomationProperties.SizeOfSet="40" />
                    </MenuFlyout>)"));

            xaml_automation::AutomationProperties::SetName(menuFlyout, ref new Platform::String(automationName));
            xaml_automation::AutomationProperties::SetAutomationId(menuFlyout, ref new Platform::String(automationId));

            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"Button!");
            button->Flyout = menuFlyout;

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(button);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowMenuFlyout(menuFlyout, button, 0, 0);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button);
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = automationName;
            uiaInfo.m_AutomationID = automationId;
            uiaInfo.m_cType = UIA_MenuItemControlTypeId;

            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout), uiaInfo);

            wrl::ComPtr<IUIAutomation> automation;
            automationClientManager->GetAutomation(&automation);

            wrl::ComPtr<IUIAutomationElement> automationElement;
            automationClientManager->GetCurrentUIAutomationElement(&automationElement);

            wrl::ComPtr<IUIAutomationCondition> automationTrueCondition;
            LogThrow_IfFailedWithMessage(automation->CreateTrueCondition(&automationTrueCondition), L"Failed creating TrueCondition");

            wrl::ComPtr<IUIAutomationTreeWalker> treeWalker;
            LogThrow_IfFailedWithMessage(automation->CreateTreeWalker(automationTrueCondition.Get(), &treeWalker), L"Failed in creating TreeWalker.");

            wrl::ComPtr<IUIAutomationElement> currentElement;
            LogThrow_IfFailedWithMessage(treeWalker->GetFirstChildElement(automationElement.Get(), &currentElement), L"Failed to get first child.");

            // The items are set as 10/40, 20/40, 30/40 and 40/40, so we jump up in tens:
            const LONG expectedSizeOfSet = 40;
            LONG expectedPositionInSet = 10;
            while (expectedPositionInSet <= expectedSizeOfSet)
            {
                Common::AutoVariant autoVar;

                LogThrow_IfFailed(currentElement->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, autoVar.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(expectedSizeOfSet, autoVar.Get().lVal);

                LogThrow_IfFailed(currentElement->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, autoVar.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(expectedPositionInSet, autoVar.Get().lVal);

                wrl::ComPtr<IUIAutomationElement> nextElement;
                LogThrow_IfFailedWithMessage(treeWalker->GetNextSiblingElement(currentElement.Get(), &nextElement), L"Failed to get next sibling");
                currentElement = nextElement;

                expectedPositionInSet += 10;
            }
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    namespace
    {
        // UIA_E_ELEMENTNOTENABLED from UIAutomationCoreApi.h.
        const int c_splitItemElementNotEnabled = static_cast<int>(0x80040200);

        xaml_controls::MenuFlyout^ CreateMenuFlyoutWithSplitItem()
        {
            xaml_controls::MenuFlyout^ menuFlyout = nullptr;

            RunOnUIThread([&]()
            {
                menuFlyout = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(
                    L"<MenuFlyout xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
                    L"    <MenuFlyoutItem Text='Menu item 1'/>"
                    L"    <SplitMenuFlyoutItem x:Name='splitItem' Text='Split item' KeyboardAcceleratorTextOverride='Ctrl+K'>"
                    L"        <MenuFlyoutItem Text='Split child 1'/>"
                    L"        <MenuFlyoutItem Text='Split child 2'/>"
                    L"    </SplitMenuFlyoutItem>"
                    L"    <MenuFlyoutItem Text='Menu item 3'/>"
                    L"</MenuFlyout>"));
            });

            return menuFlyout;
        }

        // Collapses an item whose submenu was never open. Nothing may happen, and the submenu must still open after that.
        void VerifyCollapseBeforeFirstOpen(xaml_controls::MenuFlyout^ menuFlyout, unsigned int itemIndex)
        {
            xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
            xaml_controls::Button^ button1 = nullptr;
            RunOnUIThread([&]() { button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1")); });
            ShowMenuFlyout(menuFlyout, button1, -50, 50);

            xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
            RunOnUIThread([&]()
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(menuFlyout->Items->GetAt(itemIndex));
                expandCollapse = safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));

                LOG_OUTPUT(L"Collapse before the submenu was ever open. A crash here means that the popup of the submenu was used before it existed.");
                expandCollapse->Collapse();
                VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapse->ExpandCollapseState);

                expandCollapse->Expand();
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Expanded, expandCollapse->ExpandCollapseState);
                expandCollapse = nullptr;
            });
            FlyoutHelper::HideFlyout(menuFlyout);
        }
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyCollapseBeforeSubMenuWasOpen()
    {
        TestCleanupWrapper cleanup;
        VerifyCollapseBeforeFirstOpen(CreateMenuFlyoutFromXaml(), 5 /* subItem1 */);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyCollapseBeforeSubMenuOfSplitItemWasOpen()
    {
        TestCleanupWrapper cleanup;
        VerifyCollapseBeforeFirstOpen(CreateMenuFlyoutWithSplitItem(), 1 /* splitItem */);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifySplitMenuItemPeerInvokeAndExpandCollapseProviders()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutWithSplitItem();
        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::SplitMenuFlyoutItem^ splitItem = nullptr;

        auto clickCount = std::make_shared<int>(0);
        auto clickEvent = std::make_shared<Event>();
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, Click);
        auto closedEvent = std::make_shared<Event>();
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            splitItem = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(menuFlyout->Items->GetAt(1));

            clickRegistration.Attach(splitItem, ref new xaml::RoutedEventHandler([clickCount, clickEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++(*clickCount);
                clickEvent->Set();
            }));
            closedRegistration.Attach(menuFlyout, ref new wf::EventHandler<Platform::Object^>([closedEvent](Platform::Object^, Platform::Object^)
            {
                closedEvent->Set();
            }));
        });

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapseProvider = nullptr;

        RunOnUIThread([&]()
        {
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(splitItem);
            VERIFY_IS_NOT_NULL(peer);

            VERIFY_ARE_EQUAL(ref new Platform::String(L"SplitMenuFlyoutItem"), peer->GetClassName());
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::MenuItem, peer->GetAutomationControlType());

            LOG_OUTPUT(L"The peer itself provides the Invoke and ExpandCollapse patterns.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse)));

            LOG_OUTPUT(L"Other patterns come from the base peer, which has no Toggle pattern.");
            VERIFY_IS_NULL(peer->GetPattern(xaml_automation_peers::PatternInterface::Toggle));

            expandCollapseProvider = safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseProvider->ExpandCollapseState);

            LOG_OUTPUT(L"Expand() opens the sub menu.");
            expandCollapseProvider->Expand();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Expanded, expandCollapseProvider->ExpandCollapseState);

            LOG_OUTPUT(L"Collapse() closes the sub menu.");
            expandCollapseProvider->Collapse();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseProvider->ExpandCollapseState);
            VERIFY_ARE_EQUAL(0, *clickCount);

            LOG_OUTPUT(L"Invoke() clicks the item, which closes the menu.");
            safe_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke))->Invoke();
        });
        clickEvent->WaitForDefault();
        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *clickCount);
            peer = nullptr;
            expandCollapseProvider = nullptr;
        });
    }

    void MenuFlyoutAutomationIntegrationTests::VerifySplitMenuItemPeerForwardsToPrimaryButtonPeer()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutWithSplitItem();
        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::SplitMenuFlyoutItem^ splitItem = nullptr;

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            splitItem = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(menuFlyout->Items->GetAt(1));
        });

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        // GetPeerFromPoint focuses the primary button with FocusState::Programmatic. CFocusManager::CoerceFocusState
        // (focusmgr.cpp) turns a Programmatic request into Keyboard only when the last input device is Keyboard or
        // GamepadOrRemote, and into Pointer otherwise; explicit Keyboard requests are not coerced. Make the last input
        // device Mouse so a Programmatic request is observable as Pointer and distinguishable from a Keyboard request.
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = splitItem->XamlRoot;
        });
        TestServices::WindowHelper->SetLastInputMethod(test_infra::LastInputDeviceType::Mouse, xamlRoot);

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(splitItem);
            auto primaryButton = safe_cast<xaml_controls::Control^>(TreeHelper::GetVisualChildByName(splitItem, L"PrimaryButton"));
            auto secondaryButton = safe_cast<xaml_controls::Control^>(TreeHelper::GetVisualChildByName(splitItem, L"SecondaryButton"));
            VERIFY_IS_NOT_NULL(primaryButton);
            VERIFY_IS_NOT_NULL(secondaryButton);
            auto primaryPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(primaryButton);
            VERIFY_IS_NOT_NULL(primaryPeer);

            LOG_OUTPUT(L"The bounding rectangle is the primary button's, which is narrower than the whole item.");
            VERIFY_IS_LESS_THAN(primaryButton->ActualWidth, splitItem->ActualWidth);
            auto itemRect = peer->GetBoundingRectangle();
            auto primaryRect = primaryPeer->GetBoundingRectangle();
            LOG_OUTPUT(L"Item peer rect = (%f, %f, %f, %f), primary button peer rect = (%f, %f, %f, %f)",
                itemRect.X, itemRect.Y, itemRect.Width, itemRect.Height,
                primaryRect.X, primaryRect.Y, primaryRect.Width, primaryRect.Height);
            VERIFY_IS_GREATER_THAN(primaryRect.Width, 0.0f);
            VERIFY_ARE_EQUAL(primaryRect.X, itemRect.X);
            VERIFY_ARE_EQUAL(primaryRect.Y, itemRect.Y);
            VERIFY_ARE_EQUAL(primaryRect.Width, itemRect.Width);
            VERIFY_ARE_EQUAL(primaryRect.Height, itemRect.Height);

            LOG_OUTPUT(L"Keyboard focusability is the primary button's.");
            VERIFY_IS_TRUE(primaryPeer->IsKeyboardFocusable());
            VERIFY_IS_TRUE(peer->IsKeyboardFocusable());

            LOG_OUTPUT(L"Keyboard focus is reported only while the primary button has focus.");
            VERIFY_IS_TRUE(secondaryButton->Focus(xaml::FocusState::Keyboard));
            VERIFY_IS_FALSE(primaryPeer->HasKeyboardFocus());
            VERIFY_IS_FALSE(peer->HasKeyboardFocus());
            VERIFY_IS_TRUE(primaryButton->Focus(xaml::FocusState::Keyboard));
            VERIFY_IS_TRUE(peer->HasKeyboardFocus());

            LOG_OUTPUT(L"Hit-testing returns the primary button's peer and moves focus to the primary button.");
            VERIFY_IS_TRUE(secondaryButton->Focus(xaml::FocusState::Keyboard));
            VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, secondaryButton->FocusState);
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, primaryButton->FocusState);
            auto peerFromPoint = peer->GetPeerFromPoint(wf::Point(itemRect.X + 1, itemRect.Y + 1));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(primaryPeer, peerFromPoint));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(primaryButton, xaml_input::FocusManager::GetFocusedElement(splitItem->XamlRoot)));
            VERIFY_IS_TRUE(peer->HasKeyboardFocus());
            LOG_OUTPUT(L"The primary button was focused programmatically: with Mouse as the last input device the Programmatic request is coerced to Pointer, unlike a Keyboard request.");
            VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, primaryButton->FocusState);

            LOG_OUTPUT(L"Without AcceleratorKey, the KeyboardAcceleratorTextOverride is reported, with trailing spaces removed.");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Ctrl+K"), peer->GetAcceleratorKey());
            splitItem->KeyboardAcceleratorTextOverride = L"Ctrl+J   ";
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Ctrl+J"), peer->GetAcceleratorKey());
            splitItem->KeyboardAcceleratorTextOverride = L"  ";
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(ref new Platform::String(L""), peer->GetAcceleratorKey()));

            LOG_OUTPUT(L"AutomationProperties.AcceleratorKey takes precedence over KeyboardAcceleratorTextOverride.");
            splitItem->KeyboardAcceleratorTextOverride = L"Ctrl+K";
            xaml_automation::AutomationProperties::SetAcceleratorKey(splitItem, L"Alt+K");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Alt+K"), peer->GetAcceleratorKey());
            splitItem->ClearValue(xaml_automation::AutomationProperties::AcceleratorKeyProperty);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Ctrl+K"), peer->GetAcceleratorKey());
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifySplitMenuItemPeerWithoutTemplateAndWhenDisabled()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto splitItem = ref new xaml_controls::SplitMenuFlyoutItem();
            splitItem->Text = L"Detached split item";

            auto clickCount = std::make_shared<int>(0);
            auto clickToken = splitItem->Click += ref new xaml::RoutedEventHandler([clickCount](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++(*clickCount);
            });

            LOG_OUTPUT(L"Create the peer with the public SplitMenuFlyoutItemAutomationPeer constructor.");
            auto peer = ref new xaml_automation_peers::SplitMenuFlyoutItemAutomationPeer(splitItem);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(splitItem, peer->Owner));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"SplitMenuFlyoutItem"), peer->GetClassName());

            LOG_OUTPUT(L"Without a template there is no primary button, so the peer falls back to its own behavior.");
            VERIFY_IS_FALSE(peer->HasKeyboardFocus());
            VERIFY_IS_FALSE(peer->IsKeyboardFocusable());
            auto rect = peer->GetBoundingRectangle();
            VERIFY_ARE_EQUAL(0.0f, rect.Width);
            VERIFY_ARE_EQUAL(0.0f, rect.Height);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, peer->GetPeerFromPoint(wf::Point(1, 1))));
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer)->ExpandCollapseState);

            LOG_OUTPUT(L"Invoke() on a disabled item fails with UIA_E_ELEMENTNOTENABLED and does not click it.");
            splitItem->IsEnabled = false;
            VERIFY_IS_FALSE(peer->IsEnabled());
            bool threw = false;
            try
            {
                safe_cast<xaml_automation::Provider::IInvokeProvider^>(peer)->Invoke();
            }
            catch (Platform::Exception^ e)
            {
                threw = true;
                VERIFY_ARE_EQUAL(c_splitItemElementNotEnabled, e->HResult);
            }
            VERIFY_IS_TRUE(threw);
            VERIFY_ARE_EQUAL(0, *clickCount);

            splitItem->Click -= clickToken;
        });
    }

    void MenuFlyoutAutomationIntegrationTests::VerifySplitMenuItemPeerRaisesExpandCollapseStateChanged()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutWithSplitItem();
        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::SplitMenuFlyoutItem^ splitItem = nullptr;

        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            splitItem = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(menuFlyout->Items->GetAt(1));
        });

        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);

        if (PopupHelper::AreWindowedPopupsEnabled())
        {
            // Temporary fix for UiaEndpoint synchronization
            AutomationClient::AutomationClientInitializer::TEMP_WaitForOpenWindowedPopup(button1);
        }

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"Split item";
        uiaInfo.m_cType = UIA_MenuItemControlTypeId;

        auto stateChangedEvent = std::make_shared<Event>();
        wrl::ComPtr<AutomationClient::AutomationPropertyChangedHandler<1>> propertyChangedHandler;
        HWND handle = FlyoutHelper::GetUIAHandleToUseForWindowedFlyout(menuFlyout);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            const std::array<PROPERTYID, 1> propertyIds = { UIA_ExpandCollapseExpandCollapseStatePropertyId };
            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoPopup(handle, uiaInfo);
            propertyChangedHandler.Attach(new AutomationClient::AutomationPropertyChangedHandler<1>(automationClientManager, stateChangedEvent, TreeScope_Element, propertyIds));
            propertyChangedHandler->AttachEventHandler();
        });
        TestServices::WindowHelper->WaitForIdle();

        auto removeHandlerOnExit = wil::scope_exit([&]()
        {
            try
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    propertyChangedHandler->RemoveEventHandler();
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the property changed handler failed.");
            }
        });

        xaml_automation::Provider::IExpandCollapseProvider^ expandCollapseProvider = nullptr;

        LOG_OUTPUT(L"Expanding the split item notifies the listener and reports Expanded.");
        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(splitItem);
            expandCollapseProvider = safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseProvider->ExpandCollapseState);
            expandCollapseProvider->Expand();
        });
        stateChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Expanded, expandCollapseProvider->ExpandCollapseState);
        });

        LOG_OUTPUT(L"Collapsing the split item notifies the listener again and reports Collapsed.");
        stateChangedEvent->Reset();
        RunOnUIThread([&]()
        {
            expandCollapseProvider->Collapse();
        });
        stateChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseProvider->ExpandCollapseState);
            expandCollapseProvider = nullptr;
        });

        FlyoutHelper::HideFlyout(menuFlyout);
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyClientsAreToldWhenSubMenuOfSplitItemOpensAndCloses()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
        xaml_controls::MenuFlyout^ menuFlyout = CreateMenuFlyoutWithSplitItem();
        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::SplitMenuFlyoutItem^ splitItem = nullptr;
        RunOnUIThread([&]()
        {
            button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1"));
            splitItem = safe_cast<xaml_controls::SplitMenuFlyoutItem^>(menuFlyout->Items->GetAt(1));
        });
        ShowMenuFlyout(menuFlyout, button1, DefaultHorizontalOffset, DefaultVerticalOffset);
        auto hideOnExit = wil::scope_exit([menuFlyout]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menuFlyout); });
        FocusTestHelper::EnsureFocus(splitItem, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Move focus from the primary button to the secondary one, which has the submenu.");
        TestServices::KeyboardHelper->Right();
        TestServices::WindowHelper->WaitForIdle();

        MenuItemClient client(menuFlyout, button1, L"Split item");
        VerifyClientIsToldAboutSubMenu(client);
    }

    namespace
    {
        // Lets the app close the submenu of an item from inside its opening. The client must be told Collapsed then,
        // and not Expanded.
        void VerifyClientIsNotToldExpandedWhenAppClosesOpeningSubMenu(xaml_controls::MenuFlyout^ menuFlyout, unsigned int itemIndex, const WCHAR* itemName)
        {
            xaml_controls::Canvas^ rootPanel = SetupRootPanelForSubMenuTest();
            xaml_controls::Button^ button1 = nullptr;
            RunOnUIThread([&]() { button1 = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button1")); });
            ShowMenuFlyout(menuFlyout, button1, -50, 50);
            auto hideOnExit = wil::scope_exit([menuFlyout]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menuFlyout); });

            LOG_OUTPUT(L"Open the submenu once, because its presenter is created then.");
            xaml_automation_peers::AutomationPeer^ peer = nullptr;
            xaml_automation::Provider::IExpandCollapseProvider^ expandCollapse = nullptr;
            RunOnUIThread([&]()
            {
                peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(menuFlyout->Items->GetAt(itemIndex));
                expandCollapse = safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
                expandCollapse->Expand();
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Close it. From now on the app closes it whenever focus moves into it, which happens while it opens.");
            xaml_controls::MenuFlyoutPresenter^ presenter = nullptr;
            long long callbackToken = 0;
            RunOnUIThread([&]()
            {
                // The popup that opened last comes first.
                presenter = safe_cast<xaml_controls::MenuFlyoutPresenter^>(xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(rootPanel->XamlRoot)->GetAt(0)->Child);
                expandCollapse->Collapse();

                // GotFocus would be too late for this. It is raised after the submenu has opened.
                callbackToken = presenter->RegisterPropertyChangedCallback(xaml::UIElement::FocusStateProperty,
                    ref new xaml::DependencyPropertyChangedCallback([expandCollapse](xaml::DependencyObject^ sender, xaml::DependencyProperty^)
                    {
                        if (safe_cast<xaml::UIElement^>(sender)->FocusState != xaml::FocusState::Unfocused)
                        {
                            expandCollapse->Collapse();
                        }
                    }));
            });
            auto unregisterOnExit = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        presenter->UnregisterPropertyChangedCallback(xaml::UIElement::FocusStateProperty, callbackToken);
                        expandCollapse = nullptr;
                        peer = nullptr;
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: unregistering the callback failed.");
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            MenuItemClient client(menuFlyout, button1, itemName);
            client.VerifyTold(ExpandCollapseState_Collapsed, L"the app closed the submenu while it opened", [&]()
            {
                RunOnUIThread([&]()
                {
                    expandCollapse->Expand();
                    VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapse->ExpandCollapseState, L"Precondition: the app closed the submenu while it opened.");
                });
            });
            client.WaitForOneMoreEvent(peer);
            VERIFY_IS_FALSE(client.WasToldExpanded(), L"The app closed the submenu while it opened, so UI Automation clients should not be told that it is Expanded.");
        }
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyClientsAreNotToldExpandedWhenAppClosesOpeningSubMenu()
    {
        TestCleanupWrapper cleanup;
        VerifyClientIsNotToldExpandedWhenAppClosesOpeningSubMenu(CreateMenuFlyoutFromXaml(), 5 /* subItem1 */, L"Menu sub item 4");
    }

    void MenuFlyoutAutomationIntegrationTests::VerifyClientsAreNotToldExpandedWhenAppClosesOpeningSubMenuOfSplitItem()
    {
        TestCleanupWrapper cleanup;
        VerifyClientIsNotToldExpandedWhenAppClosesOpeningSubMenu(CreateMenuFlyoutWithSplitItem(), 1 /* splitItem */, L"Split item");
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::MenuFlyout
