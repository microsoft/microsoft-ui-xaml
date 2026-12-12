// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreServicesRenderingIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <ControlHelper.h>
#include <IslandCoreTestHelpers.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <wrl/implements.h>
#include <algorithm>
#include <functional>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace WEX::Logging;
using namespace IslandCoreTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace CoreServicesRenderingDetail
{
    // Purple XamlCompositionBrushBase whose Refresh() re-sets CompositionBrush, which marks the brush dirty for rendering.
    ref class RefreshablePurpleBrush sealed : public xaml_media::XamlCompositionBrushBase
    {
    public:
        void Refresh()
        {
            CompositionBrush = m_brush;
        }

    protected:
        void OnConnected() override
        {
            if (m_brush == nullptr)
            {
                m_brush = xaml_media::CompositionTarget::GetCompositorForCurrentThread()->CreateColorBrush(Microsoft::UI::Colors::Purple);
            }
            CompositionBrush = m_brush;
        }

        void OnDisconnected() override
        {
            CompositionBrush = nullptr;
            delete m_brush; // IClosable::Close
            m_brush = nullptr;
        }

    private:
        Microsoft::UI::Composition::CompositionBrush^ m_brush = nullptr;
    };
}

namespace
{
    // BGRA8 pixels read as little-endian 0xAARRGGBB.
    constexpr uint32_t c_black = 0xFF000000;
    constexpr uint32_t c_white = 0xFFFFFFFF;
    constexpr uint32_t c_red = 0xFFFF0000;
    constexpr uint32_t c_purple = 0xFF800080;
    constexpr uint32_t c_lime = 0xFF00FF00;

    // HighContrastTheme::Test palette (ThemingHelper::GetHighContrastPalette): every system color is distinct.
    constexpr uint32_t c_hcWindowText = 0xFFFF7F00;
    constexpr uint32_t c_hcHotlight = 0xFFFFFF00;
    constexpr uint32_t c_hcGrayText = 0xFF8080FF;
    constexpr uint32_t c_hcHighlight = 0xFFFF0066;
    constexpr uint32_t c_hcWindow = 0xFF00007F;

    constexpr ULONGLONG c_ageFreeSafeMs = 1900; // VSIS frees off-screen tiles older than ~2 s regardless of the cache budget.

