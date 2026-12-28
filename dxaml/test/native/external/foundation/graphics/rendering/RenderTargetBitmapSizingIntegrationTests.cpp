// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RenderTargetBitmapSizingIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <RenderingProbeTestHelpers.h>
#include <MUX-ETWEvents.h>
#include "TraceConsumerSession.h"
#include <PublicApiCallEventTestHelpers.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace Microsoft::UI::Xaml::Tests::Common::RenderingProbe;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const uint32_t c_red = 0xFFFF0000;
    const uint32_t c_blue = 0xFF0000FF;
    const uint32_t c_lime = 0xFF00FF00;
    const uint32_t c_yellow = 0xFFFFFF00;

    // The largest RenderTargetBitmap side: the device maximum texture size, but never more than 4096 pixels.
    const int c_maxCaptureSide = 4096;

    // Result of an operation that was never started (a success code distinct from S_OK); only E_PENDING means running.
    const HRESULT c_notStarted = MAKE_HRESULT(SEVERITY_SUCCESS, FACILITY_ITF, 0x200);

    // One RenderTargetBitmap with its pending operations. The completion handlers hold this state by value, so the
    // bitmap stays alive until RenderAsync and GetPixelsAsync have completed even if the test stops waiting. The bitmap
    // is created, used and released on the UI thread only.
    struct BitmapState
    {
        xaml_imaging::RenderTargetBitmap^ bitmap = nullptr;
        std::shared_ptr<Event> renderDone = std::make_shared<Event>();
        std::shared_ptr<Event> pixelsDone = std::make_shared<Event>();
        std::atomic<HRESULT> renderHr{ c_notStarted };
        std::atomic<HRESULT> pixelsHr{ c_notStarted };
        wsts::IBuffer^ buffer = nullptr;
        bool completedHandlerReadBack = false;
    };

    // UI thread. width/height 0 render at the element's size.
    void StartRender(const std::shared_ptr<BitmapState>& state, xaml::UIElement^ element, int width = 0, int height = 0)
    {
        state->renderDone->Reset();
        state->renderHr = E_PENDING;
        try
        {
            wf::IAsyncAction^ action = (width == 0 && height == 0) ? state->bitmap->RenderAsync(element) : state->bitmap->RenderAsync(element, width, height);
            action->Completed = ref new wf::AsyncActionCompletedHandler([state](wf::IAsyncAction^ op, wf::AsyncStatus status)
            {
                state->renderHr = (status == wf::AsyncStatus::Completed) ? S_OK : (status == wf::AsyncStatus::Error ? op->ErrorCode.Value : E_ABORT);
                state->renderDone->Set();
            });
        }
        catch (Platform::Exception^ e)
        {
            state->renderHr = e->HResult;
            state->renderDone->Set();
        }
    }

    // UI thread. Also reads the Completed handler back from the operation.
    void StartGetPixels(const std::shared_ptr<BitmapState>& state)
    {
        state->pixelsDone->Reset();
        state->pixelsHr = E_PENDING;
        state->buffer = nullptr;
        try
        {
            wf::IAsyncOperation<wsts::IBuffer^>^ operation = state->bitmap->GetPixelsAsync();
            auto handler = ref new wf::AsyncOperationCompletedHandler<wsts::IBuffer^>([state](wf::IAsyncOperation<wsts::IBuffer^>^ op, wf::AsyncStatus status)
            {
                HRESULT hr = (status == wf::AsyncStatus::Error) ? op->ErrorCode.Value : E_ABORT;
                if (status == wf::AsyncStatus::Completed)
                {
                    try
                    {
                        state->buffer = op->GetResults();
                        hr = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        hr = e->HResult;
                    }
                }
                state->pixelsHr = hr;
                state->pixelsDone->Set();
            });
            operation->Completed = handler;
            state->completedHandlerReadBack = ControlHelper::AreSameObject(reinterpret_cast<IUnknown*>(operation->Completed), reinterpret_cast<IUnknown*>(handler));
        }
        catch (Platform::Exception^ e)
        {
            state->pixelsHr = e->HResult;
            state->pixelsDone->Set();
        }
    }

    bool WaitFor(const std::shared_ptr<Event>& done, const wchar_t* what)
    {
        const bool completed = done->WaitForNoThrow(std::chrono::milliseconds(15000));
        LOG_OUTPUT(L"%s %s", what, completed ? L"completed" : L"did NOT complete in time");
        return completed;
    }

    // Releases the bitmap on the UI thread unless one of its operations is still running (E_PENDING); operations that
    // were never started (c_notStarted) or have completed do not keep it.
    void ReleaseBitmapState(const std::shared_ptr<BitmapState>& state)
    {
        ReleaseOnUIThread([state]()
        {
            const bool idle = (state->renderHr != E_PENDING) && (state->pixelsHr != E_PENDING);
            state->buffer = nullptr;
            if (idle)
            {
                state->bitmap = nullptr;
            }
        });
    }

    // Selects the stop event (IsStart false) of a PublicApiCall by method name and HR. For a successful call the start
    // event carries HR 0 as well, so only this criteria checks the HRESULT the call returned.
    Platform::String^ PublicApiCallStopCriteria(const wchar_t* methodName, HRESULT hr)
    {
        wchar_t criteria[160] = {};
        swprintf_s(criteria, L"@MethodName='%s' and @IsStart=0 and @HR=%u", methodName, static_cast<uint32_t>(hr));
        return ref new Platform::String(criteria);
    }

    uint32_t ReadPixel(wsts::IBuffer^ buffer, int width, int x, int y)
    {
        BYTE* bytes = GetBufferBytes(buffer);
        VERIFY_IS_NOT_NULL(bytes);
        const size_t offset = (static_cast<size_t>(y) * width + x) * 4;
        VERIFY_IS_TRUE(offset + 4 <= buffer->Length);
        uint32_t pixel = 0;
        memcpy(&pixel, bytes + offset, sizeof(pixel));
        return pixel;
    }

    using float3 = ::Windows::Foundation::Numerics::float3;

    const float3 c_flat(0, 0, 0);
    const float3 c_lifted(0, 0, 16);

    // UI thread.
    xaml_controls::Border^ CreateBorder(double width, double height, ::Windows::UI::Color color, float3 translation)
    {
        auto border = ref new xaml_controls::Border();
        border->Width = width;
        border->Height = height;
        border->Background = ref new xaml_media::SolidColorBrush(color);
        border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        border->VerticalAlignment = xaml::VerticalAlignment::Top;
        border->Translation = translation;
        return border;
    }

    struct ExpectedPixel { int x; int y; uint32_t color; };

    // Shows the element that create returns, away from the corner of the window, and verifies the size of its capture and
    // the given pixels of the capture. At scale 1.0 a pixel of the capture is a DIP, unless a width is requested.
    template <typename Create>
    void VerifyCapture(Create create, int expectedWidth, int expectedHeight, std::initializer_list<ExpectedPixel> expectedPixels, int requestedWidth = 0)
    {
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        xaml::UIElement^ element = nullptr;
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
        {
            element = create();
            auto root = ref new xaml_controls::Canvas();
            xaml_controls::Canvas::SetLeft(element, 60);
            xaml_controls::Canvas::SetTop(element, 50);
            root->Children->Append(element);
            TestServices::WindowHelper->WindowContent = root;
        }));
        TestServices::WindowHelper->WaitForIdle();

        RenderCaptureResult capture;
        VERIFY_IS_TRUE(TryCaptureElement(element, &capture, std::chrono::milliseconds(15000), requestedWidth));
        VERIFY_SUCCEEDED(capture.hr);
        LOG_OUTPUT(L"Captured %d x %d, expected %d x %d", capture.width, capture.height, expectedWidth, expectedHeight);
        VERIFY_ARE_EQUAL(expectedWidth, capture.width);
        VERIFY_ARE_EQUAL(expectedHeight, capture.height);

        for (const ExpectedPixel& expected : expectedPixels)
        {
            uint32_t pixel = 0;
            memcpy(&pixel, capture.bgra.data() + (static_cast<size_t>(expected.y) * capture.width + expected.x) * 4, sizeof(pixel));
            LOG_OUTPUT(L"Pixel (%d, %d) = %08x, expected %08x", expected.x, expected.y, pixel, expected.color);
            VERIFY_IS_TRUE(IsNearColor(pixel, expected.color));
        }
    }

    // UI thread. A red right-to-left Canvas of 100x60 with a blue child of 50x20 in its top right corner, moved by childLeft.
    xaml_controls::Canvas^ CreateRightToLeftCanvas(double childLeft, float3 childTranslation)
    {
        auto canvas = ref new xaml_controls::Canvas();
        canvas->Width = 100;
        canvas->Height = 60;
        canvas->FlowDirection = xaml::FlowDirection::RightToLeft;
        canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        auto child = CreateBorder(50, 20, Microsoft::UI::Colors::Blue, childTranslation);
        xaml_controls::Canvas::SetLeft(child, childLeft);
        canvas->Children->Append(child);
        return canvas;
    }

    // UI thread. A lime Border of 120x120 at (40, 40).
    xaml_controls::Border^ CreatePlainSibling()
    {
        auto sibling = CreateBorder(120, 120, Microsoft::UI::Colors::Lime, c_flat);
        xaml_controls::Canvas::SetLeft(sibling, 40);
        xaml_controls::Canvas::SetTop(sibling, 40);
        return sibling;
    }

    // UI thread. A panel of 200x200 with a perspective and a red child of the same size. The Z of the child makes it half as
    // large around the center of the panel, from 50 to 150, which is inside the plain sibling.
    xaml_controls::Canvas^ CreatePerspectivePanel()
    {
        auto panel = ref new xaml_controls::Canvas();
        panel->Width = 200;
        panel->Height = 200;
        auto perspective = ref new xaml_media::Media3D::PerspectiveTransform3D();
        perspective->Depth = 500;
        panel->Transform3D = perspective;
        panel->Children->Append(CreateBorder(200, 200, Microsoft::UI::Colors::Red, float3(0, 0, -500)));
        return panel;
    }

    // UI thread. Four 50x40 cells: red, lime / blue, yellow.
    xaml_controls::Grid^ CreateTwoByTwoGrid(float3 topRowTranslation, float3 bottomRowTranslation)
    {
        const ::Windows::UI::Color colors[] = { Microsoft::UI::Colors::Red, Microsoft::UI::Colors::Lime, Microsoft::UI::Colors::Blue, Microsoft::UI::Colors::Yellow };
        auto grid = ref new xaml_controls::Grid();
        for (int i = 0; i < 2; i++)
        {
            auto column = ref new xaml_controls::ColumnDefinition();
            column->Width = xaml::GridLengthHelper::FromPixels(50);
            grid->ColumnDefinitions->Append(column);
            auto row = ref new xaml_controls::RowDefinition();
            row->Height = xaml::GridLengthHelper::FromPixels(40);
            grid->RowDefinitions->Append(row);
        }
        for (int i = 0; i < 4; i++)
        {
            auto cell = CreateBorder(50, 40, colors[i], i < 2 ? topRowTranslation : bottomRowTranslation);
            xaml_controls::Grid::SetColumn(cell, i % 2);
            xaml_controls::Grid::SetRow(cell, i / 2);
            grid->Children->Append(cell);
        }
        return grid;
    }
}

bool RenderTargetBitmapSizingIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool RenderTargetBitmapSizingIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool RenderTargetBitmapSizingIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncClampsOversizedElementToMaxTextureSize()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    struct Case { const wchar_t* name; double width; double height; };
    const Case cases[] = {
        { L"wide", 5000, 100 },
        { L"tall", 100, 5000 },
        { L"wide and tall", 5000, 10000 },
    };

    for (const Case& c : cases)
    {
        LOG_OUTPUT(L"Case %s: %.0f x %.0f", c.name, c.width, c.height);
        xaml_controls::Border^ border = nullptr;
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
        {
            auto root = ref new xaml_controls::Canvas();
            border = ref new xaml_controls::Border();
            border->Width = c.width;
            border->Height = c.height;
            border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            root->Children->Append(border);
            TestServices::WindowHelper->WindowContent = root;
        }));
        TestServices::WindowHelper->WaitForIdle();

        // The capture keeps the aspect ratio: the larger side becomes 4096 pixels and the other one is scaled by the
        // same factor (within the rounding of a pixel).
        const double scale = (std::min)(1.0, (std::min)(c_maxCaptureSide / c.width, c_maxCaptureSide / c.height));
        const double expectedWidth = c.width * scale;
        const double expectedHeight = c.height * scale;

        RenderCaptureResult capture;
        VERIFY_IS_TRUE(TryCaptureElement(border, &capture, std::chrono::milliseconds(30000)));
        VERIFY_SUCCEEDED(capture.hr);
        LOG_OUTPUT(L"Captured %d x %d, expected about %.2f x %.2f", capture.width, capture.height, expectedWidth, expectedHeight);
        VERIFY_ARE_EQUAL(c_maxCaptureSide, (std::max)(capture.width, capture.height));
        VERIFY_IS_TRUE(fabs(capture.width - expectedWidth) <= 1.0);
        VERIFY_IS_TRUE(fabs(capture.height - expectedHeight) <= 1.0);
        VERIFY_ARE_EQUAL(static_cast<size_t>(capture.width) * capture.height * 4, capture.bgra.size());

        // Probe inside the capture (away from the partially covered last row/column): the Border fills it.
        const int probes[][2] = {
            { 1, 1 },
            { capture.width / 2, capture.height / 2 },
            { capture.width - 3, capture.height - 3 },
        };
        for (const auto& p : probes)
        {
            uint32_t pixel = 0;
            memcpy(&pixel, capture.bgra.data() + (static_cast<size_t>(p[1]) * capture.width + p[0]) * 4, sizeof(pixel));
            LOG_OUTPUT(L"Pixel (%d, %d) = %08x", p[0], p[1], pixel);
            VERIFY_IS_TRUE(IsNearColor(pixel, c_red));
        }
    }
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncOfElementWithDepthUsesItsLayoutSize()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    // A 120x60 Canvas with a child that overflows it to x = 200; Canvas does not clip its children.
    xaml_controls::Canvas^ canvas = nullptr;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto root = ref new xaml_controls::Canvas();
        canvas = ref new xaml_controls::Canvas();
        canvas->Width = 120;
        canvas->Height = 60;
        canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        auto overflow = ref new xaml_shapes::Rectangle();
        overflow->Width = 50;
        overflow->Height = 20;
        overflow->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
        xaml_controls::Canvas::SetLeft(overflow, 150);
        canvas->Children->Append(overflow);
        xaml_controls::Canvas::SetLeft(canvas, 20);
        xaml_controls::Canvas::SetTop(canvas, 20);
        root->Children->Append(canvas);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"Without depth the capture covers the overflowing child.");
    {
        RenderCaptureResult capture;
        VERIFY_IS_TRUE(TryCaptureElement(canvas, &capture));
        VERIFY_SUCCEEDED(capture.hr);
        LOG_OUTPUT(L"Captured %d x %d", capture.width, capture.height);
        VERIFY_ARE_EQUAL(200, capture.width);
        VERIFY_ARE_EQUAL(60, capture.height);
    }

    LOG_OUTPUT(L"With a PerspectiveTransform3D (3D depth) the capture has the Canvas' layout size.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        canvas->Transform3D = ref new xaml_media::Media3D::PerspectiveTransform3D();
    }));
    TestServices::WindowHelper->WaitForIdle();
    {
        RenderCaptureResult capture;
        VERIFY_IS_TRUE(TryCaptureElement(canvas, &capture));
        VERIFY_SUCCEEDED(capture.hr);
        LOG_OUTPUT(L"Captured %d x %d", capture.width, capture.height);
        VERIFY_ARE_EQUAL(120, capture.width);
        VERIFY_ARE_EQUAL(60, capture.height);
        VERIFY_ARE_EQUAL(static_cast<size_t>(120 * 60 * 4), capture.bgra.size());
    }
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIncludesLiftedChildren()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]() { return CreateTwoByTwoGrid(c_lifted, c_lifted); }, 100, 80,
        { { 25, 20, c_red }, { 75, 20, c_lime }, { 25, 60, c_blue }, { 75, 60, c_yellow } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIncludesLiftedRow()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]() { return CreateTwoByTwoGrid(c_flat, float3(0, 0, -16)); }, 100, 80,
        { { 25, 20, c_red }, { 75, 20, c_lime }, { 25, 60, c_blue }, { 75, 60, c_yellow } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIncludesLiftedChildOutsideItsLiftedParent()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]()
    {
        auto grid = ref new xaml_controls::Grid();
        auto parent = CreateBorder(100, 60, Microsoft::UI::Colors::Red, c_lifted);
        parent->Child = CreateBorder(50, 20, Microsoft::UI::Colors::Blue, float3(-30, -10, 16));
        grid->Children->Append(parent);
        return grid;
    }, 130, 70, { { 2, 2, c_blue }, { 45, 15, c_blue }, { 80, 40, c_red }, { 127, 67, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncClipsScaledLiftedChildToItsParentsClip()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]()
    {
        auto grid = ref new xaml_controls::Grid();
        auto clipped = ref new xaml_controls::Canvas();
        auto clip = ref new xaml_media::RectangleGeometry();
        clip->Rect = wf::Rect(0, 0, 60, 50);
        clipped->Clip = clip;
        auto child = CreateBorder(40, 30, Microsoft::UI::Colors::Red, c_lifted);
        child->Scale = float3(2, 2, 1);
        clipped->Children->Append(child);
        grid->Children->Append(clipped);
        return grid;
    }, 60, 50, { { 2, 2, c_red }, { 57, 47, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncClipsLiftedPanelToItsLayoutSlot()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]()
    {
        auto grid = ref new xaml_controls::Grid();
        grid->Width = 100;
        grid->Height = 60;
        auto panel = ref new xaml_controls::StackPanel();
        panel->Width = 200;
        panel->Height = 60;
        panel->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        panel->Translation = c_lifted;
        grid->Children->Append(panel);
        return grid;
    }, 100, 60, { { 2, 2, c_red }, { 97, 57, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIgnoresLiftedChildrenThatAreNotDrawn()
{
    TestCleanupWrapper cleanup;
    xaml_primitives::Popup^ popup = nullptr;
    auto closePopup = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (popup != nullptr)
            {
                popup->IsOpen = false;
                popup = nullptr;
            }
        });
    });
    VerifyCapture([&]()
    {
        auto canvas = ref new xaml_controls::Canvas();
        canvas->Children->Append(CreateBorder(100, 60, Microsoft::UI::Colors::Red, c_flat));

        // Collapsed after layout: the lifted child keeps its size, so it would count if the collapsed parent was not checked.
        auto collapsed = ref new xaml_controls::Canvas();
        auto lifted = CreateBorder(200, 100, Microsoft::UI::Colors::Blue, c_lifted);
        collapsed->Children->Append(lifted);
        canvas->Children->Append(collapsed);

        // The plain child gives the popup bounds of its own, the lifted one makes the capture look at the popup.
        popup = ref new xaml_primitives::Popup();
        auto popupChild = CreateBorder(50, 50, Microsoft::UI::Colors::Blue, c_flat);
        popupChild->Child = CreateBorder(20, 20, Microsoft::UI::Colors::Blue, c_lifted);
        popup->Child = popupChild;
        popup->HorizontalOffset = 150;
        canvas->Children->Append(popup);

        canvas->Loaded += ref new xaml::RoutedEventHandler([collapsed, lifted, popup](Platform::Object^, xaml::RoutedEventArgs^)
        {
            VERIFY_ARE_EQUAL(200.0, lifted->ActualWidth);
            collapsed->Visibility = xaml::Visibility::Collapsed;
            popup->IsOpen = true;
        });
        return canvas;
    }, 100, 60, { { 50, 30, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncLeavesOutBoundsOfLiftedChildBelowPerspective()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]()
    {
        auto canvas = ref new xaml_controls::Canvas();
        canvas->Children->Append(CreatePlainSibling());
        canvas->Children->Append(CreatePerspectivePanel());
        return canvas;
    }, 120, 120, { { 4, 4, c_lime }, { 115, 115, c_lime }, { 14, 14, c_red }, { 105, 105, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncLeavesOutBoundsBelowPerspectiveBeforeItsFirstFrame()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    auto state = std::make_shared<BitmapState>();
    auto release = wil::scope_exit([state]() { ReleaseBitmapState(state); });
    xaml_controls::Canvas^ canvas = nullptr;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        canvas = ref new xaml_controls::Canvas();
        canvas->Children->Append(CreatePlainSibling());
        TestServices::WindowHelper->WindowContent = canvas;
    }));
    TestServices::WindowHelper->WaitForIdle();

    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
        canvas->Children->Append(CreatePerspectivePanel());
        StartRender(state, canvas);
    }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->renderHr));

    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        LOG_OUTPUT(L"Captured %d x %d, expected 120 x 120", state->bitmap->PixelWidth, state->bitmap->PixelHeight);
        VERIFY_ARE_EQUAL(120, state->bitmap->PixelWidth);
        VERIFY_ARE_EQUAL(120, state->bitmap->PixelHeight);
    }));
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIncludesLiftedChildWithZScale()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]()
    {
        auto grid = ref new xaml_controls::Grid();
        auto child = CreateBorder(40, 30, Microsoft::UI::Colors::Red, c_lifted);
        child->Scale = float3(2, 2, 2);
        grid->Children->Append(child);
        return grid;
    }, 80, 60, { { 2, 2, c_red }, { 77, 57, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIncludesLiftedChildOutsideRightToLeftParent()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]() { return CreateRightToLeftCanvas(-30, c_lifted); }, 130, 60,
        { { 2, 50, c_red }, { 97, 50, c_red }, { 82, 10, c_blue }, { 127, 10, c_blue } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIncludesPlainChildOutsideRightToLeftParent()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]() { return CreateRightToLeftCanvas(-30, c_flat); }, 130, 60,
        { { 2, 50, c_red }, { 97, 50, c_red }, { 82, 10, c_blue }, { 127, 10, c_blue } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncScalesRightToLeftElementToRequestedWidth()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]() { return CreateRightToLeftCanvas(0, c_flat); }, 200, 120,
        { { 2, 2, c_red }, { 97, 37, c_red }, { 103, 2, c_blue }, { 197, 37, c_blue }, { 197, 117, c_red } }, 200 /* requestedWidth */);
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIgnoresOwnTranslation()
{
    TestCleanupWrapper cleanup;
    VerifyCapture([]()
    {
        auto border = CreateBorder(100, 60, Microsoft::UI::Colors::Red, float3(10, 20, 0));
        border->CenterPoint = float3(50, 30, 0);
        border->Scale = float3(1.5f, 1.5f, 1);
        border->Rotation = 30;
        return border;
    }, 100, 60, { { 2, 2, c_red }, { 97, 57, c_red } });

    VerifyCapture([]()
    {
        auto canvas = CreateRightToLeftCanvas(0, c_flat);
        canvas->Translation = float3(10, 20, 0);
        return canvas;
    }, 100, 60, { { 2, 2, c_red }, { 47, 17, c_red }, { 53, 2, c_blue }, { 97, 17, c_blue }, { 97, 57, c_red } });
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncIgnoresOwnTranslationOfZoomedContent()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    xaml_controls::ScrollViewer^ scrollViewer = nullptr;
    xaml_controls::Border^ content = nullptr;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        content = CreateBorder(100, 60, Microsoft::UI::Colors::Red, float3(10, 20, 0));
        scrollViewer = ref new xaml_controls::ScrollViewer();
        scrollViewer->ZoomMode = xaml_controls::ZoomMode::Enabled;
        scrollViewer->Content = content;
        TestServices::WindowHelper->WindowContent = scrollViewer;
    }));
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        VERIFY_IS_TRUE(scrollViewer->ChangeView(nullptr, nullptr, 0.5f, true /* disableAnimation */));
    }));
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { VERIFY_ARE_EQUAL(0.5f, scrollViewer->ZoomFactor); }));

    const auto captured = CaptureElement(content, 100);
    VERIFY_ARE_EQUAL(100, captured->width);
    VERIFY_ARE_EQUAL(60, captured->height);
    captured->VerifyColor(2, 2, c_red);
    captured->VerifyColor(97, 57, c_red);
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncOfOpenAppBarWithTranslationIsNotShifted()
{
    TestCleanupWrapper cleanup;
    xaml_controls::AppBar^ appBar = nullptr;
    VerifyCapture([&appBar]()
    {
        // With its own template, the size and color of the AppBar do not depend on the default style.
        appBar = ref new xaml_controls::AppBar();
        appBar->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
            LR"(<ControlTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" TargetType="AppBar">
                    <Border Background="Red"/>
                </ControlTemplate>)"));
        appBar->Width = 100;
        appBar->Height = 60;
        appBar->IsSticky = true;
        appBar->Translation = float3(10, 20, 0);
        appBar->Loaded += ref new xaml::RoutedEventHandler([](Platform::Object^ sender, xaml::RoutedEventArgs^)
        {
            safe_cast<xaml_controls::AppBar^>(sender)->IsOpen = true;
        });
        return appBar;
    }, 100, 60, { { 2, 2, c_red }, { 97, 57, c_red } });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { VERIFY_IS_TRUE(appBar->IsOpen); }));
}

