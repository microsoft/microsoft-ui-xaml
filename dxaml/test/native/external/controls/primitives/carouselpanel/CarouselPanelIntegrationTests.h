// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace CarouselPanel {

    // CarouselPanel as the IScrollInfo items panel of a re-templated ComboBox (non-carousel mode; an ItemsPresenter only
    // accepts a CarouselPanel for a ComboBox), plus one standalone empty panel: scrolling commands, snap points,
    // MakeVisible, scroll owner changes and item collection changes.
    class CarouselPanelIntegrationTests : public WEX::TestClass<CarouselPanelIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CarouselPanelIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(EmptyStandaloneCarouselPanelIgnoresScrollCommands)
            TEST_METHOD_PROPERTY(L"Description", L"A CarouselPanel without items and without a scroll owner keeps a zero extent and offset through LineDown, MouseWheelDown, PageDown and SetVerticalOffset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LineAndWheelCommandsScrollVerticallyByItemFractions)
            TEST_METHOD_PROPERTY(L"Description", L"With 20 uniform 40px items the extent is 20 items; LineDown moves 16px (0.4 item) per call, LineUp moves back, and one wheel notch down then up returns to the same offset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerticalScrollingClampsAtExtentEdges)
            TEST_METHOD_PROPERTY(L"Description", L"Vertical offsets are clamped to [0, extent - viewport]: SetVerticalOffset beyond either end, repeated LineDown at the end and LineUp at the start leave the offset at the edge.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalScrollCommandsMoveInPixelsWhenContentIsWider)
            TEST_METHOD_PROPERTY(L"Description", L"With horizontal scrolling enabled and a 400px item the horizontal extent is 400px; LineLeft/LineRight move 16px, PageLeft/PageRight move one viewport, wheel left/right are symmetric and SetHorizontalOffset clamps to [0, extent - viewport].")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalScrollCommandsIgnoredWhenHorizontalScrollingDisabled)
            TEST_METHOD_PROPERTY(L"Description", L"When the ScrollViewer disables horizontal scrolling, every horizontal scroll command leaves the horizontal offset at 0 and the extent equal to the viewport.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SnapPointsQueriesReportNoRegularOrHorizontalSnapPoints)
            TEST_METHOD_PROPERTY(L"Description", L"The panel reports irregular (not regular) snap points in both orientations, no horizontal snap points, a zero regular horizontal interval, and fails regular vertical snap point queries (any failure HRESULT).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SnapPointsChangedNotRaisedWhileSnapPointSetIsEmpty)
            TEST_METHOD_PROPERTY(L"Description", L"While the non-carouseling panel reports empty snap point sets, item resizes raise neither snap points changed event through adding two handlers per event, removing one, removing the last and re-adding one; the panel still scrolls afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MakeVisibleReturnsEmptyRectAndDoesNotScroll)
            TEST_METHOD_PROPERTY(L"Description", L"CarouselPanel.MakeVisible is a no-op returning an empty rectangle for a realized visible item and for a realized item outside the viewport, leaves the panel and ScrollViewer offsets unchanged and rejects a null visual.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ScrollOwnerChangeResetsScrollData)
            TEST_METHOD_PROPERTY(L"Description", L"Assigning a different ScrollOwner clears the panel's extent, viewport and offset until the next layout; assigning the same owner again keeps them; restoring the owner restores the extent after layout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReplacingAndRemovingItemsUpdatesRealizedContainers)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing a visible item, removing realized and unrealized items and inserting then removing an item at the start keep the extent equal to the item count and the realized containers in item order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StandardVirtualizationRealizesAndRemovesContainers)
            TEST_METHOD_PROPERTY(L"Description", L"With VirtualizationMode Standard a small scroll keeps the first container instance, while scrolling 30 items away removes the first container and realizes item 30 at the top.")
        END_TEST_METHOD()
    };

} } } } } } }
