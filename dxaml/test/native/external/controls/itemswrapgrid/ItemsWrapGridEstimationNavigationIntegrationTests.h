// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsWrapGrid {

    class ItemsWrapGridEstimationNavigationIntegrationTests : public WEX::TestClass<ItemsWrapGridEstimationNavigationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsWrapGridEstimationNavigationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyGroupedJumpsWithInlineHeadersPlaceContainersAtLogicalPositions)
            TEST_METHOD_PROPERTY(L"Description", L"Jumping far forward and back in a grouped ListView on an ItemsWrapGrid with inline headers (vertical scrolling) realizes the containers and headers of the new viewport at their logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGroupedJumpsWithParallelHeadersPlaceContainersAtLogicalPositions)
            TEST_METHOD_PROPERTY(L"Description", L"Jumping far forward and scrolling back in small steps in a grouped ListView on an ItemsWrapGrid with parallel headers (horizontal scrolling) realizes the containers and headers of the new viewport at their logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScrollIntoViewOfFarItemsInEqualGroups)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView of items that are far from the realized range in a grouped ItemsWrapGrid with equal groups brings them fully into view, with the viewport laid out at the logical positions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScrollIntoViewOfFarItemsInGroupsWithZeroHeightHeaders)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView of far items in a grouped ItemsWrapGrid whose group headers take no space realizes them and brings them fully into view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyZoomOutAtGroupHeaderResolvesTheItemBelowThePoint)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming out with Ctrl+wheel over the header of a group in a grouped ItemsWrapGrid reports the item of that group in the column under the point as the source item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyZoomOutAtEmptyCellResolvesTheItemAboveThePoint)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming out with Ctrl+wheel over an empty cell in the last row of a group in a grouped ItemsWrapGrid reports the nearest item, the one above the cell, as the source item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyZoomOutInSecondGroupResolvesTheItemUnderThePoint)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming out with Ctrl+wheel over an item of the second group of a grouped ItemsWrapGrid that is scrolled to that group reports that item (a source index, not an index inside its group) as the source item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardNavigationBetweenGroupHeadersAndItems)
            TEST_METHOD_PROPERTY(L"Description", L"Arrow keys move focus between the items and the group headers of a grouped ItemsWrapGrid, returning to the item that was focused before a header received focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGroupedPortalTransitionMovesAgainstTheWidthOfARow)
            TEST_METHOD_PROPERTY(L"Description", L"Drives the AddDeleteThemeTransition (ITransitionPrivate::CreateStoryboard) for the real container that moves to the end of the previous row after a delete in a grouped ItemsWrapGrid: from its real bounds to its new cell, the item is animated out of its old row and into the new one against the full width of a row, which the layout strategy supplies as the portal bounds.")
        END_TEST_METHOD()
        BEGIN_TEST_METHOD(VerifyKeyboardNavigationReachesHeaderOfTrailingEmptyGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Pressing Down on the last line of the last non-empty group moves focus to the header of a trailing empty group, and Up returns to the item.")
        END_TEST_METHOD()
    };

} } } } } }
