// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerSnapPointsCoverageIntegrationTests : public WEX::TestClass<ScrollViewerSnapPointsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerSnapPointsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(RegularSnapPointAlignmentsAdjustNonAnimatedChangeView)
            TEST_METHOD_PROPERTY(L"Description", L"A non-animated ChangeView lands on the closest reachable regular mandatory snap point for Near/Center/Far alignment, MandatorySingle moves one interval, resetting the type to None restores free offsets; a sub-tolerance animated request jumps to its snap point.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IrregularSnapPointsSnapToChildEdges)
            TEST_METHOD_PROPERTY(L"Description", L"A non-animated ChangeView lands on the closest reachable irregular (child edge/center) snap point; MandatorySingle moves to the next snap point in the request direction or stays when there is none.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DegenerateAndOversizedRegularSnapIntervals)
            TEST_METHOD_PROPERTY(L"Description", L"Center-aligned regular snap points with a zero interval do not constrain offsets; items larger than the viewport are still centered.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomSnapPointsAdjustNonAnimatedZoom)
            TEST_METHOD_PROPERTY(L"Description", L"A non-animated zoom change lands on the closest mandatory zoom snap point within [MinZoomFactor, MaxZoomFactor]; type None keeps the requested factor; an animated request to the current view honors a mandatory zoom snap point.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomChangeRefreshesAlignedScrollSnapPoints)
            TEST_METHOD_PROPERTY(L"Description", L"After a zoom change, Center/Far aligned irregular scroll snap points of either axis are computed for the new zoom factor.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VirtualizedListLogicalOffsetSnapsToWholeItems)
            TEST_METHOD_PROPERTY(L"Description", L"With Near mandatory snap points a logical (item based) offset is truncated to a whole item unless it is within rounding tolerance below the next item; non-Near alignment leaves it unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SnapPointJustBeyondFarEdgeClampsToScrollableHeight)
            TEST_METHOD_PROPERTY(L"Description", L"An app IScrollSnapPointsInfo snap point a rounding error beyond the far edge is treated as the far edge; one clearly beyond it is ignored.")
        END_TEST_METHOD()
    };

} } } } } }