void RenderTargetBitmapSizingIntegrationTests::PixelBufferRejectsLengthChangeAndUnrenderedBitmapHasNoSize()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    auto state = std::make_shared<BitmapState>();
    auto release = wil::scope_exit([state]() { ReleaseBitmapState(state); });
    xaml_controls::Image^ image = nullptr;
    xaml_controls::Border^ border = nullptr;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto root = ref new xaml_controls::Canvas();
        state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
        image = ref new xaml_controls::Image();
        image->Stretch = xaml_media::Stretch::None;
        image->Source = state->bitmap;
        border = ref new xaml_controls::Border();
        border->Width = 40;
        border->Height = 30;
        border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        xaml_controls::Canvas::SetLeft(border, 100);
        root->Children->Append(image);
        root->Children->Append(border);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    // RenderTargetBitmap.PixelWidth/PixelHeight are not read before the first RenderAsync: their property getters
    // (CRenderTargetBitmap::PixelWidth/PixelHeight) call the implementation object that only RenderAsync creates,
    // without the null check GetPixelWidth has, and crash the process. Once fixed, also verify both are 0 here.
    double imageWidth = -1;
    double imageHeight = -1;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        imageWidth = image->ActualWidth;
        imageHeight = image->ActualHeight;
    }));
    LOG_OUTPUT(L"Unrendered: image %.1f x %.1f", imageWidth, imageHeight);
    VERIFY_ARE_EQUAL(0.0, imageWidth);
    VERIFY_ARE_EQUAL(0.0, imageHeight);

    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartRender(state, border); }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->renderHr));

    // The Image measures again once the bitmap has content.
    int pixelWidth = -1;
    int pixelHeight = -1;
    const ULONGLONG start = GetTickCount64();
    do
    {
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
        {
            imageWidth = image->ActualWidth;
            imageHeight = image->ActualHeight;
            pixelWidth = state->bitmap->PixelWidth;
            pixelHeight = state->bitmap->PixelHeight;
        }));
    } while ((imageWidth != 40.0 || imageHeight != 30.0) && GetTickCount64() - start < 5000);
    LOG_OUTPUT(L"Rendered: image %.1f x %.1f, bitmap %d x %d", imageWidth, imageHeight, pixelWidth, pixelHeight);
    VERIFY_ARE_EQUAL(40.0, imageWidth);
    VERIFY_ARE_EQUAL(30.0, imageHeight);
    VERIFY_ARE_EQUAL(40, pixelWidth);
    VERIFY_ARE_EQUAL(30, pixelHeight);

    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartGetPixels(state); }));
    VERIFY_IS_TRUE(WaitFor(state->pixelsDone, L"GetPixelsAsync"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->pixelsHr));
    VERIFY_IS_TRUE(state->completedHandlerReadBack, L"IAsyncOperation.Completed returns the handler that was set.");

    wsts::IBuffer^ buffer = state->buffer;
    VERIFY_IS_NOT_NULL(buffer);
    const unsigned int length = buffer->Length;
    LOG_OUTPUT(L"Length %u, Capacity %u", length, buffer->Capacity);
    VERIFY_ARE_EQUAL(40u * 30u * 4u, length);
    VERIFY_ARE_EQUAL(length, buffer->Capacity);
    VERIFY_IS_TRUE(IsNearColor(ReadPixel(buffer, 40, 20, 15), c_red));

    // Setting the same Length is allowed and changes nothing.
    buffer->Length = length;
    VERIFY_ARE_EQUAL(length, buffer->Length);

    // Any other Length is rejected; the buffer keeps its size.
    for (unsigned int other : { length + 4, length - 4, 0u })
    {
        HRESULT hr = S_OK;
        try
        {
            buffer->Length = other;
        }
        catch (Platform::Exception^ e)
        {
            hr = e->HResult;
        }
        LOG_OUTPUT(L"Length = %u -> 0x%08x", other, hr);
        VERIFY_ARE_EQUAL(E_FAIL, hr);
        VERIFY_ARE_EQUAL(length, buffer->Length);
        VERIFY_ARE_EQUAL(length, buffer->Capacity);
    }

    IInspectable* inspectable = reinterpret_cast<IInspectable*>(buffer);
    VERIFY_IS_TRUE(ListsIid(inspectable, __uuidof(wsts::IBuffer^)));
    VERIFY_IS_TRUE(ListsIid(inspectable, __uuidof(::Windows::Storage::Streams::IBufferByteAccess)));
}

