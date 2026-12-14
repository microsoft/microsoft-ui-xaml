// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <collection.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    // Validates navigation of grouped ListViews: arrow keys in lists whose items panel is a legacy StackPanel
    // (GroupItem containers with StackPanel group panels, which do not implement panel-driven key navigation,
    // so ListViewBase falls back to its own group-aware navigation), and Tab into an ItemsStackPanel list
    // whose first group is empty.
    class GroupedListViewNavigationIntegrationTests : public WEX::TestClass<GroupedListViewNavigationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(GroupedListViewNavigationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(RightLeftBetweenHorizontalGroupsKeepRow)
            TEST_METHOD_PROPERTY(L"Description", L"With a horizontal outer StackPanel and vertical group panels, Right/Left move to the item in the same row of the adjacent group (clamped to a shorter group), Down/Up at a group edge move to the next/previous item across the boundary, and keys at the outermost edges keep focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RightToLeftFlowInvertsHorizontalGroupNavigation)
            TEST_METHOD_PROPERTY(L"Description", L"With FlowDirection=RightToLeft, Left moves to the next group and Right to the previous group, keeping the row.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DownUpMoveWithinAndAcrossVerticalGroups)
            TEST_METHOD_PROPERTY(L"Description", L"With vertical outer and group StackPanels, Down/Up move inside a group and, at a group edge, to the nearest item of the adjacent group; Up at the first item keeps focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DownSkipsEmptyAndDisabledGroupsAndUnfocusableItems)
            TEST_METHOD_PROPERTY(L"Description", L"Navigation between groups skips an empty group and a disabled GroupItem, and moves past a disabled closest item to the next focusable item of the target group (and back on Up).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TabVisitsLeadingEmptyGroupHeaderBeforeItems)
            TEST_METHOD_PROPERTY(L"Description", L"Tabbing from the ListView Header into a grouped ListView (ItemsStackPanel) whose first group is empty focuses that group's header before any item; Shift+Tab then returns to the ListView Header and a further Shift+Tab leaves the ListView for the preceding Button.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HomeAndEndMoveToFirstAndLastItemAcrossGroups)
            TEST_METHOD_PROPERTY(L"Description", L"In a legacy grouped ListView, Home and End move focus to the first and last item of the whole list regardless of the focused item's group.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LocalTabNavigationVisitsEmptyGroupHeaders)
            TEST_METHOD_PROPERTY(L"Description", L"With TabNavigation=Local on an ItemsStackPanel ListView with leading and trailing empty groups, Tab visits the leading empty group header first, then every group header and item in order (including the trailing empty group header), then leaves the list; Shift+Tab re-enters on the last item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LeftRightMoveWithinHorizontalGroupPanel)
            TEST_METHOD_PROPERTY(L"Description", L"In a legacy grouped ListView whose group panels are horizontal StackPanels, Right/Left move to the next/previous item of the group; with FlowDirection=RightToLeft, Left moves to the next item and Right to the previous one; Up from the first item of a group after an empty group keeps focus on that item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FocusedGroupHeaderKeysAndListFocus)
            TEST_METHOD_PROPERTY(L"Description", L"In an ItemsStackPanel ListView, Down from an empty group's header moves focus off it, Focus() on the (non-tab-stop) ListView keeps focus on the focused group header, Home/End from a header with only disabled items (also a single disabled item) keep focus on a header, Tab back into the list after its last focused item was disabled focuses a header or item, and focusing a tab-stop ListView after the groups before a focused header were removed succeeds and leaves focus on the ListView or one of its items.")
        END_TEST_METHOD()

    private:
        static xaml_controls::ListView^ LoadGroupedList(Platform::String^ xamlString, Platform::Collections::Vector<Platform::Object^>^ groups);
    };

} } } } } }
