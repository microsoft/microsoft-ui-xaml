// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    class ItemsControlPeerCoverageIntegrationTests : public WEX::TestClass<ItemsControlPeerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsControlPeerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // In-proc UIA client, like AutomationPeerIntegrationTests.
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(FindItemByPropertyRescanAndUnavailableItems)
            TEST_METHOD_PROPERTY(L"Description", L"ListView ItemContainer FindItemByProperty continues after any given start item (also one that is not the last match), matches realized containers by AutomationId and skips unrealized ones without failing, reaches unrealized items by Name, does not fail an IsSelected search whose selected item is unrealized (any match is that item), and rejects an unsupported property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(AppDefinedItemsControlPeerOverrides)
            TEST_METHOD_PROPERTY(L"Description", L"Getting the children of a base ItemsControlAutomationPeer does not fail, and FindItemByProperty of an app ItemsControl peer treats an item peer that reports ElementNotAvailable as non-matching and continues to the next match for Name, AutomationId and ControlType.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupedListViewCreateItemPeerForUnrealizedItem)
            TEST_METHOD_PROPERTY(L"Description", L"CreateItemAutomationPeer on a grouped ListView returns an item peer for the requested item and owner peer, whether or not the item is realized, rejects a null item, and a realized item reports its in-group PositionInSet and SizeOfSet.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LegacyGroupedListViewScrollAndGroupRemoval)
            TEST_METHOD_PROPERTY(L"Description", L"A ListView grouped with a legacy StackPanel scrolls an item of a later group and a group (by its CollectionViewGroup.Group) into view, reports either no PositionInSet (-1) or the in-group position for a grouped item, never its flat-list position, and on removal of a middle group drops its GroupItem and containers while the other groups keep their order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BottomUpItemPeerResolvesItemsControlEventsSource)
            TEST_METHOD_PROPERTY(L"Description", L"A UIA client that reaches a focused list item bottom-up finds it under the owning list, also for a legacy grouped ListView, the item container's peer then has the list's item peer for that item as its EventsSource (already when the focused element is resolved, before any parent lookup), and a list peer created during that lookup becomes the EventsSource of the template ScrollViewer peer that was created before it.")
        END_TEST_METHOD()
    };

} } } } } }
