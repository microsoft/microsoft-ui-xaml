// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    // Validates how grouped CollectionViewSource views and the item container generator react to changes of
    // the grouped source, the GroupStyle and the ItemsSource (legacy GroupItem containers and ItemsStackPanel).
    class GroupedItemsSourceIntegrationTests : public WEX::TestClass<GroupedItemsSourceIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(GroupedItemsSourceIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ReplacingGroupRegeneratesGroupItem)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing a group in the grouped source replaces its GroupItem (hidden when the new group is empty and HidesIfEmpty is set), and replacing an item inside a group is reported by the view as a change at the item's flat index.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovingLastGroupItemHidesGroupWhenHidesIfEmpty)
            TEST_METHOD_PROPERTY(L"Description", L"For two ItemsControls sharing one grouped view, removing the last item of a group at runtime collapses its GroupItem only in the control whose GroupStyle.HidesIfEmpty is set; a group that loses one of two items stays visible, and adding an item shows the emptied group again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupStyleAndSourceChangesRefreshGenerator)
            TEST_METHOD_PROPERTY(L"Description", L"Changing GroupStyle.HidesIfEmpty, replacing the GroupStyle and switching ItemsSource regenerate the GroupItems; the replaced GroupStyle and the previous source no longer affect the control.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupedGeneratorApisAcrossBlocksAndRecycling)
            TEST_METHOD_PROPERTY(L"Description", L"For a grouped ItemsControl, ContainerFromIndex/IndexFromContainer use flat item indexes across many groups and around a recycled group, a recycled GroupItem is reused for its group, and an empty grouped source yields no containers.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CollectionViewSourceViewsEnumerateSource)
            TEST_METHOD_PROPERTY(L"Description", L"The views of a grouped and of a vector-view CollectionViewSource expose the source items through GetView, First and IndexOf in source order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupedKeepLastItemInViewScrollsToLastElement)
            TEST_METHOD_PROPERTY(L"Description", L"A grouped ListView whose ItemsStackPanel uses KeepLastItemInView scrolls to the end when its grouped source is set, both when the last group has items and when it is empty.")
        END_TEST_METHOD()
    };

} } } } } }
