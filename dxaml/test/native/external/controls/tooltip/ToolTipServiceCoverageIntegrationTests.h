// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ToolTip {

    // ToolTipService placement fallbacks within the monitor work area, owner registration and dismissal.
    class ToolTipServiceCoverageIntegrationTests : public WEX::TestClass<ToolTipServiceCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ToolTipServiceCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyKeyboardToolTipFallbackPlacementStaysInWorkArea)
            TEST_METHOD_PROPERTY(L"Description", L"A keyboard-opened ToolTip whose PlacementRect leaves no room on the preferred side falls back to the opposite, axial and remaining sides and finally to the preferred edge of the monitor work area, for Top, Bottom, Left and Right (shifted into the work area when centring on a PlacementRect near its edge would leave part of it outside); changing Placement alone does not move it but a root resize re-places it, and a ToolTip larger than the work area keeps its size but is placed as if shrunk to the work area.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardToolTipAxialFallbackFollowsMenuDropAlignment)
            TEST_METHOD_PROPERTY(L"Description", L"When neither Top nor Bottom fits, a keyboard-opened ToolTip goes to the left of a vertical PlacementRect strip for left-aligned menus and to its right for right-aligned menus (SPI_SETMENUDROPALIGNMENT), and uses the other side when that one does not fit.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyToolTipRegistrationFollowsOwnerReentryAndReplacement)
            TEST_METHOD_PROPERTY(L"Description", L"A Hyperlink shows only its current ToolTipService.ToolTip after the value is replaced, still shows it after re-entering the tree and shows none after it is cleared; a KeyboardAccelerator ToolTip shows the new key after its owner re-enters the tree.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFrameworkElementToolTipValueIsWrappedOrReusesParentToolTip)
            TEST_METHOD_PROPERTY(L"Description", L"A parentless FrameworkElement set as ToolTipService.ToolTip is shown inside a new ToolTip, and the TextBlock content of an open ToolTip set as another owner's ToolTipService.ToolTip makes ToolTipService show that same ToolTip for the owner.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlDismissesOnlyAutomaticToolTipNotProgrammaticOne)
            TEST_METHOD_PROPERTY(L"Description", L"Pressing and releasing Ctrl closes only the ToolTip opened by ToolTipService; a ToolTip opened by setting IsOpen stays open, with or without an automatic ToolTip.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkToolTipSetBeforeAttachingCanBeCleared)
            TEST_METHOD_PROPERTY(L"Description", L"Clearing a ToolTip that was set on a Hyperlink before it had a containing element does not crash; a ToolTip set afterwards shows on keyboard focus, and nothing shows once it is cleared.")
        END_TEST_METHOD()

#ifdef MUX_PRERELEASE
        BEGIN_TEST_METHOD(VerifyWpfParityAttachedPropertyDefaultsValidationAndClearValue)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies InitialShowDelay, ShowDuration, BetweenShowDelay, IsEnabled, and ShowOnDisabled defaults, DP metadata, E_INVALIDARG rejection of negative values for both typed and boxed SetValue, and ClearValue restoration.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIsEnabledSuppressesAndClosesAutomaticToolTip)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies ToolTipService.IsEnabled=False prevents mouse and keyboard tooltips, cancels pending tooltips, and immediately closes an open automatic tooltip when toggled to False.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInitialShowDelayAndShowDurationControlTiming)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies InitialShowDelay controls automatic tooltip open delay, ShowDuration auto-closes open tooltips via the close timer, and unset ShowDuration preserves safe-zone behavior.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBetweenShowDelayControlsReshowWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies BetweenShowDelay enables immediate reshow within the configured window (including when the next owner leaves InitialShowDelay unset) and disables reshow when set to 0.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShowOnDisabledShowsToolTipOnDisabledControlWithoutEnablingClicks)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies ToolTipService.ShowOnDisabled=True shows tooltips when hovering a disabled Button without enabling clicks, respects IsEnabled=False, and closes when moving away or toggling ShowOnDisabled off.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShowOnDisabledReopensAfterShowDurationAndRespectsOcclusion)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies a disabled Button's tooltip reopens after ShowDuration closes it once the pointer leaves and returns, does not show when occluded by a covering hit-testable Border, and remains healthy across repeated ShowOnDisabled and IsEnabled toggles.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShowDurationExpiryInSafeZoneAllowsReopenOnNextHover)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that when ShowDuration expires with the pointer resting on the tooltip (in the safe zone, off the owner), hovering the owner again reopens the tooltip, whereas expiring with the pointer still on the owner does not immediately reopen it.")
        END_TEST_METHOD()
#endif // MUX_PRERELEASE
    };

} } } } } }