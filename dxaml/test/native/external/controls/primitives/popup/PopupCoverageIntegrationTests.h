// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Popup {

    // Popup placement relative to a PlacementTarget, back-button dismissal, ShouldConstrainToRootBounds rules,
    // tab navigation into light-dismiss popups and DisconnectChildrenRecursive.
    class PopupCoverageIntegrationTests : public WEX::TestClass<PopupCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PopupCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDesiredPlacementPositionsChildForEveryModeLtrAndRtl)
            TEST_METHOD_PROPERTY(L"Description", L"For each of the 12 DesiredPlacement modes, a popup opened with a PlacementTarget reports that mode as ActualPlacement and places its child on the requested side with the requested edge alignment; with RightToLeft flow direction the placement is mirrored around the target.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDesiredPlacementFlipsWhenOutOfBounds)
            TEST_METHOD_PROPERTY(L"Description", L"When the desired side or edge alignment does not fit in the window, the popup flips to the opposite side or alignment and reports it as ActualPlacement; a child that exactly fits does not flip.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPlacedPopupLayoutCycleFailsAndRecovers)
            TEST_METHOD_PROPERTY(L"Description", L"A SizeChanged handler that keeps resizing the child of a popup placed relative to a target inside another popup makes UpdateLayout fail with a layout cycle error; once the handler is removed the child is placed below its target again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPlacedPopupLayoutUpdatedCycleFailsAndRecovers)
            TEST_METHOD_PROPERTY(L"Description", L"A LayoutUpdated handler that keeps resizing the child of a popup placed relative to a target inside another popup, so the popup re-places its child during every pass, makes UpdateLayout fail with a layout cycle error; once the handler is removed the child is placed below its target again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIslandFocusLossClosesLightDismissPopups)
            TEST_METHOD_PROPERTY(L"Description", L"When keyboard focus moves from the XAML content to another window, an open light-dismiss popup with a child closes, while a light-dismiss popup without a child and a popup without light dismiss stay open.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBackButtonPressDismissesOnlyLightDismissPopups)
            TEST_METHOD_PROPERTY(L"Description", L"A back-button press closes and handles an open light-dismiss popup and leaves a popup without light dismiss open and unhandled; the decision follows the current IsLightDismissEnabled value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyComboBoxPopupUsesWindowSizeDismissalOnly)
            TEST_METHOD_PROPERTY(L"Description", L"ComboBox turns off light dismiss on its template popup and only lets that popup dismiss on window size changes: a back-button press does not close the open drop-down, a window size change does.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShouldConstrainToRootBoundsIsFixedOnceOpened)
            TEST_METHOD_PROPERTY(L"Description", L"An open windowed popup is not constrained to root bounds and cannot be constrained again; a popup that was opened once cannot be unconstrained; a popup that was never opened can.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDisconnectChildrenRecursiveClearsPopupChild)
            TEST_METHOD_PROPERTY(L"Description", L"VisualTreeHelper.DisconnectChildrenRecursive clears the Child of a popup, both when called on the popup and on a panel that contains it, and the popup can take a new child and open afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShiftTabIntoLightDismissPopupFocusesLastElement)
            TEST_METHOD_PROPERTY(L"Description", L"With an open light-dismiss popup and nothing focused, Shift+Tab focuses the last focusable element inside the popup, and a second Shift+Tab moves backwards inside the popup.")
        END_TEST_METHOD()
    };

} } } } } } }
