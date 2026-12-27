// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "MenuFlyoutCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <PopupsAndMenusTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    namespace
    {
        // UIA_E_ELEMENTNOTENABLED (UIAutomationCoreApi.h).
        const HRESULT c_elementNotEnabled = static_cast<HRESULT>(0x80040200);

        xaml_controls::Button^ LoadTargetButton()
        {
            xaml_controls::Button^ target = nullptr;
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                target = ref new xaml_controls::Button();
                target->Content = L"Menu target";
                target->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                target->VerticalAlignment = xaml::VerticalAlignment::Top;
                root->Children->Append(target);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return target;
        }

        // The popup that hosts the open MenuFlyoutPresenter. Must be called on the UI thread.
        xaml_primitives::Popup^ FindOpenMenuPopup(xaml::UIElement^ element)
        {
            xaml_primitives::Popup^ menuPopup = nullptr;
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(element->XamlRoot);
            for (unsigned int i = 0; i < popups->Size; ++i)
            {
                if (dynamic_cast<xaml_controls::MenuFlyoutPresenter^>(popups->GetAt(i)->Child))
                {
                    VERIFY_IS_NULL(menuPopup);
                    menuPopup = popups->GetAt(i);
                }
            }
            VERIFY_IS_NOT_NULL(menuPopup);
            return menuPopup;
        }

        HRESULT InvokeAndGetResult(std::function<void()> action)
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }
    }

    bool MenuFlyoutCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MenuFlyoutCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MenuFlyoutCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void MenuFlyoutCoverageIntegrationTests::VerifyToggleMenuFlyoutItemPeerToggleStateAndAcceleratorKey()
    {
        TestCleanupWrapper cleanup;

        auto target = LoadTargetButton();
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::ToggleMenuFlyoutItem^ boldItem = nullptr;
        xaml_controls::ToggleMenuFlyoutItem^ italicItem = nullptr;
        auto italicClicks = std::make_shared<int>(0);
        auto italicClickRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, Click);
        auto menuClosed = std::make_shared<Event>();
        auto menuClosedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);

        RunOnUIThread([&]()
        {
            menu = ref new xaml_controls::MenuFlyout();
            boldItem = ref new xaml_controls::ToggleMenuFlyoutItem();
            boldItem->Text = L"Bold";
            boldItem->IsChecked = true;
            boldItem->KeyboardAcceleratorTextOverride = L"Ctrl+B   ";
            italicItem = ref new xaml_controls::ToggleMenuFlyoutItem();
            italicItem->Text = L"Italic";
            menu->Items->Append(boldItem);
            menu->Items->Append(italicItem);
            italicClickRegistration.Attach(italicItem, ref new xaml::RoutedEventHandler([italicClicks](Platform::Object^, xaml::RoutedEventArgs^) { ++(*italicClicks); }));
            menuClosedRegistration.Attach(menu, [menuClosed]() { menuClosed->Set(); });
        });
        auto hideOnExit = wil::scope_exit([menu]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menu); });
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);

        xaml_automation::Provider::IToggleProvider^ boldToggle = nullptr;
        xaml_automation::Provider::IToggleProvider^ italicToggle = nullptr;

        RunOnUIThread([&]()
        {
            auto boldPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(boldItem);
            auto italicPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(italicItem);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Microsoft.UI.Xaml.Automation.Peers.ToggleMenuFlyoutItemAutomationPeer", PopupsAndMenusTestHelpers::GetRuntimeClassName(boldPeer)));

            LOG_OUTPUT(L"The Toggle pattern is the peer itself; other patterns are not offered.");
            auto togglePattern = boldPeer->GetPattern(xaml_automation_peers::PatternInterface::Toggle);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(togglePattern, boldPeer));
            boldToggle = dynamic_cast<xaml_automation::Provider::IToggleProvider^>(togglePattern);
            italicToggle = dynamic_cast<xaml_automation::Provider::IToggleProvider^>(italicPeer->GetPattern(xaml_automation_peers::PatternInterface::Toggle));
            VERIFY_IS_NOT_NULL(boldToggle);
            VERIFY_IS_NOT_NULL(italicToggle);
            VERIFY_IS_NULL(boldPeer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_IS_NULL(boldPeer->GetPattern(xaml_automation_peers::PatternInterface::Value));

            LOG_OUTPUT(L"ToggleState mirrors IsChecked.");
            VERIFY_ARE_EQUAL(xaml_automation::ToggleState::On, boldToggle->ToggleState);
            VERIFY_ARE_EQUAL(xaml_automation::ToggleState::Off, italicToggle->ToggleState);

            LOG_OUTPUT(L"Without AutomationProperties.AcceleratorKey, the trimmed KeyboardAcceleratorTextOverride is reported.");
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Ctrl+B", boldPeer->GetAcceleratorKey()));
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"", italicPeer->GetAcceleratorKey()));
            xaml_automation::AutomationProperties::SetAcceleratorKey(boldItem, L"Alt+B");
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Alt+B", boldPeer->GetAcceleratorKey()));
            boldItem->ClearValue(xaml_automation::AutomationProperties::AcceleratorKeyProperty);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Ctrl+B", boldPeer->GetAcceleratorKey()));

            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(boldPeer, __uuidof(xaml_automation::Provider::IToggleProvider^));
            PopupsAndMenusTestHelpers::VerifyItemStatusRoundTripsOnPeer(boldPeer);

            LOG_OUTPUT(L"Toggle checks the unchecked item, clicks it and closes the menu.");
            italicToggle->Toggle();
            VERIFY_IS_TRUE(italicItem->IsChecked);
            VERIFY_ARE_EQUAL(xaml_automation::ToggleState::On, italicToggle->ToggleState);
        });
        menuClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(menu->IsOpen);
            VERIFY_ARE_EQUAL(1, *italicClicks);
            VERIFY_IS_TRUE(boldItem->IsChecked);
            VERIFY_ARE_EQUAL(xaml_automation::ToggleState::On, boldToggle->ToggleState);

            LOG_OUTPUT(L"ToggleState follows IsChecked changes made by the app.");
            boldItem->IsChecked = false;
            VERIFY_ARE_EQUAL(xaml_automation::ToggleState::Off, boldToggle->ToggleState);
            boldToggle = nullptr;
            italicToggle = nullptr;
        });
    }

    void MenuFlyoutCoverageIntegrationTests::VerifyDisabledMenuItemPeersRejectInvokeAndToggle()
    {
        TestCleanupWrapper cleanup;

        auto target = LoadTargetButton();
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutItem^ disabledItem = nullptr;
        xaml_controls::ToggleMenuFlyoutItem^ disabledToggleItem = nullptr;
        auto clicks = std::make_shared<int>(0);
        auto itemClickRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, Click);
        auto toggleClickRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, Click);
        auto menuClosed = std::make_shared<Event>();
        auto menuClosedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);

        RunOnUIThread([&]()
        {
            menu = ref new xaml_controls::MenuFlyout();
            disabledItem = ref new xaml_controls::MenuFlyoutItem();
            disabledItem->Text = L"Disabled item";
            disabledItem->IsEnabled = false;
            disabledToggleItem = ref new xaml_controls::ToggleMenuFlyoutItem();
            disabledToggleItem->Text = L"Disabled toggle";
            disabledToggleItem->IsEnabled = false;
            auto enabledItem = ref new xaml_controls::MenuFlyoutItem();
            enabledItem->Text = L"Enabled item";
            menu->Items->Append(disabledItem);
            menu->Items->Append(disabledToggleItem);
            menu->Items->Append(enabledItem);
            auto clickHandler = ref new xaml::RoutedEventHandler([clicks](Platform::Object^, xaml::RoutedEventArgs^) { ++(*clicks); });
            itemClickRegistration.Attach(disabledItem, clickHandler);
            toggleClickRegistration.Attach(disabledToggleItem, clickHandler);
            menuClosedRegistration.Attach(menu, [menuClosed]() { menuClosed->Set(); });
        });
        auto hideOnExit = wil::scope_exit([menu]() { PopupsAndMenusTestHelpers::HideFlyoutNoThrow(menu); });
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);

        xaml_automation::Provider::IToggleProvider^ toggleProvider = nullptr;
        RunOnUIThread([&]()
        {
            auto invokeProvider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(disabledItem)->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            toggleProvider = dynamic_cast<xaml_automation::Provider::IToggleProvider^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(disabledToggleItem)->GetPattern(xaml_automation_peers::PatternInterface::Toggle));
            VERIFY_IS_NOT_NULL(invokeProvider);
            VERIFY_IS_NOT_NULL(toggleProvider);

            LOG_OUTPUT(L"Invoking or toggling a disabled item fails with UIA_E_ELEMENTNOTENABLED.");
            VERIFY_ARE_EQUAL(c_elementNotEnabled, InvokeAndGetResult([invokeProvider]() { invokeProvider->Invoke(); }));
            auto toggle = toggleProvider;
            VERIFY_ARE_EQUAL(c_elementNotEnabled, InvokeAndGetResult([toggle]() { toggle->Toggle(); }));

            VERIFY_IS_FALSE(disabledToggleItem->IsChecked);
            VERIFY_ARE_EQUAL(xaml_automation::ToggleState::Off, toggleProvider->ToggleState);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Nothing was clicked and the menu is still open.");
            VERIFY_ARE_EQUAL(0, *clicks);
            VERIFY_IS_TRUE(menu->IsOpen);
            VERIFY_IS_FALSE(menuClosed->HasFired());

            LOG_OUTPUT(L"Once enabled, toggling checks and clicks the item.");
            disabledToggleItem->IsEnabled = true;
            toggleProvider->Toggle();
            VERIFY_IS_TRUE(disabledToggleItem->IsChecked);
        });
        menuClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(menu->IsOpen);
            VERIFY_ARE_EQUAL(1, *clicks);
            toggleProvider = nullptr;
        });
    }

    void MenuFlyoutCoverageIntegrationTests::VerifyMenuFlyoutOpensWithoutOpenCloseAnimations()
    {
        TestCleanupWrapper cleanup;

        auto target = LoadTargetButton();
        xaml_controls::MenuFlyout^ animatedMenu = nullptr;
        xaml_controls::MenuFlyout^ staticMenu = nullptr;

        RunOnUIThread([&]()
        {
            animatedMenu = ref new xaml_controls::MenuFlyout();
            staticMenu = ref new xaml_controls::MenuFlyout();
            staticMenu->AreOpenCloseAnimationsEnabled = false;
            for (auto menu : { animatedMenu, staticMenu })
            {
                // Non-windowed popups, so the menu transition is set on the popup itself.
                menu->ShouldConstrainToRootBounds = true;
                auto item = ref new xaml_controls::MenuFlyoutItem();
                item->Text = L"Item";
                menu->Items->Append(item);
            }
        });
        auto hideOnExit = wil::scope_exit([animatedMenu, staticMenu]()
        {
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(animatedMenu);
            PopupsAndMenusTestHelpers::HideFlyoutNoThrow(staticMenu);
        });

        FlyoutHelper::OpenFlyout(animatedMenu, target, FlyoutOpenMethod::Programmatic_ShowAt);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"An animated MenuFlyout gives its popup the menu open/close transition.");
            VERIFY_IS_TRUE(animatedMenu->AreOpenCloseAnimationsEnabled);
            auto transitions = FindOpenMenuPopup(target)->ChildTransitions;
            VERIFY_IS_NOT_NULL(transitions);
            VERIFY_IS_GREATER_THAN(transitions->Size, 0u);
        });
        FlyoutHelper::HideFlyout(animatedMenu);

        FlyoutHelper::OpenFlyout(staticMenu, target, FlyoutOpenMethod::Programmatic_ShowAt);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"With animations disabled the menu opens, and its popup has no child transition.");
            VERIFY_IS_TRUE(staticMenu->IsOpen);
            auto transitions = FindOpenMenuPopup(target)->ChildTransitions;
            VERIFY_IS_TRUE(transitions == nullptr || transitions->Size == 0);
        });
        FlyoutHelper::HideFlyout(staticMenu);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(staticMenu->IsOpen);
            VERIFY_IS_FALSE(animatedMenu->IsOpen);
        });
    }

} } } } } }
