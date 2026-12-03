// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsPresenterCoverage {

    // ItemsPresenter header/footer containers, on-demand panel creation, header-aware logical scrolling,
    // snap points with a header, list persistence parts, an items host outside the control template and the panel/owner checks.
    class ItemsPresenterCoverageIntegrationTests : public WEX::TestClass<ItemsPresenterCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsPresenterCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ListBoxItemsStackPanelForwardsHeaderAndFooterTransitions)
            TEST_METHOD_PROPERTY(L"Description", L"A ListBox accepts an ItemsStackPanel; the ItemsPresenter lays out its header, items and footer in order and forwards HeaderTransitions/FooterTransitions (set, replaced, cleared) only to the matching header or footer container.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsPanelSwapAppliesTemplateOnDemand)
            TEST_METHOD_PROPERTY(L"Description", L"After ListBox.ItemsPanel is replaced, querying the ItemsPresenter's snap point orientation before layout creates the new panel at once with the ItemsPresenter as its ScrollOwner; layout keeps that panel and it scrolls horizontally.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VirtualizingHeaderScrollsWithinPanelExtent)
            TEST_METHOD_PROPERTY(L"Description", L"For a ListBox with a VirtualizingStackPanel (vertical and horizontal) whose items fit but whose items plus header do not, ScrollIntoView of the partly hidden last item and a far ChangeView both scroll exactly the header overshoot, which the ScrollViewer reports as its scrollable range; a fully visible item does not scroll, and a header that fits disables scrolling.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StackPanelSnapPointsIncludeHeader)
            TEST_METHOD_PROPERTY(L"Description", L"An ItemsControl with a regular-snap-point StackPanel reports regular snap points without a header and irregular ones with a header: the header point followed by item points spaced by the item size, for Near, Center and Far alignments.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RelativeScrollPositionReportsHeaderAndFooterParts)
            TEST_METHOD_PROPERTY(L"Description", L"ListViewPersistenceHelper.GetRelativeScrollPosition keys only item positions (not header or footer positions) for vertical and horizontal lists, and SetRelativeScrollPositionAsync restores header and footer positions (including one inside the footer away from the scroll end).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NonTemplatedItemsPresenterHostsItems)
            TEST_METHOD_PROPERTY(L"Description", L"An ItemsPresenter added in code inside an ItemsControl's template root (so it is not part of the template) becomes the items host and realizes the items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsPanelNotSupportedByOwnerFailsMeasure)
            TEST_METHOD_PROPERTY(L"Description", L"Measuring an items control whose ItemsPanel its ItemsPresenter does not support for that control (WrapGrid, ItemsWrapGrid, VariableSizedWrapGrid or CarouselPanel in a ListBox, CalendarPanel in an ItemsControl) fails, while supported pairs (WrapGrid in an ItemsControl, VariableSizedWrapGrid in a GridView, ItemsStackPanel in a ListBox) measure and create that panel.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VirtualizingPanelInGroupItemFailsMeasure)
            TEST_METHOD_PROPERTY(L"Description", L"Measuring a grouped ItemsControl whose GroupStyle.Panel is a VirtualizingStackPanel fails (virtualizing panels are not supported inside a GroupItem), while the same scene with a StackPanel group panel measures and realizes every group with its items.")
        END_TEST_METHOD()
    };

} } } } } }
