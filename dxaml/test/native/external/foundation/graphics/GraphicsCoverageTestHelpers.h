// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <atomic>
#include <chrono>
#include <collection.h>
#include <memory>
#include <vector>
#include <TestEvent.h>
#include <XamlTailored.h>
#include <ControlHelper.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

inline bool ContainsElement(::Windows::Foundation::Collections::IIterable<xaml::UIElement^>^ elements, xaml::UIElement^ element)
{
    for (xaml::UIElement^ candidate : elements)
    {
        if (Common::ControlHelper::AreSameObject(candidate, element))
        {
            return true;
        }
    }
    return false;
}

// Signaled on the UI thread when a BitmapImage opens or fails. The handlers hold only this shared state, so they may
// outlive the test.
struct ImageLoadState
{
    std::shared_ptr<Common::Event> done = std::make_shared<Common::Event>();
    std::atomic<bool> opened{ false };
    std::atomic<bool> failed{ false };
};

// Called on the UI thread.
inline xaml_imaging::BitmapImage^ CreateObservedBitmapImage(const std::shared_ptr<ImageLoadState>& state)
{
    auto bitmap = ref new xaml_imaging::BitmapImage();
    bitmap->ImageOpened += ref new xaml::RoutedEventHandler([state](Platform::Object^, xaml::RoutedEventArgs^)
    {
        state->opened = true;
        state->done->Set();
    });
    bitmap->ImageFailed += ref new xaml::ExceptionRoutedEventHandler([state](Platform::Object^, xaml::ExceptionRoutedEventArgs^ args)
    {
        LOG_OUTPUT(L"ImageFailed: %s", args->ErrorMessage->Data());
        state->failed = true;
        state->done->Set();
    });
    return bitmap;
}

// Waits for ImageOpened or ImageFailed and verifies the image opened.
inline bool WaitForImageOpened(const std::shared_ptr<ImageLoadState>& state)
{
    state->done->WaitForDefault();
    const bool opened = state->opened.load();
    const bool failed = state->failed.load();
    LOG_OUTPUT(L"Image opened: %d, failed: %d.", opened ? 1 : 0, failed ? 1 : 0);
    VERIFY_IS_FALSE(failed);
    VERIFY_IS_TRUE(opened);
    return opened && !failed;
}

// Releases test-owned XAML objects on the UI thread; a failure is logged instead of escaping a cleanup path.
template <typename TRelease>
void ReleaseOnUIThread(TRelease release)
{
    try
    {
        Common::RunOnUIThread(release);
    }
    catch (...)
    {
        LOG_OUTPUT(L"Releasing test objects on the UI thread failed.");
    }
}

// Compares two ARGB/BGRA colors channel by channel.
inline bool IsNearColor(uint32_t actual, uint32_t expected, int tolerance = 12)
{
    for (int shift = 0; shift < 32; shift += 8)
    {
        if (abs(static_cast<int>((actual >> shift) & 0xFF) - static_cast<int>((expected >> shift) & 0xFF)) > tolerance)
        {
            return false;
        }
    }
    return true;
}

// Result of a RenderTargetBitmap capture: BGRA bytes, premultiplied, row-major.
struct RenderCaptureResult
{
    HRESULT hr = E_PENDING;
    int width = 0;
    int height = 0;
    std::vector<BYTE> bgra;
};

namespace RenderCaptureDetails
{
    // Owned by the completion handlers. The bitmap is only created, used and released on the UI thread, and it
    // stays alive until its async operations have completed, even if the caller stopped waiting.
    struct State
    {
        xaml_imaging::RenderTargetBitmap^ bitmap = nullptr;
        Microsoft::UI::Dispatching::DispatcherQueue^ uiQueue = nullptr;
        std::shared_ptr<Common::Event> done = std::make_shared<Common::Event>();
        RenderCaptureResult result;
    };

    // Any thread: records the outcome, queues the release of the bitmap to the UI thread and signals the caller.
    inline void Finish(const std::shared_ptr<State>& state, HRESULT hr)
    {
        state->result.hr = hr;
        state->uiQueue->TryEnqueue(ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([state]()
        {
            state->bitmap = nullptr;
        }));
        state->done->Set();
    }

    // UI thread.
    inline void StartGetPixels(const std::shared_ptr<State>& state)
    {
        try
        {
            state->result.width = state->bitmap->PixelWidth;
            state->result.height = state->bitmap->PixelHeight;
            state->bitmap->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<wsts::IBuffer^>(
                [state](wf::IAsyncOperation<wsts::IBuffer^>^ operation, wf::AsyncStatus status)
            {
                HRESULT hr = (status == wf::AsyncStatus::Error) ? operation->ErrorCode.Value : E_ABORT;
                if (status == wf::AsyncStatus::Completed)
                {
                    try
                    {
                        wsts::IBuffer^ buffer = operation->GetResults();
                        state->result.bgra.resize(buffer->Length);
                        if (!state->result.bgra.empty())
                        {
                            wsts::DataReader::FromBuffer(buffer)->ReadBytes(
                                Platform::ArrayReference<BYTE>(state->result.bgra.data(), static_cast<unsigned int>(state->result.bgra.size())));
                        }
                        hr = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        hr = e->HResult;
                    }
                }
                Finish(state, hr);
            });
        }
        catch (Platform::Exception^ e)
        {
            Finish(state, e->HResult);
        }
    }
}

