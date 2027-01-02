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
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // One method uses the in-proc UIA client.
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

        BEGIN_TEST_METHOD(VerifySubMenuOwnerRoleOfOverflowAppBarButton)
            TEST_METHOD_PROPERTY(L"Description", L"Through its sub-menu owner interface, an overflow AppBarButton prepares nothing without a flyout, rejects a parent owner, keeps its open sub menu open when the sub-menu direction changes, and closes it on CloseSubMenu.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLabeledElementReportsLabelOnlyAtEffectivePosition)
            TEST_METHOD_PROPERTY(L"Description", L"An AppBarButton reports its label only at its effective label position: the CommandBar default position unless LabelPosition is Collapsed, and never for an empty label.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrimaryAppBarButtonPeerExpandOpensFlyoutLikeTap)
            TEST_METHOD_PROPERTY(L"Description", L"For a primary AppBarButton with a MenuFlyout, Expand opens the flyout like a tap: in the same place, and a tap on another button closes it. UI Automation clients are told that the button is Expanded, and Expand leaves a flyout alone that is open already.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrimaryAppBarButtonPeerExpandOpensFlyoutAfterMouseOver)
            TEST_METHOD_PROPERTY(L"Description", L"A primary AppBarButton has a Flyout that lets pointer input through to the button. When the mouse was over the button while the Flyout was open, Expand after Collapse opens the Flyout again, without the mouse leaving the button. UI Automation clients are told once that the button is Expanded.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrimaryAppBarButtonPeerExpandTellsNothingAboutCanceledOpening)
            TEST_METHOD_PROPERTY(L"Description", L"When the app hides the Flyout of a primary AppBarButton in its Opening event after Expand, UI Automation clients are not told that the button is Expanded, also not when the app opens the Flyout later. They are told it once when a later Expand opens the Flyout, also after the button has moved to the overflow.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrimaryAppBarButtonPeerExpandTellsWhenDelayedFlyoutOpens)
            TEST_METHOD_PROPERTY(L"Description", L"When another flyout has to close before the Flyout of a primary AppBarButton can open after Expand, UI Automation clients are told once that the button is Expanded, when the Flyout has opened.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrimaryAppBarButtonPeerExpandTellsNothingAboutLaterOpening)
            TEST_METHOD_PROPERTY(L"Description", L"When the opening that Expand asked for has to wait for another flyout, and the app then replaces the button's Flyout or cancels the opening, UI Automation clients are not told that the button is Expanded when the app opens a Flyout later.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrimaryAppBarButtonPeerExpandTellsWhenOpenedHandlerExpandsReplacement)
            TEST_METHOD_PROPERTY(L"Description", L"When an Opened handler of the app replaces the Flyout of a primary AppBarButton and calls Expand, UI Automation clients are told once that the button is Expanded, when the new Flyout has opened.")
        END_TEST_METHOD()
    };

} } } } } }
