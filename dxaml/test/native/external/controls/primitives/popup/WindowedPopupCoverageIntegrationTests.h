// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Popup {

    // Windowed Popup rendering requirements, window bounds policies, child ownership and light-dismiss chain.
    class WindowedPopupCoverageIntegrationTests : public WEX::TestClass<WindowedPopupCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WindowedPopupCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRotatedWindowedPopupFallsBackToRootBounds)
            TEST_METHOD_PROPERTY(L"Description", L"An unconstrained parented popup gets its own window sized to its child plus the drop-shadow insets while the child and its ancestors only scale or translate; a rotation on the child or on an ancestor makes the next open render inside the main window, and an ancestor scale keeps it windowed with a scaled window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyActualBoundsModeSizesWindowAndDebugVisualFromChildActualSize)
            TEST_METHOD_PROPERTY(L"Description", L"With the WindowedPopupActualBoundsMode and EnableWindowedPopupDebugVisual runtime features on, a windowed popup's window is placed at the popup position plus its offsets and sized to the child's ActualWidth/ActualHeight (the child margin is excluded), and a green debug visual sized to those bounds follows offset and size changes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPopupChildOwnershipAndDeferredOpenInIslands)
            TEST_METHOD_PROPERTY(L"Description", L"A parsed popup whose IsOpen follows its Child opens once it enters the live tree; an element that is already the child of another popup is rejected; an implicit style added at runtime reaches the open popup's child; a popup given 3D depth before it has a XamlRoot still opens.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUnloadingTopPopupIsSkippedByLightDismissChain)
            TEST_METHOD_PROPERTY(L"Description", L"While the newest popup plays an implicit hide animation after closing, the light-dismiss element skips it: the popup root peer offers Invoke and flows to the light-dismiss popup underneath, Invoke closes that popup, and the unloading popup can be reopened.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLightDismissElementTargetsNewestLightDismissPopup)
            TEST_METHOD_PROPERTY(L"Description", L"With two light-dismiss popups open, the popup root peer is an invokable light-dismiss element that flows only to the newest popup; Invoke closes just that popup, leaves the older one open, and the element then flows to the older popup.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHitTestScopedToOpenPopupFindsOnlyItsContent)
            TEST_METHOD_PROPERTY(L"Description", L"VisualTreeHelper.FindElementsInHostCoordinates scoped to an open popup returns the popup content under the point and nothing for points outside the child or after the popup closed; for a light-dismiss popup with an overlay the child is still found and points outside it report neither popup content nor the main tree.")
        END_TEST_METHOD()
    };

} } } } } } }