void RenderTargetBitmapSizingIntegrationTests::GetPixelsAfterDeviceLostFailsUntilRerendered()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    auto state = std::make_shared<BitmapState>();
    auto release = wil::scope_exit([state]() { ReleaseBitmapState(state); });
    xaml_controls::Border^ border = nullptr;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto root = ref new xaml_controls::Canvas();
        state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
        border = ref new xaml_controls::Border();
        border->Width = 40;
        border->Height = 30;
        border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
        root->Children->Append(border);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartRender(state, border); }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->renderHr));

    TestServices::WindowHelper->SimulateDeviceLost();
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartGetPixels(state); }));
    VERIFY_IS_TRUE(WaitFor(state->pixelsDone, L"GetPixelsAsync after device lost"));
    const HRESULT lostHr = state->pixelsHr;
    const unsigned int lostLength = (state->buffer != nullptr) ? state->buffer->Length : 0;
    LOG_OUTPUT(L"GetPixelsAsync after device lost: 0x%08x, %u bytes", lostHr, lostLength);
    // The rendered content was lost with the device: the operation fails instead of returning pixels.
    VERIFY_ARE_EQUAL(E_FAIL, lostHr);
    VERIFY_ARE_EQUAL(0u, lostLength);

    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartRender(state, border); }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync after device lost"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->renderHr));
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartGetPixels(state); }));
    VERIFY_IS_TRUE(WaitFor(state->pixelsDone, L"GetPixelsAsync after re-render"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->pixelsHr));
    VERIFY_IS_NOT_NULL(state->buffer);
    VERIFY_ARE_EQUAL(40u * 30u * 4u, state->buffer->Length);
    VERIFY_IS_TRUE(IsNearColor(ReadPixel(state->buffer, 40, 20, 15), c_blue));
}

