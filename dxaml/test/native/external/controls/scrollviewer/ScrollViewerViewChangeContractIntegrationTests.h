// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerViewChangeContractIntegrationTests : public WEX::TestClass<ScrollViewerViewChangeContractIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerViewChangeContractIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateChangeViewArgumentValidationAndZoomClamping)
            TEST_METHOD_PROPERTY(L"Description", L"ChangeView with no target is a no-op returning false, NaN/infinite targets throw E_INVALIDARG without changing the view, and ChangeView/ZoomToFactor clamp zoom requests to [MinZoomFactor, MaxZoomFactor].")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateZoomFactorBoundsCoercion)
            TEST_METHOD_PROPERTY(L"Description", L"MinZoomFactor/MaxZoomFactor changes coerce MaxZoomFactor and ZoomFactor into range and restore the last requested values when the range allows; non-finite or below-0.1 bounds are rejected and leave the bounds unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateEmptyTemplateScrollApisAreNoOps)
            TEST_METHOD_PROPERTY(L"Description", L"A ScrollViewer whose template has no ScrollContentPresenter measures to zero (empty template), ignores scroll APIs and leaves mouse-wheel input unhandled for its ancestors.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateSubToleranceAnimatedChangeViewJumps)
            TEST_METHOD_PROPERTY(L"Description", L"An animated ChangeView to a view within the rounding tolerance of the current one jumps without a DirectManipulation animation; a near-identical animated request during a running animation still lands on the target. Forces EnableGlobalAnimations so the result does not depend on the Windows animation setting.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateContentAlignmentWhenZoomedOut)
            TEST_METHOD_PROPERTY(L"Description", L"Content smaller than the viewport after zooming out keeps its alignment (far edge or centered) inside the viewport.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateLogicalScrollingZoomKeepsLogicalOffsets)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming a ScrollViewer over a logically scrolling VirtualizingStackPanel keeps the logical (item-based) offsets and extent with the first visible item at the leading edge; zoomed-out logical content follows the ScrollViewer content alignments.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateScrollViewerRemovedInIntermediateViewChanged)
            TEST_METHOD_PROPERTY(L"Description", L"An app can remove a ScrollViewer from its panel in an intermediate ViewChanged event, which comes in the middle of a layout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateScrollViewerRemovedInViewChangedOfJump)
            TEST_METHOD_PROPERTY(L"Description", L"An app can remove a ScrollViewer from its panel in the ViewChanged event of a ChangeView without animation.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateListViewRemovedInViewChanged)
            TEST_METHOD_PROPERTY(L"Description", L"An app can remove a ListView from its panel in an intermediate ViewChanged event of the ListView's ScrollViewer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateBorderAroundScrollViewerRemovedInViewChanged)
            TEST_METHOD_PROPERTY(L"Description", L"An app can remove a Border around a ScrollViewer in an intermediate ViewChanged event. The Border lives until the layout is over and not longer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateBorderAroundListViewRemovedInViewChanged)
            TEST_METHOD_PROPERTY(L"Description", L"An app can remove a Border around a ListView in an intermediate ViewChanged event. The Border lives until the layout is over and not longer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateScrollViewerMovedToOtherPanelInViewChanged)
            TEST_METHOD_PROPERTY(L"Description", L"A ScrollViewer that an app moves to another panel in an intermediate ViewChanged event is laid out there, keeps its offset and scrolls.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateScrollViewerPutBackInViewChangedFailsWithError)
            TEST_METHOD_PROPERTY(L"Description", L"Removing a ScrollViewer and inserting it into the same panel in one intermediate ViewChanged event gives an error that the app can catch. Inserting it later works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateOtherElementRemovedInViewChanged)
            TEST_METHOD_PROPERTY(L"Description", L"An app can remove another element of the panel in an intermediate ViewChanged event, and the ScrollViewer scrolls on to its target.")
        END_TEST_METHOD()
    };

} } } } } }