// Renders element with a RenderTargetBitmap and reads its pixels. Returns false if the capture did not finish within
// the timeout; then the pending operations keep the bitmap alive and release it on the UI thread when they complete.
// requestedWidth 0 renders at the element's size.
inline bool TryCaptureElement(xaml::UIElement^ element, RenderCaptureResult* result, std::chrono::milliseconds timeout = std::chrono::milliseconds(15000), int requestedWidth = 0)
{
    auto state = std::make_shared<RenderCaptureDetails::State>();
    Common::RunOnUIThread([&]()
    {
        state->uiQueue = test_infra::TestServices::WindowHelper->CurrentDispatcher;
        try
        {
            state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
            wf::IAsyncAction^ renderAction = (requestedWidth == 0) ? state->bitmap->RenderAsync(element) : state->bitmap->RenderAsync(element, requestedWidth, 0);
            renderAction->Completed = ref new wf::AsyncActionCompletedHandler(
                [state](wf::IAsyncAction^ action, wf::AsyncStatus status)
            {
                if (status != wf::AsyncStatus::Completed)
                {
                    RenderCaptureDetails::Finish(state, status == wf::AsyncStatus::Error ? action->ErrorCode.Value : E_ABORT);
                }
                else if (!state->uiQueue->TryEnqueue(ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([state]()
                    {
                        RenderCaptureDetails::StartGetPixels(state);
                    })))
                {
                    RenderCaptureDetails::Finish(state, E_ABORT);
                }
            });
        }
        catch (Platform::Exception^ e)
        {
            RenderCaptureDetails::Finish(state, e->HResult);
        }
    });

    if (!state->done->WaitForNoThrow(timeout))
    {
        LOG_OUTPUT(L"RenderTargetBitmap capture did not complete in time.");
        return false;
    }
    *result = state->result;
    return true;
}

// Pixels captured with RenderTargetBitmap (BGRA as little-endian uint32), looked up in logical coordinates.
struct CapturedPixels
{
    int width = 0;
    int height = 0;
    double scale = 1.0;
    std::vector<uint32_t> pixels;

    uint32_t At(double x, double y) const
    {
        const int px = static_cast<int>(x * scale);
        const int py = static_cast<int>(y * scale);
        const bool inside = px >= 0 && py >= 0 && px < width && py < height &&
            static_cast<size_t>(py) * width + px < pixels.size();
        if (!inside)
        {
            LOG_OUTPUT(L"Pixel (%.1f, %.1f) is outside the %d x %d capture", x, y, width, height);
        }
        VERIFY_IS_TRUE(inside);
        return inside ? pixels[static_cast<size_t>(py) * width + px] : 0;
    }

    void VerifyColor(double x, double y, uint32_t expected) const
    {
        const uint32_t actual = At(x, y);
        LOG_OUTPUT(L"Pixel (%.1f, %.1f) = %08x, expected %08x", x, y, actual, expected);
        VERIFY_IS_TRUE(IsNearColor(actual, expected));
    }
};

// Captures element; logicalWidth converts logical coordinates to capture pixels. The capture is empty (0 x 0) while element
// has nothing to draw, for example an image that isn't decoded yet.
inline std::shared_ptr<CapturedPixels> CaptureElementOrNothing(xaml::UIElement^ element, double logicalWidth)
{
    auto captured = std::make_shared<CapturedPixels>();
    RenderCaptureResult capture;
    VERIFY_IS_TRUE(TryCaptureElement(element, &capture));
    VERIFY_SUCCEEDED(capture.hr);
    captured->width = capture.width;
    captured->height = capture.height;
    captured->pixels.resize(capture.bgra.size() / 4);
    if (!captured->pixels.empty())
    {
        memcpy(captured->pixels.data(), capture.bgra.data(), captured->pixels.size() * 4);
    }
    captured->scale = captured->width / logicalWidth;
    LOG_OUTPUT(L"Captured %d x %d pixels", captured->width, captured->height);
    return captured;
}

// Like CaptureElementOrNothing, but element must have drawn something.
inline std::shared_ptr<CapturedPixels> CaptureElement(xaml::UIElement^ element, double logicalWidth)
{
    auto captured = CaptureElementOrNothing(element, logicalWidth);
    VERIFY_IS_TRUE(captured->width > 0 && captured->height > 0);
    return captured;
}

// Decode and present are asynchronous: captures until element draws something and ready(pixel at (x, y)) holds, for at most
// timeoutMs, and returns the last capture. ready is called synchronously on the calling thread.
template <typename Ready>
std::shared_ptr<CapturedPixels> CaptureElementWhen(xaml::UIElement^ element, double logicalWidth, double x, double y, const Ready& ready, ULONGLONG timeoutMs = 3000)
{
    const ULONGLONG start = GetTickCount64();
    auto isReady = [&](const CapturedPixels& capture)
    {
        return capture.width > 0 && capture.height > 0 && ready(capture.At(x, y));
    };
    auto captured = CaptureElementOrNothing(element, logicalWidth);
    while (!isReady(*captured) && GetTickCount64() - start < timeoutMs)
    {
        Sleep(50);
        captured = CaptureElementOrNothing(element, logicalWidth);
    }
    VERIFY_IS_TRUE(captured->width > 0 && captured->height > 0);
    LOG_OUTPUT(L"Pixel (%.1f, %.1f) = %08x after %llu ms", x, y, captured->At(x, y), GetTickCount64() - start);
    return captured;
}

inline bool IsOpaque(uint32_t color)
{
    return (color >> 24) == 0xFF;
}

} } } } } }