void RenderTargetBitmapSizingIntegrationTests::PublicApiCallEventsReportImagingApiResults()
{
    TestCleanupWrapper cleanup;

    auto state = std::make_shared<BitmapState>();
    auto release = wil::scope_exit([state]() { ReleaseBitmapState(state); });
    xaml_controls::Border^ border = nullptr;
    xaml_imaging::WriteableBitmap^ writeableBitmap = nullptr;
    auto releaseBitmap = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { writeableBitmap = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto root = ref new xaml_controls::Canvas();
        state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
        writeableBitmap = ref new xaml_imaging::WriteableBitmap(4, 4);
        border = ref new xaml_controls::Border();
        border->Width = 20;
        border->Height = 20;
        border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        root->Children->Append(border);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    // Each generated method writes a PublicApiCall start event (HR 0) before it runs and a stop event with its HRESULT
    // when it returns. Other XAML activity writes PublicApiCall events too, so events are matched by name and HR; the
    // successful calls are matched by their stop event, whose HR is the HRESULT the call returned.
    TraceConsumerSession traceSession(WINDOWS_UI_XAML_ETW_PROVIDER);
    TraceConsumer::EnableTracingByEventId(ApiFunctionCallStart_value);

    VERIFY_IS_TRUE(ObservePublicApiCall(L"RenderAsync", PublicApiCallStopCriteria(L"RenderTargetBitmap_RenderAsync", S_OK), [&]()
    {
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartRender(state, border); }));
    }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->renderHr));

    VERIFY_IS_TRUE(ObservePublicApiCall(L"RenderAsync with a size", PublicApiCallStopCriteria(L"RenderTargetBitmap_RenderToSizeAsync", S_OK), [&]()
    {
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartRender(state, border, 10, 10); }));
    }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync with a size"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->renderHr));

    VERIFY_IS_TRUE(ObservePublicApiCall(L"GetPixelsAsync", PublicApiCallStopCriteria(L"RenderTargetBitmap_GetPixelsAsync", S_OK), [&]()
    {
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { StartGetPixels(state); }));
    }));
    VERIFY_IS_TRUE(WaitFor(state->pixelsDone, L"GetPixelsAsync"));
    VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(state->pixelsHr));
    VERIFY_IS_NOT_NULL(state->buffer);
    VERIFY_ARE_EQUAL(10u * 10u * 4u, state->buffer->Length);

    VERIFY_IS_TRUE(ObservePublicApiCall(L"Invalidate", PublicApiCallStopCriteria(L"WriteableBitmap_Invalidate", S_OK), [&]()
    {
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { writeableBitmap->Invalidate(); }));
    }));

    // From a thread without XAML the call fails with RPC_E_WRONG_THREAD. (Its PublicApiCall stop event is not awaited: the
    // ETW waiter fails with 0x80073A9D for that event in instrumented coverage runs, and it covers no other code.)
    HRESULT offThreadHr = S_OK;
    try
    {
        writeableBitmap->Invalidate();
    }
    catch (Platform::Exception^ e)
    {
        offThreadHr = e->HResult;
    }
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadHr);
}

