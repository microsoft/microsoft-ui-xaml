// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace VirtualizingStackPanelCoverage {

    // VirtualizingStackPanel as the items panel of an ItemsControl (40px items) whose template is a ScrollViewer around the
    // ItemsPresenter. The ItemsPresenter is the ScrollViewer's IScrollInfo, so the panel's own IScrollInfo commands are called
    // directly and the panel's logical (item-based) offsets are checked right after layout.
    class VirtualizingStackPanelCoverageIntegrationTests : public WEX::TestClass<VirtualizingStackPanelCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VirtualizingStackPanelCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyLineAndPageCommandsScrollVerticalPanel)
            TEST_METHOD_PROPERTY(L"Description", L"A vertical panel with 50 items: LineDown/LineUp move 0.4 item (16px), PageDown/PageUp move one viewport, horizontal commands are no-ops, commands issued before layout from far offsets give the same results, offsets clamp at both ends and growing the viewport at the end realizes earlier items with a fractional offset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLineAndPageCommandsScrollHorizontalPanel)
            TEST_METHOD_PROPERTY(L"Description", L"A horizontal panel with 50 items: LineRight/LineLeft move 0.4 item, repeated identical requests before layout give the same offset, vertical commands are no-ops, PageRight/PageLeft move one viewport, growing the viewport at the end realizes earlier items and changing Orientation resets scrolling.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMouseWheelCommandsScrollAlongPhysicalOrientation)
            TEST_METHOD_PROPERTY(L"Description", L"One wheel notch scrolls 15% of the panel size (60px of 400px, 1.5 items) along the stacking direction for both vertical and horizontal wheel commands, the opposite notch returns, and wheel commands across the stacking direction leave the offsets unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlMouseWheelDoesNotScrollPanel)
            TEST_METHOD_PROPERTY(L"Description", L"While Ctrl is held, the panel's MouseWheelDown/MouseWheelUp do not scroll the panel; without Ctrl the same calls scroll.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlMouseWheelIsPassedToScrollOwner)
            TEST_METHOD_PROPERTY(L"Description", L"During a real Ctrl+wheel, the panel's MouseWheelUp/MouseWheelDown hand the wheel to the zoom-enabled scroll owner and not with the opposite zoom direction: wheel up zooms in from the minimum zoom, wheel down zooms out from the maximum zoom, and a handled wheel that is not handed over does not zoom.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMakeVisibleAndRegularSnapPointQueries)
            TEST_METHOD_PROPERTY(L"Description", L"MakeVisible returns an empty rectangle without scrolling and rejects a null visual; GetRegularSnapPoints fails while AreScrollSnapPointsRegular is false and otherwise reports the item size as interval with Near/Center/Far offsets from the panel margins, and 0/0 across the stacking direction.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInsertionIndexesInBothOrientations)
            TEST_METHOD_PROPERTY(L"Description", L"IInsertionPanel.GetInsertionIndexes on 5 stacked 40px items: points in the leading half of item k give (k-1, k), points in the trailing half give (k, k+1) (exact item boundaries are not probed), the first item reports no previous neighbour and points past the end follow the last item, in both orientations; calls off the UI thread fail with RPC_E_WRONG_THREAD.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyReplacingItemsUpdatesRecyclingPanel)
            TEST_METHOD_PROPERTY(L"Description", L"In Recycling mode, replacing the first, a middle and the last visible item shows the new item at the same position while neighbouring containers stay the same objects; replacing an unrealized item changes no realized container and shows up after scrolling to it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyStandardModeVirtualizationReleasesContainers)
            TEST_METHOD_PROPERTY(L"Description", L"In Standard mode a resize keeps the realized containers, scrolling far away discards the containers of items that left the view (no recycled containers stay in Children), scrolling back realizes them again, and switching to Recycling keeps every container consistent with its item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRemovingAndInsertingAroundRecycledContainers)
            TEST_METHOD_PROPERTY(L"Description", L"In Recycling mode, removing items before and inside the view, shrinking the viewport so recycled containers stay in Children, removing a visible item and inserting items at the first visible positions keep every realized container showing the item at its index.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOffsetRequestedDuringMeasureIsIgnored)
            TEST_METHOD_PROPERTY(L"Description", L"SetVerticalOffset/SetHorizontalOffset called by an item while the panel measures it are ignored (the offset stays 0) on vertical and horizontal panels, while the same request outside layout scrolls the panel.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBatchedInsertsAndClearKeepContainersConsistent)
            TEST_METHOD_PROPERTY(L"Description", L"In Recycling mode with a 3-item viewport, three inserts in one tick (before the realized range and twice at the first visible position) leave every realized container showing the item at its index with the item at the scroll offset on top; clearing the items releases every container and appended items are shown from the top.")
        END_TEST_METHOD()
    };

} } } } } }
