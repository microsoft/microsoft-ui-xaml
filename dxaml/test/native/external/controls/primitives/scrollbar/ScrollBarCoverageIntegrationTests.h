// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace ScrollBar {

    // ScrollBar re-templating, thumb dragging (also inside a ScrollViewer), double-tap handling and its automation peer.
    class ScrollBarCoverageIntegrationTests : public WEX::TestClass<ScrollBarCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollBarCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ReappliedTemplateUsesNewPartsAndHorizontalThumbDrags)
            TEST_METHOD_PROPERTY(L"Description", L"After its template is removed and applied again, a horizontal ScrollBar scrolls through the new parts (one LargeIncrement per click) and dragging its thumb to the right raises ThumbTrack and increases Value within range.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DetachedOldThumbNoLongerDrivesScrollBar)
            TEST_METHOD_PROPERTY(L"Description", L"After a horizontal ScrollBar is re-templated, dragging its previous HorizontalThumb (moved into the window) raises the thumb's own drag events but no longer changes the ScrollBar's Value or raises Scroll.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ProgrammaticScrollDuringThumbDragShiftsTheDrag)
            TEST_METHOD_PROPERTY(L"Description", L"When a ScrollViewer is scrolled programmatically while its vertical ScrollBar thumb is being dragged with the mouse, the rest of the drag continues from the new offset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LayoutCycleThroughScrollBarSizeFailsUpdateLayoutAndRecovers)
            TEST_METHOD_PROPERTY(L"Description", L"A SizeChanged handler that keeps resizing a ScrollBar makes UpdateLayout fail with a layout cycle error; once the handler is removed the ScrollBar lays out at its requested width.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleTapIsHandledAndPeerReportsOrientation)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse double-click on a ScrollBar marks DoubleTapped handled; ScrollBarAutomationPeer reports the ScrollBar orientation; the Orientation and ViewportSize identifiers address the typed properties.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(AutoHiddenIndicatorRootsCollapseOnFirstFrame)
            TEST_METHOD_PROPERTY(L"Description", L"With auto-hiding scroll bars, a vertical ScrollBar that applies its template in NoIndicator has VerticalRoot and VerticalPanningRoot collapsed on the first rendered frame when PerfOptIn is on (visible until the NoIndicator storyboard ends when it is off). Showing the mouse indicator afterwards shows and lays out the thumb, the touch indicator shows the panning root and its thumb, and hiding them collapses both roots again.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomVisualStateManagerGetsSameRequestsWithPerfOptIn)
            TEST_METHOD_PROPERTY(L"Description", L"With auto-hiding scroll bars, a ScrollBar whose template root sets a custom VisualStateManager makes the same number of NoIndicator requests to it while loading with PerfOptIn on as with PerfOptIn off.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CollapsedStateSettersApplyAfterLoadWithPerfOptIn)
            TEST_METHOD_PROPERTY(L"Description", L"With auto-hiding scroll bars, a ScrollBar template whose Collapsed state sets the same property as its NoIndicator state, in another group or in the same group, has the Collapsed value after loading, with PerfOptIn on and off.")
        END_TEST_METHOD()
    };

} } } } } } }
