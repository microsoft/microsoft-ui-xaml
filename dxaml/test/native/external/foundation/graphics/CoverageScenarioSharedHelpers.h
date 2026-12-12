// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "GraphicsCoverageTestHelpers.h"
#include <DisableErrorReportingScopeGuard.h>
#include <GuardedUIThreadHelpers.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <functional>
#include <vector>
#include <wrl.h>

// Scenario helpers shared by the graphics coverage tests: a TimeSpan from ticks, the HRESULT of a throwing call, and the
// scrolled VirtualSurfaceImageSource scene that checks the visible bounds reported to the image sources.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

inline wf::TimeSpan Ticks(int64 ticks)
{
    wf::TimeSpan span;
    span.Duration = ticks;
    return span;
}

// Runs op and returns the HRESULT of the exception it threw, or S_OK. Call on the thread that owns the objects.
inline HRESULT HResultOf(const std::function<void()>& op)
{
    HRESULT hr = S_OK;
    Common::DisableErrorReportingScopeGuard disableErrors;
    try
    {
        op();
    }
    catch (Platform::Exception^ e)
    {
        hr = e->HResult;
    }
    return hr;
}

// Shows VirtualSurfaceImageSources of 2000x2000 painted by ImageBrushes inside a 2000x2000 canvas in a 200x200 scroll viewer,
// and verifies that every source is told the visible part of the canvas: the viewport at the origin first, and the viewport
// at the scroll offset after scrolling. populate (UI thread) attaches the brushes, one per source, to the canvas, which
// must stay at its size of 2000x2000 at the origin of the scroll viewer.
inline void VerifyVirtualSurfaceImageSourcesReportVisibleBounds(
    int sourceCount,
    const std::function<void(xaml_controls::Canvas^ content, const std::vector<xaml_media::ImageBrush^>& brushes)>& populate)
{
    using Common::Guarded::RunOnUIThread;
    const auto& wh = test_infra::TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

    const int c_size = 2000;
    const int c_viewport = 200;
    const double c_offset = 300;

    xaml_controls::ScrollViewer^ scrollViewer = nullptr;
    std::vector<xaml_imaging::VirtualSurfaceImageSource^> sources;
    std::vector<Microsoft::WRL::ComPtr<IVirtualSurfaceImageSourceNative>> natives;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            natives.clear();
            sources.clear();
            scrollViewer = nullptr;
            wh->WindowContent = nullptr;
        });
    });

    // The first failed QueryInterface, if any: later sources must not hide it.
    HRESULT queryResult = S_OK;
    RunOnUIThread([&]()
    {
        std::vector<xaml_media::ImageBrush^> brushes;
        for (int i = 0; i < sourceCount; ++i)
        {
            auto source = ref new xaml_imaging::VirtualSurfaceImageSource(c_size, c_size);
            Microsoft::WRL::ComPtr<IVirtualSurfaceImageSourceNative> native;
            const HRESULT queried = reinterpret_cast<IUnknown*>(source)->QueryInterface(IID_PPV_ARGS(&native));
            if (SUCCEEDED(queryResult))
            {
                queryResult = queried;
            }
            sources.push_back(source);
            natives.push_back(native);

            auto brush = ref new xaml_media::ImageBrush();
            brush->ImageSource = source;
            brushes.push_back(brush);
        }

        auto content = ref new xaml_controls::Canvas();
        content->Width = c_size;
        content->Height = c_size;
        populate(content, brushes);

        scrollViewer = ref new xaml_controls::ScrollViewer();
        scrollViewer->Width = c_viewport;
        scrollViewer->Height = c_viewport;
        scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Enabled;
        scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Enabled;
        scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        scrollViewer->Content = content;
        wh->WindowContent = scrollViewer;
    });
    VERIFY_SUCCEEDED(queryResult);
    wh->WaitForIdle();
    VERIFY_ARE_EQUAL(static_cast<size_t>(sourceCount), natives.size());
    for (int i = 0; i < sourceCount; ++i)
    {
        VERIFY_IS_NOT_NULL(natives[i].Get());
    }

    auto verifyVisibleBounds = [&](const wchar_t* phase, const RECT& expected)
    {
        for (int i = 0; i < sourceCount; ++i)
        {
            RECT visible = {};
            HRESULT hr = E_FAIL;
            RunOnUIThread([&]()
            {
                hr = natives[i]->GetVisibleBounds(&visible);
            });
            LOG_OUTPUT(L"%s, source %d: visible bounds {%d, %d, %d, %d}, expected {%d, %d, %d, %d}", phase, i,
                visible.left, visible.top, visible.right, visible.bottom, expected.left, expected.top, expected.right, expected.bottom);
            VERIFY_SUCCEEDED(hr);
            VERIFY_ARE_EQUAL(expected.left, visible.left);
            VERIFY_ARE_EQUAL(expected.top, visible.top);
            VERIFY_ARE_EQUAL(expected.right, visible.right);
            VERIFY_ARE_EQUAL(expected.bottom, visible.bottom);
        }
    };

    verifyVisibleBounds(L"Unscrolled", { 0, 0, c_viewport, c_viewport });

    RunOnUIThread([&]()
    {
        scrollViewer->ChangeView(c_offset, c_offset, nullptr, true /*disableAnimation*/);
    });
    wh->WaitForIdle();
    double horizontalOffset = 0;
    double verticalOffset = 0;
    RunOnUIThread([&]()
    {
        horizontalOffset = scrollViewer->HorizontalOffset;
        verticalOffset = scrollViewer->VerticalOffset;
    });
    VERIFY_ARE_EQUAL(c_offset, horizontalOffset);
    VERIFY_ARE_EQUAL(c_offset, verticalOffset);
    const int offset = static_cast<int>(c_offset);
    verifyVisibleBounds(L"Scrolled", { offset, offset, offset + c_viewport, offset + c_viewport });
}

} } } } } }
