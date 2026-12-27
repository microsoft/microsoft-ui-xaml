// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    // ItemsStackPanel layout estimation (jumps and ScrollIntoView in grouped lists), keyboard navigation between group
    // headers and items, and horizontal insertion indexes.
    class ItemsStackPanelEstimationNavigationIntegrationTests : public WEX::TestClass<ItemsStackPanelEstimationNavigationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsStackPanelEstimationNavigationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyGroupedJumpsWithInlineHeadersPlaceContainersAtLogicalPositions)
            TEST_METHOD_PROPERTY(L"Description", L"Jumping far forward and back in a grouped, vertically scrolling ItemsStackPanel with inline headers realizes the containers and headers of the new viewport at their logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGroupedJumpsWithParallelHeadersPlaceContainersAtLogicalPositions)
            TEST_METHOD_PROPERTY(L"Description", L"Jumping far forward and scrolling back in a grouped, vertically scrolling ItemsStackPanel whose headers sit beside their items realizes the containers and headers of the new viewport at their logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGroupedJumpsInHorizontalPanelPlaceContainersAtLogicalPositions)
            TEST_METHOD_PROPERTY(L"Description", L"Jumping far forward and scrolling back in a grouped, horizontally scrolling ItemsStackPanel (headers above their items) realizes the containers and headers of the new viewport at their logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScrollIntoViewOfFarItemsInEqualGroups)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView of items that are far from the realized range in a grouped ItemsStackPanel with equal groups brings them fully into view, with the viewport laid out at the logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScrollIntoViewOfFarItemsInEqualGroupsWithParallelHeaders)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView of items that are far from the realized range in a grouped ItemsStackPanel with equal groups and headers beside their items brings them fully into view, with the viewport laid out at the logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScrollIntoViewOfFarItemsInGroupsWithZeroHeightHeaders)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView of far items in a grouped ItemsStackPanel whose group headers take no space realizes them and brings them fully into view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGroupedJumpsWithParallelHeadersTallerThanTheirItems)
            TEST_METHOD_PROPERTY(L"Description", L"In a grouped ItemsStackPanel whose headers sit beside their items and are taller than them, every group is as high as its header: the estimated extent matches that after load and after jumps, and the jumps lay out the viewport at the logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyStickyHeaderStaysPinnedAfterJumps)
            TEST_METHOD_PROPERTY(L"Description", L"With sticky group headers the header of the group at the top of the viewport stays at the top, until the next group pushes it up, also right after jumps over many groups.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyZoomOutAtGroupHeaderResolvesTheFirstItemOfTheGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming out with Ctrl+wheel over the header of a group in a grouped ItemsStackPanel reports the first item of that group as the source item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEmptiedGroupIsHiddenAndLaterGroupsMoveUp)
            TEST_METHOD_PROPERTY(L"Description", L"When the last item of a group is removed and empty groups are hidden, the group takes no space and the following groups are laid out right after the previous one, also after a jump.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCollapsedGroupHeaderLeavesTheEstimatedExtentOfOtherGroupsUnchanged)
            TEST_METHOD_PROPERTY(L"Description", L"Collapsing the realized header of the first group of a long grouped ItemsStackPanel moves that group's items and the next group up by the header's height, and the scrollable extent loses exactly that height: the estimated extent of the unrealized groups is unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardNavigationAtTheEndOfTheLastGroups)
            TEST_METHOD_PROPERTY(L"Description", L"Down on the last item moves focus to the header of a trailing empty group (and Up returns); without a trailing group focus stays on the last item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHorizontalInsertionIndexesAtListEdges)
            TEST_METHOD_PROPERTY(L"Description", L"For an ungrouped horizontal ItemsStackPanel, insertion indexes are (-1,0) before the first item, (i-1,i) in the leading half and (i,i+1) in the trailing half of item i; at the end only the index before the insertion point is checked.")
        END_TEST_METHOD()
    };

} } } } } }
