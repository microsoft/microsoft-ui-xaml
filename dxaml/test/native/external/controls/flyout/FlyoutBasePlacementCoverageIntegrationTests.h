// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Flyout {

    // FlyoutBase placement fallbacks, app-bar hosted targets, dismissal triggers and ShowAt contracts.
    class FlyoutBasePlacementCoverageIntegrationTests : public WEX::TestClass<FlyoutBasePlacementCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(FlyoutBasePlacementCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPresenterResizedToFitWhenNoPlacementFits)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout that fits on no side switches to the side with more room, shrinks to the available space or the window, and a Full flyout is centered at its max size.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAppBarHostedTargetsForcePlacementAwayFromAppBars)
            TEST_METHOD_PROPERTY(L"Description", L"Flyouts opened from targets in open top/bottom app bars open away from the bar, and a Full flyout is centered in the space between the bars.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPenOpenedMenuFlyoutFollowsSystemHandedness)
            TEST_METHOD_PROPERTY(L"Description", L"With the session handedness set to right and then left (restored afterwards), a MenuFlyout opened at a point after pen input opens away from the writing hand in LTR and RTL, mouse input ignores handedness, and at the monitor edge the pen menu flips back on screen; just inside the right monitor edge in RTL, a left-handed pen menu opens entirely to the left of the point (checked when the window position makes the product's monitor-width comparison apply).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointPlacementWithExclusionRectIsNudgedIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout shown at a point with an exclusion rect near the window edges (LTR and RTL) ends up fully inside the window, and a tall windowed flyout at the top of the monitor is limited to a height between the window and its content height.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutBasePrivatePickerPlacementAndFlags)
            TEST_METHOD_PROPERTY(L"Description", L"IFlyoutBasePrivate: picker theme and light-dismiss flags round-trip and take effect, and PlaceFlyoutForDateTimePicker keeps the presenter inside the window in LTR and RTL.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutDismissedByPointerMoveAwayAndFocusLoss)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout switched to TransientWithDismissOnPointerMoveAway stays open when the pointer is about 50 px to the left of or above it and closes when it moves about 100 px away, and closes when focus moves into a non-light-dismiss popup.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShowAtArgumentAndDetachedTargetContracts)
            TEST_METHOD_PROPERTY(L"Description", L"ShowAt without target or position and ShowAttachedFlyout without an attached flyout fail with E_INVALIDARG; ShowAt on a target outside the live tree is silently dropped (adding the target does not open it) and a later ShowAt opens below it; once the flyout has a XamlRoot, re-assigning the same XamlRoot is accepted but clearing it fails and keeps the root.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySimulatedInputPaneRepositionsOpenFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"An open flyout shrinks to the space left by a (simulated) input pane and returns to its natural size when the input pane hides.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAutoPlacementFlyoutOpensAtDefaultPlacement)
            TEST_METHOD_PROPERTY(L"Description", L"A Flyout with Placement=Auto opens above its target (the default placement) through ShowAt, ShowAt with options (including at a point), ShowAttachedFlyout, a click, Space and Enter, and FlyoutShowOptions.Placement still overrides it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAutoPlacementMenuFlyoutOpensAtDefaultPlacement)
            TEST_METHOD_PROPERTY(L"Description", L"A MenuFlyout with Placement=Auto opens above its target (the default placement) through ShowAt and a button click, and also opens at a point.")
        END_TEST_METHOD()
    };

} } } } } }