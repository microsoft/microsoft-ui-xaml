// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    // ListView item data peers (ScrollItem pattern), GroupItem peers and composable ItemIndexRange.
    class ItemsCoverageIntegrationTests : public WEX::TestClass<ItemsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ListViewItemDataPeerScrollIntoViewScrollsList)
            TEST_METHOD_PROPERTY(L"Description", L"IScrollItemProvider.ScrollIntoView on a ListViewItemDataAutomationPeer scrolls the ListView so an unrealized item becomes realized and fully visible, and scrolls back to the top for the first item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ListViewItemDataPeerScrollIntoViewBringsNonScrollingListIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"For a ListView that cannot scroll itself (vertical scroll mode disabled) inside an outer ScrollViewer, ScrollIntoView on an item's data peer scrolls the outer ScrollViewer so the item is visible and leaves the ListView's own offset at 0.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedListViewItemDataPeerScrollsItsItem)
            TEST_METHOD_PROPERTY(L"Description", L"A class derived from ListViewItemDataAutomationPeer reports its item and scrolls that item into view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupItemPeerExposesHeaderControlsAndReusesItemPeers)
            TEST_METHOD_PROPERTY(L"Description", L"A GroupItem peer (class GroupItem, control type Group, its runtime class and activation factory answering QueryInterface for every IID they report) lists the peers of the controls in its header before its item peers, returns the same item peers on a second query, lists only header peers for an empty group, supports a derived peer class and rejects a null owner.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedItemIndexRangeSelectsItsRange)
            TEST_METHOD_PROPERTY(L"Description", L"A class derived from ItemIndexRange reports FirstIndex/Length/LastIndex and selects exactly its items through ListView.SelectRange.")
        END_TEST_METHOD()
    };

} } } } } }