void RenderTargetBitmapSizingIntegrationTests::RenderAsyncFailsWhenElementCollapsesBeforeItRenders()
{
    namespace xaml_anim = Microsoft::UI::Xaml::Media::Animation;
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    auto state = std::make_shared<BitmapState>();
    auto release = wil::scope_exit([state]() { ReleaseBitmapState(state); });
    xaml_controls::Border^ target = nullptr;
    xaml_controls::Border^ trigger = nullptr;
    xaml_anim::Storyboard^ collapse = nullptr;
    wf::EventRegistrationToken sizeChangedToken{};
    auto detach = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (trigger != nullptr && sizeChangedToken.Value != 0)
            {
                trigger->SizeChanged -= sizeChangedToken;
            }
            if (collapse != nullptr)
            {
                collapse->Stop();
            }
            collapse = nullptr;
            trigger = nullptr;
            target = nullptr;
        });
    });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto root = ref new xaml_controls::Canvas();
        state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
        target = ref new xaml_controls::Border();
        target->Width = 40;
        target->Height = 30;
        target->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        trigger = ref new xaml_controls::Border();
        trigger->Width = 20;
        trigger->Height = 20;
        xaml_controls::Canvas::SetLeft(trigger, 100);
        root->Children->Append(target);
        root->Children->Append(trigger);

        // A storyboard that collapses the target as soon as it is ticked.
        auto frames = ref new xaml_anim::ObjectAnimationUsingKeyFrames();
        auto frame = ref new xaml_anim::DiscreteObjectKeyFrame();
        frame->KeyTime = xaml_anim::KeyTimeHelper::FromTimeSpan(wf::TimeSpan{ 0 });
        frame->Value = xaml::Visibility::Collapsed;
        frames->KeyFrames->Append(frame);
        xaml_anim::Storyboard::SetTarget(frames, target);
        xaml_anim::Storyboard::SetTargetProperty(frames, L"Visibility");
        collapse = ref new xaml_anim::Storyboard();
        collapse->Children->Append(frames);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    // During the next layout pass the SizeChanged handler requests the capture of the still visible target and begins the
    // storyboard: the capture is picked up in that frame, but the storyboard collapses the target before it is rendered.
    auto fired = std::make_shared<std::atomic<int>>(0);
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto targetCopy = target;
        auto collapseCopy = collapse;
        sizeChangedToken = trigger->SizeChanged += ref new xaml::SizeChangedEventHandler([state, targetCopy, collapseCopy, fired](Platform::Object^, xaml::SizeChangedEventArgs^)
        {
            if (fired->fetch_add(1) == 0)
            {
                StartRender(state, targetCopy);
                collapseCopy->Begin();
            }
        });
        trigger->Width = 50;
    }));
    VERIFY_IS_TRUE(WaitFor(state->renderDone, L"RenderAsync of the target collapsed in the same frame"));
    const HRESULT collapsedHr = state->renderHr;
    xaml::Visibility visibility = xaml::Visibility::Visible;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { visibility = target->Visibility; }));
    LOG_OUTPUT(L"SizeChanged raised %d time(s); RenderAsync returned 0x%08x; target visibility %d", fired->load(), collapsedHr, static_cast<int>(visibility));
    VERIFY_IS_GREATER_THAN_OR_EQUAL(fired->load(), 1);
    VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, visibility);
    VERIFY_ARE_EQUAL(E_FAIL, collapsedHr);

    // Stopping the storyboard restores the target, which can be captured again.
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { collapse->Stop(); }));
    TestServices::WindowHelper->WaitForIdle();
    RenderCaptureResult capture;
    VERIFY_IS_TRUE(TryCaptureElement(target, &capture));
    VERIFY_SUCCEEDED(capture.hr);
    VERIFY_ARE_EQUAL(40, capture.width);
    VERIFY_ARE_EQUAL(30, capture.height);
    uint32_t center = 0;
    memcpy(&center, capture.bgra.data() + (static_cast<size_t>(15) * capture.width + 20) * 4, sizeof(center));
    VERIFY_IS_TRUE(IsNearColor(center, c_red));
}

} } } } } }
