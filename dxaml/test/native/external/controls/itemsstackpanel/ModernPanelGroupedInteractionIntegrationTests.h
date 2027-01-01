// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    // ModernCollectionBasePanel (ItemsStackPanel/ItemsWrapGrid) insertion lookups, paging, group header recycling
    // and group-style/panel changes in ListViews.
    class ModernPanelGroupedInteractionIntegrationTests : public WEX::TestClass<ModernPanelGroupedInteractionIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ModernPanelGroupedInteractionIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(GroupedInsertionIndexesRejectPointsInEmptyGroup)
            TEST_METHOD_PROPERTY(L"Description", L"IInsertionPanel.GetInsertionIndexes on a grouped vertical ItemsStackPanel fails (any failure HRESULT) for points inside the header of an empty visible group, including its top edge.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalGroupedInsertionIndexesUseXAxisForEmptyGroup)
            TEST_METHOD_PROPERTY(L"Description", L"For a horizontal grouped ItemsStackPanel the group under a point is found along X: points inside the empty group's header column fail (any failure HRESULT) whatever their Y.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UngroupedInsertionIndexesAtListEdges)
            TEST_METHOD_PROPERTY(L"Description", L"For an ungrouped ItemsStackPanel, insertion indexes are (-1,0) above the first item, (i-1,i) in the leading half and (i,i+1) in the trailing half of item i away from the end; next to and below the last item only the index before the insertion point is checked (second-to-last, then last).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InsertionIndexesAboveFirstRealizedContainer)
            TEST_METHOD_PROPERTY(L"Description", L"In a scrolled list with no cache, a point above the first realized container resolves to an insertion just before that container.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NegativeCacheLengthIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Setting a negative CacheLength on ItemsStackPanel or ItemsWrapGrid fails with E_INVALIDARG, while zero and fractional lengths are accepted.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageKeysWithItemsTallerThanViewportMoveOneItem)
            TEST_METHOD_PROPERTY(L"Description", L"When every item is taller than the viewport, PageDown moves focus to the next item, PageUp back to the previous one, and neither moves past the ends.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageDownFromOffscreenFocusedItemPagesFromThatItem)
            TEST_METHOD_PROPERTY(L"Description", L"PageDown from a focused item that is scrolled out of view pages relative to that item (focus lands one page below it); when the page lands in a tall footer the last item keeps focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageKeysInFullHeightListInsideScrollViewerMoveOneVisiblePage)
            TEST_METHOD_PROPERTY(L"Description", L"A ListView laid out at its full height inside an outer ScrollViewer pages by what the outer ScrollViewer shows: PageDown/PageUp move focus to the last/first item on screen, or one screen further, not to the last/first item of the list (GitHub #11351).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageDownFromOffscreenFocusInFullHeightListInsideScrollViewer)
            TEST_METHOD_PROPERTY(L"Description", L"In a full-height ListView inside an outer ScrollViewer, PageDown from a focused item that the outer ScrollViewer scrolled out of view pages from that item, as it does when the list scrolls itself (GitHub #11351).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageKeysInSelfScrollingListPartlyHiddenByScrollViewerAreUnchanged)
            TEST_METHOD_PROPERTY(L"Description", L"A ListView that scrolls itself keeps paging by its own viewport when an outer ScrollViewer hides part of it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageKeysInFullWidthHorizontalListInsideScrollViewerMoveOneVisiblePage)
            TEST_METHOD_PROPERTY(L"Description", L"A horizontal ListView laid out at its full width inside a horizontal outer ScrollViewer pages by what the outer ScrollViewer shows (GitHub #11351).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageKeysInFixedHeightListInsideScrollViewerAreUnchanged)
            TEST_METHOD_PROPERTY(L"Description", L"A fixed-height ListView that fills an outer ScrollViewer and scrolls itself pages by its own viewport, as before.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupHeaderTemplateChangeAndItemsPanelSwapRefreshGroupedList)
            TEST_METHOD_PROPERTY(L"Description", L"Changing GroupStyle.HeaderTemplate re-templates the realized headers; replacing the items panel of a grouped ListView with an ItemsWrapGrid hosts the groups in the new panel, which then shows groups added later.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ScrollingPastHiddenEmptyGroupsSkipsTheirHeaders)
            TEST_METHOD_PROPERTY(L"Description", L"Scrolling a grouped list whose empty groups are hidden (HidesIfEmpty) through every group and back never shows a header for an empty group and realizes the last item at the end.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalGroupedListKeepsItemsInViewWhenGroupInsertedBefore)
            TEST_METHOD_PROPERTY(L"Description", L"A horizontal grouped ItemsStackPanel with GroupPadding and KeepItemsInView keeps the same items in view when a group is inserted or removed before the viewport.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderHeightChangeWhileScrolledShiftsItemsByTheChange)
            TEST_METHOD_PROPERTY(L"Description", L"When the ListView.Header of a scrolled ItemsStackPanel list (KeepItemsInView) grows by 100px, the item that was first visible moves down by exactly 100px in the viewport and stays realized; when the header shrinks back, it is first visible at its original position again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MutationsAndJumpsAroundTrackedAndEmptyElements)
            TEST_METHOD_PROPERTY(L"Description", L"A scrolled ItemsWrapGrid keeps working after an insert before the viewport; a jump into a long run of empty groups realizes the headers there; removing the only item of the first visible group (HidesIfEmpty) keeps the next group's header realized; PageDown with two partly visible items taller than the viewport moves focus forward; inserting a non-empty group after a leading empty group at offset 0 realizes its header and items; without a cache, removing the only item of the first realized group (HidesIfEmpty) keeps the next header realized; shrinking the cache and jumping between widely padded empty-group headers keeps the list working; appending an empty group while an app CollectionGroups handler that runs before the panel's adds an item to the first group succeeds, and clearing ItemsSource afterwards empties the list.")
        END_TEST_METHOD()
    };

} } } } } }