    // Decode and text rasterization are asynchronous: capture until the predicate holds (bounded), return the last capture.
    PixelCapture CaptureUntil(xaml::UIElement^ element, const std::function<bool(const PixelCapture&)>& isReady)
    {
        PixelCapture capture;
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            capture = CapturePixels(element);
            if (capture.succeeded && isReady(capture))
            {
                break;
            }
            Sleep(100);
        }
        return capture;
    }

    void LogColors(const wchar_t* name, const PixelCapture& capture)
    {
        LOG_OUTPUT(L"%s: %dx%d red=%zu hotlight=%zu windowText=%zu grayText=%zu highlight=%zu window=%zu", name, capture.width, capture.height,
            capture.CountOf(c_red), capture.CountOf(c_hcHotlight), capture.CountOf(c_hcWindowText), capture.CountOf(c_hcGrayText),
            capture.CountOf(c_hcHighlight), capture.CountOf(c_hcWindow));
    }

    auto MakeHighContrastRestorer()
    {
        return wil::scope_exit([]()
        {
            try
            {
                TestServices::ThemingHelper->HighContrastTheme = HighContrastTheme::None;
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring high contrast failed.");
            }
        });
    }

    xaml::FrameworkElement^ FindElement(xaml::FrameworkElement^ root, Platform::String^ name)
    {
        return dynamic_cast<xaml::FrameworkElement^>(root->FindName(name));
    }

    // ---- VirtualSurfaceImageSource harness ----

    enum class DrawPolicy
    {
        AllRequested,   // draw every requested rect
        VisibleOnly,    // draw only the part of a requested rect that is currently visible
    };

    struct UpdateRequest
    {
        ULONGLONG tick = 0;
        std::vector<RECT> rects;
    };

    HRESULT FillRect(IVirtualSurfaceImageSourceNative* vsis, ID2D1DeviceContext* context, const RECT& rect, const D2D1::ColorF& color)
    {
        POINT offset{};
        Microsoft::WRL::ComPtr<IDXGISurface> surface;
        HRESULT hr = vsis->BeginDraw(rect, &surface, &offset);
        if (FAILED(hr))
        {
            return hr;
        }
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        hr = context->CreateBitmapFromDxgiSurface(surface.Get(), nullptr, &bitmap);
        if (SUCCEEDED(hr))
        {
            context->SetTarget(bitmap.Get());
            context->BeginDraw();
            context->Clear(color);
            hr = context->EndDraw();
            context->SetTarget(nullptr);
        }
        const HRESULT endHr = vsis->EndDraw();
        return FAILED(hr) ? hr : endHr;
    }

    // Records every UpdatesNeeded callback (UI thread) and draws according to the policy. Only touched on the UI thread.
    class VsisUpdateRecorder : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IVirtualSurfaceUpdatesCallbackNative>
    {
    public:
        VsisUpdateRecorder(IVirtualSurfaceImageSourceNative* vsis, ID2D1DeviceContext* context)
            : m_vsisNoRef(vsis), m_context(context)
        {
        }

        IFACEMETHODIMP UpdatesNeeded() override
        {
            UpdateRequest request;
            request.tick = GetTickCount64();
            DWORD count = 0;
            HRESULT hr = m_vsisNoRef->GetUpdateRectCount(&count);
            if (SUCCEEDED(hr) && count > 0)
            {
                request.rects.resize(count);
                hr = m_vsisNoRef->GetUpdateRects(request.rects.data(), count);
            }
            RECT visible{};
            if (SUCCEEDED(hr) && policy == DrawPolicy::VisibleOnly)
            {
                hr = m_vsisNoRef->GetVisibleBounds(&visible);
            }
            for (size_t i = 0; SUCCEEDED(hr) && i < request.rects.size(); ++i)
            {
                RECT target = request.rects[i];
                if (policy == DrawPolicy::VisibleOnly && !::IntersectRect(&target, &request.rects[i], &visible))
                {
                    continue;
                }
                hr = FillRect(m_vsisNoRef, m_context.Get(), target, D2D1::ColorF(D2D1::ColorF::SeaGreen));
            }
            if (FAILED(hr))
            {
                failure = hr;
            }
            requests.push_back(std::move(request));
            return S_OK;
        }

        DrawPolicy policy = DrawPolicy::AllRequested;
        HRESULT failure = S_OK;
        std::vector<UpdateRequest> requests;

    private:
        IVirtualSurfaceImageSourceNative* m_vsisNoRef; // the VSIS owns this callback
        Microsoft::WRL::ComPtr<ID2D1DeviceContext> m_context;
    };

    struct VsisScene
    {
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_media::Imaging::VirtualSurfaceImageSource^ vsis = nullptr;
        Microsoft::WRL::ComPtr<IVirtualSurfaceImageSourceNative> native;
        Microsoft::WRL::ComPtr<ID2D1DeviceContext> context;
        Microsoft::WRL::ComPtr<VsisUpdateRecorder> recorder;
        HRESULT setupResult = E_PENDING;
    };

    HRESULT CreateDrawingContext(IDXGIDevice** dxgiDevice, ID2D1DeviceContext** context)
    {
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
        Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, &d3dDevice, nullptr, nullptr);
        if (FAILED(hr))
        {
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, &d3dDevice, nullptr, nullptr);
        }
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
        Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice;
        if (SUCCEEDED(hr)) { hr = d3dDevice.As(&dxgi); }
        if (SUCCEEDED(hr)) { hr = D2D1CreateDevice(dxgi.Get(), nullptr, &d2dDevice); }
        if (SUCCEEDED(hr)) { hr = d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, context); }
        if (SUCCEEDED(hr)) { *dxgiDevice = dxgi.Detach(); }
        return hr;
    }

    // A 300x300 ScrollViewer whose content is a surfaceSize x surfaceSize Canvas painted by a VSIS (one surface pixel per DIP).
    void LoadVsisScene(VsisScene& scene, int surfaceSize)
    {
        RunOnUIThread([&]()
        {
            auto canvas = ref new xaml_controls::Canvas();
            canvas->Width = surfaceSize;
            canvas->Height = surfaceSize;
            scene.vsis = ref new xaml_media::Imaging::VirtualSurfaceImageSource(surfaceSize, surfaceSize);
            auto brush = ref new xaml_media::ImageBrush();
            brush->ImageSource = scene.vsis;
            canvas->Background = brush;

            scene.scrollViewer = ref new xaml_controls::ScrollViewer();
            scene.scrollViewer->Width = 300;
            scene.scrollViewer->Height = 300;
            scene.scrollViewer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scene.scrollViewer->VerticalAlignment = xaml::VerticalAlignment::Top;
            scene.scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
            scene.scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
            scene.scrollViewer->Content = canvas;

            Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
            HRESULT hr = reinterpret_cast<IUnknown*>(scene.vsis)->QueryInterface(IID_PPV_ARGS(&scene.native));
            if (SUCCEEDED(hr)) { hr = CreateDrawingContext(&dxgi, &scene.context); }
            if (SUCCEEDED(hr)) { hr = scene.native->SetDevice(dxgi.Get()); }
            if (SUCCEEDED(hr))
            {
                scene.recorder = Microsoft::WRL::Make<VsisUpdateRecorder>(scene.native.Get(), scene.context.Get());
                hr = scene.recorder ? scene.native->RegisterForUpdatesNeeded(scene.recorder.Get()) : E_OUTOFMEMORY;
            }
            scene.setupResult = hr;
            TestServices::WindowHelper->WindowContent = scene.scrollViewer;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void ReleaseVsisSceneNoThrow(VsisScene& scene)
    {
        try
        {
            RunOnUIThread([&]()
            {
                if (scene.native)
                {
                    scene.native->RegisterForUpdatesNeeded(nullptr);
                }
                TestServices::WindowHelper->WindowContent = nullptr;
                scene.recorder = nullptr;
                scene.native = nullptr;
                scene.context = nullptr;
                scene.vsis = nullptr;
                scene.scrollViewer = nullptr;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Cleanup: releasing the VSIS scene failed.");
        }
    }

    // Scrolls without animation, waits for idle and returns the requests recorded since the scroll plus the visible bounds.
    std::vector<UpdateRequest> ScrollAndCollect(VsisScene& scene, double x, double y, RECT* visible, ULONGLONG* settledTick)
    {
        bool accepted = false;
        RunOnUIThread([&]()
        {
            scene.recorder->requests.clear();
            accepted = scene.scrollViewer->ChangeView(ref new Platform::Box<double>(x), ref new Platform::Box<double>(y), nullptr, true);
        });
        VERIFY_IS_TRUE(accepted);
        TestServices::WindowHelper->WaitForIdle();

        std::vector<UpdateRequest> requests;
        double horizontal = -1;
        double vertical = -1;
        HRESULT boundsResult = E_PENDING;
        RunOnUIThread([&]()
        {
            requests = scene.recorder->requests;
            horizontal = scene.scrollViewer->HorizontalOffset;
            vertical = scene.scrollViewer->VerticalOffset;
            boundsResult = scene.native->GetVisibleBounds(visible);
            *settledTick = GetTickCount64();
        });
        VERIFY_SUCCEEDED(boundsResult);
        VERIFY_ARE_EQUAL(x, horizontal);
        VERIFY_ARE_EQUAL(y, vertical);
        LOG_OUTPUT(L"Scrolled to (%d,%d): visible [%d,%d)-[%d,%d), %zu UpdatesNeeded callbacks", static_cast<int>(x), static_cast<int>(y),
            visible->left, visible->top, visible->right, visible->bottom, requests.size());
        return requests;
    }

    LONG MinLeft(const UpdateRequest& request)
    {
        LONG value = LONG_MAX;
        for (const auto& rect : request.rects) { value = (std::min)(value, rect.left); }
        return value;
    }

    LONG MinTop(const UpdateRequest& request)
    {
        LONG value = LONG_MAX;
        for (const auto& rect : request.rects) { value = (std::min)(value, rect.top); }
        return value;
    }

    // Sample coordinates every 25 px from 'begin' plus the last one (end - 1).
    std::vector<LONG> Samples(LONG begin, LONG end)
    {
        std::vector<LONG> samples;
        for (LONG v = begin; v < end; v += 25)
        {
            samples.push_back(v);
        }
        if (end > begin)
        {
            samples.push_back(end - 1);
        }
        return samples;
    }

    // True if every sample point of a non-empty 'area' lies in one of the request's rects.
    bool Covers(const UpdateRequest& request, const RECT& area)
    {
        if (area.right <= area.left || area.bottom <= area.top)
        {
            return false;
        }
        for (LONG y : Samples(area.top, area.bottom))
        {
            for (LONG x : Samples(area.left, area.right))
            {
                const POINT point{ x, y };
                if (!std::any_of(request.rects.begin(), request.rects.end(), [&](const RECT& r) { return ::PtInRect(&r, point) != FALSE; }))
                {
                    LOG_OUTPUT(L"Point (%d,%d) of the visible area was not requested.", x, y);
                    return false;
                }
            }
        }
        return true;
    }

    struct OffscreenCacheResult
    {
        bool reRequested = false;
        ULONGLONG requestAfterPaintMs = 0;
        ULONGLONG lastCheckAfterPaintMs = 0;
    };

    // Draws the whole surface, then scrolls to far positions and reports whether any already drawn area is requested again.
    OffscreenCacheResult RunOffscreenCacheScenario(int surfaceSize, bool tryOtherCorners)
    {
        VsisScene scene;
        auto release = wil::scope_exit([&]() { ReleaseVsisSceneNoThrow(scene); });
        LoadVsisScene(scene, surfaceSize);
        VERIFY_SUCCEEDED(scene.setupResult);

        HRESULT paintResult = S_OK;
        ULONGLONG paintTick = 0;
        RunOnUIThread([&]()
        {
            const LONG block = 1000;
            for (LONG y = 0; SUCCEEDED(paintResult) && y < surfaceSize; y += block)
            {
                for (LONG x = 0; SUCCEEDED(paintResult) && x < surfaceSize; x += block)
                {
                    const RECT rect{ x, y, (std::min<LONG>)(x + block, surfaceSize), (std::min<LONG>)(y + block, surfaceSize) };
                    paintResult = FillRect(scene.native.Get(), scene.context.Get(), rect, D2D1::ColorF(D2D1::ColorF::Orange));
                }
            }
            paintTick = GetTickCount64();
            scene.recorder->requests.clear();
        });
        VERIFY_SUCCEEDED(paintResult);
        TestServices::WindowHelper->WaitForIdle();

        size_t requestsWhileIdle = 0;
        RunOnUIThread([&]() { requestsWhileIdle = scene.recorder->requests.size(); });
        // Precondition: everything is drawn, so nothing in view needs an update.
        VERIFY_ARE_EQUAL(size_t{ 0 }, requestsWhileIdle);

        const double farOffset = surfaceSize - 300.0;
        const std::pair<double, double> positions[] = { { farOffset, farOffset }, { farOffset, 0.0 }, { 0.0, farOffset } };
        OffscreenCacheResult result;
        for (const auto& position : positions)
        {
            RECT visible{};
            ULONGLONG settledTick = 0;
            auto requests = ScrollAndCollect(scene, position.first, position.second, &visible, &settledTick);
            result.lastCheckAfterPaintMs = settledTick - paintTick;
            for (const auto& request : requests)
            {
                if (!request.rects.empty())
                {
                    result.reRequested = true;
                    result.requestAfterPaintMs = request.tick - paintTick;
                    LOG_OUTPUT(L"Drawn area requested again %llu ms after painting (%zu rects, first [%d,%d)-[%d,%d)).", result.requestAfterPaintMs,
                        request.rects.size(), request.rects[0].left, request.rects[0].top, request.rects[0].right, request.rects[0].bottom);
                    break;
                }
            }
            if (result.reRequested || !tryOtherCorners)
            {
                break;
            }
        }

        HRESULT drawFailure = E_PENDING;
        RunOnUIThread([&]() { drawFailure = scene.recorder->failure; });
        VERIFY_SUCCEEDED(drawFailure);
        return result;
    }

    // VSIS tiles are 504 px (hwtexturemgr.h TileSize, the alignment of UpdatesNeeded rects); a full tile is 504 * 504 * 4 = 1,016,064 B
    // (TiledSurface.h GetAllocationSize) and the off-screen tile cache budget is 16 MiB = 16,777,216 B (xcpcore.cpp).
    constexpr LONG c_tile = 504;
    constexpr LONG c_ageSurfaceSize = 9 * c_tile;                                     // 9 x 9 full tiles
    constexpr RECT c_oldestArea{ 0, 6 * c_tile, 2 * c_tile, 7 * c_tile };             // OLD_A: row 6, cols 0-1 (2 tiles)
    constexpr RECT c_olderArea{ 0, 3 * c_tile, 7 * c_tile, 5 * c_tile };              // OLD_B: rows 3-4, cols 0-6 (14 tiles)
    constexpr RECT c_newArea{ 0, 7 * c_tile, 2 * c_tile, 8 * c_tile };                // NEW: row 7, cols 0-1 (2 tiles)
    constexpr RECT c_neverDrawnArea{ 0, 8 * c_tile, 2 * c_tile, 9 * c_tile };         // row 8, cols 0-1: never drawn
    constexpr double c_ageCheckOffsetY = 7 * c_tile - 150;                            // the 300 px view spans rows 6 and 7

    struct AgeOrderResult
    {
        std::vector<RECT> requested;     // every rect requested after scrolling onto OLD_A and NEW
        RECT visible{};
        size_t rectsBeforeScroll = 0;    // rects requested while only off-screen tiles were drawn
        ULONGLONG olderAfterOldestMs = 0;
        ULONGLONG newAfterOlderMs = 0;
        ULONGLONG checkAfterOldestMs = 0; // from the OLD_A paint to the settled scroll check
        ULONGLONG checkAfterNewMs = 0;    // from the NEW paint to the settled scroll check
    };

    UpdateRequest MergeRequests(const std::vector<RECT>& rects)
    {
        UpdateRequest merged;
        merged.rects = rects;
        return merged;
    }

    bool AnyIntersects(const std::vector<RECT>& rects, const RECT& area)
    {
        RECT overlap{};
        return std::any_of(rects.begin(), rects.end(), [&](const RECT& r) { return ::IntersectRect(&overlap, &r, &area) != FALSE; });
    }

    // From a fresh cache (the class runs each method in its own process), a 4536 px VSIS viewed at (0,0) has only rows 0-1 x cols 0-1
    // desired (visible tile plus 1 tile). Off-screen it draws OLD_A, about 300 ms later OLD_B and about 300 ms later NEW, so the three
    // groups are in different 256 ms age buckets. 16 standby tiles (16,257,024 B) fit the budget; NEW makes 18 (18,289,152 B), so that
    // frame must free exactly 2 tiles. Then scrolls to (0,3378): the view spans rows 6-7 and the desired area (rows 5-8, cols 0-1)
    // contains OLD_A, NEW and the never-drawn row 8, but not OLD_B.
    AgeOrderResult RunCacheAgeOrderScenario()
    {
        VsisScene scene;
        auto release = wil::scope_exit([&]() { ReleaseVsisSceneNoThrow(scene); });
        LoadVsisScene(scene, c_ageSurfaceSize);
        VERIFY_SUCCEEDED(scene.setupResult);

        auto paint = [&](const RECT& area, const D2D1::ColorF& color, ULONGLONG* tick, bool clearRequests)
        {
            HRESULT paintResult = E_PENDING;
            RunOnUIThread([&]()
            {
                if (clearRequests)
                {
                    scene.recorder->requests.clear();
                }
                paintResult = FillRect(scene.native.Get(), scene.context.Get(), area, color);
                *tick = GetTickCount64();
            });
            VERIFY_SUCCEEDED(paintResult);
            TestServices::WindowHelper->WaitForIdle();
        };

        ULONGLONG oldestTick = 0;
        ULONGLONG olderTick = 0;
        ULONGLONG newTick = 0;
        paint(c_oldestArea, D2D1::ColorF(D2D1::ColorF::Orange), &oldestTick, true);
        Sleep(300);
        paint(c_olderArea, D2D1::ColorF(D2D1::ColorF::Orange), &olderTick, false);
        Sleep(300);
        paint(c_newArea, D2D1::ColorF(D2D1::ColorF::Purple), &newTick, false);

        AgeOrderResult result;
        RunOnUIThread([&]()
        {
            for (const auto& request : scene.recorder->requests)
            {
                result.rectsBeforeScroll += request.rects.size();
            }
        });

        ULONGLONG settledTick = 0;
        const auto requests = ScrollAndCollect(scene, 0, c_ageCheckOffsetY, &result.visible, &settledTick);
        for (const auto& request : requests)
        {
            result.requested.insert(result.requested.end(), request.rects.begin(), request.rects.end());
        }
        result.olderAfterOldestMs = olderTick - oldestTick;
        result.newAfterOlderMs = newTick - olderTick;
        result.checkAfterOldestMs = settledTick - oldestTick;
        result.checkAfterNewMs = settledTick - newTick;
        LOG_OUTPUT(L"Age order: OLD_B drawn %llu ms after OLD_A, NEW %llu ms after OLD_B; checked %llu ms after OLD_A (%llu ms after NEW); "
            L"%zu rects requested before the scroll, %zu after", result.olderAfterOldestMs, result.newAfterOlderMs, result.checkAfterOldestMs,
            result.checkAfterNewMs, result.rectsBeforeScroll, result.requested.size());
        for (const auto& rect : result.requested)
        {
            LOG_OUTPUT(L"  requested [%d,%d)-[%d,%d)", rect.left, rect.top, rect.right, rect.bottom);
        }

        HRESULT drawFailure = E_PENDING;
        RunOnUIThread([&]() { drawFailure = scene.recorder->failure; });
        VERIFY_SUCCEEDED(drawFailure);
        return result;
    }

    struct FollowUpResult
    {
        std::vector<UpdateRequest> requests;
        RECT visible{};
        ULONGLONG waitedMs = 0;
    };

    // With undrawn area outstanding, moves the VSIS content by a RenderTransform under a ScrollViewer without scroll bars, then only
    // polls the recorder (bounded 3 s, no WaitForIdle and no forced tick). Frames come from the move and from the recorder's own
    // VisibleOnly draws (each draw dirties the surface), not from the harness.
    FollowUpResult CollectRequestsAfterTransformMove()
    {
        VsisScene scene;
        auto release = wil::scope_exit([&]() { ReleaseVsisSceneNoThrow(scene); });
        LoadVsisScene(scene, 4536);
        VERIFY_SUCCEEDED(scene.setupResult);

        HRESULT invalidateResult = E_PENDING;
        RunOnUIThread([&]()
        {
            scene.scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Disabled;
            scene.scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Disabled;
            scene.recorder->policy = DrawPolicy::VisibleOnly;
            invalidateResult = scene.native->Invalidate(RECT{ 0, 0, 4536, 4536 });
        });
        VERIFY_SUCCEEDED(invalidateResult);
        TestServices::WindowHelper->WaitForIdle();
        DWORD outstanding = 0;
        HRESULT countResult = E_PENDING;
        RunOnUIThread([&]() { countResult = scene.native->GetUpdateRectCount(&outstanding); });
        VERIFY_SUCCEEDED(countResult);
        VERIFY_IS_GREATER_THAN(outstanding, DWORD{ 0 });

        ULONGLONG start = 0;
        RunOnUIThread([&]()
        {
            scene.recorder->requests.clear();
            auto move = ref new xaml_media::TranslateTransform();
            move->X = -1200;
            move->Y = -1200;
            safe_cast<xaml::UIElement^>(scene.scrollViewer->Content)->RenderTransform = move;
            start = GetTickCount64();
        });
        FollowUpResult result;
        HRESULT boundsResult = E_PENDING;
        for (int attempt = 0; attempt < 60 && result.requests.size() < 2; ++attempt)
        {
            Sleep(50);
            RunOnUIThread([&]()
            {
                result.requests = scene.recorder->requests;
                boundsResult = scene.native->GetVisibleBounds(&result.visible);
                result.waitedMs = GetTickCount64() - start;
            });
        }
        VERIFY_SUCCEEDED(boundsResult);
        LOG_OUTPUT(L"Transform move: %zu requests after %llu ms, visible [%d,%d)-[%d,%d)", result.requests.size(), result.waitedMs,
            result.visible.left, result.visible.top, result.visible.right, result.visible.bottom);
        for (const auto& request : result.requests)
        {
            LOG_OUTPUT(L"  request at +%lld ms: %zu rects, min left %d, min top %d", static_cast<LONGLONG>(request.tick - start), request.rects.size(),
                MinLeft(request), MinTop(request));
        }

        HRESULT drawFailure = E_PENDING;
        RunOnUIThread([&]() { drawFailure = scene.recorder->failure; });
        VERIFY_SUCCEEDED(drawFailure);
        return result;
    }

    // ---- Image decode harness ----

    // 256x256 24-bpp BMP of 1-px vertical stripes: even columns black, odd columns white.
    std::vector<BYTE> MakeStripedBitmap()
    {
        const int size = 256;
        const DWORD rowBytes = size * 3;
        const DWORD pixelBytes = rowBytes * size;
        BITMAPFILEHEADER file{};
        BITMAPINFOHEADER info{};
        file.bfType = 0x4D42;
        file.bfOffBits = sizeof(file) + sizeof(info);
        file.bfSize = file.bfOffBits + pixelBytes;
        info.biSize = sizeof(info);
        info.biWidth = size;
        info.biHeight = size;
        info.biPlanes = 1;
        info.biBitCount = 24;
        info.biCompression = BI_RGB;
        info.biSizeImage = pixelBytes;

        std::vector<BYTE> data(file.bfSize);
        memcpy(data.data(), &file, sizeof(file));
        memcpy(data.data() + sizeof(file), &info, sizeof(info));
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const BYTE value = (x % 2 == 0) ? 0 : 255;
                BYTE* pixel = data.data() + file.bfOffBits + y * rowBytes + x * 3;
                pixel[0] = pixel[1] = pixel[2] = value;
            }
        }
        return data;
    }

    // Unique temp directory with two identical striped bitmaps (separate files so they do not share an image cache entry).
    struct StripedImageFiles
    {
        std::wstring directory;
        std::wstring files[2];
        bool written = false;

        StripedImageFiles()
        {
            wchar_t tempPath[MAX_PATH] = {};
            if (GetTempPathW(ARRAYSIZE(tempPath), tempPath) == 0)
            {
                return;
            }
            directory = std::wstring(tempPath) + L"CoreSvcDecodeMerge_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64());
            if (!CreateDirectoryW(directory.c_str(), nullptr))
            {
                directory.clear();
                return;
            }
            const auto data = MakeStripedBitmap();
            written = true;
            for (int i = 0; i < 2; ++i)
            {
                files[i] = directory + L"\\stripes" + std::to_wstring(i) + L".bmp";
                wil::unique_hfile file(CreateFileW(files[i].c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
                DWORD bytesWritten = 0;
                written = written && file && WriteFile(file.get(), data.data(), static_cast<DWORD>(data.size()), &bytesWritten, nullptr) && bytesWritten == data.size();
            }
        }

        ~StripedImageFiles()
        {
            for (const auto& file : files)
            {
                if (!file.empty() && !DeleteFileW(file.c_str()))
                {
                    LOG_OUTPUT(L"Cleanup: could not delete %s (%u).", file.c_str(), GetLastError());
                }
            }
            if (!directory.empty())
            {
                RemoveDirectoryW(directory.c_str());
            }
        }

        Platform::String^ Uri(int index) const
        {
            std::wstring uri = L"file:///" + files[index];
            std::replace(uri.begin(), uri.end(), L'\\', L'/');
            return ref new Platform::String(uri.c_str());
        }

        StripedImageFiles(const StripedImageFiles&) = delete;
        StripedImageFiles& operator=(const StripedImageFiles&) = delete;
    };

    // Every probed column of rows 64/128/192 (away from the edges) of the 256x256 image at (originX, 0) is exactly the source stripe color.
    bool IsSharpStripesAt(const PixelCapture& capture, int originX)
    {
        if (capture.width < originX + 256 || capture.height < 256)
        {
            return false;
        }
        for (int y : { 64, 128, 192 })
        {
            for (int x = 4; x < 252; ++x)
            {
                if (capture.At(originX + x, y) != ((x % 2 == 0) ? c_black : c_white))
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool IsSharpStripes(const PixelCapture& capture)
    {
        return capture.width == 256 && capture.height == 256 && IsSharpStripesAt(capture, 0);
    }
}

    bool CoreServicesRenderingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CoreServicesRenderingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CoreServicesRenderingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CoreServicesRenderingIntegrationTests::OffscreenTilesAboveCacheBudgetAreDiscardedAndRequestedAgain()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

        LOG_OUTPUT(L"Control: a 1512 px surface (about 9 MB drawn, about 5 MB of it off-screen).");
        const auto controlResult = RunOffscreenCacheScenario(1512, false);
        if (controlResult.reRequested ? controlResult.requestAfterPaintMs >= c_ageFreeSafeMs : controlResult.lastCheckAfterPaintMs >= c_ageFreeSafeMs)
        {
            Log::Result(TestResults::Skipped, L"The scroll check took longer than the VSIS age-based tile lifetime; the cache budget cannot be isolated.");
            return;
        }
        VERIFY_IS_FALSE(controlResult.reRequested);

        LOG_OUTPUT(L"A 4536 px surface (about 82 MB drawn, nearly all of it off-screen).");
        const auto large = RunOffscreenCacheScenario(4536, true);
        if (large.reRequested && large.requestAfterPaintMs >= c_ageFreeSafeMs)
        {
            Log::Result(TestResults::Skipped, L"The re-request came after the VSIS age-based tile lifetime; it cannot be attributed to the cache budget.");
            return;
        }
        VERIFY_IS_TRUE(large.reRequested);
    }

    void CoreServicesRenderingIntegrationTests::OldestOffscreenTilesAreDiscardedFirstOverCacheBudget()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

        const auto result = RunCacheAgeOrderScenario();
        if (result.checkAfterOldestMs >= c_ageFreeSafeMs)
        {
            Log::Result(TestResults::Skipped, L"The age-order steps took longer than the VSIS age-based tile lifetime; the cache budget cannot be isolated.");
            return;
        }

        // Drawing off-screen (and the budget trim in the NEW frame) left nothing in the desired area undrawn.
        VERIFY_ARE_EQUAL(size_t{ 0 }, result.rectsBeforeScroll);
        // The view at (0,3378) spans the OLD_A row and the NEW row.
        VERIFY_ARE_EQUAL(0L, result.visible.left);
        VERIFY_IS_LESS_THAN(result.visible.top, c_newArea.top);
        VERIFY_IS_GREATER_THAN(result.visible.bottom, c_newArea.top);
        // Control: never-drawn desired area is requested, so the callbacks after the scroll were recorded.
        VERIFY_IS_TRUE(Covers(MergeRequests(result.requested), c_neverDrawnArea));
        // The scenario sizes the areas for 504-px tiles and a 16 MiB off-screen budget (see c_tile); check both assumptions first so a
        // product change of these constants is not reported as an eviction-order failure.
        for (const auto& rect : result.requested)
        {
            VERIFY_IS_TRUE(rect.left % c_tile == 0 && rect.top % c_tile == 0, L"Precondition: update rects are aligned to the assumed 504-px VSIS tile size.");
        }
        VERIFY_IS_TRUE(AnyIntersects(result.requested, c_oldestArea) || AnyIntersects(result.requested, c_newArea),
            L"Precondition: the 18 drawn off-screen tiles exceeded the assumed 16 MiB budget, so some drawn tile was discarded.");
        // 18 standby tiles are 2 over the budget and the 2 oldest are OLD_A: both are requested again ...
        VERIFY_IS_TRUE(Covers(MergeRequests(result.requested), c_oldestArea), L"Over the (assumed 16 MiB) cache budget the oldest off-screen tiles were discarded");
        // ... while the 2 newest off-screen tiles (NEW) were kept and are not requested.
        VERIFY_IS_FALSE(AnyIntersects(result.requested, c_newArea), L"Over the (assumed 16 MiB) cache budget the newest off-screen tiles were kept");
    }

    void CoreServicesRenderingIntegrationTests::RevealingUndrawnAreaRequestsHighPriorityUpdates()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

        VsisScene scene;
        auto release = wil::scope_exit([&]() { ReleaseVsisSceneNoThrow(scene); });
        LoadVsisScene(scene, 4536);
        VERIFY_SUCCEEDED(scene.setupResult);

        // 1) Everything requested so far was drawn: the first request after a scroll already includes the prefetch area
        //    behind the motion, and no later request reaches further back.
        RECT visible{};
        ULONGLONG tick = 0;
        auto requests = ScrollAndCollect(scene, 1200, 1200, &visible, &tick);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(requests.size(), size_t{ 1 });
        const auto& first = requests[0];
        LOG_OUTPUT(L"Nothing outstanding: first request %zu rects, min left %d, min top %d", first.rects.size(), MinLeft(first), MinTop(first));
        VERIFY_IS_TRUE(Covers(first, visible));
        VERIFY_IS_LESS_THAN(MinLeft(first), visible.left);
        VERIFY_IS_LESS_THAN(MinTop(first), visible.top);
        for (size_t i = 1; i < requests.size(); ++i)
        {
            if (!requests[i].rects.empty())
            {
                VERIFY_IS_GREATER_THAN_OR_EQUAL(MinLeft(requests[i]), MinLeft(first));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(MinTop(requests[i]), MinTop(first));
            }
        }

        // 2) Leave requested area undrawn: invalidate everything and draw only what is visible.
        HRESULT invalidateResult = E_PENDING;
        RunOnUIThread([&]()
        {
            scene.recorder->policy = DrawPolicy::VisibleOnly;
            invalidateResult = scene.native->Invalidate(RECT{ 0, 0, 4536, 4536 });
        });
        VERIFY_SUCCEEDED(invalidateResult);
        TestServices::WindowHelper->WaitForIdle();
        DWORD outstanding = 0;
        HRESULT countResult = E_PENDING;
        RunOnUIThread([&]() { countResult = scene.native->GetUpdateRectCount(&outstanding); });
        VERIFY_SUCCEEDED(countResult);
        LOG_OUTPUT(L"Outstanding update rects before the second scroll: %u", outstanding);
        VERIFY_IS_GREATER_THAN(outstanding, DWORD{ 0 });

        // 3) With area outstanding, the first request after the scroll is limited to the newly visible area (high priority);
        //    the prefetch area behind the motion follows in a later request without further app action.
        requests = ScrollAndCollect(scene, 2400, 2400, &visible, &tick);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(requests.size(), size_t{ 2 });
        const auto& highPriority = requests[0];
        LOG_OUTPUT(L"Outstanding area: first request %zu rects, min left %d, min top %d", highPriority.rects.size(), MinLeft(highPriority), MinTop(highPriority));
        VERIFY_IS_TRUE(Covers(highPriority, visible));
        bool laterReachesBehind = false;
        for (size_t i = 1; i < requests.size(); ++i)
        {
            if (!requests[i].rects.empty())
            {
                LOG_OUTPUT(L"Later request %zu: %zu rects, min left %d, min top %d", i, requests[i].rects.size(), MinLeft(requests[i]), MinTop(requests[i]));
                laterReachesBehind = laterReachesBehind || (MinLeft(requests[i]) < MinLeft(highPriority) && MinTop(requests[i]) < MinTop(highPriority));
            }
        }
        VERIFY_IS_TRUE(laterReachesBehind);

        HRESULT drawFailure = E_PENDING;
        RunOnUIThread([&]() { drawFailure = scene.recorder->failure; });
        VERIFY_SUCCEEDED(drawFailure);
        release.reset();

        // 4) The same without any harness-driven frame (no WaitForIdle, no forced tick): after a RenderTransform move with area
        //    outstanding, the first request covers the visible area and a later request reaches behind the motion. The frames come
        //    from the move and from the recorder's own draw of the visible part, which dirties the surface.
        const auto followUp = CollectRequestsAfterTransformMove();
        VERIFY_IS_GREATER_THAN_OR_EQUAL(followUp.requests.size(), size_t{ 2 });
        VERIFY_IS_TRUE(Covers(followUp.requests[0], followUp.visible));
        VERIFY_IS_LESS_THAN(MinLeft(followUp.requests[1]), MinLeft(followUp.requests[0]));
        VERIFY_IS_LESS_THAN(MinTop(followUp.requests[1]), MinTop(followUp.requests[0]));
    }

    void CoreServicesRenderingIntegrationTests::HyperlinkButtonTextUsesHotlightColorOnHighContrastBackplate()
    {
        TestCleanupWrapper cleanup;
        auto restoreHighContrast = MakeHighContrastRestorer();
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

        xaml::FrameworkElement^ adjustedLink = nullptr;
        xaml::FrameworkElement^ plainText = nullptr;
        xaml::FrameworkElement^ unadjustedLink = nullptr;
        auto releaseElements = ReleaseOnUIThreadNoThrow([&]()
        {
            adjustedLink = nullptr;
            plainText = nullptr;
            unadjustedLink = nullptr;
        });
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF336699'>"
                L"  <StackPanel HighContrastAdjustment='Auto'>"
                L"    <HyperlinkButton x:Name='adjustedLink' HighContrastAdjustment='Auto' Content='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red' IsHitTestVisible='False' IsTabStop='False'/>"
                L"    <TextBlock x:Name='plainText' HighContrastAdjustment='Auto' Text='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red'/>"
                L"  </StackPanel>"
                L"  <StackPanel HighContrastAdjustment='None'>"
                L"    <HyperlinkButton x:Name='unadjustedLink' HighContrastAdjustment='None' Content='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red' IsHitTestVisible='False' IsTabStop='False'/>"
                L"  </StackPanel>"
                L"</StackPanel>"));
            adjustedLink = FindElement(root, L"adjustedLink");
            plainText = FindElement(root, L"plainText");
            unadjustedLink = FindElement(root, L"unadjustedLink");
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(adjustedLink);
        VERIFY_IS_NOT_NULL(plainText);
        VERIFY_IS_NOT_NULL(unadjustedLink);

        TestServices::ThemingHelper->HighContrastTheme = HighContrastTheme::Test;

        const auto adjusted = CaptureUntil(adjustedLink, [](const PixelCapture& c) { return c.CountOf(c_hcHotlight) > 0 && c.CountOf(c_red) == 0; });
        const auto plain = CaptureUntil(plainText, [](const PixelCapture& c) { return c.CountOf(c_hcWindowText) > 0 && c.CountOf(c_red) == 0; });
        const auto unadjusted = CaptureUntil(unadjustedLink, [](const PixelCapture& c) { return c.CountOf(c_red) > 0; });
        LogColors(L"HyperlinkButton (Auto)", adjusted);
        LogColors(L"TextBlock (Auto)", plain);
        LogColors(L"HyperlinkButton (None)", unadjusted);
        VERIFY_IS_TRUE(adjusted.succeeded);
        VERIFY_IS_TRUE(plain.succeeded);
        VERIFY_IS_TRUE(unadjusted.succeeded);

        // Backplate text in a HyperlinkButton: Hotlight, not WindowText and not the app's red; the backplate is drawn.
        VERIFY_IS_GREATER_THAN(adjusted.CountOf(c_hcHotlight), size_t{ 0 });
        VERIFY_ARE_EQUAL(size_t{ 0 }, adjusted.CountOf(c_hcWindowText));
        VERIFY_ARE_EQUAL(size_t{ 0 }, adjusted.CountOf(c_red));
        VERIFY_IS_GREATER_THAN(adjusted.CountOf(c_hcWindow), size_t{ 0 });
        // The identical unadjusted button shows its whole text in red: all of it is recolored, not just part.
        VERIFY_ARE_EQUAL(unadjusted.CountOf(c_red), adjusted.CountOf(c_hcHotlight));

        // Plain backplate text: WindowText, never Hotlight.
        VERIFY_IS_GREATER_THAN(plain.CountOf(c_hcWindowText), size_t{ 0 });
        VERIFY_ARE_EQUAL(size_t{ 0 }, plain.CountOf(c_hcHotlight));
        VERIFY_ARE_EQUAL(size_t{ 0 }, plain.CountOf(c_red));
        VERIFY_IS_GREATER_THAN(plain.CountOf(c_hcWindow), size_t{ 0 });

        // No adjustment: the app foreground is kept and no system color override is applied.
        VERIFY_IS_GREATER_THAN(unadjusted.CountOf(c_red), size_t{ 0 });
        VERIFY_ARE_EQUAL(size_t{ 0 }, unadjusted.CountOf(c_hcHotlight));
        VERIFY_ARE_EQUAL(size_t{ 0 }, unadjusted.CountOf(c_hcWindowText));
    }

    void CoreServicesRenderingIntegrationTests::HighContrastSystemBrushesRecoverAfterDeviceLost()
    {
        TestCleanupWrapper cleanup;
        auto restoreHighContrast = MakeHighContrastRestorer();
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 500), 1.0f);

        xaml::FrameworkElement^ root = nullptr;
        auto releaseRoot = ReleaseOnUIThreadNoThrow([&]() { root = nullptr; });
        RunOnUIThread([&]()
        {
            root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF336699' HighContrastAdjustment='Auto'>"
                L"  <TextBlock x:Name='plainText' Text='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red'/>"
                L"  <TextBlock x:Name='selectedText' Text='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red' IsTextSelectionEnabled='True'/>"
                L"  <ContentControl x:Name='disabledText' IsEnabled='False' IsTabStop='False'>"
                L"    <TextBlock Text='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red'/>"
                L"  </ContentControl>"
                L"  <HyperlinkButton x:Name='link' Content='HHHH' FontSize='48' FontWeight='Bold' Foreground='Red' IsHitTestVisible='False' IsTabStop='False'/>"
                L"</StackPanel>"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(root);
        TestServices::ThemingHelper->HighContrastTheme = HighContrastTheme::Test;

        Platform::String^ selected = nullptr;
        RunOnUIThread([&]()
        {
            auto selectable = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"selectedText"));
            selectable->Focus(xaml::FocusState::Keyboard);
            selectable->SelectAll();
            selected = selectable->SelectedText;
        });
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(selected, L"HHHH"));

        struct Expectation
        {
            const wchar_t* name;
            uint32_t color;
            xaml::FrameworkElement^ element;
        };
        Expectation expectations[] =
        {
            { L"plainText", c_hcWindowText, nullptr },
            { L"plainText", c_hcWindow, nullptr },
            { L"selectedText", c_hcHighlight, nullptr },
            // ContentControl has no disabled visual state: only the backplate override turns the red text GrayText.
            { L"disabledText", c_hcGrayText, nullptr },
            { L"link", c_hcHotlight, nullptr },
        };
        auto releaseElements = ReleaseOnUIThreadNoThrow([&]()
        {
            for (auto& expectation : expectations)
            {
                expectation.element = nullptr;
            }
            root = nullptr;
        });
        size_t countsBefore[ARRAYSIZE(expectations)] = {};
        bool beforeDeviceLost = true;
        RunOnUIThread([&]()
        {
            for (auto& expectation : expectations)
            {
                expectation.element = FindElement(root, Platform::StringReference(expectation.name));
            }
        });

        // Before the device loss: each expected system color is present and the app's red is not. After it: the same, with
        // exactly as many pixels of that color as before (the same text re-rendered with the same brushes).
        auto verifyColors = [&]()
        {
            for (size_t i = 0; i < ARRAYSIZE(expectations); ++i)
            {
                const auto& expectation = expectations[i];
                VERIFY_IS_NOT_NULL(expectation.element);
                const uint32_t color = expectation.color;
                const size_t expectedCount = countsBefore[i];
                const auto capture = CaptureUntil(expectation.element, [=](const PixelCapture& c)
                {
                    return c.CountOf(c_red) == 0 && (beforeDeviceLost ? c.CountOf(color) > 0 : c.CountOf(color) == expectedCount);
                });
                LOG_OUTPUT(L"%s: %s expects %08x", beforeDeviceLost ? L"Before device lost" : L"After device lost", expectation.name, color);
                LogColors(expectation.name, capture);
                VERIFY_IS_TRUE(capture.succeeded);
                VERIFY_IS_GREATER_THAN(capture.CountOf(color), size_t{ 0 });
                VERIFY_ARE_EQUAL(size_t{ 0 }, capture.CountOf(c_red));
                if (beforeDeviceLost)
                {
                    countsBefore[i] = capture.CountOf(color);
                }
                else
                {
                    VERIFY_ARE_EQUAL(expectedCount, capture.CountOf(color));
                }
            }
        };

        verifyColors();

        TestServices::WindowHelper->SimulateDeviceLost();
        TestServices::WindowHelper->WaitForIdle();

        beforeDeviceLost = false;
        verifyColors();
    }

    void CoreServicesRenderingIntegrationTests::SharedBitmapImageDecodesAtLargestRenderSize()
    {
        TestCleanupWrapper cleanup;
        StripedImageFiles files;
        VERIFY_IS_TRUE(files.written);
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(640, 320), 1.0f);

        xaml::FrameworkElement^ root = nullptr;
        xaml_controls::Image^ images[4] = {};
        xaml_media::Imaging::BitmapImage^ bitmaps[2] = {};
        auto releaseImages = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (auto& image : images) { if (image) { image->Source = nullptr; } image = nullptr; }
                    bitmaps[0] = bitmaps[1] = nullptr;
                    root = nullptr;
                    TestServices::WindowHelper->WindowContent = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the images failed.");
            }
        });
        RunOnUIThread([&]()
        {
            // Tree (and render) order: small A, large A, large B, small B.
            root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(
                L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'                 Width='640' Height='300' Background='#FF336699'>"
                L"  <Image x:Name='smallA' Canvas.Left='0' Width='32' Height='32' Stretch='Fill'/>"
                L"  <Image x:Name='largeA' Canvas.Left='40' Width='256' Height='256' Stretch='Fill'/>"
                L"  <Image x:Name='largeB' Canvas.Left='310' Width='256' Height='256' Stretch='Fill'/>"
                L"  <Image x:Name='smallB' Canvas.Left='574' Width='32' Height='32' Stretch='Fill'/>"
                L"</Canvas>"));
            const wchar_t* names[] = { L"smallA", L"largeA", L"largeB", L"smallB" };
            for (int i = 0; i < 4; ++i)
            {
                images[i] = dynamic_cast<xaml_controls::Image^>(root->FindName(Platform::StringReference(names[i])));
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        for (auto image : images)
        {
            VERIFY_IS_NOT_NULL(image);
        }

        struct LoadState
        {
            std::shared_ptr<Event> opened[2] = { std::make_shared<Event>(), std::make_shared<Event>() };
            std::shared_ptr<Event> failed = std::make_shared<Event>();
        };
        auto loadState = std::make_shared<LoadState>();
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 2; ++i)
            {
                bitmaps[i] = ref new xaml_media::Imaging::BitmapImage();
                auto opened = loadState->opened[i];
                auto failed = loadState->failed;
                bitmaps[i]->ImageOpened += ref new xaml::RoutedEventHandler([opened](Platform::Object^, xaml::RoutedEventArgs^) { opened->Set(); });
                bitmaps[i]->ImageFailed += ref new xaml::ExceptionRoutedEventHandler([failed](Platform::Object^, xaml::ExceptionRoutedEventArgs^) { failed->Set(); });
                bitmaps[i]->UriSource = ref new wf::Uri(files.Uri(i));
            }
            // Both Images of a pair share one BitmapImage and are in the tree before the source is set,
            // so their decode requests arrive in the same render walk.
            images[0]->Source = bitmaps[0];
            images[1]->Source = bitmaps[0];
            images[2]->Source = bitmaps[1];
            images[3]->Source = bitmaps[1];
        });

        const bool openedA = loadState->opened[0]->WaitForNoThrow(std::chrono::seconds(30));
        const bool openedB = loadState->opened[1]->WaitForNoThrow(std::chrono::seconds(30));
        VERIFY_IS_FALSE(loadState->failed->HasFired());
        VERIFY_IS_TRUE(openedA);
        VERIFY_IS_TRUE(openedB);

        int pixelWidths[2] = {};
        RunOnUIThread([&]()
        {
            pixelWidths[0] = bitmaps[0]->PixelWidth;
            pixelWidths[1] = bitmaps[1]->PixelWidth;
        });
        VERIFY_ARE_EQUAL(256, pixelWidths[0]);
        VERIFY_ARE_EQUAL(256, pixelWidths[1]);

        // Capture the whole tree first: every walk of it visits small A before large A, so only a merged (largest) decode
        // request makes large A sharp. Large B (large first) is the control. Per-element captures below would request each size alone.
        const auto whole = CaptureUntil(root, [](const PixelCapture& c) { return IsSharpStripesAt(c, 40) && IsSharpStripesAt(c, 310); });
        LOG_OUTPUT(L"Whole tree: %dx%d, row 128 pixels 44..47 = %08x %08x %08x %08x, 314..317 = %08x %08x %08x %08x", whole.width, whole.height,
            whole.At(44, 128), whole.At(45, 128), whole.At(46, 128), whole.At(47, 128), whole.At(314, 128), whole.At(315, 128), whole.At(316, 128), whole.At(317, 128));
        VERIFY_IS_TRUE(whole.succeeded);
        VERIFY_ARE_EQUAL(640, whole.width);
        VERIFY_ARE_EQUAL(300, whole.height);
        VERIFY_IS_TRUE(IsSharpStripesAt(whole, 310));
        VERIFY_IS_TRUE(IsSharpStripesAt(whole, 40));

        // A decode for the 32 px Image would average the 1-px stripes to gray; both large Images must show every stripe.
        const auto largeA = CaptureUntil(images[1], IsSharpStripes);
        const auto largeB = CaptureUntil(images[2], IsSharpStripes);
        LOG_OUTPUT(L"Large A (small first): %dx%d, row 128 pixels 4..7 = %08x %08x %08x %08x", largeA.width, largeA.height,
            largeA.At(4, 128), largeA.At(5, 128), largeA.At(6, 128), largeA.At(7, 128));
        LOG_OUTPUT(L"Large B (large first): %dx%d, row 128 pixels 4..7 = %08x %08x %08x %08x", largeB.width, largeB.height,
            largeB.At(4, 128), largeB.At(5, 128), largeB.At(6, 128), largeB.At(7, 128));
        VERIFY_IS_TRUE(largeA.succeeded);
        VERIFY_IS_TRUE(largeB.succeeded);
        VERIFY_IS_TRUE(IsSharpStripes(largeA));
        VERIFY_IS_TRUE(IsSharpStripes(largeB));

        // The small Images render the shared source too.
        for (int index : { 0, 3 })
        {
            const auto smallCapture = CaptureUntil(images[index], [](const PixelCapture& c) { return (c.At(16, 16) >> 24) == 0xFF; });
            VERIFY_IS_TRUE(smallCapture.succeeded);
            VERIFY_ARE_EQUAL(32, smallCapture.width);
            VERIFY_ARE_EQUAL(0xFFu, smallCapture.At(16, 16) >> 24);
        }
    }

    void CoreServicesRenderingIntegrationTests::PerXamlRootBrushReplacesSingletonCompositionBrush()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        using CoreServicesRenderingDetail::RefreshablePurpleBrush;
        RefreshablePurpleBrush^ targetBrush = nullptr;
        RefreshablePurpleBrush^ otherBrush = nullptr;
        xaml_controls::Border^ target = nullptr;
        xaml_controls::Border^ other = nullptr;
        Platform::Object^ registered = nullptr;
        Microsoft::UI::Composition::CompositionColorBrush^ limeBrush = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            targetBrush = nullptr;
            otherBrush = nullptr;
            target = nullptr;
            other = nullptr;
            registered = nullptr;
            limeBrush = nullptr;
        });
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->Orientation = xaml_controls::Orientation::Horizontal;
            panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            targetBrush = ref new RefreshablePurpleBrush();
            otherBrush = ref new RefreshablePurpleBrush();
            // A fallback color would only show if the brush could not be rendered.
            targetBrush->FallbackColor = Microsoft::UI::Colors::Blue;
            otherBrush->FallbackColor = Microsoft::UI::Colors::Blue;
            target = ref new xaml_controls::Border();
            other = ref new xaml_controls::Border();
            for (auto border : { target, other })
            {
                border->Width = 100;
                border->Height = 80;
                border->Margin = xaml::ThicknessHelper::FromLengths(0, 0, 20, 0);
                panel->Children->Append(border);
            }
            target->Background = targetBrush;
            other->Background = otherBrush;
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        const auto before = CaptureUntil(target, [](const PixelCapture& c) { return c.At(50, 40) == c_purple; });
        LOG_OUTPUT(L"Before: target center %08x", before.At(50, 40));
        VERIFY_IS_TRUE(before.succeeded);
        VERIFY_ARE_EQUAL(c_purple, before.At(50, 40));

        Platform::Object^ registeredBefore = nullptr;
        Platform::Object^ otherRegistered = nullptr;
        RunOnUIThread([&]()
        {
            registeredBefore = TestServices::WindowHelper->GetBrushForXamlRoot(targetBrush, target->XamlRoot);
            limeBrush = xaml_media::CompositionTarget::GetCompositorForCurrentThread()->CreateColorBrush(Microsoft::UI::Colors::Lime);
            TestServices::WindowHelper->SetBrushForXamlRoot(targetBrush, target->XamlRoot, limeBrush);
            registered = TestServices::WindowHelper->GetBrushForXamlRoot(targetBrush, target->XamlRoot);
            otherRegistered = TestServices::WindowHelper->GetBrushForXamlRoot(otherBrush, other->XamlRoot);
            targetBrush->Refresh();
            otherBrush->Refresh();
        });
        VERIFY_IS_NULL(registeredBefore);
        VERIFY_IS_NOT_NULL(registered);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(registered, limeBrush));
        VERIFY_IS_NULL(otherRegistered);

        const auto after = CaptureUntil(target, [](const PixelCapture& c) { return c.At(50, 40) == c_lime; });
        const auto otherAfter = CaptureUntil(other, [](const PixelCapture& c) { return c.At(50, 40) == c_purple; });
        LOG_OUTPUT(L"After: target center %08x, other center %08x", after.At(50, 40), otherAfter.At(50, 40));
        VERIFY_IS_TRUE(after.succeeded);
        VERIFY_IS_TRUE(otherAfter.succeeded);
        VERIFY_ARE_EQUAL(c_lime, after.At(50, 40));
        VERIFY_ARE_EQUAL(c_lime, after.At(5, 5));
        VERIFY_ARE_EQUAL(c_purple, otherAfter.At(50, 40));
    }

    void CoreServicesRenderingIntegrationTests::ApplyElevationSetsTieredDepthAndThemeShadow()
    {
        TestCleanupWrapper cleanup;

        using float3 = ::Windows::Foundation::Numerics::float3;
        xaml_controls::Border^ first = nullptr;
        xaml_controls::Border^ second = nullptr;
        xaml_controls::Border^ untouched = nullptr;
        xaml_controls::Button^ flyoutTarget = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            if (flyout)
            {
                flyout->Hide();
            }
            flyout = nullptr;
            flyoutTarget = nullptr;
            first = nullptr;
            second = nullptr;
            untouched = nullptr;
        });
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            first = ref new xaml_controls::Border();
            second = ref new xaml_controls::Border();
            untouched = ref new xaml_controls::Border();
            for (auto border : { first, second, untouched })
            {
                border->Width = 60;
                border->Height = 40;
                border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Teal);
                panel->Children->Append(border);
            }
            first->Translation = float3(5, 7, 0);
            second->Translation = float3(-3, 11, 20);
            untouched->Translation = float3(2, 4, 6);
            flyoutTarget = ref new xaml_controls::Button();
            flyoutTarget->Content = L"Target";
            panel->Children->Append(flyoutTarget);
            flyout = ref new xaml_controls::Flyout();
            auto flyoutContent = ref new xaml_controls::Border();
            flyoutContent->Width = 80;
            flyoutContent->Height = 40;
            flyout->Content = flyoutContent;
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        float3 firstLevel0{};
        float3 secondLevel0{};
        float3 secondLevel1{};
        float3 secondLevel3{};
        float3 secondBackTo0{};
        float3 untouchedTranslation{};
        bool firstHasThemeShadow = false;
        bool secondHasThemeShadow = false;
        bool untouchedHasShadow = true;
        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->ApplyElevationEffect(first, 0);
            firstLevel0 = first->Translation;
            TestServices::WindowHelper->ApplyElevationEffect(second, 0);
            secondLevel0 = second->Translation;
            TestServices::WindowHelper->ApplyElevationEffect(second, 1);
            secondLevel1 = second->Translation;
            TestServices::WindowHelper->ApplyElevationEffect(second, 3);
            secondLevel3 = second->Translation;
            TestServices::WindowHelper->ApplyElevationEffect(second, 0);
            secondBackTo0 = second->Translation;
            firstHasThemeShadow = dynamic_cast<xaml_media::ThemeShadow^>(first->Shadow) != nullptr;
            secondHasThemeShadow = dynamic_cast<xaml_media::ThemeShadow^>(second->Shadow) != nullptr;
            untouchedTranslation = untouched->Translation;
            untouchedHasShadow = untouched->Shadow != nullptr;
        });
        LOG_OUTPUT(L"Z: first level 0 = %f, second levels 0/1/3/0 = %f %f %f %f", firstLevel0.z, secondLevel0.z, secondLevel1.z, secondLevel3.z, secondBackTo0.z);

        // X/Y are kept.
        VERIFY_ARE_EQUAL(5.0f, firstLevel0.x);
        VERIFY_ARE_EQUAL(7.0f, firstLevel0.y);
        for (const auto& t : { secondLevel0, secondLevel1, secondLevel3, secondBackTo0 })
        {
            VERIFY_ARE_EQUAL(-3.0f, t.x);
            VERIFY_ARE_EQUAL(11.0f, t.y);
        }

        // Elevated above the base plane; the level alone determines Z (not the previous Z, not earlier applications).
        VERIFY_IS_GREATER_THAN(firstLevel0.z, 0.0f);
        VERIFY_ARE_EQUAL(firstLevel0.z, secondLevel0.z);
        VERIFY_IS_GREATER_THAN(secondLevel1.z, secondLevel0.z);
        VERIFY_IS_GREATER_THAN(secondLevel3.z, secondLevel1.z);
        VERIFY_ARE_EQUAL(secondLevel0.z, secondBackTo0.z);

        VERIFY_IS_TRUE(firstHasThemeShadow);
        VERIFY_IS_TRUE(secondHasThemeShadow);

        // An element that was not elevated keeps its translation and has no shadow.
        VERIFY_ARE_EQUAL(2.0f, untouchedTranslation.x);
        VERIFY_ARE_EQUAL(4.0f, untouchedTranslation.y);
        VERIFY_ARE_EQUAL(6.0f, untouchedTranslation.z);
        VERIFY_IS_FALSE(untouchedHasShadow);

        // The hook's level 0 is the tier the product itself gives a top-level popup: FlyoutPresenter elevates its
        // template root with the default depth when its template is applied. Compare with that instead of the
        // private depth constants.
        RunOnUIThread([&]()
        {
            flyout->ShowAt(flyoutTarget);
        });
        TestServices::WindowHelper->WaitForIdle();

        bool presenterFound = false;
        bool presenterShadowEnabled = false;
        bool presenterRootHasThemeShadow = false;
        float3 presenterRootTranslation{};
        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(flyoutTarget->XamlRoot);
            for (unsigned int i = 0; i < popups->Size; ++i)
            {
                auto presenter = dynamic_cast<xaml_controls::FlyoutPresenter^>(popups->GetAt(i)->Child);
                if (presenter == nullptr || xaml_media::VisualTreeHelper::GetChildrenCount(presenter) == 0)
                {
                    continue;
                }
                auto presenterRoot = dynamic_cast<xaml::UIElement^>(xaml_media::VisualTreeHelper::GetChild(presenter, 0));
                if (presenterRoot == nullptr)
                {
                    continue;
                }
                presenterFound = true;
                presenterShadowEnabled = presenter->IsDefaultShadowEnabled;
                presenterRootHasThemeShadow = dynamic_cast<xaml_media::ThemeShadow^>(presenterRoot->Shadow) != nullptr;
                presenterRootTranslation = presenterRoot->Translation;
            }
        });
        LOG_OUTPUT(L"Open flyout presenter root Z = %f (hook level 0 Z = %f)", presenterRootTranslation.z, firstLevel0.z);

        VERIFY_IS_TRUE(presenterFound);
        VERIFY_IS_TRUE(presenterShadowEnabled);
        VERIFY_IS_TRUE(presenterRootHasThemeShadow, L"The product elevated the flyout presenter's root.");
        VERIFY_ARE_EQUAL(presenterRootTranslation.z, firstLevel0.z, L"Hook level 0 matches the product's top-level popup elevation.");
        VERIFY_IS_GREATER_THAN(secondLevel1.z, presenterRootTranslation.z, L"Level 1 sits above a top-level popup.");
    }

    void CoreServicesRenderingIntegrationTests::DottedLineHyperlinkFocusRectIsRenderedWithItsTextBlock()
    {
        TestCleanupWrapper cleanup;

        xaml::FocusVisualKind previousKind = xaml::FocusVisualKind::HighVisibility;
        RunOnUIThread([&]()
        {
            previousKind = xaml::Application::Current->FocusVisualKind;
            xaml::Application::Current->FocusVisualKind = xaml::FocusVisualKind::DottedLine;
        });
        auto restoreKind = wil::scope_exit([previousKind]()
        {
            try
            {
                RunOnUIThread([previousKind]() { xaml::Application::Current->FocusVisualKind = previousKind; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring Application.FocusVisualKind failed.");
            }
        });

        xaml_controls::Button^ start = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            link = nullptr;
            textBlock = nullptr;
            start = nullptr;
        });
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            start = ref new xaml_controls::Button();
            start->Content = L"start";
            textBlock = ref new xaml_controls::TextBlock();
            auto before = ref new xaml_docs::Run();
            before->Text = L"before ";
            auto linkRun = ref new xaml_docs::Run();
            linkRun->Text = L"link";
            link = ref new xaml_docs::Hyperlink();
            link->Inlines->Append(linkRun);
            textBlock->Inlines->Append(before);
            textBlock->Inlines->Append(link);
            root->Children->Append(start);
            root->Children->Append(textBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Each read uses a fresh vector: the hook appends.
        const auto countVisuals = [&]()
        {
            auto visuals = ref new Platform::Collections::Vector<Platform::Object^>();
            TestServices::WindowHelper->GetElementRenderedVisuals(textBlock, visuals);
            return visuals->Size;
        };

        // Start from a pointer-focused Button, which shows no focus visual.
        bool startFocused = false;
        RunOnUIThread([&]() { startFocused = start->Focus(xaml::FocusState::Pointer); });
        TestServices::WindowHelper->WaitForIdle();
        const unsigned int unfocused = countVisuals();

        bool linkFocused = false;
        xaml::FocusState linkFocusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]()
        {
            linkFocused = link->Focus(xaml::FocusState::Keyboard);
            linkFocusState = link->FocusState;
        });
        TestServices::WindowHelper->WaitForIdle();
        const unsigned int focused = countVisuals();

        bool startRefocused = false;
        RunOnUIThread([&]() { startRefocused = start->Focus(xaml::FocusState::Pointer); });
        TestServices::WindowHelper->WaitForIdle();
        const unsigned int unfocusedAgain = countVisuals();

        LOG_OUTPUT(L"TextBlock rendered visuals: unfocused %u, Hyperlink keyboard-focused %u, unfocused again %u", unfocused, focused, unfocusedAgain);
        VERIFY_IS_TRUE(startFocused);
        VERIFY_IS_TRUE(linkFocused);
        VERIFY_ARE_EQUAL(static_cast<int>(xaml::FocusState::Keyboard), static_cast<int>(linkFocusState));
        VERIFY_IS_TRUE(startRefocused);

        VERIFY_IS_GREATER_THAN_OR_EQUAL(unfocused, 1u, L"The TextBlock's text is rendered.");
        VERIFY_IS_GREATER_THAN(focused, unfocused, L"The dotted focus rectangle of the keyboard-focused Hyperlink is rendered with its TextBlock.");
        VERIFY_ARE_EQUAL(unfocused, unfocusedAgain, L"The focus rectangle goes away when focus leaves the Hyperlink.");
    }

} } } } } }
