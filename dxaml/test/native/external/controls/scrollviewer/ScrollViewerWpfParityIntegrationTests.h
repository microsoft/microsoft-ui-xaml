// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerWpfParityIntegrationTests : public WEX::TestClass<ScrollViewerWpfParityIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerWpfParityIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateLineAndPageScrollMethods)
            TEST_METHOD_PROPERTY(L"Description", L"LineUp/LineDown/LineLeft/LineRight and PageUp/PageDown/PageLeft/PageRight scroll by line/page deltas and clamp at min/max bounds.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateScrollToBoundaryMethods)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollToTop/ScrollToBottom/ScrollToLeftEnd/ScrollToRightEnd scroll a single axis to its boundary; ScrollToHome scrolls to top-left and ScrollToEnd scrolls to bottom-left.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateDisabledScrollAxesAndScrollModes)
            TEST_METHOD_PROPERTY(L"Description", L"Disabled ScrollBarVisibility prevents scrolling on that axis while allowing the other axis; programmatic methods still work when ScrollMode is Disabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateZoomedAndRtlScrolling)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollViewer WPF parity methods respect zoomed extents/offsets when ZoomFactor != 1.0 and operate in logical scroll coordinates under FlowDirection::RightToLeft.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidatePreTemplateEmptyTemplateAndVirtualizingPanel)
            TEST_METHOD_PROPERTY(L"Description", L"All 14 methods are safe no-ops before template application or with an empty template, and scroll virtualizing IScrollInfo content (ListView/ItemsStackPanel).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateViewportGrowthCoercesPendingOrigin)
            TEST_METHOD_PROPERTY(L"Description", L"Growing the viewport while scrolled to the bottom coerces pending m_Offset so the first LineUp/PageUp moves by the expected delta.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateHorizontalListBoxSingleStepVerticalKeyScroll)
            TEST_METHOD_PROPERTY(L"Description", L"Up/Down in a horizontal StackPanel ListBox with vertical overflow scrolls one line step per keypress.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCarouselPanelScrollToEndThenLineUp)
            TEST_METHOD_PROPERTY(L"Description", L"Same-tick ScrollToEnd(); LineUp(); on a touch-opened ComboBox CarouselPanel uses a bounded endpoint and does not hang.")
        END_TEST_METHOD()
    };

} } } } } }
