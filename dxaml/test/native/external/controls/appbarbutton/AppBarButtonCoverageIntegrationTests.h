// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {

    // AppBarButton automation peer (accelerator key, focusability, expand/collapse), its sub-menu owner role in the
    // CommandBar overflow, and the labeled-element contract.
    class AppBarButtonCoverageIntegrationTests : public WEX::TestClass<AppBarButtonCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(AppBarButtonCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // Some methods use the in-proc UIA client.
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyStandaloneAppBarButtonPeerAcceleratorKeyFocusAndState)
            TEST_METHOD_PROPERTY(L"Description", L"Outside a CommandBar, the AppBarButton peer reports KeyboardAcceleratorTextOverride (trimmed) as accelerator key unless AutomationProperties.AcceleratorKey is set, is keyboard focusable only while enabled, and reports Expanded only while the button's flyout is open.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowAppBarButtonPeerExpandCollapse)
            TEST_METHOD_PROPERTY(L"Description", L"For an overflow AppBarButton with a MenuFlyout, Expand opens the sub menu and reports Expanded, Collapse closes it and reports Collapsed, and UI Automation clients are notified of the ExpandCollapseState change.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreToldWhenFlyoutOpensAndCloses)
            TEST_METHOD_PROPERTY(L"Description", L"When the flyout of a primary command opens or closes, UI Automation clients are told the new ExpandCollapseState of the button: after Enter and Escape, after the app showed the flyout and the user picked an item, and after a tap and a tap outside.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreToldOnceThatFlyoutOpened)
            TEST_METHOD_PROPERTY(L"Description", L"A click on an AppBarButton with a Flyout tells UI Automation clients at once that the button is Expanded, the Flyout's Opened event doesn't tell it again, and they are told that the button is Collapsed when the app hides the Flyout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreToldOnceWhenOverflowSubMenuOpensAndCloses)
            TEST_METHOD_PROPERTY(L"Description", L"For an overflow AppBarButton with a MenuFlyout, UI Automation clients are told each new ExpandCollapseState once: Expand and Collapse tell it, the MenuFlyout's events don't tell it again, Left tells Collapsed, and Collapse on a closed button tells nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreToldWhenOpenFlyoutIsReplaced)
            TEST_METHOD_PROPERTY(L"Description", L"When the app replaces the open flyout of an AppBarButton, UI Automation clients are told that the button is Collapsed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreNotToldAboutCanceledOpening)
            TEST_METHOD_PROPERTY(L"Description", L"When the app hides the Flyout of an AppBarButton in its Opening event, UI Automation clients are not told that the button is Expanded. They are told it when the next click opens the Flyout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreNotToldAboutCanceledClosing)
            TEST_METHOD_PROPERTY(L"Description", L"When Collapse wants to close the sub menu of an overflow AppBarButton and the app cancels that in its Closing event, UI Automation clients are not told that the button is Collapsed. They are told it when the sub menu closes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClientsAreNotToldAboutFlyoutReplacedDuringPeerCreation)
            TEST_METHOD_PROPERTY(L"Description", L"When an app replaces the open flyout of an AppBarButton while the button's automation peer is created, UI Automation clients are not told that the button is Expanded. They are told it when the new flyout opens.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySubMenuOwnerRoleOfOverflowAppBarButton)
            TEST_METHOD_PROPERTY(L"Description", L"Through its sub-menu owner interface, an overflow AppBarButton prepares nothing without a flyout, rejects a parent owner, keeps its open sub menu open when the sub-menu direction changes, and closes it on CloseSubMenu.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLabeledElementReportsLabelOnlyAtEffectivePosition)
            TEST_METHOD_PROPERTY(L"Description", L"An AppBarButton reports its label only at its effective label position: the CommandBar default position unless LabelPosition is Collapsed, and never for an empty label.")
        END_TEST_METHOD()
    };

} } } } } }
