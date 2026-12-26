// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerWpfParityIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
namespace sh = ::Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        const std::wstring c_ns = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";

        Platform::IBox<double>^ D(double value) { return ref new Platform::Box<double>(value); }
        Platform::IBox<float>^ F(float value) { return ref new Platform::Box<float>(value); }

        xaml_controls::ScrollViewer^ LoadScrollViewer(
            int contentWidth,
            int contentHeight,
            const std::wstring& svAttributes = L"HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto'")
        {
            const std::wstring markup =
                L"<ScrollViewer" + c_ns +
                L"Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' " +
                svAttributes +
                L"><Rectangle x:Name='content' Fill='SteelBlue' Width='" +
                std::to_wstring(contentWidth) + L"' Height='" + std::to_wstring(contentHeight) + L"'/></ScrollViewer>";
            return sh::LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String(markup.c_str()));
        }

        void InvokeAndWait(const std::function<void()>& action)
        {
            RunOnUIThread([&]() { action(); });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool ScrollViewerWpfParityIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerWpfParityIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerWpfParityIntegrationTests::ValidateLineAndPageScrollMethods()
    {
        TestCleanupWrapper cleanup;
        auto scrollViewer = LoadScrollViewer(1000, 1000);
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        const auto initial = sh::ReadView(scrollViewer);
        sh::VerifyNear(0.0, initial.horizontalOffset, L"Initial HorizontalOffset");
        sh::VerifyNear(0.0, initial.verticalOffset, L"Initial VerticalOffset");
        VERIFY_IS_GREATER_THAN(initial.scrollableWidth, 0.0);
        VERIFY_IS_GREATER_THAN(initial.scrollableHeight, 0.0);

        // Clamping at 0 for decrement methods.
        InvokeAndWait([&]() { scrollViewer->LineUp(); scrollViewer->LineLeft(); });
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).verticalOffset, L"LineUp clamped at 0");
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).horizontalOffset, L"LineLeft clamped at 0");

        InvokeAndWait([&]() { scrollViewer->PageUp(); scrollViewer->PageLeft(); });
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).verticalOffset, L"PageUp clamped at 0");
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).horizontalOffset, L"PageLeft clamped at 0");

        // Vertical LineDown / LineUp.
        InvokeAndWait([&]() { scrollViewer->LineDown(); });
        auto view = sh::ReadView(scrollViewer);
        sh::VerifyNear(16.0, view.verticalOffset, L"LineDown offset", 0.5);
        sh::VerifyNear(0.0, view.horizontalOffset, L"LineDown preserves HorizontalOffset", 0.5);

        InvokeAndWait([&]() { scrollViewer->LineUp(); });
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).verticalOffset, L"LineUp returns to 0", 0.5);

        // Horizontal LineRight / LineLeft.
        InvokeAndWait([&]() { scrollViewer->LineRight(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(16.0, view.horizontalOffset, L"LineRight offset", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"LineRight preserves VerticalOffset", 0.5);

        InvokeAndWait([&]() { scrollViewer->LineLeft(); });
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).horizontalOffset, L"LineLeft returns to 0", 0.5);

        double viewportWidth = 0.0;
        double viewportHeight = 0.0;
        RunOnUIThread([&]()
        {
            viewportWidth = scrollViewer->ViewportWidth;
            viewportHeight = scrollViewer->ViewportHeight;
        });

        // Vertical PageDown / PageUp.
        InvokeAndWait([&]() { scrollViewer->PageDown(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(viewportHeight, view.verticalOffset, L"PageDown offset", 0.5);
        sh::VerifyNear(0.0, view.horizontalOffset, L"PageDown preserves HorizontalOffset", 0.5);

        InvokeAndWait([&]() { scrollViewer->PageUp(); });
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).verticalOffset, L"PageUp returns to 0", 0.5);

        // Horizontal PageRight / PageLeft.
        InvokeAndWait([&]() { scrollViewer->PageRight(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(viewportWidth, view.horizontalOffset, L"PageRight offset", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"PageRight preserves VerticalOffset", 0.5);

        InvokeAndWait([&]() { scrollViewer->PageLeft(); });
        sh::VerifyNear(0.0, sh::ReadView(scrollViewer).horizontalOffset, L"PageLeft returns to 0", 0.5);

        // Clamping at max bounds.
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(initial.scrollableWidth - 5.0), D(initial.scrollableHeight - 5.0), nullptr, true));
        InvokeAndWait([&]() { scrollViewer->LineDown(); scrollViewer->LineRight(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(initial.scrollableHeight, view.verticalOffset, L"LineDown clamped at ScrollableHeight", 0.5);
        sh::VerifyNear(initial.scrollableWidth, view.horizontalOffset, L"LineRight clamped at ScrollableWidth", 0.5);

        InvokeAndWait([&]() { scrollViewer->PageDown(); scrollViewer->PageRight(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(initial.scrollableHeight, view.verticalOffset, L"PageDown clamped at ScrollableHeight", 0.5);
        sh::VerifyNear(initial.scrollableWidth, view.horizontalOffset, L"PageRight clamped at ScrollableWidth", 0.5);

        // Same-tick chained calls accumulate instead of overwriting pending offset (matching WPF command queue).
        InvokeAndWait([&]() { scrollViewer->ScrollToHome(); });
        InvokeAndWait([&]()
        {
            scrollViewer->PageDown();
            scrollViewer->LineDown();
            scrollViewer->LineDown();
            scrollViewer->PageRight();
            scrollViewer->LineRight();
        });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(viewportHeight + 32.0, view.verticalOffset, L"Chained PageDown + 2x LineDown", 0.5);
        sh::VerifyNear(viewportWidth + 16.0, view.horizontalOffset, L"Chained PageRight + LineRight", 0.5);

        // Same-tick boundary scroll cancels a pending relative scroll.
        InvokeAndWait([&]() { scrollViewer->ScrollToHome(); });
        InvokeAndWait([&]()
        {
            scrollViewer->LineDown();
            scrollViewer->LineRight();
            scrollViewer->ScrollToHome();
        });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(0.0, view.verticalOffset, L"Same-tick ScrollToHome cancels pending LineDown", 0.5);
        sh::VerifyNear(0.0, view.horizontalOffset, L"Same-tick ScrollToHome cancels pending LineRight", 0.5);
    }

    void ScrollViewerWpfParityIntegrationTests::ValidateScrollToBoundaryMethods()
    {
        TestCleanupWrapper cleanup;
        auto scrollViewer = LoadScrollViewer(1000, 800);
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        const auto initial = sh::ReadView(scrollViewer);
        VERIFY_IS_GREATER_THAN(initial.scrollableWidth, 0.0);
        VERIFY_IS_GREATER_THAN(initial.scrollableHeight, 0.0);

        // Start from a non-zero interior offset to verify single-axis vs dual-axis methods.
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(250.0), D(180.0), nullptr, true));

        // ScrollToBottom changes vertical only.
        InvokeAndWait([&]() { scrollViewer->ScrollToBottom(); });
        auto view = sh::ReadView(scrollViewer);
        sh::VerifyNear(250.0, view.horizontalOffset, L"ScrollToBottom preserves HorizontalOffset", 0.5);
        sh::VerifyNear(initial.scrollableHeight, view.verticalOffset, L"ScrollToBottom reaches ScrollableHeight", 0.5);

        // ScrollToTop changes vertical only.
        InvokeAndWait([&]() { scrollViewer->ScrollToTop(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(250.0, view.horizontalOffset, L"ScrollToTop preserves HorizontalOffset", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"ScrollToTop reaches 0", 0.5);

        // Move vertically to interior and test horizontal-only boundaries.
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(250.0), D(180.0), nullptr, true));

        InvokeAndWait([&]() { scrollViewer->ScrollToRightEnd(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(initial.scrollableWidth, view.horizontalOffset, L"ScrollToRightEnd reaches ScrollableWidth", 0.5);
        sh::VerifyNear(180.0, view.verticalOffset, L"ScrollToRightEnd preserves VerticalOffset", 0.5);

        InvokeAndWait([&]() { scrollViewer->ScrollToLeftEnd(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(0.0, view.horizontalOffset, L"ScrollToLeftEnd reaches 0", 0.5);
        sh::VerifyNear(180.0, view.verticalOffset, L"ScrollToLeftEnd preserves VerticalOffset", 0.5);

        // ScrollToHome resets BOTH axes to top-left (0, 0).
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(initial.scrollableWidth), D(initial.scrollableHeight), nullptr, true));
        InvokeAndWait([&]() { scrollViewer->ScrollToHome(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(0.0, view.horizontalOffset, L"ScrollToHome resets HorizontalOffset to 0", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"ScrollToHome resets VerticalOffset to 0", 0.5);

        // ScrollToEnd moves to bottom-left (0, ScrollableHeight), matching WPF ScrollViewer.ScrollToEnd().
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(300.0), D(100.0), nullptr, true));
        InvokeAndWait([&]() { scrollViewer->ScrollToEnd(); });
        view = sh::ReadView(scrollViewer);
        sh::VerifyNear(0.0, view.horizontalOffset, L"ScrollToEnd resets HorizontalOffset to 0", 0.5);
        sh::VerifyNear(initial.scrollableHeight, view.verticalOffset, L"ScrollToEnd reaches ScrollableHeight", 0.5);
    }

    void ScrollViewerWpfParityIntegrationTests::ValidateDisabledScrollAxesAndScrollModes()
    {
        TestCleanupWrapper cleanup;

        // Horizontal disabled, vertical enabled.
        auto verticalOnly = LoadScrollViewer(
            1000,
            1000,
            L"HorizontalScrollBarVisibility='Disabled' VerticalScrollBarVisibility='Auto'");
        VERIFY_IS_NOT_NULL(verticalOnly);
        if (!verticalOnly)
        {
            return;
        }

        const auto vInitial = sh::ReadView(verticalOnly);
        VERIFY_IS_GREATER_THAN(vInitial.scrollableHeight, 0.0);

        InvokeAndWait([&]()
        {
            verticalOnly->LineRight();
            verticalOnly->PageRight();
            verticalOnly->ScrollToRightEnd();
        });
        auto view = sh::ReadView(verticalOnly);
        sh::VerifyNear(0.0, view.horizontalOffset, L"Horizontal methods are no-ops when HorizontalScrollBarVisibility=Disabled", 0.5);

        InvokeAndWait([&]() { verticalOnly->ScrollToEnd(); });
        view = sh::ReadView(verticalOnly);
        sh::VerifyNear(0.0, view.horizontalOffset, L"ScrollToEnd keeps horizontal at 0", 0.5);
        sh::VerifyNear(vInitial.scrollableHeight, view.verticalOffset, L"ScrollToEnd still scrolls vertically", 0.5);

        InvokeAndWait([&]() { verticalOnly->ScrollToHome(); });
        sh::VerifyNear(0.0, sh::ReadView(verticalOnly).verticalOffset, L"ScrollToHome returns vertically to 0", 0.5);

        // Vertical disabled, horizontal enabled.
        auto horizontalOnly = LoadScrollViewer(
            1000,
            1000,
            L"HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Disabled'");
        VERIFY_IS_NOT_NULL(horizontalOnly);
        if (!horizontalOnly)
        {
            return;
        }

        const auto hInitial = sh::ReadView(horizontalOnly);
        VERIFY_IS_GREATER_THAN(hInitial.scrollableWidth, 0.0);

        InvokeAndWait([&]()
        {
            horizontalOnly->LineDown();
            horizontalOnly->PageDown();
            horizontalOnly->ScrollToBottom();
        });
        sh::VerifyNear(0.0, sh::ReadView(horizontalOnly).verticalOffset, L"Vertical methods are no-ops when VerticalScrollBarVisibility=Disabled", 0.5);

        InvokeAndWait([&]() { horizontalOnly->ScrollToRightEnd(); });
        sh::VerifyNear(hInitial.scrollableWidth, sh::ReadView(horizontalOnly).horizontalOffset, L"ScrollToRightEnd scrolls horizontally", 0.5);
        InvokeAndWait([&]() { horizontalOnly->ScrollToLeftEnd(); });
        sh::VerifyNear(0.0, sh::ReadView(horizontalOnly).horizontalOffset, L"ScrollToLeftEnd returns to 0", 0.5);

        // ScrollMode=Disabled disables user manipulation, but programmatic scrolling still functions when ScrollBarVisibility != Disabled.
        auto scrollModeDisabled = LoadScrollViewer(
            1000,
            1000,
            L"HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto' HorizontalScrollMode='Disabled' VerticalScrollMode='Disabled'");
        VERIFY_IS_NOT_NULL(scrollModeDisabled);
        if (!scrollModeDisabled)
        {
            return;
        }

        double smViewportWidth = 0.0;
        RunOnUIThread([&]() { smViewportWidth = scrollModeDisabled->ViewportWidth; });
        InvokeAndWait([&]() { scrollModeDisabled->LineDown(); scrollModeDisabled->PageRight(); });
        view = sh::ReadView(scrollModeDisabled);
        sh::VerifyNear(16.0, view.verticalOffset, L"Programmatic LineDown works with VerticalScrollMode=Disabled", 0.5);
        sh::VerifyNear(smViewportWidth, view.horizontalOffset, L"Programmatic PageRight works with HorizontalScrollMode=Disabled", 0.5);

        InvokeAndWait([&]() { scrollModeDisabled->ScrollToHome(); });
        view = sh::ReadView(scrollModeDisabled);
        sh::VerifyNear(0.0, view.horizontalOffset, L"ScrollToHome resets horizontal with ScrollMode=Disabled", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"ScrollToHome resets vertical with ScrollMode=Disabled", 0.5);
    }

    void ScrollViewerWpfParityIntegrationTests::ValidateZoomedAndRtlScrolling()
    {
        TestCleanupWrapper cleanup;

        // ZoomFactor = 2.0 on 400x400 content inside 200x200 viewport -> zoomed extent 800x800, scrollable 600x600.
        auto zoomed = LoadScrollViewer(
            400,
            400,
            L"HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto' ZoomMode='Enabled' MinZoomFactor='0.5' MaxZoomFactor='4.0'");
        VERIFY_IS_NOT_NULL(zoomed);
        if (!zoomed)
        {
            return;
        }

        VERIFY_IS_TRUE(sh::ChangeViewAndWait(zoomed, D(0.0), D(0.0), F(2.0f), true));
        const auto zoomedView = sh::ReadView(zoomed);
        VERIFY_ARE_EQUAL(2.0f, zoomedView.zoomFactor);
        VERIFY_IS_GREATER_THAN(zoomedView.scrollableWidth, 400.0);
        VERIFY_IS_GREATER_THAN(zoomedView.scrollableHeight, 400.0);

        InvokeAndWait([&]() { zoomed->LineDown(); zoomed->LineRight(); });
        auto view = sh::ReadView(zoomed);
        sh::VerifyNear(16.0, view.verticalOffset, L"Zoomed LineDown", 0.5);
        sh::VerifyNear(16.0, view.horizontalOffset, L"Zoomed LineRight", 0.5);

        InvokeAndWait([&]() { zoomed->ScrollToRightEnd(); zoomed->ScrollToBottom(); });
        view = sh::ReadView(zoomed);
        sh::VerifyNear(zoomedView.scrollableWidth, view.horizontalOffset, L"Zoomed ScrollToRightEnd", 0.5);
        sh::VerifyNear(zoomedView.scrollableHeight, view.verticalOffset, L"Zoomed ScrollToBottom", 0.5);

        InvokeAndWait([&]() { zoomed->ScrollToHome(); });
        view = sh::ReadView(zoomed);
        sh::VerifyNear(0.0, view.horizontalOffset, L"Zoomed ScrollToHome H", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"Zoomed ScrollToHome V", 0.5);

        InvokeAndWait([&]() { zoomed->ScrollToRightEnd(); });
        InvokeAndWait([&]() { zoomed->ScrollToEnd(); });
        view = sh::ReadView(zoomed);
        sh::VerifyNear(0.0, view.horizontalOffset, L"Zoomed ScrollToEnd H", 0.5);
        sh::VerifyNear(zoomedView.scrollableHeight, view.verticalOffset, L"Zoomed ScrollToEnd V", 0.5);

        // FlowDirection = RightToLeft: programmatic methods operate in logical scroll coordinates (matching WPF).
        auto rtl = LoadScrollViewer(
            1000,
            1000,
            L"FlowDirection='RightToLeft' HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto'");
        VERIFY_IS_NOT_NULL(rtl);
        if (!rtl)
        {
            return;
        }

        const auto rtlInitial = sh::ReadView(rtl);
        InvokeAndWait([&]() { rtl->LineRight(); });
        sh::VerifyNear(16.0, sh::ReadView(rtl).horizontalOffset, L"RTL LineRight increases HorizontalOffset", 0.5);

        InvokeAndWait([&]() { rtl->LineLeft(); });
        sh::VerifyNear(0.0, sh::ReadView(rtl).horizontalOffset, L"RTL LineLeft decreases HorizontalOffset", 0.5);

        InvokeAndWait([&]() { rtl->ScrollToRightEnd(); });
        sh::VerifyNear(rtlInitial.scrollableWidth, sh::ReadView(rtl).horizontalOffset, L"RTL ScrollToRightEnd reaches ScrollableWidth", 0.5);

        InvokeAndWait([&]() { rtl->ScrollToEnd(); });
        view = sh::ReadView(rtl);
        sh::VerifyNear(0.0, view.horizontalOffset, L"RTL ScrollToEnd resets HorizontalOffset to 0", 0.5);
        sh::VerifyNear(rtlInitial.scrollableHeight, view.verticalOffset, L"RTL ScrollToEnd reaches ScrollableHeight", 0.5);

        InvokeAndWait([&]() { rtl->ScrollToHome(); });
        view = sh::ReadView(rtl);
        sh::VerifyNear(0.0, view.horizontalOffset, L"RTL ScrollToHome H", 0.5);
        sh::VerifyNear(0.0, view.verticalOffset, L"RTL ScrollToHome V", 0.5);
    }

    void ScrollViewerWpfParityIntegrationTests::ValidatePreTemplateEmptyTemplateAndVirtualizingPanel()
    {
        TestCleanupWrapper cleanup;

        // 1. Pre-template / unloaded ScrollViewer: all 14 methods must be safe no-ops.
        RunOnUIThread([&]()
        {
            auto detached = ref new xaml_controls::ScrollViewer();
            detached->LineUp();
            detached->LineDown();
            detached->LineLeft();
            detached->LineRight();
            detached->PageUp();
            detached->PageDown();
            detached->PageLeft();
            detached->PageRight();
            detached->ScrollToTop();
            detached->ScrollToBottom();
            detached->ScrollToHome();
            detached->ScrollToEnd();
            detached->ScrollToLeftEnd();
            detached->ScrollToRightEnd();
            VERIFY_ARE_EQUAL(0.0, detached->HorizontalOffset);
            VERIFY_ARE_EQUAL(0.0, detached->VerticalOffset);
        });

        // 2. Empty ControlTemplate (no ScrollContentPresenter): all 14 methods must be safe no-ops.
        const std::wstring emptyTemplateMarkup =
            L"<ScrollViewer" + c_ns +
            L"Width='200' Height='200'>"
            L"<ScrollViewer.Template><ControlTemplate TargetType='ScrollViewer'><Grid/></ControlTemplate></ScrollViewer.Template>"
            L"<Rectangle Width='1000' Height='1000' Fill='Red'/></ScrollViewer>";
        auto emptyTemplate = sh::LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String(emptyTemplateMarkup.c_str()));
        VERIFY_IS_NOT_NULL(emptyTemplate);
        if (emptyTemplate)
        {
            InvokeAndWait([&]()
            {
                emptyTemplate->LineUp();
                emptyTemplate->LineDown();
                emptyTemplate->LineLeft();
                emptyTemplate->LineRight();
                emptyTemplate->PageUp();
                emptyTemplate->PageDown();
                emptyTemplate->PageLeft();
                emptyTemplate->PageRight();
                emptyTemplate->ScrollToTop();
                emptyTemplate->ScrollToBottom();
                emptyTemplate->ScrollToHome();
                emptyTemplate->ScrollToEnd();
                emptyTemplate->ScrollToLeftEnd();
                emptyTemplate->ScrollToRightEnd();
            });
            const auto view = sh::ReadView(emptyTemplate);
            VERIFY_ARE_EQUAL(0.0, view.horizontalOffset);
            VERIFY_ARE_EQUAL(0.0, view.verticalOffset);
        }

        // 3. Virtualizing ListView (ItemsStackPanel implementing IScrollInfo).
        const std::wstring listMarkup =
            L"<ListView" + c_ns +
            L"Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'/>";
        auto listView = sh::LoadContent<xaml_controls::ListView>(ref new Platform::String(listMarkup.c_str()));
        VERIFY_IS_NOT_NULL(listView);
        if (!listView)
        {
            return;
        }

        xaml_controls::ScrollViewer^ innerScrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 60; ++i)
            {
                listView->Items->Append(L"Item " + i.ToString());
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            innerScrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(listView);
        });
        VERIFY_IS_NOT_NULL(innerScrollViewer);
        if (!innerScrollViewer)
        {
            return;
        }

        const auto listInitial = sh::ReadView(innerScrollViewer);
        VERIFY_IS_GREATER_THAN(listInitial.scrollableHeight, 0.0);

        InvokeAndWait([&]() { innerScrollViewer->LineDown(); });
        VERIFY_IS_GREATER_THAN(sh::ReadView(innerScrollViewer).verticalOffset, 0.0);

        InvokeAndWait([&]() { innerScrollViewer->PageDown(); });
        const double afterPageDown = sh::ReadView(innerScrollViewer).verticalOffset;
        VERIFY_IS_GREATER_THAN(afterPageDown, 16.0);

        InvokeAndWait([&]() { innerScrollViewer->ScrollToBottom(); });
        sh::VerifyNear(listInitial.scrollableHeight, sh::ReadView(innerScrollViewer).verticalOffset, L"Virtualizing ScrollToBottom", 1.0);

        InvokeAndWait([&]() { innerScrollViewer->ScrollToTop(); });
        sh::VerifyNear(0.0, sh::ReadView(innerScrollViewer).verticalOffset, L"Virtualizing ScrollToTop", 1.0);

        InvokeAndWait([&]() { innerScrollViewer->ScrollToEnd(); });
        sh::VerifyNear(listInitial.scrollableHeight, sh::ReadView(innerScrollViewer).verticalOffset, L"Virtualizing ScrollToEnd", 1.0);

        InvokeAndWait([&]() { innerScrollViewer->ScrollToHome(); });
        sh::VerifyNear(0.0, sh::ReadView(innerScrollViewer).verticalOffset, L"Virtualizing ScrollToHome", 1.0);
    }

} } } } } }
