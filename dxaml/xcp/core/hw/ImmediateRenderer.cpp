// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ImmediateRenderer.h"
#include "ImmediateRenderer.Materials.h"
#include "ImmediateRenderer.Shapes.h"
#include <GdiPlusPainter.h>
#include <share.h>
#include <RenderingResourceDiagnostics.h>
#include <XamlProfilerTracing.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dxgi1_3.h>
#include <RootScale.h>
#include <UIThreadScheduler.h>
#include "XamlIslandRoot.h"
#include "VisualTree.h"
#include "TextBlock.h"
#include "SolidColorBrush.h"
#include "shape.h"
#include "rectangle.h"
#include "RectangleGeometry.h"
#include "Transform.h"
#include "RichTextBlock.h"
#include "RichTextBlockOverflow.h"
#include "PasswordBox.h"
#include "LayoutTransitionElement.h"
#include <TransitionRoot.h>
#include <CalendarViewBaseItemChrome.h>
#include "focusmgr.h"
#include <FocusRectOptions.h>
#include "ListViewBaseItemChrome.h"
#include <ImmediateTextSink.h>
#include <PixelFormat.h>
#include <XamlCompositionBrush.h>
#include <FxCallbacks.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include "ImmediateRenderer.Independent.h"
// ---- clips3d ----
#include "ImmediateRenderer.HandOff.h"
#include <Transform3D.h>
#include <LocalTransformBuilder.h>
#include <ImmediateAnimations.h>
#include <InputServices.h> // ---- scrollgaps ----
#include <queue>
#include "DMViewport.h"

using namespace RenderingBackend;
using Microsoft::WRL::ComPtr;

namespace RenderingBackend
{
    extern uint64_t g_layerBitmapAllocs; // D2DPainter.cpp
    extern uint64_t g_batchCounts[15]; // D2DPainter.cpp
    extern uint64_t g_gpuCounts[21];
    extern float g_gpuLastGlyphTransform[6];   // D2DPainter.cpp
}

namespace
{
    // WINUI_IMMEDIATE_CLIP_LOOKAHEAD stats: rounded clips seen, squared (no corner reached), blocked by a matching rounded
    // fill, blocked by other ink in a corner, blocked by unknown ink / perspective, rotated clip transform.
    uint64_t g_clipLookahead[6] = {};
    uint64_t g_clipLookBlockType[64] = {};
    char g_clipLookSample[256] = {}; // diag: first blocked example per stats window // diag: blocker CommandType (+32 when the blocker covers the whole clip rect)

    bool IsClipLookaheadEnabled() noexcept
    {
        static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_CLIP_LOOKAHEAD", nullptr, 0) != 0;
        return enabled;
    }

    // WINUI_IMMEDIATE_CLIP_LOOKAHEAD_TOL: DIPs the corner arcs may trim off child ink and still be replaced by the rect (0 = exact).
    float ClipLookaheadTolerance() noexcept
    {
        static const float tolerance = []
        {
            wchar_t value[32]{};
            return GetEnvironmentVariableW(L"WINUI_IMMEDIATE_CLIP_LOOKAHEAD_TOL", value, ARRAYSIZE(value)) != 0 ? std::max(0.0f, static_cast<float>(_wtof(value))) : 0.0f;
        }();
        return tolerance;
    }

    constexpr uint32_t c_maxDamageRects = 32;
    constexpr uint32_t c_maxRawDamageRects = 256;

    bool IsEmptyRect(const RectF& r) noexcept
    {
        return !(r.right > r.left && r.bottom > r.top);
    }

    RectF IntersectRect(const RectF& a, const RectF& b) noexcept
    {
        return { std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom) };
    }

    RectF UnionRect(const RectF& a, const RectF& b) noexcept
    {
        if (IsEmptyRect(a)) return b;
        if (IsEmptyRect(b)) return a;
        return { std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom) };
    }

    bool RectsIntersect(const RectF& a, const RectF& b) noexcept
    {
        return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
    }

    bool RectsEqual(const RectF& a, const RectF& b) noexcept
    {
        return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
    }

    RectF TransformRectBounds(const CMILMatrix& m, const RectF& r) noexcept
    {
        XPOINTF points[4] = { { r.left, r.top }, { r.right, r.top }, { r.left, r.bottom }, { r.right, r.bottom } };
        m.Transform(points, points, 4);
        RectF out{ points[0].x, points[0].y, points[0].x, points[0].y };
        for (const auto& p : points)
        {
            out.left = std::min(out.left, p.x);
            out.top = std::min(out.top, p.y);
            out.right = std::max(out.right, p.x);
            out.bottom = std::max(out.bottom, p.y);
        }
        return out;
    }

    RectF FromXRect(const XRECTF& r) noexcept
    {
        return { r.X, r.Y, r.X + r.Width, r.Y + r.Height };
    }

    Matrix3x2F ToMatrix(const CMILMatrix& m) noexcept
    {
        return { m.GetM11(), m.GetM12(), m.GetM21(), m.GetM22(), m.GetDx(), m.GetDy() };
    }

    // Prototype diagnostics: WINUI_IMMEDIATE_CAPTURE=<path.bmp> writes the most recently presented swap-chain buffer
    // after every paint. Screen capture (BitBlt/Graphics.Capture) cannot see app content in a disconnected session.
    const std::wstring& GetCapturePath()
    {
        static const std::wstring s_path = []
        {
            wchar_t buffer[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_CAPTURE", buffer, ARRAYSIZE(buffer));
            return (length > 0 && length < ARRAYSIZE(buffer)) ? std::wstring(buffer, length) : std::wstring();
        }();
        return s_path;
    }

    // Painters copy only the frame's damage (plus scrolled areas) into the flip swap chain's back buffer and present
    // with dirty rects; DXGI carries the previous frame forward outside them (verified with mid-scroll captures of both
    // painters). WINUI_IMMEDIATE_PRESENT_UNION=1 also repaints the previous frame's damage, for presenters that don't.
    bool UnionPresentedDamage()
    {
        static const bool s_union = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_PRESENT_UNION", nullptr, 0) != 0;
        return s_union;
    }

    // Diagnostic: WINUI_IMMEDIATE_FULL_WALK=1 walks the whole tree every frame (no subtree reuse).
    bool DisableIncrementalWalk()
    {
        static const bool s_fullWalk = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_FULL_WALK", nullptr, 0) != 0;
        return s_fullWalk;
    }

    // Ablation (Mode Lab "what each optimization brings"): WINUI_IMMEDIATE_NO_DAMAGE=1 repaints the whole surface every
    // painted frame; WINUI_IMMEDIATE_NO_SCROLL_BLIT=1 repaints scrolled content instead of shifting last frame's pixels.
    bool IsDamageDisabled()
    {
        static const bool s_off = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_NO_DAMAGE", nullptr, 0) != 0;
        return s_off;
    }

    bool IsScrollBlitDisabled()
    {
        static const bool s_off = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_NO_SCROLL_BLIT", nullptr, 0) != 0;
        return s_off;
    }

    // ---- retained layers ---- WINUI_IMMEDIATE_RETAINED_LAYERS=1 caches each independent (animating) layer's subtree in a
    // painter bitmap in element space and draws it with one transformed bitmap draw per frame (painters that support it).
    // WINUI_IMMEDIATE_REUSE_TRANSFORMED=1: a clean leaf whose ancestors' transform changed (e.g. the TextBlock inside a
    // rotating Border) reuses last frame's commands with the world delta applied instead of being re-emitted.
    bool IsReuseTransformedEnabled()
    {
        static const bool s_enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_REUSE_TRANSFORMED", nullptr, 0) != 0;
        return s_enabled;
    }

    // WINUI_IMMEDIATE_REUSE_CLIPGROUPS (with REUSE_TRANSFORMED): a moved leaf may contain its own geometry clip groups
    // (e.g. a TextBlock layout clip under a rotated ancestor); the clips are re-transformed with the leaf.
    bool IsReuseClipGroupsEnabled()
    {
        static const bool s_enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_REUSE_CLIPGROUPS", nullptr, 0) != 0;
        return s_enabled;
    }

    // Diagnostics (WINUI_IMMEDIATE_STATS): why ReuseSubtree declined. 0 dirty, 1 no span, 2 3d/layer, 3 key, 4 world flag/leaf,
    // 5 cmd check, 6 group, 7 folded, 8 reused-same, 9 reused-moved.
    uint32_t g_reuseReasons[18] = {};
    // WINUI_IMMEDIATE_WALK_PROFILE: reuse failures keyed by (reason << 16) | KnownTypeIndex.
    // Built on first use: a global map allocates in its constructor, which fail-fasts DLL load under UsePrivateHeap.
    std::unordered_map<uint32_t, uint32_t>& ReuseByType()
    {
        static std::unordered_map<uint32_t, uint32_t> map;
        return map;
    }

    // Diagnostics (WINUI_IMMEDIATE_WALK_PROFILE=1, printed with WINUI_IMMEDIATE_STATS): exclusive Walk() time per element
    // type; reused subtrees are tallied under type 0xFFFF.
    bool IsWalkProfileEnabled()
    {
        static const bool s_enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_WALK_PROFILE", nullptr, 0) != 0;
        return s_enabled;
    }
    struct WalkProfileEntry
    {
        uint64_t ticks = 0;
        uint32_t count = 0;
    };
    // Built on first use (see ReuseByType).
    std::unordered_map<uint32_t, WalkProfileEntry>& WalkProfile()
    {
        static std::unordered_map<uint32_t, WalkProfileEntry> map;
        return map;
    }
    // Exclusive phase times inside Walk() for Border elements (children excluded).
    uint64_t g_walkPhase[10] = {};
    // Sub-phases of ProbeIndependent (all elements): 0 opacity, 1 transform model + tracks, 2 render0 eval, 3 progress ring,
    // 4 ticks inside Track(), 5 track-cache hits, 6 track-cache misses, 7 Track() calls.
    uint64_t g_probePhase[8] = {};
    // ReplayCommands (ticks; glyphs inside rebuilds are also counted in 2): 0 top-level replay, 1 retained layers incl.
    // rebuilds, 2 rebuilds, 3 glyph runs, 4 geometry clip push/pop, 5 other draws, 6 sprite flush; 7 glyph run count.
    uint64_t g_drawPhase[8] = {};
    // ---- blocking ---- thread cycles of draw phases 0 (total), 1 (prepass/retained), 2 (rebuilds), 6 (flush).
    uint64_t g_drawPhaseCycles[8] = {};
    // BeginCachedLayer ticks (layer storage allocation + target setup), outside the rebuild phase.
    uint64_t g_layerBeginTicks = 0;
    // EndCachedLayer ticks (EndDraw on the cache context = GPU submit), inside the rebuild phase.
    uint64_t g_layerEndTicks = 0;
    // WINUI_IMMEDIATE_LAYER_PREPASS: prepass walk + command recording ticks, and the batch EndDraw (flush) ticks.
    uint64_t g_prepassRecordTicks = 0;
    uint64_t g_prepassFlushTicks = 0;
    uint32_t g_prepassFrames = 0;
    struct WalkPhaseTimer
    {
        bool active = false;
        uint64_t last = 0;
        static uint64_t Now() noexcept
        {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            return static_cast<uint64_t>(now.QuadPart);
        }
        void Start(bool enable) noexcept
        {
            active = enable && IsWalkProfileEnabled();
            if (active)
            {
                last = Now();
            }
        }
        void Mark(int phase) noexcept
        {
            if (active)
            {
                const uint64_t now = Now();
                g_walkPhase[phase] += now - last;
                last = now;
            }
        }
        void Skip() noexcept
        {
            if (active)
            {
                last = Now();
            }
        }
    };
    struct WalkProfileScope
    {
        static inline WalkProfileScope* s_current = nullptr;
        WalkProfileScope* outer = nullptr;
        uint64_t start = 0;
        uint64_t childTicks = 0;
        uint32_t type = 0;
        bool active = false;
        void Begin(uint32_t elementType) noexcept
        {
            if (!IsWalkProfileEnabled())
            {
                return;
            }
            active = true;
            type = elementType;
            outer = s_current;
            s_current = this;
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            start = static_cast<uint64_t>(now.QuadPart);
        }
        ~WalkProfileScope()
        {
            if (!active)
            {
                return;
            }
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            const uint64_t total = static_cast<uint64_t>(now.QuadPart) - start;
            WalkProfileEntry& e = WalkProfile()[type];
            e.ticks += total - (std::min)(childTicks, total);
            ++e.count;
            s_current = outer;
            if (outer != nullptr)
            {
                outer->childTicks += total;
            }
        }
    };

    // WINUI_IMMEDIATE_PIPELINE=1: paint + Present on a worker thread, overlapped with the next frame's tick/layout/walk.
    bool IsPipelineEnabled()
    {
        static const bool s_pipeline = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_PIPELINE", nullptr, 0) != 0;
        return s_pipeline;
    }

    bool IsRetainedLayersEnabled()
    {
        static const bool s_retained = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_RETAINED_LAYERS", nullptr, 0) != 0;
        return s_retained;
    }

    // Prototype: WINUI_IMMEDIATE_HWND_SWAPCHAIN=1 presents each island's swapchain directly to the island's bridge HWND
    // (DWM composes it like a game's swapchain) instead of through a lifted-compositor SpriteVisual. The island keeps an
    // empty, brushless root sprite so hosting state is unchanged.
    bool IsHwndSwapChainEnabled()
    {
        static const bool s_hwnd = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_HWND_SWAPCHAIN", nullptr, 0) != 0;
        return s_hwnd;
    }

    uint32_t ReadEnvUInt(_In_z_ const wchar_t* name, uint32_t fallback)
    {
        wchar_t value[16]{};
        const DWORD length = GetEnvironmentVariableW(name, value, ARRAYSIZE(value));
        return (length > 0 && length < ARRAYSIZE(value)) ? static_cast<uint32_t>(wcstoul(value, nullptr, 10)) : fallback;
    }

    // WINUI_IMMEDIATE_SWAPCHAIN_BUFFERS=2..4: flip buffers per island swapchain. With 2, the next back buffer is the one
    // DWM is still showing, so a frame that misses a vblank waits a whole extra one; 3 lets the app run a frame ahead.
    uint32_t GetSwapChainBufferCount()
    {
        static const uint32_t s_count = (std::min)((std::max)(ReadEnvUInt(L"WINUI_IMMEDIATE_SWAPCHAIN_BUFFERS", 2), 2u), 4u);
        return s_count;
    }

    // WINUI_IMMEDIATE_WAITABLE=1: frame-latency waitable swapchain (max latency 1). Each painted frame first waits until
    // DXGI can accept a new frame, so work starts right after a vblank instead of blocking inside Present.
    bool IsWaitableSwapChainEnabled()
    {
        static const bool s_waitable = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_WAITABLE", nullptr, 0) != 0;
        return s_waitable;
    }

    // WINUI_IMMEDIATE_LAYER_BUDGET_MB=n: least-recently-used retained layers are released while their bitmaps exceed n MB.
    uint64_t GetRetainedLayerBudgetBytes()
    {
        static const uint64_t s_bytes = static_cast<uint64_t>(ReadEnvUInt(L"WINUI_IMMEDIATE_LAYER_BUDGET_MB", 0)) * 1024 * 1024;
        return s_bytes;
    }

    // WINUI_IMMEDIATE_LAYER_IDLE_FRAMES=n: frames a retained layer may go unused before it is released (default 240).
    uint32_t GetRetainedLayerIdleFrames()
    {
        static const uint32_t s_frames = ReadEnvUInt(L"WINUI_IMMEDIATE_LAYER_IDLE_FRAMES", 240);
        return s_frames;
    }

    // Prototype diagnostics: WINUI_IMMEDIATE_STATS=<path.txt> appends one line per painted island frame.
    FILE* GetStatsFile()
    {
        static FILE* s_file = []() -> FILE*
        {
            wchar_t buffer[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_STATS", buffer, ARRAYSIZE(buffer));
            FILE* file = nullptr;
            if (length > 0 && length < ARRAYSIZE(buffer) && (file = _wfsopen(buffer, L"w", _SH_DENYNO)) != nullptr)
            {
                fprintf(file, "frame island elements visited painted culled commands blits blitdx blitdy damagerects damagepx full walkus paintus reused scrollrepaint retainedhits retainedrebuilds retainedbails retainedfallbacks enddrawus presentus startus tickus layoutus renderingcbus prewalkus idleus prevtailus walkwallus walkcpuus prepaintcpuus paintcpuus tickcpuus layoutcpuus prewalkcpuus latencywaitus pipewaitus pipelined workerpaintus workerlatencywaitus\n");
                return file;
            }
            return nullptr;
        }();
        return s_file;
    }

    int64_t QpcMicroseconds() noexcept
    {
        static const int64_t s_frequency = []
        {
            LARGE_INTEGER f{};
            QueryPerformanceFrequency(&f);
            return f.QuadPart;
        }();
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        // Split so ticks * 1e6 can't overflow int64 (at 19.2 MHz it would after ~5.5 days of uptime).
        return (now.QuadPart / s_frequency) * 1000000 + (now.QuadPart % s_frequency) * 1000000 / s_frequency;
    }

    // Frame-phase timestamps (QPC us) for the current UI-thread frame; see ImmediateRenderer::MarkFramePhase.
    int64_t g_framePhase[static_cast<size_t>(ImmediateRenderer::FramePhase::Count)] = {};
    int64_t g_renderingCallbackUs = 0;
    int64_t g_prevFrameEnd = 0;
    int64_t g_lastPaintEnd = 0;
    int64_t g_idleUs = 0;
    int64_t g_prevTailUs = 0;

    // ---- blocking ---- UI-thread CPU per phase (QueryThreadCycleTime) next to wall time: wall - CPU = time blocked.
    uint64_t g_framePhaseCycles[static_cast<size_t>(ImmediateRenderer::FramePhase::Count)] = {};
    uint64_t ThreadCycles() noexcept
    {
        ULONG64 cycles = 0;
        QueryThreadCycleTime(GetCurrentThread(), &cycles);
        return cycles;
    }
    // Thread cycles per microsecond of a busy spin; converts cycle deltas to CPU us. Re-measured every 60 frames.
    double MeasureCyclesPerUs() noexcept
    {
        const int64_t start = QpcMicroseconds();
        const uint64_t c0 = ThreadCycles();
        volatile uint64_t sink = 0;
        while (QpcMicroseconds() - start < 2000)
        {
            for (int i = 0; i < 1000; ++i) { sink = sink + i; }
        }
        const int64_t elapsed = QpcMicroseconds() - start;
        const uint64_t cycles = ThreadCycles() - c0;
        return elapsed > 0 ? static_cast<double>(cycles) / static_cast<double>(elapsed) : 0.0;
    }
    double g_cyclesPerUs = 0;

    HRESULT CapturePresentedBuffer(_In_ IDXGISwapChain1* swapChain, _In_z_ const wchar_t* path)
    {
        DXGI_SWAP_CHAIN_DESC1 desc{};
        IFC_RETURN(swapChain->GetDesc1(&desc));
        // Flip model: buffer 0 is the next back buffer; the last buffer is the one just presented.
        ComPtr<ID3D11Texture2D> presented;
        IFC_RETURN(swapChain->GetBuffer(desc.BufferCount - 1, IID_PPV_ARGS(&presented)));
        ComPtr<ID3D11Device> device;
        presented->GetDevice(&device);
        D3D11_TEXTURE2D_DESC textureDesc{};
        presented->GetDesc(&textureDesc);
        textureDesc.Usage = D3D11_USAGE_STAGING;
        textureDesc.BindFlags = 0;
        textureDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        textureDesc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        IFC_RETURN(device->CreateTexture2D(&textureDesc, nullptr, &staging));
        ComPtr<ID3D11DeviceContext> context;
        device->GetImmediateContext(&context);
        context->CopyResource(staging.Get(), presented.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        IFC_RETURN(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped));
        auto unmap = wil::scope_exit([&] { context->Unmap(staging.Get(), 0); });

        const uint32_t rowBytes = textureDesc.Width * 4;
        BITMAPFILEHEADER fileHeader{};
        BITMAPINFOHEADER infoHeader{};
        infoHeader.biSize = sizeof(infoHeader);
        infoHeader.biWidth = static_cast<LONG>(textureDesc.Width);
        infoHeader.biHeight = -static_cast<LONG>(textureDesc.Height);
        infoHeader.biPlanes = 1;
        infoHeader.biBitCount = 32;
        infoHeader.biCompression = BI_RGB;
        fileHeader.bfType = 0x4D42;
        fileHeader.bfOffBits = sizeof(fileHeader) + sizeof(infoHeader);
        fileHeader.bfSize = fileHeader.bfOffBits + rowBytes * textureDesc.Height;

        wil::unique_hfile file(CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file)
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        DWORD written = 0;
        WriteFile(file.get(), &fileHeader, sizeof(fileHeader), &written, nullptr);
        WriteFile(file.get(), &infoHeader, sizeof(infoHeader), &written, nullptr);
        for (uint32_t y = 0; y < textureDesc.Height; ++y)
        {
            WriteFile(file.get(), static_cast<const uint8_t*>(mapped.pData) + y * mapped.RowPitch, rowBytes, &written, nullptr);
        }
        return S_OK;
    }

    ColorF ToColor(uint32_t argb, float opacity) noexcept
    {
        ColorF c;
        c.a = ((argb >> 24) & 0xff) / 255.0f * opacity;
        c.r = ((argb >> 16) & 0xff) / 255.0f;
        c.g = ((argb >> 8) & 0xff) / 255.0f;
        c.b = (argb & 0xff) / 255.0f;
        return c;
    }

    enum class BrushResult { None, Color, Unsupported };

    // Solid colors are exact; gradients are approximated by the average of their stops (the target scenes only use
    // them for subtle control borders). Anything else is unsupported.
    BrushResult ResolveBrush(_In_opt_ CBrush* brush, float opacity, _Out_ ColorF* color) noexcept
    {
        *color = {};
        if (brush == nullptr)
        {
            return BrushResult::None;
        }
        const float brushOpacity = brush->m_eOpacity * opacity;
        if (auto solid = do_pointer_cast<CSolidColorBrush>(brush))
        {
            *color = ToColor(solid->m_rgb, brushOpacity);
            return color->a > 0 ? BrushResult::Color : BrushResult::None;
        }
        if (auto composition = do_pointer_cast<CXamlCompositionBrush>(brush))
        {
            // AcrylicBrush and other XamlCompositionBrushBase effects: paint the fallback color (the brush's own
            // "effects unavailable" rendering); callers report it through CompositionBrushDetail.
            *color = ToColor(composition->m_fallbackColor, brushOpacity);
            return color->a > 0 ? BrushResult::Color : BrushResult::None;
        }
        if (auto gradient = do_pointer_cast<CGradientBrush>(brush))
        {
            float a = 0, r = 0, g = 0, b = 0;
            uint32_t count = 0;
            if (gradient->m_pStops != nullptr)
            {
                for (CDependencyObject* item : *gradient->m_pStops)
                {
                    if (auto stop = do_pointer_cast<CGradientStop>(item))
                    {
                        const ColorF c = ToColor(stop->m_rgb, 1.0f);
                        a += c.a; r += c.r; g += c.g; b += c.b;
                        ++count;
                    }
                }
            }
            if (count == 0)
            {
                return BrushResult::None;
            }
            color->a = a / count * brushOpacity;
            color->r = r / count;
            color->g = g / count;
            color->b = b / count;
            return color->a > 0 ? BrushResult::Color : BrushResult::None;
        }
        return BrushResult::Unsupported;
    }

    // Unsupported-content detail for a brush painted with its fallback color, or nullptr.
    const wchar_t* CompositionBrushDetail(_In_opt_ CBrush* brush) noexcept
    {
        if (do_pointer_cast<CXamlCompositionBrush>(brush) == nullptr)
        {
            return nullptr;
        }
        const CClassInfo* info = brush->GetClassInformation();
        if (info != nullptr)
        {
            const xstring_ptr name = info->GetFullName();
            if (!name.IsNullOrEmpty() && wcsstr(name.GetBuffer(), L"AcrylicBrush") != nullptr)
            {
                return L"AcrylicBrush:fallback";
            }
        }
        // MUXC's AcrylicBrush is a custom type: the core class info only knows its XamlCompositionBrushBase base.
        DECLARE_CONST_STRING_IN_FUNCTION_SCOPE(c_acrylicBrush, L"Microsoft.UI.Xaml.Media.AcrylicBrush");
        if (brush->HasManagedPeer()
            && SUCCEEDED(FxCallbacks::FrameworkCallbacks_CheckPeerType(brush, c_acrylicBrush, FALSE)))
        {
            return L"AcrylicBrush:fallback";
        }
        return L"XamlCompositionBrush:fallback";
    }

    struct Fnv
    {
        uint64_t hash = 14695981039346656037ull;

        void Add(const void* data, size_t size) noexcept
        {
            auto bytes = static_cast<const uint8_t*>(data);
            for (size_t i = 0; i < size; ++i)
            {
                hash ^= bytes[i];
                hash *= 1099511628211ull;
            }
        }

        template <typename T> void AddValue(const T& value) noexcept { Add(&value, sizeof(value)); }
    };

    // Maps XAML family names ("XamlAutoFontFamily", "A, B", "ms-appx:///font.ttf#Name") to one installed family name.
    [[maybe_unused]] std::wstring ResolveFontFamily(_In_opt_ CFontFamily* family)
    {
        std::wstring name;
        xstring_ptr source;
        if (family != nullptr && SUCCEEDED(family->get_Source(&source)) && !source.IsNullOrEmpty())
        {
            name.assign(source.GetBuffer(), source.GetCount());
        }
        const auto comma = name.find(L',');
        if (comma != std::wstring::npos)
        {
            name.resize(comma);
        }
        const auto hash = name.find(L'#');
        if (hash != std::wstring::npos)
        {
            name = name.substr(hash + 1);
        }
        const auto first = name.find_first_not_of(L" \t");
        const auto last = name.find_last_not_of(L" \t");
        name = first == std::wstring::npos ? std::wstring() : name.substr(first, last - first + 1);
        if (name.empty() || _wcsicmp(name.c_str(), L"XamlAutoFontFamily") == 0)
        {
            name = L"Segoe UI";
        }
        return name;
    }

    // Coalesces damage into at most maxCount disjoint rects. ---- scrollgaps ---- overlaps are split rather than unioned
    // when the union would paint many extra pixels (ImmediateRenderingPolicy::CoalesceDamageRects).
    // WINUI_IMMEDIATE_GPU_QUADS=1: one bounding rect, because the painter's instanced GPU path is off on multi-rect
    // frames (D2D clips those with a mask layer that does not interleave with direct D3D draws).
    bool GpuQuadsSingleDamage() noexcept
    {
        static const bool s_enabled = []
        {
            wchar_t value[8] = {};
            const DWORD length = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_GPU_QUADS", value, ARRAYSIZE(value));
            return length == 1 && value[0] == L'1';
        }();
        return s_enabled;
    }

    void CoalesceDamage(_Inout_ std::vector<RectF>& rects, uint32_t maxCount)
    {
        ImmediateRenderingPolicy::CoalesceDamageRects(rects, GpuQuadsSingleDamage() ? 1u : maxCount);
    }

    // ---- scrollgaps ---- gap 1 (ImmediateRenderingPolicy::IsOffThreadScrollEnabled).
    constexpr float c_offThreadOverscan = 1.0f; // viewports walked beyond each edge of a DManip-moving scroller
    bool IsOffThreadScrollActive() noexcept
    {
        static const bool s_enabled = []
        {
            wchar_t value[8] = {};
            const DWORD length = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_OFFTHREAD_SCROLL", value, ARRAYSIZE(value));
            return length > 0 && length < ARRAYSIZE(value) && ImmediateRenderingPolicy::IsOffThreadScrollEnabled(value);
        }();
        return s_enabled;
    }

    // WINUI_IMMEDIATE_OFFTHREAD_LOG=<path.txt>: "walk <us> <scrollers> <cachedBytes>" per UI frame that has (or just
    // dropped) overscan caches; "rt <us> <tid> <dx> <dy> <ty>" per render-thread scroller frame.
    FILE* GetOffThreadLogFile() noexcept
    {
        static FILE* s_file = []() -> FILE*
        {
            wchar_t buffer[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_OFFTHREAD_LOG", buffer, ARRAYSIZE(buffer));
            return length > 0 && length < ARRAYSIZE(buffer) ? _wfsopen(buffer, L"w", _SH_DENYNO) : nullptr;
        }();
        return s_file;
    }

    bool IsDeviceLost(HRESULT hr) noexcept
    {
        return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == static_cast<HRESULT>(0x8899000CL) /* D2DERR_RECREATE_TARGET */;
    }
}



namespace ImmediateRenderingDetail
{
    enum class CommandType : uint8_t
    {
        Nop, FillRect, FillRounded, StrokeRounded, Text, GlyphRun, Bitmap, FillPath, StrokePath,
        PushLayer, PopLayer, PushRoundedClip, PopRoundedClip,
        // S13 (ImmediateRenderer.Materials.cpp). Gradients: paths[index] (no verbs: rounded rect `rect`); Shadow: blur in
        // `thickness`, offset in sourceRect.left/top; Backdrop: blur in `thickness`.
        FillGradient, FillPathGradient, Shadow, Backdrop,
        // ---- shapes ---- (ImmediateRenderer.Shapes.cpp) BrushFill/BrushStroke: paths[index] with a paint (no verbs:
        // rounded rect `rect`); BrushGlyphRun: glyphRuns[index] with a paint.
        BrushFill, BrushStroke, BrushGlyphRun,
        // ---- clips3d ---- (ImmediateRenderer.Clips3D.inl). PushGeometryClip: path in paths[key] (element DIPs, under
        // transform), rect = path bounds; PushPerspective: layer rect (0, 0, w, h) in layer DIPs, perspective[key] maps it
        // into the enclosing surface, clip = enclosing clip.
        PushGeometryClip, PopGeometryClip, PushPerspective, PopPerspective,
        // ---- text ----
        InvertRect, // CompositeMode DestInvert: MASK_INVERT of `rect` filled with `color`
    };

    struct Command
    {
        CommandType type = CommandType::FillRect;
        Matrix3x2F transform;  // DIPs, element -> island
        RectF clip;            // DIPs, island space; always set (unclipped = island bounds)
        RectF rect;            // DIPs, element space
        RectF deviceBounds;    // physical pixels, island space (clipped); for pushes, the union of the group
        ColorF color;
        float radiusX = 0;
        float radiusY = 0;
        float thickness = 0;
        float fontSize = 0;
        float opacity = 1;
        uint32_t fontWeight = 400;
        uint32_t index = 0;    // Text: strings (text, family); GlyphRun: glyphRuns; Push*: index of the matching pop
        uint64_t key = 0;      // Bitmap
        RectF sourceRect;      // Bitmap, pixels; empty = whole bitmap
        const CUIElement* owner = nullptr;
        uint32_t foldedFrom = UINT32_MAX; // index of the opacity group folded into this command (subtree reuse)
        bool pinned = false;   // PushLayer of an independent layer: never folded (the render thread re-evaluates it)
        // ---- imaging ----
        uint64_t generation = 0; // Bitmap: pixel generation of `key` (ImageSurfaceWrapper::GetContentGeneration)
        // ---- retained layers ---- drawing commands: element-space ink bounds (empty = unknown)
        RectF ink;
    };

    struct GlyphRunData
    {
        ComPtr<IDWriteFontFace> face;
        float emSize = 0;
        uint32_t bidiLevel = 0;
        std::vector<uint16_t> indices;
        std::vector<float> advances;
        std::vector<GlyphOffset> offsets;
        std::shared_ptr<const ImmediateRenderingShapes::Paint> paint; // ---- shapes ---- BrushGlyphRun
        // ---- text ----
        bool useColorFont = true; // false when XAML resolved the run to monochrome outlines (IsColorFontEnabled=False)
        // WINUI_IMMEDIATE_CLIP_LOOKAHEAD: black box from design metrics, computed on first use (0 unknown, 1 ok, 2 failed).
        mutable uint8_t tightInkState = 0;
        mutable RectF tightInk;
    };

    // Per-element drawing summary used for damage. Content and group (opacity layer / rounded clip around the children)
    // are diffed separately so an unchanged group does not damage everything under it.
    struct ElementRecord
    {
        bool hasContent = false;
        RectF bounds;            // physical pixels, island space, clipped; union of the element's own commands
        RectF relBounds;         // physical pixels relative to the innermost scroller's content origin; not clipped by viewports
        uint64_t signature = 14695981039346656037ull;
        const CUIElement* scroller = nullptr; // innermost ScrollContentPresenter
        RectF cover;             // physical pixels: the element's drawing is uniform inside this rect (blit reuse)

        bool hasGroup = false;
        RectF groupBounds;       // physical pixels, union of the group's commands
        uint64_t groupSignature = 0;
        RectF roundedClip;       // physical pixels; non-empty when the group is a rounded clip
        float roundedRadius = 0; // physical pixels
    };

    struct ScrollerInfo
    {
        const CUIElement* presenter = nullptr;
        const CUIElement* parent = nullptr;
        RectF viewport;          // physical pixels, island space
        float offsetX = 0;       // physical pixels: content origin in island space
        float offsetY = 0;
        bool hasContent = false;
        // ---- scrolling ----
        float zoom = 1;          // content world scale (DManip ZoomFactor x ancestors); blits need it unchanged
    };

    struct PathGeometryData
    {
        std::vector<PathVerb> verbs;
        std::vector<PointF> points;
        bool nonZero = false;
        // FillGradient/FillPathGradient
        std::vector<GradientStop> stops;
        PointF gradientStart, gradientEnd;
        float gradientOpacity = 1;
        std::shared_ptr<const ImmediateRenderingShapes::Paint> paint; // ---- shapes ---- BrushFill/BrushStroke
    };

    // Output range of one walked subtree (children included), recorded post-order so a subtree's descendant spans are
    // [spanBegin, own index). The parent context it was walked in is the reuse key.
    struct SubtreeSpan
    {
        const CUIElement* element = nullptr;
        Matrix3x2F world;
        RectF clip;
        RectF contentClip;
        float scale = 1;
        float offsetX = 0;
        float offsetY = 0;
        const CUIElement* scroller = nullptr;
        uint32_t cmdBegin = 0, cmdEnd = 0;
        uint32_t strBegin = 0, strEnd = 0;
        uint32_t glyphBegin = 0, glyphEnd = 0;
        uint32_t pathBegin = 0, pathEnd = 0;
        uint32_t bitmapBegin = 0, bitmapEnd = 0;
        uint32_t recordBegin = 0, recordEnd = 0;
        uint32_t spanBegin = 0;
        bool leaf = false;        // WINUI_IMMEDIATE_REUSE_TRANSFORMED: element without children
        bool clipDropped = false; // a command was dropped because it was entirely outside its clip
    };

    // A Bitmap command's pixels. key is the image's stable identity (its ImageSurfaceWrapper, so an animated GIF or a
    // WriteableBitmap keeps one painter bitmap) and generation identifies the current pixels (unique process-wide).
    struct BitmapRef
    {
        xref_ptr<IPALSurface> surface;
        uint64_t key = 0;
        uint64_t generation = 0;
        bool borrow = false; // decoded surface XAML never writes again: a CPU painter may draw from it in place
    };

    // ---- retained layers ---- Per independent layer (parallel to DisplayList::layers), computed by the UI thread: whether
    // its subtree can be drawn from a cached bitmap in the layer element's space, and how.
    struct RetainedLayerInfo
    {
        bool ok = false;
        uint8_t reason = 0;         // why not ok (stats only)
        uint64_t signature = 0;     // subtree content in element space
        RectF bounds;               // element DIPs covered by the cache
        float rasterScale = 1;      // cache pixels per element DIP
        uint32_t pixelWidth = 0;
        uint32_t pixelHeight = 0;
        Matrix3x2F toLocal;         // inverse of the layer's world0 (island DIPs -> element DIPs)
        uint32_t anchor = 0;        // first drawing command of the subtree
        Matrix3x2F anchorToWorld;   // world0 * inverse(anchor transform at the walk): world = anchorToWorld * anchor transform
        std::vector<uint64_t> fieldHashes;
        uint64_t parts[5] = {};     // diagnostics: transform, clip, fields, payload, bounds hashes
        std::vector<float> xforms;  // element-space transform of each subtree command (compared with a tolerance: float noise)
    };

    // Painter-side cached layers of an island, keyed by the layer element (guarded by IndependentState::mutex).
    struct RetainedLayerCache
    {
        struct Entry
        {
            uint64_t signature = 0;
            uint32_t pixelWidth = 0;
            uint32_t pixelHeight = 0;
            float rasterScale = 0;
            uint64_t lastUsed = 0;
            uint64_t parts[5] = {};
            std::vector<uint64_t> fieldHashes;
            RectF bounds;
            std::vector<float> xforms;
            // WINUI_IMMEDIATE_LAYER_DEMOTE: consecutive stale frames; a demoted layer draws inline until its signature
            // holds for two frames.
            uint32_t streak = 0;
            // WINUI_IMMEDIATE_LAYER_DEMOTE_WINDOW: one bit per use (1 = stale), newest in bit 0.
            uint8_t staleBits = 0;
            uint64_t historyFrame = ~0ull;
            bool demoted = false;
            uint64_t demotedSig = 0;
            uint32_t stable = 0;
            // WINUI_IMMEDIATE_LAYER_PREPASS: frame the prepass rebuilt / demoted this layer, so the main pass neither
            // re-runs demotion bookkeeping nor counts the rebuild as a hit.
            uint64_t rebuiltFrame = ~0ull;
            uint64_t demotedFrame = ~0ull;
        };
        std::unordered_map<const CUIElement*, Entry> entries;
        uint64_t frame = 0;
        uint32_t hits = 0, rebuilds = 0, bails = 0, fallbacks = 0; // since the last stats line
        uint32_t demotedDraws = 0, demotions = 0, promotions = 0;
        uint32_t bailReasons[10] = {};
        uint32_t staleReasons[9] = {};
        std::wstring sample;
        uint32_t sampledMask = 0; // new, xform, clip, fields, payload, bounds, size, scale, unknown
    };

    struct DisplayList
    {
        std::vector<Command> commands;
        std::vector<std::wstring> strings;
        std::vector<GlyphRunData> glyphRuns;
        std::vector<PathGeometryData> paths; // FillPath/StrokePath: index
        std::vector<BitmapRef> bitmaps; // Bitmap commands: decoded software surfaces
        std::unordered_map<const CUIElement*, ElementRecord> records;
        std::vector<const CUIElement*> recordOrder; // records in creation order (subtree spans index this)
        std::vector<ScrollerInfo> scrollers;
        std::vector<SubtreeSpan> spans;
        std::unordered_map<const CUIElement*, uint32_t> spanIndex;
        uint32_t uncacheable = 0; // bumped by content that depends on more than the parent context (popups, scrollers)
        uint32_t clippedDrops = 0; // commands dropped by Emitter::Push for lying outside their clip
        // Open windowed popups found by the island walk and the world transform of their child (S14).
        std::vector<std::pair<CPopup*, CMILMatrix>> windowedPopups;
        std::vector<IndependentLayer> layers; // innermost first
        std::vector<RetainedLayerInfo> retained; // ---- retained layers ---- parallel to layers (empty when disabled)
        int64_t snapshotQpc = 0;  // QPC (microseconds) when the walk sampled the animation clocks
        // ---- clips3d ----
        std::vector<IImmediatePainter::Matrix4x4F> perspective; // PushPerspective: key
        // ---- dmanip ---- ScrollPresenter hand-off visuals (VisualInteractionSource sources) and their island placement
        // (physical pixels): ImmediateRenderer::SyncHitProxies keeps them hit-testable under the island sprite.
        struct HitProxyEntry
        {
            ComPtr<WUComp::IVisual> visual;
            float x = 0, y = 0, scaleX = 1, scaleY = 1;
            // ---- scrollgaps ---- full element -> island (physical pixels) transform, row vectors (Visual.TransformMatrix):
            // 3D/perspective ancestors and rotations hit-test like the painted content.
            float matrix[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        };
        std::vector<HitProxyEntry> hitProxies;

        // ---- scrollgaps ---- gap 1: a DManip-moving ScrollViewer's content walked with an overscan clip. The display list
        // holds [cmdBegin, cmdEnd) clipped to the viewport; `overscan` holds the same commands unclipped, which the
        // render thread translates by the DManip transform change while the UI thread is blocked.
        struct OffThreadScroller
        {
            uint32_t cmdBegin = 0, cmdEnd = 0;
            std::vector<Command> overscan;
            RectF viewport;          // DIPs, island space
            float maxDx = 0, maxDy = 0; // DIPs: the overscan beyond each edge
            RenderingBackend::PointF remaining; // DIPs from the walked position to DManip's inertia end
        };
        std::vector<OffThreadScroller> offThreadScrollers;

        ElementRecord& Record(_In_ const CUIElement* element)
        {
            auto result = records.try_emplace(element);
            if (result.second)
            {
                recordOrder.push_back(element);
            }
            return result.first->second;
        }
    };

    struct WalkContext
    {
        CMILMatrix world{ true };
        RectF clip;              // DIPs, island space
        RectF contentClip;       // DIPs, island space; clip accumulated inside the innermost scroller's content
        float scale = 1;
        int scroller = -1;       // index into DisplayList::scrollers
        float offsetX = 0;       // DIPs: innermost scroller content origin
        float offsetY = 0;
        bool scrollerContent = false;
        // ---- clips3d ----
        bool has3D = false;      // world4 is not a 2D transform (Projection / Transform3D / 3D facades above)
        bool inLayer = false;    // inside a perspective layer: world/clip are relative to the layer surface
        double world4[4][4] = { {1,0,0,0}, {0,1,0,0}, {0,0,1,0}, {0,0,0,1} }; // element -> island, row vectors
        double layerInverse[3][3] = { {1,0,0}, {0,1,0}, {0,0,1} };             // island DIPs -> layer DIPs
        RectF surface{ -1e7f, -1e7f, 1e7f, 1e7f }; // DIPs: the target (perspective layers are at most this size)
        // ---- scrollgaps ---- gap 1: inside an overscan walk (clip is beyond the viewport; no subtree reuse).
        bool overscan = false;
        RectF overscanViewport;  // DIPs, island space: the moving scroller's real viewport
    };
}

using namespace ImmediateRenderingDetail;

struct ImmediateRenderer::IslandState
{
    std::unique_ptr<IImmediatePainter> painter;
    ComPtr<IDXGISwapChain1> swapChain;
    // WINUI_IMMEDIATE_WAITABLE: signaled when the swapchain can accept another frame (closed with the island).
    struct WaitableHandle
    {
        HANDLE handle = nullptr;
        WaitableHandle() = default;
        WaitableHandle(const WaitableHandle&) = delete;
        WaitableHandle& operator=(const WaitableHandle&) = delete;
        WaitableHandle(WaitableHandle&& other) noexcept : handle(other.handle) { other.handle = nullptr; }
        WaitableHandle& operator=(WaitableHandle&& other) noexcept
        {
            if (this != &other)
            {
                reset(other.handle);
                other.handle = nullptr;
            }
            return *this;
        }
        ~WaitableHandle() { reset(); }
        void reset(HANDLE value = nullptr) noexcept
        {
            if (handle)
            {
                CloseHandle(handle);
            }
            handle = value;
        }
    } frameLatencyWaitable;
    ComPtr<WUComp::ISpriteVisual> sprite;
    ComPtr<WUComp::ICompositionSurfaceBrush> surfaceBrush;
    uint32_t width = 0;
    uint32_t height = 0;
    float scale = 0;
    float brushScale = 0;
    // Scale applied to the island sprite to cancel the display scale its host applies (0 = not set yet).
    float spriteScale = 0;
    bool hwndPresent = false;
    bool fullDamage = true;
    std::unordered_map<const CUIElement*, ElementRecord> records;
    std::unordered_map<const CUIElement*, ScrollerInfo> scrollers;
    // Damage of the last presented frame, repainted again when WINUI_IMMEDIATE_PRESENT_UNION=1 (diagnostic: flip-model
    // Present1 dirty rects already carry the rest of the previous buffer forward, so this is off by default).
    std::vector<RectF> presentedDamage;
    bool presentedFull = true;
    // Decoded image surfaces uploaded to the painter (EnsureBitmap), keyed by BitmapRef::key. The surface reference keeps
    // the uploaded (possibly borrowed) pixels alive while the painter holds the bitmap; entries unused for
    // c_bitmapIdleFrames are released.
    struct BitmapEntry
    {
        xref_ptr<IPALSurface> surface;
        uint64_t lastUsed = 0;
        uint64_t generation = 0;
    };
    std::unordered_map<uint64_t, BitmapEntry> bitmaps;
    uint64_t frames = 0;
    DisplayList previousWalk;
    // S14: an island's open windowed popups, each painted into its own swap chain hosted in the popup window.
    struct WindowedPopup
    {
        xref_ptr<CPopup> popup;
        std::unique_ptr<IslandState> surface;
        int64_t openedUs = 0;
        bool presented = false;
    };
    std::vector<WindowedPopup> popups;
    bool windowedPopup = false; // this state paints a windowed popup's window
    IndependentIsland independent;
    RetainedLayerCache retained; // ---- retained layers ----

    // ---- dmanip ---- InteractionTracker input redirection (ScrollPresenter wheel and TryRedirectForManipulation)
    // hit-tests the island's Composition tree, which in immediate mode is only this sprite. Each walked ScrollPresenter's
    // hand-off visual is parented under the sprite through a positioner at its island placement, with a transparent
    // sprite child sized to it (RelativeSizeAdjustment) as the hit target. Nothing is drawn.
    struct HitProxy
    {
        ComPtr<WUComp::IVisual> handOff;
        ComPtr<WUComp::IVisual> positioner;
        ComPtr<WUComp::IVisual> hit;
        bool seen = false;
    };
    std::unordered_map<WUComp::IVisual*, HitProxy> hitProxies;

    static void RemoveChild(_In_opt_ WUComp::IVisual* parent, _In_opt_ WUComp::IVisual* child) noexcept
    {
        ComPtr<WUComp::IContainerVisual> container;
        ComPtr<WUComp::IVisualCollection> children;
        if (parent && child && SUCCEEDED(parent->QueryInterface(IID_PPV_ARGS(&container))) && SUCCEEDED(container->get_Children(&children)))
        {
            IGNOREHR(children->Remove(child));
        }
    }

    void RemoveHitProxy(_Inout_ HitProxy& proxy) noexcept
    {
        RemoveChild(proxy.handOff.Get(), proxy.hit.Get());
        RemoveChild(proxy.positioner.Get(), proxy.handOff.Get());
        ComPtr<WUComp::IVisual> root;
        if (sprite && SUCCEEDED(sprite.As(&root)))
        {
            RemoveChild(root.Get(), proxy.positioner.Get());
        }
    }

    ~IslandState()
    {
        for (auto& entry : hitProxies)
        {
            RemoveHitProxy(entry.second);
        }
    }
};

namespace
{
    // ---- dmanip ---- MUXC ScrollPresenter: a custom type, so the core class info only knows its FrameworkElement base.
    bool IsScrollPresenter(_In_ CUIElement* element) noexcept
    {
        DECLARE_CONST_STRING_IN_FUNCTION_SCOPE(c_scrollPresenter, L"Microsoft.UI.Xaml.Controls.Primitives.ScrollPresenter");
        return element->HasManagedPeer()
            && SUCCEEDED(FxCallbacks::FrameworkCallbacks_CheckPeerType(element, c_scrollPresenter, FALSE));
    }
}

// ---- dmanip ---- Parents the walked ScrollPresenter hand-off visuals under the island sprite (IslandState::HitProxy)
// and drops the ones no longer walked.
void ImmediateRenderer::SyncHitProxies(_In_ DCompTreeHost* dcompTreeHost, _Inout_ IslandState& state) noexcept
{
    const auto& entries = state.previousWalk.hitProxies;
    if (entries.empty() && state.hitProxies.empty())
    {
        return;
    }
    ComPtr<WUComp::IVisual> root;
    ComPtr<WUComp::IContainerVisual> rootContainer;
    ComPtr<WUComp::IVisualCollection> rootChildren;
    if (!state.sprite || FAILED(state.sprite.As(&root)) || FAILED(root.As(&rootContainer)) || FAILED(rootContainer->get_Children(&rootChildren)))
    {
        return;
    }
    for (auto& entry : state.hitProxies)
    {
        entry.second.seen = false;
    }
    WUComp::ICompositor* compositor = dcompTreeHost->GetCompositor();
    for (const auto& entry : entries)
    {
        auto found = state.hitProxies.find(entry.visual.Get());
        if (found == state.hitProxies.end())
        {
            IslandState::HitProxy proxy;
            proxy.handOff = entry.visual;
            ComPtr<WUComp::IContainerVisual> positioner;
            ComPtr<WUComp::ISpriteVisual> hit;
            ComPtr<WUComp::ICompositionColorBrush> transparent;
            ComPtr<WUComp::ICompositionBrush> brush;
            ComPtr<WUComp::IVisualCollection> children;
            ComPtr<WUComp::IContainerVisual> handOffContainer;
            ComPtr<WUComp::IVisual2> hitVisual2;
            if (FAILED(compositor->CreateContainerVisual(&positioner))
                || FAILED(compositor->CreateSpriteVisual(&hit))
                || FAILED(compositor->CreateColorBrushWithColor({ 0, 0, 0, 0 }, &transparent))
                || FAILED(transparent.As(&brush))
                || FAILED(hit->put_Brush(brush.Get()))
                || FAILED(positioner.As(&proxy.positioner))
                || FAILED(hit.As(&proxy.hit))
                || FAILED(hit.As(&hitVisual2))
                || FAILED(hitVisual2->put_RelativeSizeAdjustment({ 1, 1 }))
                || FAILED(entry.visual.As(&handOffContainer)))
            {
                continue;
            }
            // A hand-off visual parented elsewhere (Composition fallback) is left alone.
            if (FAILED(positioner->get_Children(&children)) || FAILED(children->InsertAtTop(entry.visual.Get())))
            {
                continue;
            }
            ComPtr<WUComp::IVisualCollection> handOffChildren;
            if (FAILED(handOffContainer->get_Children(&handOffChildren)) || FAILED(handOffChildren->InsertAtTop(proxy.hit.Get()))
                || FAILED(rootChildren->InsertAtTop(proxy.positioner.Get())))
            {
                state.RemoveHitProxy(proxy);
                continue;
            }
            found = state.hitProxies.emplace(entry.visual.Get(), std::move(proxy)).first;
            if (FILE* statsFile = GetStatsFile())
            {
                fprintf(statsFile, "# hitproxy add %p at %.1f,%.1f\n", static_cast<void*>(entry.visual.Get()), entry.x, entry.y);
                fflush(statsFile);
            }
        }
        found->second.seen = true;
        // ---- scrollgaps ---- the full 4x4 (offset/scale alone lose rotation, skew and perspective).
        IGNOREHR(found->second.positioner->put_TransformMatrix(*reinterpret_cast<const wfn::Matrix4x4*>(entry.matrix)));
    }
    for (auto it = state.hitProxies.begin(); it != state.hitProxies.end();)
    {
        if (!it->second.seen)
        {
            state.RemoveHitProxy(it->second);
            it = state.hitProxies.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

ImmediateRenderer::ImmediateRenderer(Mode mode) noexcept
    : m_mode(mode)
    , m_independent(std::make_unique<IndependentState>())
{
    SetCaptureElementCallback(&ImmediateRenderer::CaptureElementCallback);
    ImmediateAnimations::SetIsTargetImmediateCallback(&ImmediateRenderer::IsElementImmediateCallback); // ---- transitions
}

ImmediateRenderer::~ImmediateRenderer()
{
    StopPipelineThread();
    StopRenderThread();
    ReleaseResources();
}

void ImmediateRenderer::ReleaseResources() noexcept
{
    std::lock_guard<std::recursive_mutex> lock(m_independent->mutex);
    WaitForPipelineIdle();
    for (auto& entry : m_islands)
    {
        if (entry.second->painter)
        {
            IGNOREHR(entry.second->painter->SetPresentationSwapChain(nullptr));
        }
    }
    m_islands.clear();
    m_device.Reset();
    m_deviceTraced = false;
}

// gdilayers: releases painter layers and scratch (GDI+) left idle for ~2 s after the island stopped needing them, so a
// one-off large layer does not stay resident. Returns the delay to request another walk for the next trim, or 0 when
// nothing is held.
uint32_t ImmediateRenderer::TrimIdleResources(_In_ CXamlIslandRoot* island) noexcept
{
    std::lock_guard<std::recursive_mutex> lock(m_independent->mutex);
    WaitForPipelineIdle();
    auto found = m_islands.find(island);
    if (found == m_islands.end())
    {
        return 0;
    }
    const uint64_t now = GetTickCount64();
    uint32_t nextMs = 0;
    const auto trim = [&](IslandState& state)
    {
        if (!state.painter)
        {
            return;
        }
        const auto before = state.painter->GetResourceInventory();
        const uint32_t due = state.painter->TrimTransientResources(now);
        const auto after = state.painter->GetResourceInventory();
        if (after.surfaceBytes != before.surfaceBytes || after.cacheBytes != before.cacheBytes)
        {
            TraceResourceInventory(state.painter->GetDeviceIdentity().mode, after.surfaceBytes, after.cacheBytes,
                after.cachedObjectCount, 0);
        }
        if (due > 0 && (nextMs == 0 || due < nextMs))
        {
            nextMs = due;
        }
    };
    IslandState& state = *found->second;
    trim(state);
    for (auto& popup : state.popups)
    {
        if (popup.surface)
        {
            trim(*popup.surface);
        }
    }
    // Requested on every walk: any earlier walk clears the pending-walk flag, so a request from a previous frame cannot
    // be relied on (the frame scheduler keeps the earliest pending request).
    return nextMs;
}

uint32_t ImmediateRenderer::OnIslandHidden(_In_ CXamlIslandRoot* island) noexcept
{
    std::lock_guard<std::recursive_mutex> lock(m_independent->mutex);
    const int64_t now = QpcMicroseconds();
    const int64_t since = m_hiddenSinceUs.try_emplace(island, now).first->second;
    const int64_t elapsedMs = (now - since) / 1000;
    if (elapsedMs < c_trimHiddenDelayMs)
    {
        return static_cast<uint32_t>(c_trimHiddenDelayMs - elapsedMs);
    }
    WaitForPipelineIdle();

    auto found = m_islands.find(island);
    if (found == m_islands.end())
    {
        return 0;
    }
    IslandState& state = *found->second;
    for (auto& popup : state.popups)
    {
        if (popup.surface->sprite)
        {
            DetachWindowedPopupVisual(popup.popup.get(), popup.surface->sprite.Get());
        }
    }
    // The sprite stays the island's root until the next visible frame hosts a new one; dropping its brush releases the
    // composition surface's reference to the swap chain buffers now.
    if (state.sprite)
    {
        IGNOREHR(state.sprite->put_Brush(nullptr));
    }
    if (state.painter)
    {
        IGNOREHR(state.painter->SetPresentationSwapChain(nullptr));
    }
    m_islands.erase(found);

    if (m_device)
    {
        ComPtr<ID3D11DeviceContext> context;
        m_device->GetImmediateContext(&context);
        context->ClearState();
        context->Flush();
        ComPtr<IDXGIDevice3> dxgiDevice;
        if (SUCCEEDED(m_device.As(&dxgiDevice)))
        {
            dxgiDevice->Trim();
        }
    }
    // The last inventory came from the last painted frame; report the released island as owning nothing.
    TraceResourceInventory(m_mode, 0, 0, 0, 0);
    return 0;
}
void ImmediateRenderer::OnIslandRemoved(_In_ CXamlIslandRoot* island) noexcept
{
    std::lock_guard<std::recursive_mutex> lock(m_independent->mutex);
    WaitForPipelineIdle();
    m_hiddenSinceUs.erase(island);
    auto found = m_islands.find(island);
    if (found == m_islands.end())
    {
        return;
    }
    IslandState& state = *found->second;
    for (auto& popup : state.popups)
    {
        if (popup.surface && popup.surface->sprite)
        {
            DetachWindowedPopupVisual(popup.popup.get(), popup.surface->sprite.Get());
        }
    }
    if (state.painter)
    {
        IGNOREHR(state.painter->SetPresentationSwapChain(nullptr));
    }
    m_islands.erase(found); // ~IslandState removes the hit proxies
}

// ---- scrollgaps ---- closing a windowed popup can close its window's ContentIsland (and dispose the visuals in it)
// before the next walk prunes the popup, so the ScrollPresenter hand-off visuals parented there are removed now: XAML
// failfasts (RO_E_CLOSED) detaching from a disposed hand-off visual.
void ImmediateRenderer::OnWindowedPopupReleasing(_In_ CPopup* popup) noexcept
{
    std::lock_guard<std::recursive_mutex> lock(m_independent->mutex);
    WaitForPipelineIdle();
    for (auto& island : m_islands)
    {
        for (auto& entry : island.second->popups)
        {
            if (entry.popup.get() == popup && entry.surface)
            {
                for (auto& proxy : entry.surface->hitProxies)
                {
                    entry.surface->RemoveHitProxy(proxy.second);
                }
                entry.surface->hitProxies.clear();
            }
        }
    }
}

void ImmediateRenderer::PruneIslands(_In_ DCompTreeHost* dcompTreeHost)
{
    PruneFallenBack(dcompTreeHost);
    auto& renderData = dcompTreeHost->GetXamlIslandRenderData();
    std::lock_guard<std::recursive_mutex> lock(m_independent->mutex);
    WaitForPipelineIdle();
    for (auto it = m_hiddenSinceUs.begin(); it != m_hiddenSinceUs.end();)
    {
        it = renderData.find(it->first) == renderData.end() ? m_hiddenSinceUs.erase(it) : std::next(it);
    }
    for (auto it = m_islands.begin(); it != m_islands.end();)
    {
        if (renderData.find(it->first) == renderData.end())
        {
            if (it->second->painter)
            {
                IGNOREHR(it->second->painter->SetPresentationSwapChain(nullptr));
            }
            it = m_islands.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

_Check_return_ HRESULT ImmediateRenderer::EnsureDevice()
{
    if (m_device)
    {
        return S_OK;
    }

    if (m_mode == Mode::ImmediateD2DHardware || m_mode == Mode::ImmediateD2DSoftware)
    {
        // CreateD3DDeviceForMode emits DeviceInfo for the mode.
        DeviceIdentity identity{};
        IFC_RETURN(CreateD3DDeviceForMode(m_mode, m_device.ReleaseAndGetAddressOf(), &identity));
        m_deviceTraced = true;
        return S_OK;
    }

    // GDI+ paints on the CPU and only needs a device that owns the presentation swap chain. A dedicated device keeps
    // the painter off WinUI's shared, lock-guarded CD3D11Device.
    constexpr D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, m_device.ReleaseAndGetAddressOf(), nullptr, nullptr);
    if (FAILED(hr))
    {
        IFC_RETURN(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, m_device.ReleaseAndGetAddressOf(), nullptr, nullptr));
    }
    return S_OK;
}

_Check_return_ HRESULT ImmediateRenderer::EnsureIslandResources(
    _In_ DCompTreeHost* dcompTreeHost,
    _In_ CXamlIslandRoot* island,
    _Inout_ IslandState& state,
    uint32_t width,
    uint32_t height,
    float scale)
{
    IFC_RETURN(EnsureDevice());

    if (!state.painter)
    {
        PainterOptions options;
        options.width = width;
        options.height = height;
        options.dpiScale = scale;
        if (m_mode == Mode::ImmediateGdiPlus)
        {
            IFC_RETURN(CreateGdiPlusPainter(options, state.painter));
        }
        else
        {
            IFC_RETURN(CreateD2DPainter(m_mode, m_device.Get(), options, state.painter));
        }

        if (!m_deviceTraced)
        {
            const DeviceIdentity identity = state.painter->GetDeviceIdentity();
            TraceDeviceInfo(identity.mode, identity.adapterLuid, identity.isWarp, identity.featureLevel);
            m_deviceTraced = true;
        }

        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        IFC_RETURN(m_device.As(&dxgiDevice));
        IFC_RETURN(dxgiDevice->GetAdapter(&adapter));
        IFC_RETURN(adapter->GetParent(IID_PPV_ARGS(&factory)));

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = width;
        desc.Height = height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = GetSwapChainBufferCount();
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        desc.Flags = IsWaitableSwapChainEnabled() ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0;
        const HWND targetHwnd = (IsHwndSwapChainEnabled() && island) ? island->GetBridgeHostingHWND() : nullptr;
        if (targetHwnd)
        {
            // HWND swapchains don't support premultiplied alpha; the window is opaque.
            desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
            state.swapChain.Reset();
            IFC_RETURN(factory->CreateSwapChainForHwnd(m_device.Get(), targetHwnd, &desc, nullptr, nullptr, state.swapChain.ReleaseAndGetAddressOf()));
            IGNOREHR(factory->MakeWindowAssociation(targetHwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES));
            state.hwndPresent = true;
        }
        else
        {
            IFC_RETURN(factory->CreateSwapChainForComposition(m_device.Get(), &desc, nullptr, state.swapChain.ReleaseAndGetAddressOf()));
            state.hwndPresent = false;
        }
        state.frameLatencyWaitable.reset();
        if (desc.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT)
        {
            ComPtr<IDXGISwapChain2> swapChain2;
            if (SUCCEEDED(state.swapChain.As(&swapChain2)) && SUCCEEDED(swapChain2->SetMaximumFrameLatency(1)))
            {
                state.frameLatencyWaitable.reset(swapChain2->GetFrameLatencyWaitableObject());
            }
        }
        // Reports the present path actually taken, for benchmark logs (RenderBench prints it).
        SetEnvironmentVariableW(L"WINUI_IMMEDIATE_PRESENT_PATH", state.hwndPresent ? L"hwnd" : L"composition");
        IFC_RETURN(state.painter->SetPresentationSwapChain(state.swapChain.Get()));

        state.width = width;
        state.height = height;
        state.scale = scale;
        state.fullDamage = true;
        state.records.clear();
        state.scrollers.clear();
    }
    else if (state.width != width || state.height != height || state.scale != scale)
    {
        IFC_RETURN(state.painter->Resize(width, height, scale));
        state.width = width;
        state.height = height;
        state.scale = scale;
        state.fullDamage = true;
    }

    WUComp::ICompositor* compositor = dcompTreeHost->GetCompositor();
    if (!state.sprite)
    {
        state.spriteScale = 0;
    }
    if (!state.sprite && state.hwndPresent)
    {
        IFC_RETURN(compositor->CreateSpriteVisual(&state.sprite));
    }
    if (!state.sprite)
    {
        ComPtr<WUComp::ICompositionSurface> surface;
        IFC_RETURN(dcompTreeHost->CreateCompositionSurfaceForSwapChain(state.swapChain.Get(), &surface));
        IFC_RETURN(compositor->CreateSurfaceBrush(&state.surfaceBrush));
        IFC_RETURN(state.surfaceBrush->put_Surface(surface.Get()));
        IFC_RETURN(compositor->CreateSpriteVisual(&state.sprite));
        if (XamlProfilerTracing::IsProfilerEnabled())
        {
            RenderingResourceDiagnostics::LogResourceCreated(RenderingResourceDiagnostics::ResourceKind::SurfaceBrush);
            RenderingResourceDiagnostics::LogResourceCreated(RenderingResourceDiagnostics::ResourceKind::SpriteVisual);
        }
        ComPtr<WUComp::ICompositionBrush> brush;
        IFC_RETURN(state.surfaceBrush.As(&brush));
        IFC_RETURN(state.sprite->put_Brush(brush.Get()));
    }

    ComPtr<WUComp::IVisual> visual;
    IFC_RETURN(state.sprite.As(&visual));
    // The sprite, and the hit proxies under it, are laid out in the swap chain's physical pixels. An island's host already
    // applies the display scale to its root visual (XamlIslandRootScale uses RootScaleConfig::ParentApply), so the
    // sprite gets the inverse scale to land 1:1 on screen pixels; without it the content shows zoomed by the display
    // scale. Windowed popups size their sprite from the popup window's transform (AttachWindowedPopupVisual).
    IFC_RETURN(visual->put_Size({ static_cast<float>(width), static_cast<float>(height) }));
    if (island)
    {
        float systemScale = 1.0f;
        if (RootScale* rootScale = RootScale::GetRootScaleForElement(island))
        {
            systemScale = rootScale->GetSystemScale();
        }
        if (!(systemScale > 0))
        {
            systemScale = 1.0f;
        }
        const float spriteScale = 1.0f / systemScale;
        if (state.spriteScale != spriteScale)
        {
            IFC_RETURN(visual->put_Scale({ spriteScale, spriteScale, 1.0f }));
            state.spriteScale = spriteScale;
        }
    }
    if (state.surfaceBrush && state.brushScale != 1.0f)
    {
        IFC_RETURN(state.surfaceBrush->put_Stretch(WUComp::CompositionStretch_None));
        IFC_RETURN(state.surfaceBrush->put_HorizontalAlignmentRatio(0.0f));
        IFC_RETURN(state.surfaceBrush->put_VerticalAlignmentRatio(0.0f));
        state.brushScale = 1.0f;
    }

    // Host the sprite as the island's root, the same way DCompTreeHost::ConnectXamlIslandTargetRoots hosts the island's
    // comp node visual in Composition mode (which never happens here: no comp nodes are created).
    auto& renderDataMap = dcompTreeHost->GetXamlIslandRenderData();
    auto found = renderDataMap.find(island);
    if (found != renderDataMap.end() && island->GetContentRequested())
    {
        auto& renderData = found->second;
        if (renderData.m_islandRootVisual.Get() != visual.Get() && renderData.m_disconnectedRootVisual == nullptr)
        {
            ComPtr<ixp::IContentIslandExperimental> contentIslandExperimental;
            IFC_RETURN(island->GetContentIsland()->QueryInterface(IID_PPV_ARGS(&contentIslandExperimental)));
            IFC_RETURN(contentIslandExperimental->put_Root(visual.Get()));
            island->SetRootVisual(visual.Get());
            renderData.m_islandRootVisual = visual;
            renderData.contentConnected = true;
            if (XamlProfilerTracing::IsEnabled())
            {
                XamlProfilerTracing::NotifyRootSet(visual.Get(), reinterpret_cast<uint64_t>(island));
            }
        }
    }

    return S_OK;
}



void ImmediateRenderer::ReportUnsupported(_In_ CUIElement* element, _In_z_ const wchar_t* detail)
{
    const xstring_ptr className = element->GetClassName();
    std::wstring key(className.IsNullOrEmpty() ? L"" : className.GetBuffer());
    key += L'|';
    key += detail;
    if (m_deferredUnsupported != nullptr)
    {
        if (m_reportedUnsupported.find(key) == m_reportedUnsupported.end())
        {
            m_deferredUnsupported->emplace_back(className.IsNullOrEmpty() ? L"" : className.GetBuffer(), detail);
        }
        return;
    }
    if (m_reportedUnsupported.insert(key).second)
    {
        TraceUnsupportedContent(m_mode, className.IsNullOrEmpty() ? L"" : className.GetBuffer(), detail);
        if (FILE* statsFile = GetStatsFile())
        {
            fwprintf(statsFile, L"# unsupported %s %s\n", className.IsNullOrEmpty() ? L"" : className.GetBuffer(), detail);
        }
    }
}

FILE* ImmediateRenderer::StatsFile() noexcept
{
    return GetStatsFile();
}

namespace
{
    const RectF c_unbounded{ -1e7f, -1e7f, 1e7f, 1e7f };

    // DIPs -> physical pixels, rounded outward with a 1px antialiasing margin.
    RectF ToDevice(const RectF& r, float scale) noexcept
    {
        return { std::floor(r.left * scale) - 1, std::floor(r.top * scale) - 1, std::ceil(r.right * scale) + 1, std::ceil(r.bottom * scale) + 1 };
    }

    RectF ScaleRect(const RectF& r, float scale) noexcept
    {
        return { r.left * scale, r.top * scale, r.right * scale, r.bottom * scale };
    }

    RectF OffsetRect(const RectF& r, float dx, float dy) noexcept
    {
        return { r.left + dx, r.top + dy, r.right + dx, r.bottom + dy };
    }

    bool RectsNear(const RectF& a, const RectF& b) noexcept
    {
        constexpr float e = 0.01f;
        return std::fabs(a.left - b.left) < e && std::fabs(a.top - b.top) < e && std::fabs(a.right - b.right) < e && std::fabs(a.bottom - b.bottom) < e;
    }

    bool Contains(const RectF& outer, const RectF& inner) noexcept
    {
        return outer.left <= inner.left && outer.top <= inner.top && outer.right >= inner.right && outer.bottom >= inner.bottom;
    }

    int64_t Quantize(float v) noexcept
    {
        return std::llround(static_cast<double>(v) * 256.0);
    }

    bool IsDrawing(CommandType type) noexcept
    {
        switch (type)
        {
            case CommandType::Nop:
            case CommandType::PushLayer:
            case CommandType::PopLayer:
            case CommandType::PushRoundedClip:
            case CommandType::PopRoundedClip:
            case CommandType::PushGeometryClip:
            case CommandType::PopGeometryClip:
            case CommandType::PushPerspective:
            case CommandType::PopPerspective:
                return false;
            default:
                return true;
        }
    }

    bool IsPush(CommandType type) noexcept
    {
        return type == CommandType::PushLayer || type == CommandType::PushRoundedClip || type == CommandType::PushGeometryClip ||
            type == CommandType::PushPerspective;
    }

    bool IsPop(CommandType type) noexcept
    {
        return type == CommandType::PopLayer || type == CommandType::PopRoundedClip || type == CommandType::PopGeometryClip ||
            type == CommandType::PopPerspective;
    }

    // Hashes a transform relative to the innermost scroller's content origin, so content that only scrolled keeps its
    // signature (and can be reused by a ScrollPixels blit).
    void HashRelative(Fnv& fnv, const CMILMatrix& m, const WalkContext& ctx) noexcept
    {
        const int64_t values[] = {
            Quantize(m.GetM11()), Quantize(m.GetM12()), Quantize(m.GetM21()), Quantize(m.GetM22()),
            Quantize(m.GetDx() - ctx.offsetX), Quantize(m.GetDy() - ctx.offsetY),
            // ---- scrollgaps ---- unbounded edges must not depend on the offset (see the policy)
            ImmediateRenderingPolicy::QuantizeRelativeClipEdge(ctx.contentClip.left, ctx.offsetX),
            ImmediateRenderingPolicy::QuantizeRelativeClipEdge(ctx.contentClip.top, ctx.offsetY),
            ImmediateRenderingPolicy::QuantizeRelativeClipEdge(ctx.contentClip.right, ctx.offsetX),
            ImmediateRenderingPolicy::QuantizeRelativeClipEdge(ctx.contentClip.bottom, ctx.offsetY),
        };
        fnv.Add(values, sizeof(values));
    }

    // Flattens a XAML geometry into painter path verbs: quadratics are elevated to cubics and arcs are split into
    // cubic segments of at most 90 degrees. Hollow figures are stroked but not filled.
    constexpr double c_pi = 3.14159265358979323846;

    class PathFlattener final : public CXcpObjectBase<IPALGeometrySink>
    {
    public:
        PathGeometryData fill;
        PathGeometryData stroke;

        void BeginFigure(const XPOINTF& startPoint, bool fIsHollow) override
        {
            m_hollow = fIsHollow;
            m_current = startPoint;
            AddVerb(PathVerb::MoveTo, &startPoint, 1);
        }

        void EndFigure(bool fIsClosed) override
        {
            if (fIsClosed)
            {
                AddVerb(PathVerb::Close, nullptr, 0);
            }
            else if (!m_hollow)
            {
                // Fills close open figures implicitly; strokes must not.
                fill.verbs.push_back(PathVerb::Close);
            }
        }

        void AddArc(const XPOINTF& point, const XSIZEF& size, XFLOAT rotationAngle, bool fIsClockwise, bool fIsLargeArc) override
        {
            AppendArc(m_current, point, std::fabs(size.width), std::fabs(size.height), rotationAngle, fIsLargeArc, fIsClockwise);
        }

        void AddBezier(const XPOINTF& c1, const XPOINTF& c2, const XPOINTF& end) override
        {
            const XPOINTF pts[] = { c1, c2, end };
            AddVerb(PathVerb::CubicTo, pts, 3);
        }

        void AddLine(const XPOINTF& point) override
        {
            AddVerb(PathVerb::LineTo, &point, 1);
        }

        void AddQuadraticBezier(const XPOINTF& control, const XPOINTF& end) override
        {
            const XPOINTF p0 = m_current;
            const XPOINTF pts[] = {
                { p0.x + 2.0f / 3.0f * (control.x - p0.x), p0.y + 2.0f / 3.0f * (control.y - p0.y) },
                { end.x + 2.0f / 3.0f * (control.x - end.x), end.y + 2.0f / 3.0f * (control.y - end.y) },
                end,
            };
            AddVerb(PathVerb::CubicTo, pts, 3);
        }

        void AddLines(_In_reads_(uiCount) const XPOINTF* pPoints, XUINT32 uiCount) override
        {
            for (XUINT32 i = 0; i < uiCount; ++i) AddLine(pPoints[i]);
        }

        void AddBeziers(_In_reads_(uiCount) const XPOINTF* pPoints, XUINT32 uiCount) override
        {
            for (XUINT32 i = 0; i + 2 < uiCount; i += 3) AddBezier(pPoints[i], pPoints[i + 1], pPoints[i + 2]);
        }

        void AddQuadraticBeziers(_In_reads_(uiCount) const XPOINTF* pPoints, XUINT32 uiCount) override
        {
            for (XUINT32 i = 0; i + 1 < uiCount; i += 2) AddQuadraticBezier(pPoints[i], pPoints[i + 1]);
        }

        void SetFillMode(GeometryFillMode fillMode) override
        {
            fill.nonZero = stroke.nonZero = fillMode == GeometryFillMode::Winding;
        }

        _Check_return_ HRESULT Close() override { return S_OK; }

    private:
        void AddVerb(PathVerb verb, _In_reads_opt_(count) const XPOINTF* pts, uint32_t count)
        {
            stroke.verbs.push_back(verb);
            if (!m_hollow) fill.verbs.push_back(verb);
            for (uint32_t i = 0; i < count; ++i)
            {
                const PointF p{ pts[i].x, pts[i].y };
                stroke.points.push_back(p);
                if (!m_hollow) fill.points.push_back(p);
            }
            if (count > 0) m_current = pts[count - 1];
        }

        // SVG endpoint-to-center arc conversion (SVG 1.1 F.6.5), then cubic approximation per <= 90 degree segment.
        void AppendArc(const XPOINTF& p0, const XPOINTF& p1, float rx, float ry, float angleDegrees, bool largeArc, bool clockwise)
        {
            if ((p0.x == p1.x && p0.y == p1.y))
            {
                return;
            }
            if (rx < 1e-6f || ry < 1e-6f)
            {
                AddLine(p1);
                return;
            }
            const double phi = angleDegrees * c_pi / 180.0;
            const double cosPhi = std::cos(phi), sinPhi = std::sin(phi);
            const double dx = (p0.x - p1.x) / 2.0, dy = (p0.y - p1.y) / 2.0;
            const double x1 = cosPhi * dx + sinPhi * dy;
            const double y1 = -sinPhi * dx + cosPhi * dy;
            double rxd = rx, ryd = ry;
            const double lambda = (x1 * x1) / (rxd * rxd) + (y1 * y1) / (ryd * ryd);
            if (lambda > 1)
            {
                rxd *= std::sqrt(lambda);
                ryd *= std::sqrt(lambda);
            }
            const double num = rxd * rxd * ryd * ryd - rxd * rxd * y1 * y1 - ryd * ryd * x1 * x1;
            const double den = rxd * rxd * y1 * y1 + ryd * ryd * x1 * x1;
            double coef = den > 0 ? std::sqrt(std::max(0.0, num / den)) : 0;
            if (largeArc == clockwise) coef = -coef;
            const double cx1 = coef * rxd * y1 / ryd;
            const double cy1 = -coef * ryd * x1 / rxd;
            const double cx = cosPhi * cx1 - sinPhi * cy1 + (p0.x + p1.x) / 2.0;
            const double cy = sinPhi * cx1 + cosPhi * cy1 + (p0.y + p1.y) / 2.0;
            auto angle = [](double ux, double uy, double vx, double vy) {
                return std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
            };
            const double theta1 = angle(1, 0, (x1 - cx1) / rxd, (y1 - cy1) / ryd);
            double delta = angle((x1 - cx1) / rxd, (y1 - cy1) / ryd, (-x1 - cx1) / rxd, (-y1 - cy1) / ryd);
            if (clockwise && delta < 0) delta += 2 * c_pi;
            else if (!clockwise && delta > 0) delta -= 2 * c_pi;

            const int segments = std::max(1, static_cast<int>(std::ceil(std::fabs(delta) / (c_pi / 2) - 1e-6)));
            const double step = delta / segments;
            const double k = 4.0 / 3.0 * std::tan(step / 4);
            auto at = [&](double t, double ddx, double ddy) {
                // Point on the unit circle (plus derivative offset), mapped to the ellipse.
                const double ux = std::cos(t) + ddx, uy = std::sin(t) + ddy;
                return XPOINTF{ static_cast<float>(cx + rxd * cosPhi * ux - ryd * sinPhi * uy),
                                static_cast<float>(cy + rxd * sinPhi * ux + ryd * cosPhi * uy) };
            };
            double t = theta1;
            for (int i = 0; i < segments; ++i)
            {
                const double t2 = t + step;
                XPOINTF pts[] = {
                    at(t, -k * std::sin(t), k * std::cos(t)),
                    at(t2, k * std::sin(t2), -k * std::cos(t2)),
                    i == segments - 1 ? p1 : at(t2, 0, 0),
                };
                AddVerb(PathVerb::CubicTo, pts, 3);
                t = t2;
            }
        }

        XPOINTF m_current{};
        bool m_hollow = false;
    };

    struct Emitter
    {
        DisplayList& list;
        const CUIElement* element;
        const WalkContext& ctx;
        ElementRecord* record = nullptr;
        bool any = false;

        ElementRecord& Record()
        {
            if (record == nullptr)
            {
                record = &list.Record(element);
                if (!record->hasContent)
                {
                    record->hasContent = true;
                    record->bounds = {};
                    record->relBounds = {};
                    record->cover = c_unbounded;
                    record->scroller = ctx.scroller >= 0 ? list.scrollers[ctx.scroller].presenter : nullptr;
                }
            }
            return *record;
        }

        // coverLocal: element-space rect inside which this command draws uniformly (nullptr: nowhere).
        void Push(Command command, const RectF& localInk, const CMILMatrix& m, const RectF& clip, _In_opt_ const RectF* coverLocal)
        {
            ElementRecord& r = Record();
            command.transform = ToMatrix(m);
            command.clip = clip;
            command.owner = element;
            command.ink = localInk;

            Fnv fnv;
            fnv.hash = r.signature;
            fnv.AddValue(command.type);
            HashRelative(fnv, m, ctx);
            fnv.AddValue(command.rect);
            fnv.AddValue(command.color);
            fnv.AddValue(command.radiusX);
            fnv.AddValue(command.radiusY);
            fnv.AddValue(command.thickness);
            fnv.AddValue(command.fontSize);
            fnv.AddValue(command.fontWeight);
            fnv.AddValue(command.opacity);
            fnv.AddValue(command.key);
            fnv.AddValue(command.generation);
            fnv.AddValue(command.sourceRect);
            if (command.type == CommandType::Text)
            {
                const auto& text = list.strings[command.index];
                const auto& family = list.strings[command.index + 1];
                fnv.Add(text.data(), text.size() * sizeof(wchar_t));
                fnv.Add(family.data(), family.size() * sizeof(wchar_t));
            }
            else if (command.type == CommandType::GlyphRun || command.type == CommandType::BrushGlyphRun)
            {
                const GlyphRunData& run = list.glyphRuns[command.index];
                if (run.paint != nullptr)
                {
                    fnv.AddValue(run.paint->Hash());
                }
                fnv.AddValue(run.face.Get());
                fnv.AddValue(run.emSize);
                fnv.AddValue(run.bidiLevel);
                fnv.Add(run.indices.data(), run.indices.size() * sizeof(uint16_t));
                fnv.Add(run.advances.data(), run.advances.size() * sizeof(float));
                fnv.Add(run.offsets.data(), run.offsets.size() * sizeof(GlyphOffset));
                fnv.AddValue(run.useColorFont);
                // Glyph-run clips (trimming) are in glyph space; hash them relative to the content origin.
                // ---- scrollgaps ---- edges that are just the viewport's (which moves against scrolled content) hash
                // the content clip instead.
                const int64_t q[] = {
                    ImmediateRenderingPolicy::QuantizeRelativeClipEdge(clip.left > ctx.clip.left ? clip.left : ctx.contentClip.left, ctx.offsetX),
                    ImmediateRenderingPolicy::QuantizeRelativeClipEdge(clip.right < ctx.clip.right ? clip.right : ctx.contentClip.right, ctx.offsetX) };
                fnv.Add(q, sizeof(q));
            }
            else if (command.type == CommandType::FillPath || command.type == CommandType::StrokePath
                || command.type == CommandType::FillGradient || command.type == CommandType::FillPathGradient
                || command.type == CommandType::BrushFill || command.type == CommandType::BrushStroke)
            {
                const PathGeometryData& path = list.paths[command.index];
                if (path.paint != nullptr)
                {
                    fnv.AddValue(path.paint->Hash());
                }
                fnv.Add(path.verbs.data(), path.verbs.size() * sizeof(PathVerb));
                fnv.Add(path.points.data(), path.points.size() * sizeof(PointF));
                fnv.AddValue(path.nonZero);
                fnv.Add(path.stops.data(), path.stops.size() * sizeof(GradientStop));
                fnv.AddValue(path.gradientStart);
                fnv.AddValue(path.gradientEnd);
                fnv.AddValue(path.gradientOpacity);
            }
            r.signature = fnv.hash;

            const RectF ink = TransformRectBounds(m, localInk);
            const RectF rel = IntersectRect(ink, ctx.contentClip);
            if (!IsEmptyRect(rel))
            {
                r.relBounds = UnionRect(r.relBounds, ToDevice(OffsetRect(rel, -ctx.offsetX, -ctx.offsetY), ctx.scale));
            }

            const RectF device = IntersectRect(ink, clip);
            if (IsEmptyRect(device))
            {
                ++list.clippedDrops;
                return;
            }
            command.deviceBounds = ToDevice(device, ctx.scale);
            r.bounds = UnionRect(r.bounds, command.deviceBounds);

            if (coverLocal != nullptr && m.IsScaleOrTranslationOnly() && !IsEmptyRect(*coverLocal))
            {
                const RectF c = ScaleRect(IntersectRect(TransformRectBounds(m, *coverLocal), clip), ctx.scale);
                r.cover = IntersectRect(r.cover, { std::ceil(c.left), std::ceil(c.top), std::floor(c.right), std::floor(c.bottom) });
            }
            else
            {
                r.cover = {};
            }

            list.commands.push_back(command);
            any = true;
        }

        void Fill(const RectF& rect, float rx, float ry, const ColorF& color, const CMILMatrix& m)
        {
            if (IsEmptyRect(rect)) return;
            Command c;
            c.type = (rx > 0 || ry > 0) ? CommandType::FillRounded : CommandType::FillRect;
            c.rect = rect;
            c.radiusX = rx;
            c.radiusY = ry;
            c.color = color;
            const RectF interior{ rect.left + rx, rect.top + ry, rect.right - rx, rect.bottom - ry };
            Push(c, rect, m, ctx.clip, &interior);
        }

        void Stroke(const RectF& rect, float rx, float ry, float thickness, const ColorF& color, const CMILMatrix& m)
        {
            if (thickness <= 0 || rect.right < rect.left || rect.bottom < rect.top) return;
            Command c;
            c.type = CommandType::StrokeRounded;
            c.rect = rect;
            c.radiusX = rx;
            c.radiusY = ry;
            c.thickness = thickness;
            c.color = color;
            const float h = thickness / 2;
            const float r = std::max(rx, ry);
            const RectF hole{ rect.left + h + r, rect.top + h + r, rect.right - h - r, rect.bottom - h - r };
            Push(c, { rect.left - h, rect.top - h, rect.right + h, rect.bottom + h }, m, ctx.clip, &hole);
        }

        // thickness == 0: fill; otherwise stroke. localInk: element-space bounds of the drawing.
        void Path(PathGeometryData data, float thickness, const ColorF& color, const CMILMatrix& m, const RectF& localInk)
        {
            if (data.verbs.empty() || IsEmptyRect(localInk)) return;
            Command c;
            c.type = thickness > 0 ? CommandType::StrokePath : CommandType::FillPath;
            c.thickness = thickness;
            c.color = color;
            c.index = static_cast<uint32_t>(list.paths.size());
            list.paths.push_back(std::move(data));
            Push(c, localInk, m, ctx.clip, nullptr);
        }

        // S13: linear gradient fill of a rounded rect (data.verbs empty) or of a path (data.verbs set).
        void Gradient(PathGeometryData data, const RectF& rect, float rx, float ry, const CMILMatrix& m, const RectF& localInk)
        {
            if (IsEmptyRect(localInk) || data.stops.empty()) return;
            Command c;
            c.type = data.verbs.empty() ? CommandType::FillGradient : CommandType::FillPathGradient;
            c.rect = rect;
            c.radiusX = rx;
            c.radiusY = ry;
            c.index = static_cast<uint32_t>(list.paths.size());
            list.paths.push_back(std::move(data));
            Push(c, localInk, m, ctx.clip, nullptr);
        }

        // ---- shapes ---- Brush fill (thickness 0) or styled brush stroke of a rounded rect (data.verbs empty) or a path.
        void BrushPath(PathGeometryData data, std::shared_ptr<const ImmediateRenderingShapes::Paint> paint, float thickness,
            const RectF& rect, float rx, float ry, const CMILMatrix& m, const RectF& localInk)
        {
            if (paint == nullptr || IsEmptyRect(localInk) || (data.verbs.empty() && (rect.right < rect.left || rect.bottom < rect.top)))
            {
                return;
            }
            Command c;
            c.type = thickness > 0 ? CommandType::BrushStroke : CommandType::BrushFill;
            c.rect = rect;
            c.radiusX = rx;
            c.radiusY = ry;
            c.thickness = thickness;
            c.index = static_cast<uint32_t>(list.paths.size());
            data.paint = std::move(paint);
            list.paths.push_back(std::move(data));
            Push(c, localInk, m, ctx.clip, nullptr);
        }

        // S13: blurred shadow of a rounded rect. `clip` is the caster's parent clip (shadows escape the caster's clip).
        void Shadow(const RectF& rect, float rx, float ry, const ImmediateRenderingPolicy::ShadowLayer& layer, const CMILMatrix& m, const RectF& clip)
        {
            if (IsEmptyRect(rect) || !(layer.color.a > 0)) return;
            Command c;
            c.type = CommandType::Shadow;
            c.rect = rect;
            c.radiusX = rx;
            c.radiusY = ry;
            c.thickness = layer.blurRadius;
            c.sourceRect = { layer.offset.x, layer.offset.y, layer.offset.x, layer.offset.y };
            c.color = layer.color;
            Push(c, ImmediateRenderingPolicy::InflateForBlur(rect, layer.blurRadius, layer.offset), m, clip, nullptr);
        }

        // S13: blurs what is already painted under the rounded rect (AcrylicBrush).
        void Backdrop(const RectF& rect, float rx, float ry, float blurRadius, const CMILMatrix& m)
        {
            if (IsEmptyRect(rect)) return;
            Command c;
            c.type = CommandType::Backdrop;
            c.rect = rect;
            c.radiusX = rx;
            c.radiusY = ry;
            c.thickness = blurRadius;
            Push(c, rect, m, ctx.clip, nullptr);
        }

        // True when an earlier command of this display list draws under `rect`.
        bool HasPaintUnder(const RectF& rect, const CMILMatrix& m) const
        {
            const RectF device = ToDevice(IntersectRect(TransformRectBounds(m, rect), ctx.clip), ctx.scale);
            if (IsEmptyRect(device))
            {
                return false;
            }
            for (const Command& command : list.commands)
            {
                // A drop shadow alone is not a backdrop (it surrounds the popup content that casts it).
                const bool draws = command.type != CommandType::Nop && command.type != CommandType::PushLayer
                    && command.type != CommandType::PopLayer && command.type != CommandType::PushRoundedClip
                    && command.type != CommandType::PopRoundedClip && command.type != CommandType::Shadow
                    && command.type != CommandType::PushGeometryClip && command.type != CommandType::PopGeometryClip
                    && command.type != CommandType::PushPerspective && command.type != CommandType::PopPerspective;
                if (draws && !IsEmptyRect(IntersectRect(command.deviceBounds, device)))
                {
                    return true;
                }
            }
            return false;
        }

        // ---- text ----
        // CompositeMode DestInvert (the TextBox caret): MASK_INVERT of the rect over what is already painted.
        void Invert(const RectF& rect, const ColorF& color, const CMILMatrix& m)
        {
            if (IsEmptyRect(rect) || !(color.a > 0)) return;
            Command c;
            c.type = CommandType::InvertRect;
            c.rect = rect;
            c.color = color;
            Push(c, rect, m, ctx.clip, nullptr);
        }

        void Text(std::wstring text, std::wstring family, float fontSize, uint32_t weight, const RectF& layout, const RectF& ink, const ColorF& color)
        {
            if (text.empty() || fontSize <= 0) return;
            Command c;
            c.type = CommandType::Text;
            c.rect = layout;
            c.fontSize = fontSize;
            c.fontWeight = weight;
            c.color = color;
            c.index = static_cast<uint32_t>(list.strings.size());
            list.strings.push_back(std::move(text));
            list.strings.push_back(std::move(family));
            Push(c, ink, ctx.world, ctx.clip, nullptr);
        }

        void Glyphs(const DWRITE_GLYPH_RUN& run, const CMILMatrix& m, const ColorF& color, float clipLeft, float clipRight,
            std::shared_ptr<const ImmediateRenderingShapes::Paint> paint = nullptr, bool useColorFont = true)
        {
            if (run.glyphCount == 0 || run.fontFace == nullptr || run.glyphIndices == nullptr || !(run.fontEmSize > 0))
            {
                return;
            }
            GlyphRunData data;
            data.face = run.fontFace;
            data.emSize = run.fontEmSize;
            data.bidiLevel = run.bidiLevel;
            data.useColorFont = useColorFont;
            data.indices.assign(run.glyphIndices, run.glyphIndices + run.glyphCount);
            float width = 0;
            if (run.glyphAdvances != nullptr)
            {
                data.advances.assign(run.glyphAdvances, run.glyphAdvances + run.glyphCount);
            }
            else
            {
                // Painters require advances; take the design advances.
                data.advances.resize(run.glyphCount);
                std::vector<DWRITE_GLYPH_METRICS> metrics(run.glyphCount);
                DWRITE_FONT_METRICS fontMetrics{};
                run.fontFace->GetMetrics(&fontMetrics);
                if (SUCCEEDED(run.fontFace->GetDesignGlyphMetrics(run.glyphIndices, run.glyphCount, metrics.data(), run.isSideways)))
                {
                    for (uint32_t i = 0; i < run.glyphCount; ++i)
                    {
                        data.advances[i] = metrics[i].advanceWidth * run.fontEmSize / fontMetrics.designUnitsPerEm;
                    }
                }
            }
            for (float a : data.advances)
            {
                width += a;
            }
            if (run.glyphOffsets != nullptr)
            {
                data.offsets.resize(run.glyphCount);
                for (uint32_t i = 0; i < run.glyphCount; ++i)
                {
                    data.offsets[i] = { run.glyphOffsets[i].advanceOffset, run.glyphOffsets[i].ascenderOffset };
                }
            }

            const float em = run.fontEmSize;
            RectF ink = (run.bidiLevel & 1) ? RectF{ -width - em / 2, -em * 1.3f, em / 2, em * 0.6f }
                                            : RectF{ -em / 2, -em * 1.3f, width + em / 2, em * 0.6f };
            // ---- shapes ---- Glyphs positions every glyph by offset (zero advances): widen the ink to cover them.
            for (const auto& offset : data.offsets)
            {
                const float x = (run.bidiLevel & 1) ? -offset.advanceOffset : offset.advanceOffset;
                ink.left = std::min(ink.left, x - em / 2);
                ink.right = std::max(ink.right, x + em * 1.5f);
                ink.top = std::min(ink.top, -offset.ascenderOffset - em * 1.3f);
                ink.bottom = std::max(ink.bottom, -offset.ascenderOffset + em * 0.6f);
            }
            RectF clip = ctx.clip;
            if (clipLeft > -1e30f || clipRight < 1e30f)
            {
                const RectF glyphClip{ std::max(clipLeft, ink.left), ink.top - em, std::min(clipRight, ink.right), ink.bottom + em };
                if (IsEmptyRect(glyphClip))
                {
                    return;
                }
                clip = IntersectRect(clip, TransformRectBounds(m, glyphClip));
                ink = IntersectRect(ink, glyphClip);
            }

            Command c;
            c.type = paint != nullptr ? CommandType::BrushGlyphRun : CommandType::GlyphRun;
            c.color = color;
            c.fontSize = em;
            c.index = static_cast<uint32_t>(list.glyphRuns.size());
            data.paint = std::move(paint);
            list.glyphRuns.push_back(std::move(data));
            Push(c, ink, m, clip, nullptr);
        }

        // Draws the source rect (bitmap pixels) of a decoded surface into dest (element space). rx/ry > 0 clips the
        // image to a rounded rect (ImageBrush on an Ellipse or rounded Border).
        void Bitmap(const BitmapRef& bitmap, const RectF& dest, const RectF& source, float opacity, const CMILMatrix& m,
            const RectF& clipRect, float rx, float ry, _In_opt_ const CMILMatrix* clipTransform = nullptr)
        {
            if (IsEmptyRect(dest) || !(opacity > 0))
            {
                return;
            }
            size_t pushIndex = SIZE_MAX;
            // clipTransform (---- shapes ----): the clip is in a different space than the bitmap (transformed ImageBrush).
            if (rx > 0 || ry > 0 || clipTransform != nullptr)
            {
                pushIndex = list.commands.size();
                Command push;
                push.type = CommandType::PushRoundedClip;
                push.transform = ToMatrix(clipTransform != nullptr ? *clipTransform : m);
                push.rect = clipRect;
                push.radiusX = rx;
                push.radiusY = ry;
                push.owner = element;
                list.commands.push_back(push);
            }
            Command c;
            c.type = CommandType::Bitmap;
            c.rect = dest;
            c.sourceRect = source;
            c.opacity = opacity;
            c.radiusX = rx;
            c.radiusY = ry;
            c.key = bitmap.key;
            c.generation = bitmap.generation;
            c.index = static_cast<uint32_t>(list.bitmaps.size());
            list.bitmaps.push_back(bitmap);
            const size_t before = list.commands.size();
            Push(c, dest, m, ctx.clip, nullptr);
            if (pushIndex != SIZE_MAX)
            {
                if (list.commands.size() == before)
                {
                    list.commands.pop_back();
                    return;
                }
                Command& push = list.commands[pushIndex];
                push.deviceBounds = list.commands.back().deviceBounds;
                push.index = static_cast<uint32_t>(list.commands.size());
                Command pop;
                pop.type = CommandType::PopRoundedClip;
                pop.deviceBounds = push.deviceBounds;
                pop.owner = element;
                list.commands.push_back(pop);
            }
        }
    };

    // Receives the glyph runs, decorations and highlight rects XAML's text stack produced for a text element.
    class TextEmitter final : public ImmediateTextSink
    {
    public:
        TextEmitter(Emitter& emitter, const CMILMatrix& world) : m_emitter(emitter), m_world(world) {}

        void HighlightRect(const XRECTF& rect, const CMILMatrix& transform, _In_opt_ CBrush* brush) override
        {
            ColorF color;
            if (Resolve(brush, &color))
            {
                CMILMatrix m = transform;
                m.Append(m_world);
                m_emitter.Fill(FromXRect(rect), 0, 0, color, m);
            }
        }

        void GlyphRun(const DWRITE_GLYPH_RUN& run, const CMILMatrix& transform, _In_opt_ CBrush* brush, float clipLeft, float clipRight) override
        {
            const bool hasBrushBounds = m_hasBrushBounds;
            m_hasBrushBounds = false;
            const bool useColorFont = m_nextRunUsesColor;
            m_nextRunUsesColor = true;
            if (!hasBrushBounds && ImmediateRenderingShapes::IsGradientBrush(brush))
            {
                // No line bounds (Glyphs): Composition maps the brush to the glyph run's realization (ink) bounds.
                XRECTF_RB ink;
                if (GlyphRunInkBounds(run, &ink))
                {
                    transform.TransformBounds(&ink, &ink);
                    m_brushBounds = { ink.left, ink.top, ink.right, ink.bottom };
                    if (GradientGlyphRun(run, transform, brush, clipLeft, clipRight))
                    {
                        return;
                    }
                }
            }
            if (hasBrushBounds && ImmediateRenderingShapes::IsGradientBrush(brush) && GradientGlyphRun(run, transform, brush, clipLeft, clipRight))
            {
                return;
            }
            ColorF color;
            if (Resolve(brush, &color))
            {
                CMILMatrix m = transform;
                m.Append(m_world);
                m_emitter.Glyphs(run, m, color, clipLeft, clipRight, nullptr, useColorFont);
            }
        }

        // ---- text ----
        void GlyphRunImageFormats(uint32_t formats) override
        {
            // XAML already translated color runs into per-layer runs; a run left with only outline formats must not be
            // re-translated to color by the painter (IsColorFontEnabled=False, high contrast).
            m_nextRunUsesColor = (formats & ~(DWRITE_GLYPH_IMAGE_FORMATS_TRUETYPE | DWRITE_GLYPH_IMAGE_FORMATS_CFF)) != 0;
        }

        // ---- shapes ----
        void GlyphRunBrushBounds(const XRECTF& bounds) override
        {
            m_brushBounds = FromXRect(bounds);
            m_hasBrushBounds = true;
        }

        void Line(const XRECTF_RB& rect, const CMILMatrix& transform, _In_opt_ CBrush* brush) override
        {
            ColorF color;
            if (Resolve(brush, &color))
            {
                CMILMatrix m = transform;
                m.Append(m_world);
                m_emitter.Fill({ rect.left, rect.top, rect.right, rect.bottom }, 0, 0, color, m);
            }
        }

        // ---- text ----
        void Image(const XRECTF_RB& rect, const CMILMatrix& transform, _In_ CImageBrush* brush) override;

        bool unsupportedBrush = false;
        const wchar_t* imageDetail = nullptr;

    private:
        // Black box of a (horizontal, left-to-right or right-to-left) glyph run in glyph-run space, from design metrics.
        static bool GlyphRunInkBounds(const DWRITE_GLYPH_RUN& run, _Out_ XRECTF_RB* bounds)
        {
            *bounds = {};
            if (run.fontFace == nullptr || run.glyphCount == 0 || run.glyphIndices == nullptr)
            {
                return false;
            }
            DWRITE_FONT_METRICS font{};
            run.fontFace->GetMetrics(&font);
            std::vector<DWRITE_GLYPH_METRICS> metrics(run.glyphCount);
            if (font.designUnitsPerEm == 0 || FAILED(run.fontFace->GetDesignGlyphMetrics(run.glyphIndices, run.glyphCount, metrics.data(), run.isSideways)))
            {
                return false;
            }
            const float scale = run.fontEmSize / font.designUnitsPerEm;
            const float direction = (run.bidiLevel & 1) ? -1.0f : 1.0f;
            float left = FLT_MAX, top = FLT_MAX, right = -FLT_MAX, bottom = -FLT_MAX;
            float pen = 0;
            for (UINT32 i = 0; i < run.glyphCount; ++i)
            {
                const DWRITE_GLYPH_METRICS& m = metrics[i];
                const float advance = run.glyphAdvances != nullptr ? run.glyphAdvances[i] : m.advanceWidth * scale;
                const float ox = run.glyphOffsets != nullptr ? run.glyphOffsets[i].advanceOffset : 0;
                const float oy = run.glyphOffsets != nullptr ? run.glyphOffsets[i].ascenderOffset : 0;
                const float x0 = m.leftSideBearing * scale, x1 = (static_cast<float>(m.advanceWidth) - m.rightSideBearing) * scale;
                const float y0 = (m.topSideBearing - m.verticalOriginY) * scale;
                const float y1 = (static_cast<float>(m.advanceHeight) - m.bottomSideBearing - m.verticalOriginY) * scale;
                const float origin = direction > 0 ? pen + ox : pen - advance - ox;
                if (x1 > x0 && y1 > y0)
                {
                    left = std::min(left, origin + x0);
                    right = std::max(right, origin + x1);
                    top = std::min(top, y0 - oy);
                    bottom = std::max(bottom, y1 - oy);
                }
                pen += direction * advance;
            }
            if (!(right > left) || !(bottom > top))
            {
                return false;
            }
            *bounds = { left, top, right, bottom };
            return true;
        }

        // Gradient foreground: the brush maps to the line's bounds (like D2DTextDrawingContext's brush bounds) and is
        // drawn in glyph-run space. false: draw the average color instead.
        bool GradientGlyphRun(const DWRITE_GLYPH_RUN& run, const CMILMatrix& transform, _In_ CBrush* brush, float clipLeft, float clipRight)
        {
            auto paint = std::make_shared<ImmediateRenderingShapes::Paint>();
            const wchar_t* detail = nullptr;
            const auto kind = ImmediateRenderingShapes::ResolvePaint(brush, m_brushBounds, 1.0f, paint.get(), &detail);
            if (detail != nullptr)
            {
                unsupportedDetail = detail;
            }
            if (kind == ImmediateRenderingShapes::PaintKind::None)
            {
                return true;
            }
            if (kind != ImmediateRenderingShapes::PaintKind::Paint)
            {
                return false;
            }
            CMILMatrix inverse = transform;
            if (!inverse.Invert())
            {
                return true;
            }
            const Matrix3x2F& p = paint->brush.transform;
            const Matrix3x2F i = ToMatrix(inverse);
            paint->brush.transform = {
                p.m11 * i.m11 + p.m12 * i.m21, p.m11 * i.m12 + p.m12 * i.m22,
                p.m21 * i.m11 + p.m22 * i.m21, p.m21 * i.m12 + p.m22 * i.m22,
                p.dx * i.m11 + p.dy * i.m21 + i.dx, p.dx * i.m12 + p.dy * i.m22 + i.dy };
            CMILMatrix m = transform;
            m.Append(m_world);
            const ColorF color = paint->brush.color;
            m_emitter.Glyphs(run, m, color, clipLeft, clipRight, std::move(paint));
            return true;
        }

        RectF m_brushBounds{};
        bool m_hasBrushBounds = false;

    public:
        const wchar_t* unsupportedDetail = nullptr;

    private:
        bool Resolve(_In_opt_ CBrush* brush, _Out_ ColorF* color)
        {
            const BrushResult result = ResolveBrush(brush, 1.0f, color);
            if (result == BrushResult::Unsupported)
            {
                unsupportedBrush = true;
            }
            return result == BrushResult::Color;
        }

        Emitter& m_emitter;
        const CMILMatrix& m_world;
        bool m_nextRunUsesColor = true; // ---- text ----
    };

    float MaxOf(const XTHICKNESS& t) noexcept
    {
        return std::max(std::max(t.left, t.right), std::max(t.top, t.bottom));
    }

    float MaxOf(const XCORNERRADIUS& r) noexcept
    {
        return std::max(std::max(r.topLeft, r.topRight), std::max(r.bottomLeft, r.bottomRight));
    }

    bool IsUniform(const XTHICKNESS& t) noexcept
    {
        return t.left == t.right && t.left == t.top && t.left == t.bottom;
    }

    bool IsBorderLike(_In_ CUIElement* element) noexcept
    {
        return element->OfTypeByIndex<KnownTypeIndex::Panel>()
            || element->OfTypeByIndex<KnownTypeIndex::Border>()
            || (element->OfTypeByIndex<KnownTypeIndex::ContentPresenter>()
                && !element->OfTypeByIndex<KnownTypeIndex::ListViewBaseItemPresenter>());
    }

    // Paints an ImageBrush (Image element content or a Fill/Background) over bounds (element space) from its decoded
    // software surface; immediate modes force software decodes (CImageSource::PrepareDecodeParams). Requests a
    // decode at the rendered size like HWWalk::RequestImageDecode. Returns an unsupported-content detail or nullptr.
    const wchar_t* EmitImageBrush(
        Emitter& emitter,
        _In_ CImageBrush* brush,
        const RectF& bounds,
        float rx,
        float ry,
        const CMILMatrix& world,
        float scale,
        _In_opt_ const XTHICKNESS* nineGrid)
    {
        if (!(brush->m_eOpacity > 0) || IsEmptyRect(bounds) || brush->m_pImageSource == nullptr)
        {
            return nullptr;
        }

        XRECTF xbounds{ bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top };
        if (nineGrid || brush->ShouldRequestDecode())
        {
            XRECTF decodeBounds = xbounds;
            if (nineGrid)
            {
                brush->GetNaturalBounds(&decodeBounds);
            }
            else if (SUCCEEDED(brush->AdjustDecodeRectForStretch(&decodeBounds)))
            {
                const RectF device = ScaleRect(TransformRectBounds(world, FromXRect(decodeBounds)), scale);
                decodeBounds = { 0, 0, device.right - device.left, device.bottom - device.top };
            }
            IGNOREHR(brush->QueueRequestDecode(XcpRound(decodeBounds.Width), XcpRound(decodeBounds.Height), true));
        }

        IPALSurface* surface = brush->GetSoftwareSurface();
        if (surface == nullptr)
        {
            // ---- imaging ----
            // SoftwareBitmapSource uploads straight to a hardware surface; ask for a kept software copy (async, the
            // source redraws when it arrives).
            if (brush->m_pImageSource->HasHardwareSurfaces() &&
                brush->m_pImageSource->OfTypeByIndex<KnownTypeIndex::SoftwareBitmapSource>())
            {
                IGNOREHR(brush->m_pImageSource->ReloadReleasedSoftwareImage());
                return nullptr;
            }
            // Still loading/decoding, or decoded to a hardware surface (SVG, SurfaceImageSource, ...).
            return brush->m_pImageSource->HasHardwareSurfaces() ? L"Image without software surface" : nullptr;
        }
        if (surface->GetPixelFormat() != pixelColor32bpp_A8R8G8B8 || surface->GetWidth() == 0 || surface->GetHeight() == 0)
        {
            return L"Image pixel format";
        }

        XRECTF natural{};
        brush->GetNaturalBounds(&natural);
        if (!(natural.Width > 0 && natural.Height > 0))
        {
            return nullptr;
        }

        BitmapRef bitmap;
        bitmap.surface = surface;
        ImageSurfaceWrapper* wrapper = brush->m_pImageSource->GetImageSurfaceWrapperNoRef();
        bitmap.key = reinterpret_cast<uint64_t>(wrapper);
        bitmap.generation = wrapper->GetContentGeneration();
        // Decoded images are immutable once delivered (a new frame or decode replaces the surface); WriteableBitmap and
        // other kept surfaces may change in place, so painters copy those.
        bitmap.borrow = !wrapper->MustKeepSystemMemory();
        const float opacity = std::min(1.0f, brush->m_eOpacity);

        if (nineGrid != nullptr)
        {
            // Image.NineGrid (Composition: CompositionNineGridBrush over the whole surface stretched to the element, see
            // WUCBrushManager::GetNineGridBrush): source insets are the NineGrid in DIPs times the realization scale,
            // destination insets are the NineGrid in element DIPs.
            const float realizeX = std::sqrt(world.GetM11() * world.GetM11() + world.GetM12() * world.GetM12()) * scale;
            const float realizeY = std::sqrt(world.GetM21() * world.GetM21() + world.GetM22() * world.GetM22()) * scale;
            const ImmediateRenderingPolicy::NineGridInsets insets{ nineGrid->left, nineGrid->top, nineGrid->right, nineGrid->bottom };
            ImmediateRenderingPolicy::NineGridCell cells[9];
            const uint32_t count = ImmediateRenderingPolicy::ComputeNineGridCells(bounds,
                static_cast<float>(surface->GetWidth()), static_cast<float>(surface->GetHeight()), insets, realizeX, realizeY, cells);
            for (uint32_t i = 0; i < count; ++i)
            {
                emitter.Bitmap(bitmap, cells[i].dest, cells[i].source, opacity, world, bounds, rx, ry);
            }
            return nullptr;
        }

        CMILMatrix identity(true);
        CMILMatrix brushToElement(true);
        if (FAILED(brush->ComputeDeviceToSource(&identity, &xbounds, &brushToElement)))
        {
            return L"ImageBrush transform";
        }
        if (!brushToElement.IsScaleOrTranslationOnly())
        {
            // ---- shapes ---- rotated / skewed ImageBrush.Transform or RelativeTransform: draw the whole image under
            // the brush transform, clipped to the bounds in element space.
            CMILMatrix imageToWorld = brushToElement;
            imageToWorld.Append(world);
            const float rsx = surface->GetWidth() / natural.Width;
            const float rsy = surface->GetHeight() / natural.Height;
            emitter.Bitmap(bitmap, { 0, 0, natural.Width, natural.Height }, { 0, 0, natural.Width * rsx, natural.Height * rsy },
                opacity, imageToWorld, bounds, rx, ry, &world);
            return nullptr;
        }

        const RectF dest = TransformRectBounds(brushToElement, { 0, 0, natural.Width, natural.Height });
        const RectF visible = IntersectRect(dest, bounds);
        if (IsEmptyRect(visible) || IsEmptyRect(dest))
        {
            return nullptr;
        }
        const float sx = surface->GetWidth() / (dest.right - dest.left);
        const float sy = surface->GetHeight() / (dest.bottom - dest.top);
        const RectF source{ (visible.left - dest.left) * sx, (visible.top - dest.top) * sy,
            (visible.right - dest.left) * sx, (visible.bottom - dest.top) * sy };
        emitter.Bitmap(bitmap, visible, source, opacity, world, bounds, rx, ry);
        return nullptr;
    }

    // ---- text ----
    void TextEmitter::Image(const XRECTF_RB& rect, const CMILMatrix& transform, _In_ CImageBrush* brush)
    {
        CMILMatrix m = transform;
        m.Append(m_world);
        if (const wchar_t* detail = EmitImageBrush(m_emitter, brush, { rect.left, rect.top, rect.right, rect.bottom }, 0, 0, m, m_emitter.ctx.scale, nullptr))
        {
            imageDetail = detail;
        }
    }

    // Closes a group opened at pushIndex: drops empty groups, folds a single-primitive opacity group into the
    // primitive (exact), otherwise emits the pop. Records the group for damage.
    void CloseGroup(
        _Inout_ DisplayList& list,
        size_t pushIndex,
        _In_ const CUIElement* element,
        const WalkContext& ctx,
        const CMILMatrix& world)
    {
        Command& push = list.commands[pushIndex];
        RectF bounds{};
        uint32_t draws = 0;
        size_t single = SIZE_MAX;
        bool nested = false;
        for (size_t i = pushIndex + 1; i < list.commands.size(); ++i)
        {
            const Command& c = list.commands[i];
            if (c.type == CommandType::Nop)
            {
                continue;
            }
            if (IsPush(c.type) || IsPop(c.type))
            {
                nested = true;
                bounds = UnionRect(bounds, c.deviceBounds);
                continue;
            }
            ++draws;
            single = i;
            bounds = UnionRect(bounds, c.deviceBounds);
        }

        const bool isLayer = push.type == CommandType::PushLayer;
        Fnv fnv;
        ElementRecord& record = list.Record(element);
        if (!record.hasGroup)
        {
            record.hasGroup = true;
            record.groupBounds = {};
            record.groupSignature = fnv.hash;
        }
        fnv.hash = record.groupSignature;
        fnv.AddValue(push.type);
        fnv.AddValue(push.opacity);
        fnv.AddValue(push.rect);
        fnv.AddValue(push.radiusX);
        HashRelative(fnv, world, ctx);
        // ---- clips3d ----
        if (push.type == CommandType::PushGeometryClip)
        {
            const PathGeometryData& path = list.paths[static_cast<size_t>(push.key)];
            fnv.Add(path.verbs.data(), path.verbs.size() * sizeof(PathVerb));
            fnv.Add(path.points.data(), path.points.size() * sizeof(PointF));
        }
        else if (push.type == CommandType::PushPerspective)
        {
            fnv.AddValue(list.perspective[static_cast<size_t>(push.key)]);
            fnv.AddValue(push.clip);
        }
        record.groupSignature = fnv.hash;
        record.groupBounds = UnionRect(record.groupBounds, bounds);

        if (draws == 0 && !nested)
        {
            push.type = CommandType::Nop;
            return;
        }
        if (isLayer && draws == 1 && !nested && !push.pinned)
        {
            Command& c = list.commands[single];
            c.color.a *= push.opacity;
            c.opacity *= push.opacity;
            c.foldedFrom = static_cast<uint32_t>(pushIndex);
            push.type = CommandType::Nop;
            return;
        }

        if (push.type == CommandType::PushRoundedClip)
        {
            const RectF clipRect = ScaleRect(TransformRectBounds(world, push.rect), ctx.scale);
            record.roundedClip = clipRect;
            record.roundedRadius = push.radiusX * ctx.scale * std::max(std::fabs(world.GetM11()), std::fabs(world.GetM22()));
        }
        else if (push.type == CommandType::PushGeometryClip || push.type == CommandType::PushPerspective)
        {
            // clips3d: no uniform interior is known; a radius covering the whole box makes blitted viewports repaint it.
            record.roundedClip = bounds;
            record.roundedRadius = std::max(bounds.right - bounds.left, bounds.bottom - bounds.top);
        }

        push.index = static_cast<uint32_t>(list.commands.size());
        push.deviceBounds = bounds;
        Command pop;
        switch (push.type)
        {
            case CommandType::PushLayer: pop.type = CommandType::PopLayer; break;
            case CommandType::PushGeometryClip: pop.type = CommandType::PopGeometryClip; break;
            case CommandType::PushPerspective: pop.type = CommandType::PopPerspective; break;
            default: pop.type = CommandType::PopRoundedClip; break;
        }
        pop.deviceBounds = bounds;
        pop.owner = element;
        list.commands.push_back(pop);
    }
}

#include "ImmediateRenderer.Imaging.inl" // ---- imaging ----

// S13: LinearGradientBrush / AcrylicBrush fill of a rounded rect, or of the ring between `rect` and `hole` (gradient
// borders). Returns true when the brush was handled here (callers skip their solid-color approximation).
static bool EmitMaterialFill(
    Emitter& emitter,
    _In_opt_ CBrush* brush,
    const RectF& rect,
    float rx,
    float ry,
    _In_opt_ const RectF* hole,
    float holeRadius,
    const CMILMatrix& m,
    _Outptr_result_maybenull_ const wchar_t** detail)
{
    namespace irm = ImmediateRenderingMaterials;
    *detail = nullptr;
    if (brush == nullptr || IsEmptyRect(rect))
    {
        return false;
    }
    auto ring = [&](PathGeometryData& data)
    {
        ImmediateRenderingPolicy::AppendRoundedRectangle(rect, rx, ry, data.verbs, data.points);
        ImmediateRenderingPolicy::AppendRoundedRectangle(*hole, holeRadius, holeRadius, data.verbs, data.points);
        data.nonZero = false;
    };
    // ---- shapes ---- Linear and radial gradients are exact brush fills (spread, interpolation, transforms).
    if (ImmediateRenderingShapes::IsGradientBrush(brush))
    {
        namespace irs = ImmediateRenderingShapes;
        auto paint = std::make_shared<irs::Paint>();
        switch (irs::ResolvePaint(brush, rect, 1.0f, paint.get(), detail))
        {
            case irs::PaintKind::NotHandled:
                break;
            case irs::PaintKind::None:
                return true;
            case irs::PaintKind::Paint:
            {
                PathGeometryData data;
                if (hole != nullptr)
                {
                    ring(data);
                }
                if (!paint->IsGradient() && hole == nullptr)
                {
                    emitter.Fill(rect, rx, ry, paint->brush.color, m);
                }
                else
                {
                    emitter.BrushPath(std::move(data), std::move(paint), 0, rect, rx, ry, m, rect);
                }
                return true;
            }
        }
    }
    irm::AcrylicFill acrylic;
    if (hole == nullptr && irm::ResolveAcrylic(brush, 1.0f, &acrylic))
    {
        *detail = acrylic.detail;
        if (acrylic.blur)
        {
            // Noise texture is not drawn (small, costly to sample per pixel).
            if (emitter.HasPaintUnder(rect, m))
            {
                emitter.Backdrop(rect, rx, ry, ImmediateRenderingPolicy::AcrylicBlurRadius, m);
            }
            else
            {
                // Nothing beneath (e.g. the root of a windowed popup): the backdrop is the opaque fallback color.
                emitter.Fill(rect, rx, ry, acrylic.opaqueFallback, m);
            }
            emitter.Fill(rect, rx, ry, acrylic.luminosity, m);
            emitter.Fill(rect, rx, ry, acrylic.tint, m);
        }
        else if (acrylic.fallback.a > 0)
        {
            emitter.Fill(rect, rx, ry, acrylic.fallback, m);
        }
        return true;
    }
    return false;
}

// ---- shapes ---- Brush bounds of a shape part, as Composition uses them (hwwalk ShapeFillPart/ShapeStrokePart):
// fill = CShape::GetFillBounds, stroke = CShape::GetStrokeBounds (widened). Falls back to `fallback` when empty.
static RectF ShapeBrushBounds(_In_ CShape* shape, bool stroke, const RectF& fallback)
{
    XRECTF_RB rb{};
    if (FAILED(stroke ? shape->GetStrokeBounds(&rb) : shape->GetFillBounds(&rb))
        || !(rb.right > rb.left || rb.bottom > rb.top) || !std::isfinite(rb.left) || !std::isfinite(rb.right)
        || !std::isfinite(rb.top) || !std::isfinite(rb.bottom))
    {
        return fallback;
    }
    return { rb.left, rb.top, rb.right, rb.bottom };
}

// ---- shapes ---- Shape stroke with its brush (gradients exact) and style (dashes, caps, join, miter limit). `path`
// without verbs strokes the rounded rect `rect`. `bounds` is the brush bounds (RelativeToBoundingBox).
// Returns an unsupported-content detail, or nullptr.
static const wchar_t* EmitShapeStroke(
    Emitter& emitter,
    _In_ CShape* shape,
    _In_opt_ CBrush* brush,
    PathGeometryData path,
    const RectF& rect,
    float rx,
    float ry,
    float thickness,
    const ColorF& solid,
    const CMILMatrix& m,
    const RectF& bounds)
{
    namespace irs = ImmediateRenderingShapes;
    auto paint = std::make_shared<irs::Paint>();
    const wchar_t* detail = nullptr;
    switch (irs::ResolvePaint(brush, bounds, 1.0f, paint.get(), &detail))
    {
        case irs::PaintKind::None:
            return detail;
        case irs::PaintKind::NotHandled:
            // XamlCompositionBrushBase fallback colors and other brushes the caller resolved to a color.
            paint->brush = {};
            paint->brush.color = solid;
            break;
        case irs::PaintKind::Paint:
            break;
    }
    irs::ResolveStrokeStyle(shape, thickness, paint.get());
    const float reach = irs::StrokeReach(*paint, thickness);
    const RectF ink{ bounds.left - reach, bounds.top - reach, bounds.right + reach, bounds.bottom + reach };
    if (!paint->IsGradient() && !paint->hasStyle)
    {
        if (path.verbs.empty())
        {
            emitter.Stroke(rect, rx, ry, thickness, paint->brush.color, m);
        }
        else
        {
            emitter.Path(std::move(path), thickness, paint->brush.color, m, ink);
        }
    }
    else
    {
        emitter.BrushPath(std::move(path), std::move(paint), thickness, rect, rx, ry, m, ink);
    }
    return detail;
}

void ImmediateRenderer::EmitContent(
    _In_ CUIElement* element,
    const WalkContext& ctx,
    bool deferBorder,
    _Inout_ DisplayList& list)
{
    Emitter emitter{ list, element, ctx };
    const CMILMatrix& world = ctx.world;
    const float width = element->GetActualWidth();
    const float height = element->GetActualHeight();
    const KnownTypeIndex type = element->GetTypeIndex();

    if (IsBorderLike(element))
    {
        auto fe = static_cast<CFrameworkElement*>(element);
        const xref_ptr<CBrush> background = fe->GetBackgroundBrush();
        const xref_ptr<CBrush> border = fe->GetBorderBrush();
        const XTHICKNESS thickness = fe->GetBorderThickness();
        const float radius = MaxOf(fe->GetCornerRadius());
        const float t = MaxOf(thickness);

        ColorF backgroundColor;
        BrushResult backgroundResult = ResolveBrush(background.get(), 1.0f, &backgroundColor);
        if (backgroundResult == BrushResult::Color)
        {
            TryGetTransitionColor(element, &backgroundColor); // ---- transitions: BrushTransition
        }
        // ---- imaging ----
        // Like BaseContentRenderer: a window with a SystemBackdrop (Mica/DesktopAcrylic) or a XamlIsland has a
        // transparent island root, so the system-drawn backdrop shows through the premultiplied swap chain.
        if (type == KnownTypeIndex::XamlIslandRoot && static_cast<CXamlIslandRoot*>(element)->HasTransparentBackground())
        {
            backgroundResult = BrushResult::None;
            // The backdrop itself is system-drawn, but it does not show through the transparent composition swap
            // chain (the area behind the content composes white; a colour sprite in the same place blends correctly).
            if (IslandHasSystemBackdrop(static_cast<CXamlIslandRoot*>(element)))
            {
                ReportUnsupported(element, L"SystemBackdrop:approximated");
            }
        }
        ColorF borderColor;
        const BrushResult borderResult = t > 0 ? ResolveBrush(border.get(), 1.0f, &borderColor) : BrushResult::None;
        if (auto imageBrush = do_pointer_cast<CImageBrush>(background.get()))
        {
            if (const wchar_t* detail = EmitImageBrush(emitter, imageBrush, { 0, 0, width, height }, radius, radius, world, ctx.scale, nullptr))
            {
                ReportUnsupported(element, detail);
            }
            backgroundResult = BrushResult::None;
        }
        if (backgroundResult == BrushResult::Unsupported || borderResult == BrushResult::Unsupported)
        {
            ReportUnsupported(element, L"Brush");
        }
        const wchar_t* materialDetail = nullptr;
        if (background != nullptr && backgroundResult != BrushResult::Unsupported)
        {
            RectF fill{ 0, 0, width, height };
            float fillRadius = radius;
            if (fe->GetBackgroundSizing() == DirectUI::BackgroundSizing::InnerBorderEdge && borderResult == BrushResult::Color)
            {
                fill = { thickness.left, thickness.top, width - thickness.right, height - thickness.bottom };
                fillRadius = std::max(0.0f, radius - t / 2);
            }
            if (EmitMaterialFill(emitter, background.get(), fill, fillRadius, fillRadius, nullptr, 0, world, &materialDetail))
            {
                backgroundResult = BrushResult::None;
                if (materialDetail != nullptr)
                {
                    ReportUnsupported(element, materialDetail);
                }
            }
            else if (const wchar_t* detail = CompositionBrushDetail(background.get()))
            {
                ReportUnsupported(element, detail);
            }
        }

        if (backgroundResult == BrushResult::Color)
        {
            RectF fill{ 0, 0, width, height };
            float fillRadius = radius;
            if (fe->GetBackgroundSizing() == DirectUI::BackgroundSizing::InnerBorderEdge && borderResult == BrushResult::Color)
            {
                fill = { thickness.left, thickness.top, width - thickness.right, height - thickness.bottom };
                fillRadius = std::max(0.0f, radius - t / 2);
            }
            emitter.Fill(fill, fillRadius, fillRadius, backgroundColor, world);
        }

        if (!deferBorder)
        {
            EmitBorder(element, ctx, list);
        }
    }
    else if (type == KnownTypeIndex::Rectangle || type == KnownTypeIndex::Ellipse)
    {
        auto shape = static_cast<CShape*>(element);
        const xref_ptr<CBrush> stroke = shape->GetStroke();
        const float t = stroke ? shape->GetStrokeThickness() : 0.0f;
        ColorF fillColor;
        BrushResult fillResult = ResolveBrush(shape->m_pFill, 1.0f, &fillColor);
        const bool invert = fillResult == BrushResult::Color && element->GetCompositeMode() == DirectUI::ElementCompositeMode::DestInvert;
        ColorF strokeColor;
        const BrushResult strokeResult = t > 0 ? ResolveBrush(stroke.get(), 1.0f, &strokeColor) : BrushResult::None;
        CImageBrush* fillImage = do_pointer_cast<CImageBrush>(shape->m_pFill);
        if (fillImage != nullptr)
        {
            fillResult = BrushResult::None;
        }
        if (fillResult == BrushResult::Unsupported || strokeResult == BrushResult::Unsupported)
        {
            ReportUnsupported(element, L"Brush");
        }

        const float h = strokeResult == BrushResult::Color ? t / 2 : 0.0f;
        const RectF geometry{ h, h, width - h, height - h };
        float rx = 0, ry = 0;
        if (type == KnownTypeIndex::Ellipse)
        {
            rx = (geometry.right - geometry.left) / 2;
            ry = (geometry.bottom - geometry.top) / 2;
        }
        else
        {
            auto rectangle = static_cast<CRectangle*>(element);
            rx = std::min(rectangle->m_eRadiusX, (geometry.right - geometry.left) / 2);
            ry = std::min(rectangle->m_eRadiusY, (geometry.bottom - geometry.top) / 2);
        }
        if (const wchar_t* detail = nullptr; fillResult != BrushResult::Unsupported
            && EmitMaterialFill(emitter, shape->m_pFill, geometry, rx, ry, nullptr, 0, world, &detail))
        {
            if (detail != nullptr)
            {
                ReportUnsupported(element, detail);
            }
        }
        else if (fillResult == BrushResult::Color)
        {
            if (const wchar_t* compositionDetail = CompositionBrushDetail(shape->m_pFill))
            {
                ReportUnsupported(element, compositionDetail);
            }
            if (invert)
            {
                // The TextBox caret inverts what is painted under it (MASK_INVERT, like Composition's DestInvert).
                if (rx > 0 || ry > 0)
                {
                    ReportUnsupported(element, L"CompositeMode DestInvert rounded:approximated");
                }
                emitter.Invert(geometry, fillColor, world);
            }
            else
            {
                emitter.Fill(geometry, rx, ry, fillColor, world);
            }
        }
        else if (fillImage != nullptr)
        {
            if (const wchar_t* imageDetail = EmitImageBrush(emitter, fillImage, geometry, rx, ry, world, ctx.scale, nullptr))
            {
                ReportUnsupported(element, imageDetail);
            }
        }
        if (strokeResult == BrushResult::Color)
        {
            if (const wchar_t* strokeDetail = EmitShapeStroke(emitter, shape, stroke.get(), {}, geometry, rx, ry, t, strokeColor, world, ShapeBrushBounds(shape, true, geometry)))
            {
                ReportUnsupported(element, strokeDetail);
            }
        }
    }
    else if (type == KnownTypeIndex::TextBlock || type == KnownTypeIndex::RichTextBlock || type == KnownTypeIndex::RichTextBlockOverflow)
    {
        // Replay XAML's own DirectWrite layout (glyph runs, underlines, selection/highlight rects).
        TextEmitter sink(emitter, world);
        HRESULT hr = type == KnownTypeIndex::TextBlock ? static_cast<CTextBlock*>(element)->VisitImmediate(sink)
            : type == KnownTypeIndex::RichTextBlock ? static_cast<CRichTextBlock*>(element)->VisitImmediate(sink)
            : static_cast<CRichTextBlockOverflow*>(element)->VisitImmediate(sink);
        if (FAILED(hr))
        {
            ReportUnsupported(element, L"Text layout unavailable");
        }
        if (sink.unsupportedBrush)
        {
            ReportUnsupported(element, L"Foreground brush");
        }
        if (sink.unsupportedDetail != nullptr)
        {
            ReportUnsupported(element, sink.unsupportedDetail);
        }
    }
    else if (type == KnownTypeIndex::Glyphs)
    {
        // ---- shapes ---- Glyphs lays out its own glyph run (indices / unicode string, font uri, size, fill).
        TextEmitter sink(emitter, world);
        if (FAILED(static_cast<CGlyphs*>(element)->VisitImmediate(sink)))
        {
            ReportUnsupported(element, L"Glyphs layout unavailable");
        }
        if (sink.unsupportedBrush)
        {
            ReportUnsupported(element, L"Fill brush");
        }
        if (sink.unsupportedDetail != nullptr)
        {
            ReportUnsupported(element, sink.unsupportedDetail);
        }
    }
    else if (type == KnownTypeIndex::TextBoxView)
    {
        // TextBox, PasswordBox and RichEditBox: RichEdit draws itself (TxDrawD2D into the recording render target the
        // composition walk uses), and its glyph runs, selection/composition rects, decorations, spell-check wavy lines
        // and inline images replay like TextBlock's. The caret is a child Rectangle (DestInvert).
        TextEmitter sink(emitter, world);
        if (FAILED(static_cast<CTextBoxView*>(element)->VisitImmediate(sink)))
        {
            ReportUnsupported(element, L"Text layout unavailable");
        }
        if (sink.unsupportedBrush)
        {
            ReportUnsupported(element, L"Foreground brush");
        }
        if (sink.imageDetail != nullptr)
        {
            ReportUnsupported(element, sink.imageDetail);
        }
    }
    else if (element->OfTypeByIndex<KnownTypeIndex::ListViewBaseItemPresenter>())
    {
        // Rounded chrome draws its backplate, borders and selection indicator as child Borders (walked normally);
        // the legacy chrome draws them itself.
        if (!CListViewBaseItemChrome::IsRoundedListViewBaseItemChromeEnabled(element->GetContext()))
        {
            ReportUnsupported(element, L"Legacy ListViewItem chrome");
        }
    }
    else if (element->OfTypeByIndex<KnownTypeIndex::Shape>())
    {
        // Path, Line, Polyline, Polygon: flatten the render geometry and draw it under the shape's stretch transform.
        auto shape = static_cast<CShape*>(element);
        if (element->GetCompositeMode() == DirectUI::ElementCompositeMode::DestInvert)
        {
            // The right-to-left TextBox caret (a Path) is filled, not inverted.
            ReportUnsupported(element, L"CompositeMode DestInvert path:approximated");
        }
        if (shape->m_pRender == nullptr)
        {
            IGNOREHR(shape->UpdateRenderGeometry());
        }
        if (shape->m_pRender == nullptr)
        {
            return;
        }
        xref_ptr<PathFlattener> flattener;
        flattener.attach(new PathFlattener());
        if (FAILED(shape->m_pRender->VisitSink(flattener.get())) || flattener->stroke.verbs.empty())
        {
            return;
        }
        CMILMatrix stretch(true);
        if (shape->m_Stretch != DirectUI::Stretch::None)
        {
            CValue result;
            if (SUCCEEDED(CShape::GetShapeGeometryTransform(shape, 0, nullptr, nullptr, &result)))
            {
                CDependencyObject* matrixObject = result.AsObject();
                if (auto transform = do_pointer_cast<CTransform>(matrixObject))
                {
                    transform->GetTransform(&stretch);
                }
                ReleaseInterface(matrixObject);
            }
        }
        // The stretch applies to the geometry, not to the pen: transform the points, keep the stroke thickness.
        RectF b{ FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX };
        for (PathGeometryData* data : { &flattener->fill, &flattener->stroke })
        {
            for (PointF& p : data->points)
            {
                XPOINTF xp;
                stretch.Transform(XPOINTF{ p.x, p.y }, xp);
                p = { xp.x, xp.y };
                b = { std::min(b.left, p.x), std::min(b.top, p.y), std::max(b.right, p.x), std::max(b.bottom, p.y) };
            }
        }

        ColorF fillColor;
        const BrushResult fillResult = ResolveBrush(shape->m_pFill, 1.0f, &fillColor);
        const float t = shape->GetStrokeThickness();
        auto stroke = shape->GetStroke();
        ColorF strokeColor;
        const BrushResult strokeResult = t > 0 ? ResolveBrush(stroke.get(), 1.0f, &strokeColor) : BrushResult::None;
        if (fillResult == BrushResult::Unsupported || strokeResult == BrushResult::Unsupported)
        {
            ReportUnsupported(element, L"Brush");
        }
        const wchar_t* fillDetail = nullptr;
        if (fillResult == BrushResult::Color && !flattener->fill.verbs.empty())
        {
            auto paint = std::make_shared<ImmediateRenderingShapes::Paint>();
            const auto kind = ImmediateRenderingShapes::ResolvePaint(shape->m_pFill, ShapeBrushBounds(shape, false, b), 1.0f, paint.get(), &fillDetail);
            if (kind == ImmediateRenderingShapes::PaintKind::Paint && paint->IsGradient())
            {
                emitter.BrushPath(std::move(flattener->fill), std::move(paint), 0, b, 0, 0, world, b);
            }
            else if (kind == ImmediateRenderingShapes::PaintKind::Paint)
            {
                emitter.Path(std::move(flattener->fill), 0, paint->brush.color, world, b);
            }
            else if (kind == ImmediateRenderingShapes::PaintKind::NotHandled)
            {
                emitter.Path(std::move(flattener->fill), 0, fillColor, world, b);
            }
            if (fillDetail != nullptr)
            {
                ReportUnsupported(element, fillDetail);
            }
        }
        if (strokeResult == BrushResult::Color)
        {
            if (const wchar_t* strokeDetail = EmitShapeStroke(emitter, shape, stroke.get(), std::move(flattener->stroke), b, 0, 0, t, strokeColor, world, ShapeBrushBounds(shape, true, b)))
            {
                ReportUnsupported(element, strokeDetail);
            }
        }
    }
    else if (type == KnownTypeIndex::Image)
    {
        auto image = static_cast<CImageBase*>(element);
        if (CImageBrush* brush = image->GetBackgroundBrush())
        {
            // HWWalk::ShouldImageUseNineGrid: Stretch=None in a Canvas draws at source size without the nine-grid.
            XTHICKNESS grid{};
            const XTHICKNESS* nineGrid = nullptr;
            if (image->HasNinegrid())
            {
                const CUIElement* parent = image->GetUIElementAdjustedParentInternal(FALSE);
                if (!(image->m_Stretch == DirectUI::Stretch::None && parent != nullptr && parent->GetTypeIndex() == KnownTypeIndex::Canvas))
                {
                    grid = image->GetNinegrid();
                    nineGrid = &grid;
                }
            }
            if (const wchar_t* detail = EmitImageBrush(emitter, brush, { 0, 0, width, height }, 0, 0, world, ctx.scale, nineGrid))
            {
                ReportUnsupported(element, detail);
            }
        }
    }
    else if (type == KnownTypeIndex::SwapChainPanel
        || type == KnownTypeIndex::MediaPlayerPresenter)
    {
        ReportUnsupported(element, L"Element content");
    }
}

void ImmediateRenderer::EmitBorder(
    _In_ CUIElement* element,
    const WalkContext& ctx,
    _Inout_ DisplayList& list)
{
    if (!IsBorderLike(element))
    {
        return;
    }
    Emitter emitter{ list, element, ctx };
    auto fe = static_cast<CFrameworkElement*>(element);
    const float width = element->GetActualWidth();
    const float height = element->GetActualHeight();
    const XTHICKNESS thickness = fe->GetBorderThickness();
    const float t = MaxOf(thickness);
    if (!(t > 0))
    {
        return;
    }
    const xref_ptr<CBrush> border = fe->GetBorderBrush();
    const float radius = MaxOf(fe->GetCornerRadius());
    {
        // Gradient borders (e.g. ControlElevationBorderBrush): fill the ring between the outer and inner edges.
        const RectF outer{ 0, 0, width, height };
        const RectF inner{ thickness.left, thickness.top, width - thickness.right, height - thickness.bottom };
        const wchar_t* detail = nullptr;
        if (EmitMaterialFill(emitter, ImmediateRenderingShapes::IsGradientBrush(border.get()) ? border.get() : nullptr, outer, radius, radius, IsEmptyRect(inner) ? nullptr : &inner, std::max(0.0f, radius - t), ctx.world, &detail))
        {
            if (detail != nullptr)
            {
                ReportUnsupported(element, detail);
            }
            return;
        }
    }
    ColorF borderColor;
    if (ResolveBrush(border.get(), 1.0f, &borderColor) != BrushResult::Color)
    {
        return;
    }
    if (!IsUniform(thickness) && radius == 0)
    {
        emitter.Fill({ 0, 0, width, thickness.top }, 0, 0, borderColor, ctx.world);
        emitter.Fill({ 0, height - thickness.bottom, width, height }, 0, 0, borderColor, ctx.world);
        emitter.Fill({ 0, thickness.top, thickness.left, height - thickness.bottom }, 0, 0, borderColor, ctx.world);
        emitter.Fill({ width - thickness.right, thickness.top, width, height - thickness.bottom }, 0, 0, borderColor, ctx.world);
    }
    else
    {
        const float h = t / 2;
        const float r = std::max(0.0f, radius - h);
        emitter.Stroke({ h, h, width - h, height - h }, r, r, t, borderColor, ctx.world);
    }
}

void ImmediateRenderer::EmitLegacyFocusRect(
    _In_ CUIElement* element,
    const WalkContext& ctx,
    _Inout_ DisplayList& list)
{
    CFocusManager* focusManager = VisualTree::GetFocusManagerForElement(element);
    FocusRectangleOptions options;
    if (focusManager == nullptr || focusManager->GetFocusTarget() != element
        || !CFocusRectManager::GetLegacyFocusRectOptions(element, &options))
    {
        return;
    }
    if (options.bounds.Width == 0 && options.bounds.Height == 0)
    {
        options.UseElementBounds(element);
    }

    // BaseContentRenderer::RenderFocusRectangle: a Rectangle stroke of thickness t inside the bounds, dash array {1, 1}
    // (in units of t). The first brush has dash offset 0.5 and the second 1.5, so they alternate in t x t cells centered
    // on the stroke's center line every t along the perimeter, starting at the top-left corner, clockwise.
    const float t = options.firstThickness.left;
    const XRECTF& b = options.bounds;
    if (t <= 0 || b.Width <= t || b.Height <= t)
    {
        return;
    }
    ColorF first{}, second{};
    const bool hasFirst = options.drawFirst && ResolveBrush(options.firstBrush.get(), 1.0f, &first) == BrushResult::Color;
    const bool hasSecond = options.drawSecond && ResolveBrush(options.secondBrush.get(), 1.0f, &second) == BrushResult::Color;
    if (!hasFirst && !hasSecond)
    {
        return;
    }

    Emitter emitter{ list, element, ctx };
    const RectF center{ b.X + t / 2, b.Y + t / 2, b.X + b.Width - t / 2, b.Y + b.Height - t / 2 };
    const float w = center.right - center.left, h = center.bottom - center.top;
    const float perimeter = 2 * (w + h);
    for (uint32_t i = 0; i * t < perimeter; ++i)
    {
        if ((i % 2 == 0) ? !hasFirst : !hasSecond)
        {
            continue;
        }
        float s = i * t, x, y;
        if (s < w) { x = center.left + s; y = center.top; }
        else if ((s -= w) < h) { x = center.right; y = center.top + s; }
        else if ((s -= h) < w) { x = center.right - s; y = center.bottom; }
        else { s -= w; x = center.left; y = center.bottom - s; }
        emitter.Fill({ x - t / 2, y - t / 2, x + t / 2, y + t / 2 }, 0, 0, (i % 2 == 0) ? first : second, ctx.world);
    }
}

void ImmediateRenderer::WalkSecretTransitionTargets(
    _In_ CUIElement* transitionRoot,
    const WalkContext& parent,
    _Inout_ DisplayList& list)
{
    // Layout transitions on ordinary elements (theme transitions) still paint the target in place, so only targets that
    // the walk can't reach are painted here: the focus rect canvas is a "secret" child of the focus target (it isn't in
    // the target's child collection) shown through an LTE in the focus host's TransitionRoot.
    auto chainToIsland = [](CUIElement* from)
    {
        CMILMatrix m(true);
        for (CUIElement* e = from; e != nullptr && e->GetTypeIndex() != KnownTypeIndex::XamlIslandRoot
            && e->GetTypeIndex() != KnownTypeIndex::PopupRoot; e = e->GetUIElementAdjustedParentInternal(false))
        {
            CMILMatrix local;
            (void)e->GetLocalTransform(TransformRetrievalOptions::ImmediateAnimatedValues, &local);
            m.Append(local);
        }
        return m;
    };

    XUINT32 lteCount = 0;
    CUIElement** ltes = nullptr;
    transitionRoot->GetChildrenInRenderOrder(&ltes, &lteCount);
    for (XUINT32 i = 0; i < lteCount; ++i)
    {
        if (ltes[i] == nullptr || ltes[i]->GetTypeIndex() != KnownTypeIndex::LayoutTransitionElement || !ltes[i]->IsVisible())
        {
            continue;
        }
        auto lte = static_cast<CLayoutTransitionElement*>(ltes[i]);
        CUIElement* target = lte->GetTargetElement();
        CUIElement* targetParent = target != nullptr ? target->GetUIElementAdjustedParentInternal(false) : nullptr;
        // The focus rect canvas is never entered into the live tree (FocusRectManager only AddParent()s it), so it is
        // never IsActive(); the secrecy check below is what identifies it.
        if (targetParent == nullptr)
        {
            continue;
        }
        bool secret = true;
        XUINT32 siblingCount = 0;
        CUIElement** siblings = nullptr;
        targetParent->GetChildrenInRenderOrder(&siblings, &siblingCount);
        for (XUINT32 s = 0; s < siblingCount && secret; ++s)
        {
            secret = siblings[s] != target;
        }
        if (!secret)
        {
            continue;
        }
        ++list.uncacheable;

        // parent.world = chain(host) * islandRoot; the target paints in its own position: chain(targetParent) * islandRoot.
        CMILMatrix hostToIsland = chainToIsland(transitionRoot->GetUIElementAdjustedParentInternal(false));
        if (!hostToIsland.Invert())
        {
            continue;
        }
        WalkContext ctx = parent;
        // The LTE's own transform positions the target relative to its parent (FocusRectManager translates the canvas
        // to the focus bounds, i.e. by the negative FocusVisualMargin).
        CMILMatrix lteLocal(true);
        (void)lte->GetLocalTransform(TransformRetrievalOptions::None, &lteLocal);
        ctx.world = lteLocal;
        ctx.world.Append(chainToIsland(targetParent));
        ctx.world.Append(hostToIsland);
        ctx.world.Append(parent.world);
        ctx.scroller = -1;
        ctx.scrollerContent = false;
        ctx.offsetX = ctx.offsetY = 0;

        const float lteOpacity = lte->GetOpacityLocal();
        if (lteOpacity > 0)
        {
            ++m_secretTargetDepth;
            Walk(target, ctx, list);
            --m_secretTargetDepth;
        }
    }
}

#include "ImmediateRenderer.Clips3D.inl"

void ImmediateRenderer::Walk(
    _In_ CUIElement* element,
    const WalkContext& parent,
    _Inout_ DisplayList& list)
{
    ++m_elementsVisited;
    WalkProfileScope profileScope;
    profileScope.Begin(static_cast<uint32_t>(element->GetTypeIndex()));
    WalkPhaseTimer phase;
    phase.Start(element->GetTypeIndex() == KnownTypeIndex::Border);

    if (!element->IsVisible() || element->NWSkipRendering())
    {
        return;
    }
    // ---- transitions: an emulated connected animation's source/destination is drawn by the ConnectedAnimationRoot.
    if (element->HasActiveConnectedAnimation() && element != m_connectedOverlayElement && IsConnectedHidden(element))
    {
        ++list.uncacheable;
        return;
    }

    CheckFallback(element);

    const KnownTypeIndex type = element->GetTypeIndex();
    switch (type)
    {
        case KnownTypeIndex::PopupRoot:
        {
            // Open popups paint on top of the island content, oldest first (HWWalk::PopupRootRenderChildren). A popup's
            // child is parented to the PopupRoot but positioned by the popup's own ancestor chain.
            auto popupRoot = static_cast<CPopupRoot*>(element);
            ++list.uncacheable;
            const std::vector<CPopup*> popups = popupRoot->GetOpenPopupList(true /* includeUnloadingPopups */);
            WalkContext popupCtx = parent;
            popupCtx.scroller = -1;
            popupCtx.scrollerContent = false;
            popupCtx.offsetX = popupCtx.offsetY = 0;
            popupCtx.contentClip = parent.clip;
            for (auto it = popups.rbegin(); it != popups.rend(); ++it)
            {
                CPopup* popup = *it;
                const bool windowed = popup->IsWindowed();
                if (windowed && PaintWindowedPopupsInIsland())
                {
                    // Diagnostic (WINUI_IMMEDIATE_INLINE_POPUPS=1): content outside the island bounds is clipped.
                    ReportUnsupported(popup, L"Windowed popup:painted in island");
                }
                if (popup->m_overlayElement != nullptr)
                {
                    Walk(popup->m_overlayElement, popupCtx, list);
                }
                CMILMatrix popupWorld(true);
                for (CUIElement* e = popup; e != nullptr && e->GetTypeIndex() != KnownTypeIndex::XamlIslandRoot
                    && e->GetTypeIndex() != KnownTypeIndex::PopupRoot; e = e->GetUIElementAdjustedParentInternal(false))
                {
                    CMILMatrix local;
                    (void)e->GetLocalTransform(TransformRetrievalOptions::ImmediateAnimatedValues, &local);
                    popupWorld.Append(local);
                }
                popupWorld.Append(parent.world);
                if (windowed && !PaintWindowedPopupsInIsland())
                {
                    list.windowedPopups.emplace_back(popup, popupWorld);
                    continue;
                }
                WalkContext childCtx = popupCtx;
                // Walk() appends the child's own local transform (its arrange offset under the PopupRoot) to this.
                childCtx.world = popupWorld;
                if (popup->m_unloadingChild)
                {
                    Walk(popup->m_unloadingChild.get(), childCtx, list);
                }
                if (popup->m_pChild != nullptr)
                {
                    Walk(popup->m_pChild, childCtx, list);
                }
            }
            return;
        }
        case KnownTypeIndex::TransitionRoot:
            WalkSecretTransitionTargets(element, parent, list);
            return;
        case KnownTypeIndex::RenderTargetBitmapRoot:
        case KnownTypeIndex::XamlIslandRootCollection:
            return;
        case KnownTypeIndex::ConnectedAnimationRoot:
            EmitConnectedAnimations(element, parent, list); // ---- transitions
            return;
        case KnownTypeIndex::LayoutTransitionElement:
        case KnownTypeIndex::FullWindowMediaRoot:
            return;
        default:
            break;
    }

    // Incremental walk: a subtree with no render-dirty flags (cleaned after every immediate frame) walked in the same
    // parent context produces the same output as last frame. Direct scroller content is always walked (it records the
    // scroller's offset). Hand-off visual clip changes (Composition InsetClip, mirrored by DCompPropertyChangedListener)
    // only dirty bounds, so subtrees with hand-off visuals are always walked.
    const bool usesHandOffVisual = element->IsUsingHandOffVisual();
    const bool hasTransitions = HasTransitions(element); // ---- transitions
    const bool connectedOverlay = element == m_connectedOverlayElement;
    if (usesHandOffVisual || hasTransitions || connectedOverlay)
    {
        ++list.uncacheable;
    }
    else if (m_previousWalk != nullptr && !parent.scrollerContent && !parent.overscan && element->NWNeedsRendering())
    {
        ++g_reuseReasons[0];
        if (IsWalkProfileEnabled())
        {
            ++ReuseByType()[static_cast<uint32_t>(element->GetTypeIndex())];
        }
    }
    else if (m_previousWalk != nullptr && !parent.scrollerContent && !parent.overscan
        && [&] {
            uint32_t before[18];
            const bool profile = IsWalkProfileEnabled();
            if (profile)
            {
                memcpy(before, g_reuseReasons, sizeof(before));
            }
            const bool reused = ReuseSubtree(element, parent, list);
            if (profile)
            {
                for (uint32_t r = 1; r < 18; ++r)
                {
                    if (r != 15 && g_reuseReasons[r] != before[r])
                    {
                        ++ReuseByType()[(r << 16) | static_cast<uint32_t>(element->GetTypeIndex())];
                    }
                }
            }
            return reused;
        }())
    {
        profileScope.type = 0xFFFF;
        return;
    }
    const uint32_t cmdBegin = static_cast<uint32_t>(list.commands.size());
    const uint32_t strBegin = static_cast<uint32_t>(list.strings.size());
    const uint32_t glyphBegin = static_cast<uint32_t>(list.glyphRuns.size());
    const uint32_t pathBegin = static_cast<uint32_t>(list.paths.size());
    const uint32_t bitmapBegin = static_cast<uint32_t>(list.bitmaps.size());
    const uint32_t recordBegin = static_cast<uint32_t>(list.recordOrder.size());
    const uint32_t spanBegin = static_cast<uint32_t>(list.spans.size());
    const uint32_t uncacheableBefore = list.uncacheable;
    const uint32_t clippedDropsBefore = list.clippedDrops;
    phase.Mark(0);

    // ---- clips3d ---- Static properties of the element's hand-off visual (ElementCompositionPreview.GetElementVisual):
    // opacity, transform and clip are painted here; running app animations make the window fall back (CheckFallback).
    ImmediateRenderingHandOff::VisualInfo handOff;
    const bool hasHandOff = usesHandOffVisual
        && ImmediateRenderingHandOff::Read(element, element->GetActualWidth(), element->GetActualHeight(), false /* checkAnimations */, &handOff);
    if (hasHandOff && !handOff.isVisible)
    {
        return;
    }
    float handOffMatrix[16];
    const bool hasHandOffTransform = hasHandOff && ImmediateRenderingPolicy::ComputeHandOffVisualTransform(handOff.state, handOffMatrix);
    if (hasHandOff && handOff.state.unsupportedClip)
    {
        ReportUnsupported(element, L"Hand-off visual clip");
    }

    // In Composition mode XAML writes UIElement.Opacity to the hand-off visual: an app-set value replaces it. Combined =
    // UIElement.Opacity x TransitionTarget.Opacity (theme animations such as DrillIn animate the latter).
    float localOpacity = element->GetOpacityCombined();
    if (hasHandOff && handOff.state.opacity != 1.0f)
    {
        const float uiOpacity = element->GetOpacityLocal();
        localOpacity = handOff.state.opacity * (uiOpacity > 0 ? localOpacity / uiOpacity : 1.0f);
    }
    if (connectedOverlay)
    {
        localOpacity *= m_connectedOverlayOpacity;
    }
    if (hasTransitions)
    {
        ApplyTransitions(element, &localOpacity);
    }
    if (!(localOpacity > 0))
    {
        return;
    }
    IndependentProbe probe;
    phase.Mark(1);
    ProbeIndependent(element, probe);
    phase.Mark(2);

    WalkContext ctx = parent;
    ctx.scrollerContent = false;
    auto clipTo = [&](const RectF& r)
    {
        ctx.clip = IntersectRect(ctx.clip, r);
        ctx.contentClip = IntersectRect(ctx.contentClip, r);
    };

    // Clips: a rectangle under a scale/translate transform narrows ctx.clip (exact); any other clip (rotated or skewed
    // rectangles, geometries, rounded/elliptic Composition clips) becomes an antialiased geometry clip group, and its
    // bounds narrow ctx.clip for culling and damage. Ancestor layout clips are pushed at once, in the parent's space;
    // element clips are pushed inside the element's opacity layer (independent layers then move them with the element).
    using ImmediateRenderingClips3D::PendingClip;
    std::vector<PendingClip> elementClips;
    auto addClip = [&](const RectF& rect, PathGeometryData&& path, const CMILMatrix& world)
    {
        if (path.verbs.empty())
        {
            if (world.IsScaleOrTranslationOnly())
            {
                clipTo(TransformRectBounds(world, rect));
                return;
            }
            ImmediateRenderingClips3D::AppendRect(rect, path);
        }
        PendingClip clip;
        clip.bounds = ImmediateRenderingClips3D::PointBounds(path.points);
        clipTo(TransformRectBounds(world, clip.bounds));
        clip.path = std::move(path);
        clip.world = world;
        elementClips.push_back(std::move(clip));
    };
    auto pushClip = [&](PendingClip& clip)
    {
        Command push = ImmediateRenderingClips3D::MakeGeometryClipPush(list, element, std::move(clip.path), clip.world, clip.bounds);
        push.clip = ctx.clip;
        clip.index = list.commands.size();
        list.commands.push_back(push);
    };

    const bool hasLayoutClip = element->HasLayoutClip();
    const bool layoutClipIsAncestor = element->ShouldApplyLayoutClipAsAncestorClip();
    size_t ancestorClipIndex = SIZE_MAX;
    if (hasLayoutClip && layoutClipIsAncestor)
    {
        addClip(FromXRect(element->LayoutClipGeometry->m_rc), PathGeometryData{}, parent.world);
        if (!elementClips.empty())
        {
            pushClip(elementClips.back());
            ancestorClipIndex = elementClips.back().index;
            elementClips.clear();
        }
    }
    probe.outerClip = ctx.clip;

    // Transform. 2D elements under 2D parents keep the 2D path. Otherwise the 4x4 chain (Projection, Transform3D, 3D
    // facades, 3D hand-off transforms) is tracked unflattened in world4; while it is affine on the element plane the
    // element draws with that affine transform, else its subtree goes to a perspective layer (Clips3D.inl).
    ImmediateRenderingClips3D::PerspectiveScope perspective;
    WalkContext outerCtx = ctx;
    auto closeOuter = [&]()
    {
        if (perspective.pushIndex != SIZE_MAX)
        {
            ImmediateRenderingClips3D::FinishPerspective(list, perspective);
            CloseGroup(list, perspective.pushIndex, element, outerCtx, CMILMatrix(true));
        }
        if (ancestorClipIndex != SIZE_MAX)
        {
            CloseGroup(list, ancestorClipIndex, element, parent, parent.world);
        }
    };
    CMILMatrix proxyLocal(true); // ---- scrollgaps ---- local transform without the hand-off visual's own transform
    {
        using namespace ImmediateRenderingClips3D;
        CMILMatrix local(true);
        (void)element->GetLocalTransform(TransformRetrievalOptions::ImmediateAnimatedValues, &local);
        proxyLocal = local;
        const float* handOff3D = nullptr;
        if (hasHandOffTransform)
        {
            if (HandOffIs2D(handOffMatrix))
            {
                CMILMatrix m(true);
                m.SetM11(handOffMatrix[0]);
                m.SetM12(handOffMatrix[1]);
                m.SetM21(handOffMatrix[4]);
                m.SetM22(handOffMatrix[5]);
                m.SetDx(handOffMatrix[12]);
                m.SetDy(handOffMatrix[13]);
                m.Append(local);
                local = m;
            }
            else
            {
                handOff3D = handOffMatrix;
            }
        }
        double local4[4][4];
        const bool local3D = ComputeLocal4(element, local, handOff3D, local4);
        if (!local3D && !parent.has3D)
        {
            ctx.world = local;
            ctx.world.Append(parent.world);
        }
        else
        {
            double parentWorld4[4][4];
            if (parent.has3D)
            {
                memcpy(parentWorld4, parent.world4, sizeof(parentWorld4));
            }
            else
            {
                From2D(parent.world, parentWorld4);
            }
            Mul4(local4, parentWorld4, ctx.world4);
            ctx.has3D = true;
            const H3 toIsland = Homography(ctx.world4);
            H3 toTarget = toIsland;
            if (parent.inLayer)
            {
                H3 layerInverse;
                memcpy(layerInverse.m, parent.layerInverse, sizeof(layerInverse.m));
                toTarget = Mul3(toIsland, layerInverse);
            }
            RectF inner{ 0, 0, element->GetActualWidth(), element->GetActualHeight() };
            XRECTF_RB innerBounds{};
            if (SUCCEEDED(element->GetInnerBounds(&innerBounds)) && innerBounds.right >= innerBounds.left && innerBounds.bottom >= innerBounds.top)
            {
                inner = { innerBounds.left, innerBounds.top, innerBounds.right, innerBounds.bottom };
            }
            constexpr float c_layerMargin = 16.0f; // antialiasing, glyph overhang and shadows
            inner = { inner.left - c_layerMargin, inner.top - c_layerMargin, inner.right + c_layerMargin, inner.bottom + c_layerMargin };
            if (IsAffine(toTarget, inner))
            {
                if (!(toTarget.m[2][2] > 0))
                {
                    closeOuter();
                    return;
                }
                ctx.world = ToAffine(toTarget);
            }
            else
            {
                // The layer holds the part of the element plane visible through the enclosing clip.
                RectF region = inner;
                H3 targetToPlane;
                RectF visible;
                if (Invert3(toTarget, &targetToPlane) && MapBounds(targetToPlane, ctx.clip, &visible))
                {
                    region = IntersectRect(region, visible);
                }
                const float s = ctx.scale;
                region.left = std::floor(region.left * s) / s;
                region.top = std::floor(region.top * s) / s;
                float width = region.right - region.left;
                float height = region.bottom - region.top;
                const float maxWidth = parent.surface.right - parent.surface.left;
                const float maxHeight = parent.surface.bottom - parent.surface.top;
                if (width > maxWidth || height > maxHeight)
                {
                    ReportUnsupported(element, L"Perspective layer larger than the window:approximated");
                    width = std::min(width, maxWidth);
                    height = std::min(height, maxHeight);
                }
                const H3 origin = Translation(region.left, region.top);
                H3 islandToLayer;
                if (!(width > 0 && height > 0) || IsEmptyRect(ctx.clip) || !Invert3(Mul3(origin, toIsland), &islandToLayer))
                {
                    closeOuter();
                    return;
                }
                const H3 toOuter = Mul3(origin, toTarget);
                Command push;
                push.type = CommandType::PushPerspective;
                push.rect = { 0, 0, width, height };
                push.key = list.perspective.size();
                push.clip = ctx.clip;
                push.owner = element;
                list.perspective.push_back(ToPainterMatrix(toOuter));
                perspective.pushIndex = list.commands.size();
                perspective.recordBegin = static_cast<uint32_t>(list.recordOrder.size());
                perspective.scrollerBegin = list.scrollers.size();
                perspective.toOuter = toOuter;
                perspective.outerClip = ctx.clip;
                perspective.scale = ctx.scale;
                list.commands.push_back(push);
                ++list.uncacheable;

                outerCtx = ctx;
                ctx.world = CMILMatrix(true);
                ctx.world.SetDx(-region.left);
                ctx.world.SetDy(-region.top);
                ctx.clip = push.rect;
                ctx.contentClip = push.rect;
                ctx.scroller = -1;
                ctx.offsetX = ctx.offsetY = 0;
                ctx.inLayer = true;
                memcpy(ctx.layerInverse, islandToLayer.m, sizeof(ctx.layerInverse));
            }
        }
    }

    // Render-thread (independent) layers rewrite 2D island transforms: not under 3D or hand-off visual transforms.
    phase.Mark(3);
    if (ctx.has3D || hasHandOffTransform)
    {
        probe.active = false;
    }
    // ---- dmanip ---- InteractionTracker hit-test proxy (IslandState::HitProxy).
    // ---- scrollgaps ---- also under 3D/perspective (full 4x4) and hand-off visual transforms: the positioner holds the
    // element's transform to the island without the hand-off visual's own transform, which the hand-off visual (the
    // positioner's child) applies itself.
    const bool isScrollPresenter = hasHandOff && IsScrollPresenter(element); // ---- scrollgaps ----
    if (isScrollPresenter)
    {
        DisplayList::HitProxyEntry proxy;
        element->GetStoredHandOffVisual(proxy.visual.ReleaseAndGetAddressOf());
        if (proxy.visual)
        {
            using namespace ImmediateRenderingClips3D;
            double proxy4[4][4];
            if (!ctx.has3D && !hasHandOffTransform)
            {
                From2D(ctx.world, proxy4);
            }
            else if (ctx.has3D && !hasHandOffTransform)
            {
                memcpy(proxy4, ctx.world4, sizeof(proxy4));
            }
            else
            {
                double local4[4][4];
                double parent4[4][4];
                (void)ComputeLocal4(element, proxyLocal, nullptr, local4);
                if (parent.has3D)
                {
                    memcpy(parent4, parent.world4, sizeof(parent4));
                }
                else
                {
                    From2D(parent.world, parent4);
                }
                Mul4(local4, parent4, proxy4);
            }
            for (int row = 0; row < 4; ++row)
            {
                proxy4[row][0] *= ctx.scale;
                proxy4[row][1] *= ctx.scale;
                for (int column = 0; column < 4; ++column)
                {
                    proxy.matrix[row * 4 + column] = static_cast<float>(proxy4[row][column]);
                }
            }
            proxy.x = proxy.matrix[12];
            proxy.y = proxy.matrix[13];
            proxy.scaleX = proxy.matrix[0];
            proxy.scaleY = proxy.matrix[5];
            list.hitProxies.push_back(std::move(proxy));
        }
    }
    if (probe.active)
    {
        ++list.uncacheable;
    }

    if (parent.scrollerContent && parent.scroller >= 0 && !ctx.has3D)
    {
        // Scrolled content: snap its origin to device pixels (like Composition's DManip snapping) so scroll deltas are
        // whole pixels and can be blitted; clips inside the content are tracked relative to its origin.
        if (ctx.world.IsScaleOrTranslationOnly())
        {
            ctx.world.SetDx(std::round(ctx.world.GetDx() * ctx.scale) / ctx.scale);
            ctx.world.SetDy(std::round(ctx.world.GetDy() * ctx.scale) / ctx.scale);
        }
        ScrollerInfo& scroller = list.scrollers[parent.scroller];
        if (!scroller.hasContent)
        {
            scroller.hasContent = true;
            // ---- scrollgaps ---- inside an overscan walk the clip reaches beyond the moving viewport: blit only inside it.
            scroller.viewport = ScaleRect(parent.overscan ? IntersectRect(ctx.clip, parent.overscanViewport) : ctx.clip, ctx.scale);
            scroller.offsetX = ctx.world.GetDx() * ctx.scale;
            scroller.offsetY = ctx.world.GetDy() * ctx.scale;
            scroller.zoom = ctx.world.GetM11();
        }
        ctx.offsetX = ctx.world.GetDx();
        ctx.offsetY = ctx.world.GetDy();
        ctx.contentClip = c_unbounded;
    }

    // ThemeShadow: drawn as WinUI's drop-shadow recipe (ambient + directional) under the caster, in the caster's
    // parent clip, scaled by the caster's own opacity.
    CUIElement* shadowParent = element->IsShadowCaster() ? nullptr : element->GetUIElementAdjustedParentInternal();
    if (element->IsShadowCaster()
        || (shadowParent != nullptr && shadowParent->OfTypeByIndex<KnownTypeIndex::Popup>() && shadowParent->IsShadowCaster()))
    {
        ImmediateRenderingMaterials::ThemeShadowFill shadow;
        if (ImmediateRenderingMaterials::ResolveThemeShadow(element, &shadow))
        {
            Emitter emitter{ list, element, ctx };
            const RectF bounds{ 0, 0, element->GetActualWidth(), element->GetActualHeight() };
            for (uint32_t i = 0; i < shadow.count; ++i)
            {
                ImmediateRenderingPolicy::ShadowLayer layer = shadow.layers[i];
                layer.color.a *= localOpacity;
                emitter.Shadow(bounds, shadow.radiusX, shadow.radiusY, layer, ctx.world, ctx.clip);
            }
        }
    }

    // UIElement.Clip (a RectangleGeometry in WinUI, possibly with a Transform); other geometries are flattened.
    if (const xref_ptr<CGeometry> elementClip = element->GetClip())
    {
        if (auto rectangleClip = do_pointer_cast<CRectangleGeometry>(elementClip.get()))
        {
            CMILMatrix clipWorld = ctx.world;
            if (rectangleClip->m_pTransform != nullptr)
            {
                CMILMatrix clipTransform(true);
                rectangleClip->m_pTransform->GetTransform(&clipTransform);
                clipWorld = clipTransform;
                clipWorld.Append(ctx.world);
            }
            addClip(FromXRect(rectangleClip->m_rc), PathGeometryData{}, clipWorld);
        }
        else
        {
            // VisitSink applies the geometry's own Transform.
            xref_ptr<PathFlattener> flattener;
            flattener.attach(new PathFlattener());
            if (FAILED(elementClip->VisitSink(flattener.get())))
            {
                ReportUnsupported(element, L"Clip geometry");
            }
            else if (flattener->fill.verbs.empty())
            {
                clipTo({});
            }
            else
            {
                addClip({}, std::move(flattener->fill), ctx.world);
            }
        }
    }

    // A Composition clip on the element's hand-off visual (InsetClip, RectangleClip, GeometricClip with a rectangle,
    // rounded rectangle or ellipse), in the visual's space before its own transform.
    if (hasHandOff && handOff.hasClip)
    {
        CMILMatrix clipWorld = ImmediateRenderingClips3D::FromMatrix(handOff.clipTransform);
        clipWorld.Append(ctx.world);
        if (handOff.clipIsRect)
        {
            addClip(handOff.clipRect, PathGeometryData{}, clipWorld);
        }
        else
        {
            PathGeometryData path;
            path.verbs = handOff.clipVerbs;
            path.points = handOff.clipPoints;
            addClip({}, std::move(path), clipWorld);
        }
    }

    if (hasLayoutClip && !layoutClipIsAncestor)
    {
        addClip(FromXRect(element->LayoutClipGeometry->m_rc), PathGeometryData{}, ctx.world);
    }

    if (IsEmptyRect(ctx.clip))
    {
        closeOuter();
        return;
    }

    // Culling: skip subtrees entirely outside the clip (scrolled-out realized items, cache buffers). Inner bounds are
    // element-space bounds of the element and its subtree; inflate for antialiasing and glyph overhang.
    {
        XRECTF_RB inner{};
        if (SUCCEEDED(element->GetInnerBounds(&inner)) && inner.right >= inner.left && inner.bottom >= inner.top)
        {
            constexpr float c_cullMargin = 8.0f;
            const RectF local{ inner.left - c_cullMargin, inner.top - c_cullMargin, inner.right + c_cullMargin, inner.bottom + c_cullMargin };
            if (!probe.active && !RectsIntersect(TransformRectBounds(ctx.world, local), ctx.clip))
            {
                ++m_elementsCulled;
                closeOuter();
                return;
            }
        }
    }

    // Group opacity: the element and its subtree are composited together, then blended once.
    size_t layerIndex = SIZE_MAX;
    if (localOpacity < 1.0f || probe.active)
    {
        layerIndex = list.commands.size();
        Command push;
        push.type = CommandType::PushLayer;
        push.opacity = localOpacity;
        push.owner = element;
        push.pinned = probe.active;
        list.commands.push_back(push);
    }
    for (PendingClip& clip : elementClips)
    {
        pushClip(clip);
    }

    // CornerRadius on a Border/Panel/ContentPresenter with children clips the children to the rounded outer edge and
    // draws the border over them (CFrameworkElement::RequiresCompNodeForRoundedCorners in Composition mode).
    const bool roundedClip = element->RequiresCompNodeForRoundedCorners() && IsBorderLike(element);
    phase.Mark(4);

    EmitContent(element, ctx, roundedClip, list);
    phase.Mark(5);

    // Composition content parented to the element (ElementCompositionPreview.SetElementChildVisual) has no XAML
    // primitives to paint; ProgressRing's built-in Lottie is drawn natively (S12). Other hand-in content makes the
    // island fall back to Composition (CheckFallback), unless fallback is disabled.
    if (element->IsUsingHandInVisual() && m_secretTargetDepth == 0)
    {
        ImmediateRenderingMaterials::ProgressRingFill ring;
        if (!IsBuiltInProgressRingPlayer(element))
        {
            ReportUnsupported(element, L"Hand-in Composition visual");
        }
        else if (ImmediateRenderingMaterials::ResolveProgressRing(element, static_cast<double>(QpcMicroseconds()) / 1e6, &ring))
        {
            Emitter emitter{ list, element, ctx };
            const RectF ink{ ring.centerX - ring.radius - ring.thickness, ring.centerY - ring.radius - ring.thickness,
                ring.centerX + ring.radius + ring.thickness, ring.centerY + ring.radius + ring.thickness };
            if (ring.background.a > 0 && !ring.track.verbs.empty())
            {
                PathGeometryData track;
                track.verbs = std::move(ring.track.verbs);
                track.points = std::move(ring.track.points);
                emitter.Path(std::move(track), ring.thickness, ring.background, ctx.world, ink);
            }
            if (ring.foreground.a > 0 && !ring.arc.verbs.empty())
            {
                PathGeometryData arc;
                arc.verbs = std::move(ring.arc.verbs);
                arc.points = std::move(ring.arc.points);
                const size_t pathsBefore = list.paths.size();
                emitter.Path(std::move(arc), ring.thickness, ring.foreground, ctx.world, ink);
                if (ring.animating && list.paths.size() > pathsBefore)
                {
                    m_independent->pendingRing = { static_cast<uint32_t>(pathsBefore), { ring.centerX, ring.centerY }, ring.radius };
                }
            }
            if (ring.animating)
            {
                // Time-based: never reuse this subtree, and keep frames coming while the ring spins.
                ++list.uncacheable;
                element->GetContext()->RequestAdditionalFrame(RequestFrameReason::AnimationTick);
            }
        }
    }

    WalkContext childCtx = ctx;
    size_t clipIndex = SIZE_MAX;
    if (roundedClip)
    {
        const float width = element->GetActualWidth();
        const float height = element->GetActualHeight();
        const float radius = std::min(MaxOf(static_cast<CFrameworkElement*>(element)->GetCornerRadius()), std::min(width, height) / 2);
        Command push;
        push.type = CommandType::PushRoundedClip;
        push.transform = ToMatrix(ctx.world);
        push.rect = { 0, 0, width, height };
        push.radiusX = radius;
        push.radiusY = radius;
        push.owner = element;
        clipIndex = list.commands.size();
        list.commands.push_back(push);
        const RectF bounds = TransformRectBounds(ctx.world, push.rect);
        childCtx.clip = IntersectRect(childCtx.clip, bounds);
        childCtx.contentClip = IntersectRect(childCtx.contentClip, bounds);
    }

    // ---- scrollgaps ---- MUXC ScrollPresenter (InteractionTracker) is a scroller host too: its content moves through
    // Translation/Scale facades (ScrollPresenter::ApplyImmediateContentTransform), so whole-pixel motion blits.
    if (type == KnownTypeIndex::ScrollContentPresenter || (isScrollPresenter && !ctx.has3D))
    {
        ScrollerInfo scroller;
        scroller.presenter = element;
        scroller.parent = ctx.scroller >= 0 ? list.scrollers[ctx.scroller].presenter : nullptr;
        childCtx.scroller = static_cast<int>(list.scrollers.size());
        childCtx.scrollerContent = true;
        list.scrollers.push_back(scroller);
        ++list.uncacheable;
    }
    // ---- scrollgaps ---- gap 1
    int offThreadIndex = -1;
    if (type == KnownTypeIndex::ScrollContentPresenter && IsOffThreadScrollActive() && !ctx.has3D && !ctx.inLayer && !ctx.overscan)
    {
        offThreadIndex = BeginOffThreadScroller(element, childCtx, list);
    }
    const uint32_t offThreadCmdBegin = static_cast<uint32_t>(list.commands.size());
    const uint32_t offThreadRecordBegin = static_cast<uint32_t>(list.recordOrder.size());
    const size_t offThreadLayerBegin = list.layers.size();

    XUINT32 childCount = 0;
    phase.Mark(6);
    if (!IsEmptyRect(childCtx.clip))
    {
        if (element->OfTypeByIndex<KnownTypeIndex::CalendarViewBaseItem>()) // ---- imaging ----
        {
            childCount = WalkCalendarViewItem(element, ctx, childCtx, list);
        }
        else
        {
            CUIElement** children = nullptr;
            element->GetChildrenInRenderOrder(&children, &childCount);
            for (XUINT32 i = 0; i < childCount; ++i)
            {
                if (children[i] != nullptr)
                {
                    Walk(children[i], childCtx, list);
                }
            }
        }
        // Like HWWalk::Render: GetChildrenInRenderOrder omits a local transition root (the focus rect host's LTE).
        if (CTransitionRoot* localTransitionRoot = element->GetLocalTransitionRoot(false))
        {
            Walk(localTransitionRoot, childCtx, list);
        }
    }
    if (offThreadIndex >= 0)
    {
        FinishOffThreadScroller(static_cast<uint32_t>(offThreadIndex), offThreadCmdBegin, offThreadRecordBegin, offThreadLayerBegin, ctx.scale, list);
    }
    phase.Skip();

    if (!CFocusRectManager::AreHighVisibilityFocusRectsEnabled())
    {
        EmitLegacyFocusRect(element, ctx, list);
    }

    if (clipIndex != SIZE_MAX)
    {
        CloseGroup(list, clipIndex, element, ctx, ctx.world);
        EmitBorder(element, ctx, list);
    }
    for (auto it = elementClips.rbegin(); it != elementClips.rend(); ++it)
    {
        CloseGroup(list, it->index, element, ctx, it->world);
    }
    if (layerIndex != SIZE_MAX)
    {
        phase.Mark(7);
        if (probe.active && std::any_of(list.commands.begin() + layerIndex + 1, list.commands.end(),
            [](const Command& c) { return c.type == CommandType::PushPerspective; }))
        {
            // A perspective layer inside: its matrix is not a 2D transform the render thread can rewrite.
            probe.active = false;
            list.commands[layerIndex].pinned = false;
        }
        if (probe.active)
        {
            FinishIndependentLayer(element, layerIndex, probe, ctx, list);
        }
        CloseGroup(list, layerIndex, element, ctx, ctx.world);
        if (probe.active && list.commands[layerIndex].type == CommandType::PushLayer)
        {
            probe.layer.pushIndex = static_cast<uint32_t>(layerIndex);
            list.layers.push_back(std::move(probe.layer));
        }
    }
    closeOuter();
    phase.Mark(8);

    // Leaves are cheap to re-emit; record spans for subtrees only (and leaves under WINUI_IMMEDIATE_REUSE_TRANSFORMED,
    // where a leaf whose ancestors moved is re-transformed instead of re-emitted).
    if ((childCount > 0 || IsReuseTransformedEnabled()) && !parent.scrollerContent && list.uncacheable == uncacheableBefore && !parent.has3D && !parent.inLayer && !parent.overscan)
    {
        SubtreeSpan span;
        span.element = element;
        span.world = ToMatrix(parent.world);
        span.clip = parent.clip;
        span.contentClip = parent.contentClip;
        span.scale = parent.scale;
        span.offsetX = parent.offsetX;
        span.offsetY = parent.offsetY;
        span.scroller = parent.scroller >= 0 ? list.scrollers[parent.scroller].presenter : nullptr;
        span.cmdBegin = cmdBegin;
        span.cmdEnd = static_cast<uint32_t>(list.commands.size());
        span.strBegin = strBegin;
        span.strEnd = static_cast<uint32_t>(list.strings.size());
        span.glyphBegin = glyphBegin;
        span.glyphEnd = static_cast<uint32_t>(list.glyphRuns.size());
        span.pathBegin = pathBegin;
        span.pathEnd = static_cast<uint32_t>(list.paths.size());
        span.bitmapBegin = bitmapBegin;
        span.bitmapEnd = static_cast<uint32_t>(list.bitmaps.size());
        span.recordBegin = recordBegin;
        span.recordEnd = static_cast<uint32_t>(list.recordOrder.size());
        span.spanBegin = spanBegin;
        span.leaf = childCount == 0;
        span.clipDropped = list.clippedDrops != clippedDropsBefore;
        list.spanIndex[element] = static_cast<uint32_t>(list.spans.size());
        list.spans.push_back(span);
        phase.Mark(9);
    }
}

// ---- scrollgaps ---- gap 1. A ScrollContentPresenter whose DManip viewport is running or in inertia walks its content
// with an overscan clip (c_offThreadOverscan viewports beyond each edge), so the render thread can keep translating it
// while the UI thread is blocked. Requires a pure translation world (DManip units are then island DIPs).
int ImmediateRenderer::BeginOffThreadScroller(
    _In_ CUIElement* presenter,
    _Inout_ WalkContext& childCtx,
    _Inout_ DisplayList& list)
{
    const CMILMatrix& world = childCtx.world;
    if (!world.IsScaleOrTranslationOnly() || std::fabs(world.GetM11() - 1.0f) > 1e-4f || std::fabs(world.GetM22() - 1.0f) > 1e-4f
        || IsEmptyRect(childCtx.clip))
    {
        return -1;
    }
    CCoreServices* core = presenter->GetContext();
    CInputServices* input = core != nullptr ? core->GetInputServices() : nullptr;
    if (input == nullptr)
    {
        return -1;
    }
    CUIElement* content = nullptr;
    CUIElement** children = nullptr;
    XUINT32 childCount = 0;
    presenter->GetChildrenInRenderOrder(&children, &childCount);
    for (XUINT32 i = 0; i < childCount && content == nullptr; ++i)
    {
        if (children[i] != nullptr && children[i]->IsManipulatable())
        {
            content = children[i];
        }
    }
    CUIElement* container = content != nullptr ? input->GetPrimaryContentDMContainer(content) : nullptr;
    CDMViewport* viewport = container != nullptr ? input->GetViewport(container) : nullptr;
    if (viewport == nullptr)
    {
        return -1;
    }
    xref_ptr<IPALDirectManipulationService> service;
    xref_ptr<IObject> compositorContent;
    xref_ptr<IObject> clipContent;
    XDMContentType contentType = XcpDMContentTypePrimary;
    float contentOffsetX = 0, contentOffsetY = 0;
    if (FAILED(input->GetDirectManipulationServiceAndContent(content, service.ReleaseAndGetAddressOf(), compositorContent.ReleaseAndGetAddressOf(),
            clipContent.ReleaseAndGetAddressOf(), &contentType, &contentOffsetX, &contentOffsetY))
        || !service || !compositorContent)
    {
        return -1;
    }
    XDMViewportStatus status = XcpDMViewportBuilding;
    if (FAILED(service->GetViewportStatus(viewport, status)) || (status != XcpDMViewportRunning && status != XcpDMViewportInertia))
    {
        return -1;
    }
    xref_ptr<IPALDirectManipulationCompositorService> compositorService;
    if (status != XcpDMViewportInertia || FAILED(service->GetCompositorService(compositorService.ReleaseAndGetAddressOf())) || !compositorService)
    {
        return -1;
    }
    // Only inertia is extrapolated: while a finger or the wheel drives DManip, its input waits for the UI thread too.
    bool inertial = false;
    float tx = 0, ty = 0, uncompressedZoom = 1, zoomX = 1, zoomY = 1;
    float endX = 0, endY = 0, endZoom = 1;
    if (FAILED(compositorService->GetCompositorContentTransform(compositorContent.get(), contentType, inertial, tx, ty,
            uncompressedZoom, zoomX, zoomY))
        || service->GetContentInertiaEndTransform(viewport, endX, endY, endZoom) != S_OK
        || std::fabs(endZoom - zoomX) > 1e-4f * std::max(1.0f, zoomX))
    {
        return -1;
    }
    DisplayList::OffThreadScroller scroller;
    scroller.remaining = { endX - tx, endY - ty };
    scroller.viewport = childCtx.clip;
    scroller.maxDx = (childCtx.clip.right - childCtx.clip.left) * c_offThreadOverscan;
    scroller.maxDy = (childCtx.clip.bottom - childCtx.clip.top) * c_offThreadOverscan;
    childCtx.overscan = true;
    childCtx.overscanViewport = childCtx.clip;
    childCtx.clip = ImmediateRenderingPolicy::ComputeOffThreadOverscanClip(childCtx.clip, c_offThreadOverscan);
    list.offThreadScrollers.push_back(std::move(scroller));
    return static_cast<int>(list.offThreadScrollers.size() - 1);
}

// Keeps the overscan walk's commands for the render thread and clips the display list back to the viewport.
void ImmediateRenderer::FinishOffThreadScroller(
    uint32_t index,
    uint32_t cmdBegin,
    uint32_t recordBegin,
    size_t layerBegin,
    float scale,
    _Inout_ DisplayList& list)
{
    DisplayList::OffThreadScroller& scroller = list.offThreadScrollers[index];
    scroller.cmdBegin = cmdBegin;
    scroller.cmdEnd = static_cast<uint32_t>(list.commands.size());
    scroller.overscan.assign(list.commands.begin() + cmdBegin, list.commands.end());
    const RectF viewport = scroller.viewport;
    const RectF deviceViewport = ToDevice(viewport, scale);
    for (uint32_t i = cmdBegin; i < scroller.cmdEnd; ++i)
    {
        Command& c = list.commands[i];
        c.clip = IntersectRect(c.clip, viewport);
        c.deviceBounds = IntersectRect(c.deviceBounds, deviceViewport);
    }
    for (uint32_t i = recordBegin; i < list.recordOrder.size(); ++i)
    {
        ElementRecord& record = list.records[list.recordOrder[i]];
        record.bounds = IntersectRect(record.bounds, deviceViewport);
        record.groupBounds = IntersectRect(record.groupBounds, deviceViewport);
        record.cover = IntersectRect(record.cover, deviceViewport);
    }
    for (size_t i = layerBegin; i < list.layers.size(); ++i)
    {
        list.layers[i].outerClip = IntersectRect(list.layers[i].outerClip, viewport);
    }
}

bool ImmediateRenderer::ReuseSubtree(
    _In_ CUIElement* element,
    const WalkContext& parent,
    _Inout_ DisplayList& list)
{
    DisplayList& previous = *m_previousWalk;
    const auto found = previous.spanIndex.find(element);
    if (found == previous.spanIndex.end())
    {
        ++g_reuseReasons[1];
        return false;
    }
    const uint32_t spanIndex = found->second;
    const SubtreeSpan& span = previous.spans[spanIndex];
    const CUIElement* scroller = parent.scroller >= 0 ? list.scrollers[parent.scroller].presenter : nullptr;
    const Matrix3x2F world = ToMatrix(parent.world);
    if (parent.has3D || parent.inLayer)
    {
        ++g_reuseReasons[2];
        return false; // clips3d: the span key does not capture the 3D context
    }
    if (span.scroller != scroller || span.scale != parent.scale || span.offsetX != parent.offsetX || span.offsetY != parent.offsetY)
    {
        ++g_reuseReasons[3];
        return false;
    }
    // WINUI_IMMEDIATE_REUSE_TRANSFORMED: the world and/or the parent clip changed (an animated ancestor transform moves
    // both: clips are device-space bounds). Limited to leaves whose commands are plain draws clipped by the parent clip
    // and of which none was dropped by that clip (a moved leaf could otherwise reveal them). A changed clip must not have
    // clipped the ink in either frame, so the commands draw the same pixels under the new clip.
    const bool clipChanged = memcmp(&span.clip, &parent.clip, sizeof(RectF)) != 0
        || memcmp(&span.contentClip, &parent.contentClip, sizeof(RectF)) != 0;
    if (clipChanged && !IsReuseTransformedEnabled())
    {
        ++g_reuseReasons[3];
        return false;
    }
    const bool worldChanged = memcmp(&span.world, &world, sizeof(world)) != 0;
    auto bounds = [](const Matrix3x2F& m, const RectF& r)
    {
        const PointF p[4] = { { r.left, r.top }, { r.right, r.top }, { r.left, r.bottom }, { r.right, r.bottom } };
        RectF out{ FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX };
        for (const PointF& q : p)
        {
            const float x = q.x * m.m11 + q.y * m.m21 + m.dx;
            const float y = q.x * m.m12 + q.y * m.m22 + m.dy;
            out.left = std::min(out.left, x);
            out.top = std::min(out.top, y);
            out.right = std::max(out.right, x);
            out.bottom = std::max(out.bottom, y);
        }
        return out;
    };
    Matrix3x2F delta{ 1, 0, 0, 1, 0, 0 };
    if (worldChanged || clipChanged)
    {
        Matrix3x2F inverse;
        if (!IsReuseTransformedEnabled() || !span.leaf || span.clipDropped || span.spanBegin != spanIndex
            || (worldChanged && !ImmediateIndependent::Invert(span.world, &inverse)))
        {
            ++g_reuseReasons[4];
            return false;
        }
        if (worldChanged)
        {
            delta = ImmediateIndependent::Multiply(inverse, world);
        }
        const RectF newClip = IntersectRect(parent.clip, parent.contentClip);
        // Open geometry clip groups (old pop index, clip outside the group). Commands inside carry the clip narrowed by
        // the group's bounds, which the push recorded as its own clip.
        std::vector<std::pair<uint32_t, RectF>> clipGroups;
        // Per open group: its clip rect lies inside the old and new outer clips, so whatever it encloses does too.
        std::vector<bool> groupContained;
        RectF expectedClip = span.clip;
        auto nearRect = [](const RectF& a, const RectF& b)
        {
            const float tolerance = 0.01f;
            return std::fabs(a.left - b.left) <= tolerance && std::fabs(a.top - b.top) <= tolerance
                && std::fabs(a.right - b.right) <= tolerance && std::fabs(a.bottom - b.bottom) <= tolerance;
        };
        for (uint32_t i = span.cmdBegin; i < span.cmdEnd; ++i)
        {
            const Command& c = previous.commands[i];
            if (c.type == CommandType::Nop)
            {
                ++g_reuseReasons[15];
                continue;
            }
            if (!clipGroups.empty() && i == clipGroups.back().first)
            {
                if (c.type != CommandType::PopGeometryClip)
                {
                    ++g_reuseReasons[5];
                    ++g_reuseReasons[11];
                    return false;
                }
                expectedClip = clipGroups.back().second;
                clipGroups.pop_back();
                groupContained.pop_back();
                continue;
            }
            if (c.type == CommandType::PushGeometryClip && IsReuseClipGroupsEnabled() && c.index > i && c.index < span.cmdEnd
                && nearRect(c.clip, IntersectRect(expectedClip, bounds(c.transform, c.rect))))
            {
                const bool contained = (!groupContained.empty() && groupContained.back())
                    || (Contains(IntersectRect(span.clip, span.contentClip), bounds(c.transform, c.rect))
                        && Contains(newClip, bounds(ImmediateIndependent::Multiply(c.transform, delta), c.rect)));
                clipGroups.emplace_back(c.index, expectedClip);
                groupContained.push_back(contained);
                expectedClip = c.clip;
                continue;
            }
            switch (c.type)
            {
                case CommandType::PushLayer:
                    ++g_reuseReasons[5];
                    ++g_reuseReasons[16];
                    return false;
                case CommandType::PushRoundedClip:
                case CommandType::PushGeometryClip:
                case CommandType::PushPerspective:
                    ++g_reuseReasons[5];
                    ++g_reuseReasons[17];
                    return false;
                default:
                    break;
            }
            const int cmdFail = IsPop(c.type) ? 11
                : IsEmptyRect(c.ink) ? 12
                : memcmp(&c.clip, &expectedClip, sizeof(RectF)) != 0 ? 13
                : IsEmptyRect(IntersectRect(bounds(ImmediateIndependent::Multiply(c.transform, delta), c.ink), c.clip)) ? 14 : 0;
            if (cmdFail != 0)
            {
                ++g_reuseReasons[5];
                ++g_reuseReasons[cmdFail];
                return false;
            }
            // A leaf whose commands were all emitted (none dropped by its clip) holds its full ink, so re-clipping to a
            // changed clip is exact; the copy recomputes bounds for it.
            const bool reclipLeaf = IsReuseClipGroupsEnabled() && span.leaf && !span.clipDropped;
            if (clipChanged && !reclipLeaf && (groupContained.empty() || !groupContained.back())
                && (!Contains(IntersectRect(span.clip, span.contentClip), bounds(c.transform, c.ink))
                    || !Contains(newClip, bounds(ImmediateIndependent::Multiply(c.transform, delta), c.ink))))
            {
                ++g_reuseReasons[10];
                return false;
            }
        }
        if (!clipGroups.empty())
        {
            ++g_reuseReasons[5];
            ++g_reuseReasons[11];
            return false;
        }
        for (uint32_t i = span.recordBegin; i < span.recordEnd && !IsReuseClipGroupsEnabled(); ++i)
        {
            const auto record = previous.records.find(previous.recordOrder[i]);
            if (record != previous.records.end() && record->second.hasGroup)
            {
                ++g_reuseReasons[6];
                return false;
            }
        }
    }
    // A single-primitive opacity group of an ancestor folded its opacity into one of these commands.
    for (uint32_t i = span.cmdBegin; i < span.cmdEnd; ++i)
    {
        const uint32_t folded = previous.commands[i].foldedFrom;
        if (folded != UINT32_MAX && folded < span.cmdBegin)
        {
            ++g_reuseReasons[7];
            return false;
        }
    }
    ++g_reuseReasons[worldChanged ? 9 : 8];

    const int64_t cmdDelta = static_cast<int64_t>(list.commands.size()) - span.cmdBegin;
    const int64_t strDelta = static_cast<int64_t>(list.strings.size()) - span.strBegin;
    const int64_t glyphDelta = static_cast<int64_t>(list.glyphRuns.size()) - span.glyphBegin;
    const int64_t pathDelta = static_cast<int64_t>(list.paths.size()) - span.pathBegin;
    const int64_t bitmapDelta = static_cast<int64_t>(list.bitmaps.size()) - span.bitmapBegin;
    const int64_t recordDelta = static_cast<int64_t>(list.recordOrder.size()) - span.recordBegin;
    const int64_t spanDelta = static_cast<int64_t>(list.spans.size()) - span.spanBegin;
    auto shift = [](uint32_t& value, int64_t delta) { value = static_cast<uint32_t>(value + delta); };

    // Each element is walked once per frame, so the previous frame's data can be moved rather than copied.
    for (uint32_t i = span.strBegin; i < span.strEnd; ++i)
    {
        list.strings.push_back(std::move(previous.strings[i]));
    }
    for (uint32_t i = span.glyphBegin; i < span.glyphEnd; ++i)
    {
        list.glyphRuns.push_back(std::move(previous.glyphRuns[i]));
    }
    for (uint32_t i = span.pathBegin; i < span.pathEnd; ++i)
    {
        list.paths.push_back(std::move(previous.paths[i]));
    }
    for (uint32_t i = span.bitmapBegin; i < span.bitmapEnd; ++i)
    {
        list.bitmaps.push_back(std::move(previous.bitmaps[i]));
    }
    // Geometry clip groups (old pop index, clip outside the group) in the reused range; commands inside are clipped by
    // the group's re-transformed bounds.
    std::vector<std::pair<uint32_t, RectF>> copyGroups;
    RectF groupClip = parent.clip;
    bool anyClipGroup = false;
    // Bounds, cover and signatures follow the re-transformed or re-clipped commands.
    const bool rebound = worldChanged || (clipChanged && IsReuseClipGroupsEnabled());
    for (uint32_t i = span.cmdBegin; i < span.cmdEnd; ++i)
    {
        Command c = previous.commands[i];
        const bool isGroupPop = !copyGroups.empty() && i == copyGroups.back().first;
        if (isGroupPop)
        {
            groupClip = copyGroups.back().second;
            copyGroups.pop_back();
        }
        const uint32_t oldPopIndex = c.index;
        switch (c.type)
        {
            case CommandType::Text: shift(c.index, strDelta); break;
            case CommandType::GlyphRun:
            case CommandType::BrushGlyphRun: shift(c.index, glyphDelta); break;
            case CommandType::FillPath:
            case CommandType::StrokePath:
            case CommandType::BrushFill:
            case CommandType::BrushStroke:
            case CommandType::FillGradient:
            case CommandType::FillPathGradient: shift(c.index, pathDelta); break;
            case CommandType::Bitmap: shift(c.index, bitmapDelta); break;
            case CommandType::PushLayer:
            case CommandType::PushRoundedClip:
            case CommandType::PushPerspective: shift(c.index, cmdDelta); break;
            case CommandType::PushGeometryClip:
                shift(c.index, cmdDelta);
                c.key = static_cast<uint64_t>(static_cast<int64_t>(c.key) + pathDelta);
                break;
            default: break;
        }
        if (c.foldedFrom != UINT32_MAX)
        {
            shift(c.foldedFrom, cmdDelta);
        }
        if (worldChanged && !isGroupPop)
        {
            c.transform = ImmediateIndependent::Multiply(c.transform, delta);
        }
        if (c.type == CommandType::PushGeometryClip)
        {
            anyClipGroup = true;
            copyGroups.emplace_back(oldPopIndex, groupClip);
            groupClip = IntersectRect(groupClip, bounds(c.transform, c.rect));
            if (clipChanged || worldChanged)
            {
                c.clip = groupClip;
            }
            list.commands.push_back(c);
            continue;
        }
        if (isGroupPop)
        {
            list.commands.push_back(c);
            continue;
        }
        if (clipChanged || worldChanged)
        {
            c.clip = groupClip;
        }
        if (rebound)
        {
            c.deviceBounds = ToDevice(IntersectRect(bounds(c.transform, c.ink), c.clip), parent.scale);
        }
        list.commands.push_back(c);
    }
    // Same as CloseGroup: a group's push/pop bounds are the union of its commands (inner groups are fixed first).
    if (anyClipGroup && rebound)
    {
        const size_t first = list.commands.size() - (span.cmdEnd - span.cmdBegin);
        for (size_t j = list.commands.size(); j-- > first;)
        {
            Command& push = list.commands[j];
            if (push.type != CommandType::PushGeometryClip)
            {
                continue;
            }
            RectF groupBounds{};
            for (size_t k = j + 1; k < push.index; ++k)
            {
                if (list.commands[k].type != CommandType::Nop)
                {
                    groupBounds = UnionRect(groupBounds, list.commands[k].deviceBounds);
                }
            }
            push.deviceBounds = groupBounds;
            list.commands[push.index].deviceBounds = groupBounds;
        }
    }
    for (uint32_t i = span.recordBegin; i < span.recordEnd; ++i)
    {
        const CUIElement* owner = previous.recordOrder[i];
        auto record = previous.records.find(owner);
        if (record != previous.records.end())
        {
            ElementRecord moved = std::move(record->second);
            if (rebound)
            {
                // Same as Emitter::Push, for the re-transformed commands; the signature is changed so damage covers the
                // old and new bounds.
                moved.bounds = {};
                moved.relBounds = {};
                moved.cover = {};
                for (size_t ci = list.commands.size() - (span.cmdEnd - span.cmdBegin); ci < list.commands.size(); ++ci)
                {
                    const Command& c = list.commands[ci];
                    if (c.owner != owner)
                    {
                        continue;
                    }
                    moved.bounds = UnionRect(moved.bounds, c.deviceBounds);
                    const RectF rel = IntersectRect(bounds(c.transform, c.ink), parent.contentClip);
                    if (!IsEmptyRect(rel))
                    {
                        moved.relBounds = UnionRect(moved.relBounds, ToDevice(OffsetRect(rel, -parent.offsetX, -parent.offsetY), parent.scale));
                    }
                }
                Fnv fnv;
                fnv.hash = moved.signature;
                HashRelative(fnv, parent.world, parent);
                moved.signature = fnv.hash;
                if (moved.hasGroup)
                {
                    // Only geometry clips (or folded/empty layers) reach here; a superset of the old group bounds is
                    // fine for damage, and the changed signature damages the old and new bounds.
                    moved.groupBounds = moved.bounds;
                    for (size_t ci = list.commands.size() - (span.cmdEnd - span.cmdBegin); ci < list.commands.size(); ++ci)
                    {
                        const Command& c = list.commands[ci];
                        if (c.owner == owner && c.type == CommandType::PushGeometryClip)
                        {
                            moved.groupBounds = UnionRect(moved.groupBounds, c.deviceBounds);
                        }
                    }
                    if (!IsEmptyRect(moved.roundedClip))
                    {
                        moved.roundedClip = moved.groupBounds;
                        moved.roundedRadius = std::max(moved.groupBounds.right - moved.groupBounds.left,
                            moved.groupBounds.bottom - moved.groupBounds.top);
                    }
                    Fnv group;
                    group.hash = moved.groupSignature;
                    HashRelative(group, parent.world, parent);
                    moved.groupSignature = group.hash;
                }
            }
            list.records.emplace(owner, std::move(moved));
            list.recordOrder.push_back(owner);
        }
    }
    for (uint32_t i = span.spanBegin; i <= spanIndex; ++i)
    {
        SubtreeSpan s = previous.spans[i];
        shift(s.cmdBegin, cmdDelta); shift(s.cmdEnd, cmdDelta);
        shift(s.strBegin, strDelta); shift(s.strEnd, strDelta);
        shift(s.glyphBegin, glyphDelta); shift(s.glyphEnd, glyphDelta);
        shift(s.pathBegin, pathDelta); shift(s.pathEnd, pathDelta);
        shift(s.bitmapBegin, bitmapDelta); shift(s.bitmapEnd, bitmapDelta);
        shift(s.recordBegin, recordDelta); shift(s.recordEnd, recordDelta);
        shift(s.spanBegin, spanDelta);
        if (worldChanged)
        {
            s.world = world;
        }
        if (clipChanged)
        {
            s.clip = parent.clip;
            s.contentClip = parent.contentClip;
        }
        list.spanIndex[s.element] = static_cast<uint32_t>(list.spans.size());
        list.spans.push_back(s);
    }
    ++m_subtreesReused;
    return true;
}

// ---- retained layers ----
struct RetainedContext
{
    RetainedLayerCache* cache = nullptr;
    float scale = 1; // physical pixels per DIP (damage rects are physical)
};

namespace
{
    // A drawing command's clip in the layer element's space (DIPs). False when it cannot be expressed as an axis-aligned
    // rect there. Clips equal to the layer's outer clip (applied when the cache is drawn) or containing the command's
    // ink are unbounded.
    bool RetainedLocalClip(const Command& c, const Matrix3x2F& toLocal, const RectF& outerClip, const RectF& enclosing, bool axisAligned,
        _Out_ RectF* clip) noexcept
    {
        *clip = c_unbounded;
        const RectF inner{ enclosing.left + 0.01f, enclosing.top + 0.01f, enclosing.right - 0.01f, enclosing.bottom - 0.01f };
        if (RectsNear(c.clip, outerClip) || Contains(c.clip, ImmediateIndependent::TransformBounds(c.transform, c.ink))
            || (!IsEmptyRect(inner) && Contains(c.clip, inner)))
        {
            return true;
        }
        if (!axisAligned)
        {
            return false;
        }
        *clip = ImmediateIndependent::TransformBounds(toLocal, c.clip);
        return true;
    }

    // Per command after a layer push (up to its pop): the layer's outer clip narrowed by the world bounds of the clip pushes
    // inside the layer that enclose the command. Those pushes are replayed into the cache, so a command clip containing
    // this rect clips nothing extra (the walk narrows children's clips by a rotated clip push's bounds for culling only).
    void RetainedEnclosingClips(const DisplayList& list, size_t push, const RectF& outerClip, _Out_ std::vector<RectF>* out)
    {
        const size_t end = list.commands[push].index;
        out->assign(end - push - 1, outerClip);
        std::vector<std::pair<size_t, RectF>> stack;
        RectF current = outerClip;
        for (size_t k = push + 1; k < end; ++k)
        {
            while (!stack.empty() && k >= stack.back().first)
            {
                current = stack.back().second;
                stack.pop_back();
            }
            (*out)[k - push - 1] = current;
            const Command& c = list.commands[k];
            if ((c.type == CommandType::PushRoundedClip || c.type == CommandType::PushGeometryClip) && c.index > k)
            {
                stack.emplace_back(c.index, current);
                current = IntersectRect(current, ImmediateIndependent::TransformBounds(c.transform, c.rect));
            }
        }
    }

    // Decides, per independent layer, whether its subtree is drawn from a cached bitmap in element space (UI thread).
    void ComputeRetainedLayers(DisplayList& list, float scale)
    {
        list.retained.assign(list.layers.size(), RetainedLayerInfo{});
        for (size_t li = 0; li < list.layers.size(); ++li)
        {
            const IndependentLayer& layer = list.layers[li];
            RetainedLayerInfo& info = list.retained[li];
            const size_t push = layer.pushIndex;
            if (push >= list.commands.size())
            {
                continue;
            }
            const Command& p = list.commands[push];
            if (layer.ringPath != UINT32_MAX)
            {
                info.reason = 3; // like other uncacheable content: the render thread redraws the ring arc's geometry
                continue;
            }
            if (p.type != CommandType::PushLayer || !p.pinned || p.index <= push || p.index >= list.commands.size())
            {
                info.reason = 1;
                continue;
            }
            Matrix3x2F toLocal;
            if (!ImmediateIndependent::Invert(layer.world0, &toLocal))
            {
                info.reason = 2;
                continue;
            }
            const Matrix3x2F& w0 = layer.world0;
            const bool axisAligned = w0.m12 == 0 && w0.m21 == 0;

            Fnv fnv;
            Fnv fx, fc, ff;
            RectF bounds{};
            bool bail = false;
            bool haveAnchor = false;
            std::vector<RectF> enclosing;
            RetainedEnclosingClips(list, push, layer.outerClip, &enclosing);
            for (size_t k = push + 1; k < p.index && !bail; ++k)
            {
                const Command& c = list.commands[k];
                if (c.type == CommandType::Nop)
                {
                    continue;
                }
                if (c.type == CommandType::PushPerspective || c.type == CommandType::PopPerspective || c.type == CommandType::Backdrop
                    || c.type == CommandType::InvertRect || (c.type == CommandType::PushLayer && c.pinned))
                {
                    info.reason = 3;
                    bail = true;
                    break;
                }
                const bool usesTransform = IsDrawing(c.type) || IsPush(c.type); // pops carry an unused (identity) transform
                const Matrix3x2F local = usesTransform ? ImmediateIndependent::Multiply(c.transform, toLocal) : Matrix3x2F{ 1, 0, 0, 1, 0, 0 };
                fnv.AddValue(c.type);
                const int64_t q[] = { Quantize(local.m11), Quantize(local.m12), Quantize(local.m21), Quantize(local.m22), Quantize(local.dx), Quantize(local.dy) };
                info.xforms.insert(info.xforms.end(), { local.m11, local.m12, local.m21, local.m22, local.dx, local.dy });
                fx.Add(q, sizeof(q));
                // PushGeometryClip's key is a per-frame index into list.paths; its path content is hashed below.
                const uint64_t contentKey = c.type == CommandType::PushGeometryClip ? 0 : c.key;
                {
                    Fnv& f = ff;
                    f.AddValue(c.type);
                    f.AddValue(c.rect);
                    f.AddValue(c.color);
                    f.AddValue(c.radiusX);
                    f.AddValue(c.radiusY);
                    f.AddValue(c.thickness);
                    f.AddValue(c.fontSize);
                    f.AddValue(c.fontWeight);
                    f.AddValue(c.opacity);
                    f.AddValue(contentKey);
                    f.AddValue(c.generation);
                    f.AddValue(c.sourceRect);
                    Fnv g[6];
                    g[0].AddValue(c.rect); g[1].AddValue(c.color); g[2].AddValue(c.opacity);
                    g[3].AddValue(contentKey); g[4].AddValue(c.generation); g[5].AddValue(c.sourceRect);
                    for (int gi = 0; gi < 6; ++gi) { info.fieldHashes.push_back(g[gi].hash); }
                }
                fnv.AddValue(c.rect);
                fnv.AddValue(c.color);
                fnv.AddValue(c.radiusX);
                fnv.AddValue(c.radiusY);
                fnv.AddValue(c.thickness);
                fnv.AddValue(c.fontSize);
                fnv.AddValue(c.fontWeight);
                fnv.AddValue(c.opacity);
                fnv.AddValue(contentKey);
                fnv.AddValue(c.generation);
                fnv.AddValue(c.sourceRect);
                if (IsPush(c.type))
                {
                    fnv.AddValue(static_cast<uint32_t>(c.index - k));
                    if (c.type == CommandType::PushGeometryClip)
                    {
                        const PathGeometryData& path = list.paths[static_cast<size_t>(c.key)];
                        fnv.Add(path.verbs.data(), path.verbs.size() * sizeof(PathVerb));
                        fnv.Add(path.points.data(), path.points.size() * sizeof(PointF));
                        fnv.AddValue(path.nonZero);
                    }
                    continue;
                }
                if (!IsDrawing(c.type))
                {
                    continue;
                }
                RectF clip;
                if (IsEmptyRect(c.ink) || !RetainedLocalClip(c, toLocal, layer.outerClip, enclosing[k - push - 1], axisAligned, &clip))
                {
                    info.reason = IsEmptyRect(c.ink) ? 4 : 5;
                    bail = true;
                    break;
                }
                const int64_t qc[] = { Quantize(clip.left), Quantize(clip.top), Quantize(clip.right), Quantize(clip.bottom) };
                fnv.Add(qc, sizeof(qc));
                fc.Add(qc, sizeof(qc));
                bounds = UnionRect(bounds, IntersectRect(ImmediateIndependent::TransformBounds(local, c.ink), clip));
                if (!haveAnchor && RectsNear(c.clip, layer.outerClip))
                {
                    Matrix3x2F inverse;
                    if (ImmediateIndependent::Invert(c.transform, &inverse))
                    {
                        info.anchor = static_cast<uint32_t>(k);
                        info.anchorToWorld = ImmediateIndependent::Multiply(w0, inverse);
                        haveAnchor = true;
                    }
                }
                if (c.type == CommandType::Text)
                {
                    const auto& text = list.strings[c.index];
                    const auto& family = list.strings[c.index + 1];
                    fnv.Add(text.data(), text.size() * sizeof(wchar_t));
                    fnv.Add(family.data(), family.size() * sizeof(wchar_t));
                }
                else if (c.type == CommandType::GlyphRun || c.type == CommandType::BrushGlyphRun)
                {
                    const GlyphRunData& run = list.glyphRuns[c.index];
                    if (run.paint != nullptr)
                    {
                        fnv.AddValue(run.paint->Hash());
                    }
                    fnv.AddValue(run.face.Get());
                    fnv.AddValue(run.emSize);
                    fnv.AddValue(run.bidiLevel);
                    fnv.Add(run.indices.data(), run.indices.size() * sizeof(uint16_t));
                    fnv.Add(run.advances.data(), run.advances.size() * sizeof(float));
                    fnv.Add(run.offsets.data(), run.offsets.size() * sizeof(GlyphOffset));
                    fnv.AddValue(run.useColorFont);
                }
                else if (c.type == CommandType::FillPath || c.type == CommandType::StrokePath || c.type == CommandType::FillGradient
                    || c.type == CommandType::FillPathGradient || c.type == CommandType::BrushFill || c.type == CommandType::BrushStroke)
                {
                    const PathGeometryData& path = list.paths[c.index];
                    if (path.paint != nullptr)
                    {
                        fnv.AddValue(path.paint->Hash());
                    }
                    fnv.Add(path.verbs.data(), path.verbs.size() * sizeof(PathVerb));
                    fnv.Add(path.points.data(), path.points.size() * sizeof(PointF));
                    fnv.AddValue(path.nonZero);
                    fnv.Add(path.stops.data(), path.stops.size() * sizeof(GradientStop));
                    fnv.AddValue(path.gradientStart);
                    fnv.AddValue(path.gradientEnd);
                    fnv.AddValue(path.gradientOpacity);
                }
            }
            if (bail || !haveAnchor || IsEmptyRect(bounds))
            {
                info.reason = bail ? info.reason : !haveAnchor ? 6 : 7;
                continue;
            }
            bounds = { std::floor(bounds.left + 0.01f) - 2, std::floor(bounds.top + 0.01f) - 2, std::ceil(bounds.right - 0.01f) + 2,
                std::ceil(bounds.bottom - 0.01f) + 2 };
            const float axis = std::max(std::sqrt(w0.m11 * w0.m11 + w0.m12 * w0.m12), std::sqrt(w0.m21 * w0.m21 + w0.m22 * w0.m22));
            const float rs = std::max(0.25f, std::ceil(scale * axis * 4.0f - 0.01f) / 4.0f);
            const float pw = std::ceil((bounds.right - bounds.left) * rs);
            const float ph = std::ceil((bounds.bottom - bounds.top) * rs);
            if (!(pw >= 1 && ph >= 1 && pw <= 2048 && ph <= 2048))
            {
                info.reason = 8;
                continue;
            }
            {
                Fnv fb;
                fb.AddValue(bounds);
                info.parts[0] = fx.hash;
                info.parts[1] = fc.hash;
                info.parts[2] = ff.hash;
                info.parts[3] = fnv.hash; // full (payload changes show here only)
                info.parts[4] = fb.hash;
            }
            info.ok = true;
            info.signature = fnv.hash == 0 ? 1 : fnv.hash;
            info.bounds = bounds;
            info.rasterScale = rs;
            info.pixelWidth = static_cast<uint32_t>(pw);
            info.pixelHeight = static_cast<uint32_t>(ph);
            info.toLocal = toLocal;
        }
    }
}

// Replays a display list's commands that intersect the damage. skipGroups: skip push/pop groups whose recorded bounds miss
// the damage (the render thread moves layers outside their recorded group bounds, so it replays every group).
static void ReplayCommands(
    IImmediatePainter& painter,
    const std::vector<Command>& commands,
    const DisplayList& list,
    const RectF& islandClip,
    bool fullDamage,
    const std::vector<RectF>& damage,
    bool skipGroups,
    _Inout_ uint32_t& elementsRendered,
    _In_opt_ const std::vector<uint8_t>* clearTypeRuns = nullptr,
    _In_opt_ RetainedContext* retained = nullptr)
{
    auto intersects = [&](const RectF& bounds)
    {
        return fullDamage || std::any_of(damage.begin(), damage.end(), [&](const RectF& d) { return RectsIntersect(d, bounds); });
    };
    struct DrawTimer
    {
        bool on;
        uint64_t& slot;
        uint64_t start;
        uint64_t* cycleSlot;
        uint64_t startCycles;
        DrawTimer(bool enable, uint64_t& s, uint64_t* cycles = nullptr) noexcept : on(enable), slot(s), start(enable ? WalkPhaseTimer::Now() : 0),
            cycleSlot(enable ? cycles : nullptr), startCycles(cycleSlot ? ThreadCycles() : 0) {}
        ~DrawTimer()
        {
            if (on) { slot += WalkPhaseTimer::Now() - start; }
            if (cycleSlot) { *cycleSlot += ThreadCycles() - startCycles; }
        }
    };
    const bool profile = IsWalkProfileEnabled();
    DrawTimer totalTimer(profile && retained != nullptr, g_drawPhase[0], &g_drawPhaseCycles[0]);
    std::vector<bool> layerPushed;
    std::vector<bool> perspectiveClipped; // clips3d
    painter.Clear({ 0, 0, 0, 0 });
    const Matrix3x2F identity;
    Matrix3x2F current = identity;
    bool clipPushed = false;
    RectF currentClip{};
    const CUIElement* lastOwner = nullptr;
    auto setTransform = [&](const Matrix3x2F& m)
    {
        if (memcmp(&current, &m, sizeof(m)) != 0)
        {
            painter.SetTransform(m);
            current = m;
        }
    };
    // WINUI_IMMEDIATE_LAYER_SPRITEBATCH: consecutive opacity-1, unclipped cached-layer hits are queued and drawn as one
    // batch; flushed before any other painter call.
    const bool batchLayers = retained != nullptr && painter.SupportsCachedLayerBatch();
    std::vector<IImmediatePainter::CachedLayerSprite> pendingSprites;
    auto flushSprites = [&]
    {
        if (!pendingSprites.empty())
        {
            DrawTimer flushTimer(profile, g_drawPhase[6], &g_drawPhaseCycles[6]);
            painter.DrawCachedLayerBatch(pendingSprites.data(), static_cast<uint32_t>(pendingSprites.size()));
            pendingSprites.clear();
        }
    };
    auto popClip = [&]
    {
        if (clipPushed)
        {
            flushSprites();
            painter.PopAxisAlignedClip();
            clipPushed = false;
        }
    };
    // Element-space black box of a glyph run (the recorded ink is a padded estimate).
    auto tightGlyphInk = [&](const Command& cc, RectF* out) -> bool
    {
        if ((cc.type != CommandType::GlyphRun && cc.type != CommandType::BrushGlyphRun) || cc.index >= list.glyphRuns.size())
        {
            return false;
        }
        const GlyphRunData& run = list.glyphRuns[cc.index];
        if (run.tightInkState == 0)
        {
            run.tightInkState = 2;
            const size_t count = run.indices.size();
            DWRITE_FONT_METRICS font{};
            std::vector<DWRITE_GLYPH_METRICS> metrics(count);
            if (run.face != nullptr && count > 0 && run.advances.size() == count)
            {
                run.face->GetMetrics(&font);
            }
            if (font.designUnitsPerEm != 0 && SUCCEEDED(run.face->GetDesignGlyphMetrics(run.indices.data(), static_cast<UINT32>(count), metrics.data(), FALSE)))
            {
                const float scale = run.emSize / font.designUnitsPerEm;
                const bool rtl = (run.bidiLevel & 1) != 0;
                const bool offsets = run.offsets.size() == count;
                float left = FLT_MAX, top = FLT_MAX, right = -FLT_MAX, bottom = -FLT_MAX;
                float pen = 0;
                for (size_t i = 0; i < count; ++i)
                {
                    const DWRITE_GLYPH_METRICS& m = metrics[i];
                    const float advance = run.advances[i];
                    const float ox = offsets ? run.offsets[i].advanceOffset : 0;
                    const float oy = offsets ? run.offsets[i].ascenderOffset : 0;
                    const float x0 = m.leftSideBearing * scale, x1 = (static_cast<float>(m.advanceWidth) - m.rightSideBearing) * scale;
                    const float y0 = (m.topSideBearing - m.verticalOriginY) * scale;
                    const float y1 = (static_cast<float>(m.advanceHeight) - m.bottomSideBearing - m.verticalOriginY) * scale;
                    const float origin = rtl ? pen - advance - ox : pen + ox;
                    if (x1 > x0 && y1 > y0)
                    {
                        left = std::min(left, origin + x0);
                        right = std::max(right, origin + x1);
                        top = std::min(top, y0 - oy);
                        bottom = std::max(bottom, y1 - oy);
                    }
                    pen += rtl ? -advance : advance;
                }
                // Hinting/antialiasing can grow the rendered glyphs by about a pixel; no ink (spaces) stays empty.
                run.tightInk = right > left && bottom > top ? RectF{ left - 1, top - 1, right + 1, bottom + 1 } : RectF{};
                run.tightInkState = 1;
            }
        }
        if (run.tightInkState != 1)
        {
            return false;
        }
        *out = IsEmptyRect(cc.ink) || IsEmptyRect(run.tightInk) ? run.tightInk : IntersectRect(cc.ink, run.tightInk);
        return true;
    };
    // WINUI_IMMEDIATE_CLIP_LOOKAHEAD: a rounded clip only differs from its rect outside the corner arcs. When no child's
    // ink (clipped, plus a 1 DIP antialiasing margin) reaches outside them, the painter can clip to the rect without a layer.
    auto squareClip = [&](size_t pushIndex, const Command& push) -> bool
    {
        ++g_clipLookahead[0];
        if (push.transform.m12 != 0 || push.transform.m21 != 0)
        {
            ++g_clipLookahead[5];
            return false;
        }
        const RectF& r = push.rect;
        const float rx = std::min(push.radiusX, (r.right - r.left) / 2);
        const float ry = std::min(push.radiusY, (r.bottom - r.top) / 2);
        if (!(rx > 0) || !(ry > 0))
        {
            ++g_clipLookahead[1];
            return true;
        }
        const float margin = 1.0f;
        const float tolerance = ClipLookaheadTolerance();
        const RectF full = ImmediateIndependent::TransformBounds(push.transform, r);
        const float RX = rx * std::abs(push.transform.m11), RY = ry * std::abs(push.transform.m22);
        // True when b (island space, inflated by the margin) reaches outside a corner arc of `full`.
        auto outsideArcs = [&](const RectF& b) -> bool
        {
            const RectF q{ b.left - margin, b.top - margin, b.right + margin, b.bottom + margin };
            for (int i = 0; i < 4; ++i)
            {
                const bool isLeft = (i & 1) == 0, isTop = i < 2;
                const float sx0 = isLeft ? full.left : full.right - RX, sx1 = isLeft ? full.left + RX : full.right;
                const float sy0 = isTop ? full.top : full.bottom - RY, sy1 = isTop ? full.top + RY : full.bottom;
                const RectF s = IntersectRect(q, RectF{ sx0, sy0, sx1, sy1 });
                if (IsEmptyRect(s))
                {
                    continue;
                }
                // The point of s farthest from the arc center is the one nearest the outer corner.
                const float cx = isLeft ? full.left + RX : full.right - RX, cy = isTop ? full.top + RY : full.bottom - RY;
                const float dx = ((isLeft ? s.left : s.right) - cx) / RX, dy = ((isTop ? s.top : s.bottom) - cy) / RY;
                if (dx * dx + dy * dy > 1.0f)
                {
                    // How far the arc cuts into s horizontally on s's outermost row.
                    const float trim = std::abs(dx) * RX - RX * std::sqrt(std::max(0.0f, 1.0f - dy * dy));
                    if (trim > tolerance)
                    {
                        return true;
                    }
                }
            }
            return false;
        };
        const size_t end = std::min<size_t>(push.index, commands.size());
        for (size_t k = pushIndex + 1; k < end; ++k)
        {
            const Command& cc = commands[k];
            if (cc.type == CommandType::PushPerspective)
            {
                ++g_clipLookahead[4];
                return false;
            }
            if (!IsDrawing(cc.type))
            {
                continue;
            }
            RectF ink = cc.ink;
            if (tightGlyphInk(cc, &ink) && IsEmptyRect(ink))
            {
                continue;
            }
            if (IsEmptyRect(ink))
            {
                ++g_clipLookahead[4];
                return false;
            }
            RectF b = ImmediateIndependent::TransformBounds(cc.transform, ink);
            if (!RectsEqual(cc.clip, c_unbounded))
            {
                b = IntersectRect(b, cc.clip);
            }
            if (IsEmptyRect(b))
            {
                continue;
            }
            const bool hit = outsideArcs(b);
            if (hit)
            {
                const bool matchingFill = cc.type == CommandType::FillRounded && memcmp(&cc.transform, &push.transform, sizeof(Matrix3x2F)) == 0
                    && RectsEqual(cc.rect, push.rect) && cc.radiusX >= push.radiusX && cc.radiusY >= push.radiusY;
                ++g_clipLookahead[matchingFill ? 2 : 3];
                const bool covers = b.left <= full.left + 0.5f && b.top <= full.top + 0.5f && b.right >= full.right - 0.5f && b.bottom >= full.bottom - 0.5f;
                ++g_clipLookBlockType[(static_cast<size_t>(cc.type) & 31) + (covers ? 32 : 0)];
                if (!g_clipLookSample[0])
                {
                    sprintf_s(g_clipLookSample, " sample clip %.1f,%.1f,%.1f,%.1f r %.1f xf %.2f,%.2f,%.1f,%.1f ink %.1f,%.1f,%.1f,%.1f em %.1f cxf %.2f,%.1f,%.1f cclip %.1f,%.1f,%.1f,%.1f",
                        r.left, r.top, r.right, r.bottom, push.radiusX, push.transform.m11, push.transform.m22, push.transform.dx, push.transform.dy,
                        ink.left, ink.top, ink.right, ink.bottom, cc.fontSize, cc.transform.m11, cc.transform.dx, cc.transform.dy,
                        cc.clip.left, cc.clip.top, cc.clip.right, cc.clip.bottom);
                }
                return false;
            }
        }
        ++g_clipLookahead[1];
        return true;
    };
    // ---- retained layers ---- Draws a pinned layer's subtree from its cached bitmap (rebuilt from the original commands
    // in element space when its content changed). True when the group was handled (drawn or entirely outside the damage).
    // prepareOnly (layer prepass): rebuild stale layers into the batched atlas without drawing them.
    bool prepareOnly = false;
    auto drawRetained = [&](size_t pushIndex, const Command& push) -> bool
    {
        const RetainedLayerInfo* info = nullptr;
        const IndependentLayer* layer = nullptr;
        for (size_t li = 0; li < list.layers.size() && li < list.retained.size(); ++li)
        {
            if (list.layers[li].pushIndex == pushIndex)
            {
                info = &list.retained[li];
                layer = &list.layers[li];
                break;
            }
        }
        RetainedLayerCache& cache = *retained->cache;
        if (info == nullptr || !info->ok || info->anchor >= commands.size() || push.owner == nullptr)
        {
            ++cache.bailReasons[info == nullptr ? 9 : !info->ok ? info->reason : 0];
            ++cache.bails;
            return false;
        }
        if (!(push.opacity > 0))
        {
            return true;
        }
        const Command& anchor = commands[info->anchor];
        const Matrix3x2F world = ImmediateIndependent::Multiply(info->anchorToWorld, anchor.transform);
        const RectF dest{ info->bounds.left, info->bounds.top, info->bounds.left + info->pixelWidth / info->rasterScale,
            info->bounds.top + info->pixelHeight / info->rasterScale };
        const RectF island = IntersectRect(ImmediateIndependent::TransformBounds(world, dest), anchor.clip);
        if (IsEmptyRect(island) || !intersects(ToDevice(island, retained->scale)))
        {
            return true;
        }
        const uint64_t key = reinterpret_cast<uint64_t>(push.owner);
        RetainedLayerCache::Entry& entry = cache.entries[push.owner];
        entry.lastUsed = cache.frame;
        if (entry.demotedFrame == cache.frame)
        {
            return false; // demoted by the prepass this frame: draw inline
        }
        auto withinTol = [](float a, float b, float tol) { return std::fabs(a - b) <= tol; };
        size_t badXform = SIZE_MAX;
        bool geometrySame = entry.xforms.size() == info->xforms.size()
            && withinTol(entry.bounds.left, info->bounds.left, 0.05f) && withinTol(entry.bounds.top, info->bounds.top, 0.05f)
            && withinTol(entry.bounds.right, info->bounds.right, 0.05f) && withinTol(entry.bounds.bottom, info->bounds.bottom, 0.05f);
        for (size_t xi = 0; geometrySame && xi < info->xforms.size(); ++xi)
        {
            // Linear parts within 1e-3, translations within 0.02 DIP: sub-pixel float noise from world0 inversion.
            geometrySame = withinTol(entry.xforms[xi], info->xforms[xi], (xi % 6) < 4 ? 1e-3f : 0.02f);
            if (!geometrySame)
            {
                badXform = xi;
            }
        }
        bool fresh = geometrySame && entry.signature == info->signature && entry.pixelWidth == info->pixelWidth
            && entry.pixelHeight == info->pixelHeight && entry.rasterScale == info->rasterScale;
        if (!fresh)
        {
            // Exclusive stale classification: 0 new, 1 command count, 2 transform, 3 bounds, 4 pixel size, 5 scale, 6 clip,
            // 7 fields, 8 payload/other. One sample per reason per stats window.
            int r = 8;
            if (entry.signature == 0) { r = 0; }
            else if (entry.xforms.size() != info->xforms.size()) { r = 1; }
            else if (badXform != SIZE_MAX) { r = 2; }
            else if (!geometrySame) { r = 3; }
            else if (entry.pixelWidth != info->pixelWidth || entry.pixelHeight != info->pixelHeight) { r = 4; }
            else if (entry.rasterScale != info->rasterScale) { r = 5; }
            else if (entry.parts[1] != info->parts[1]) { r = 6; }
            else if (entry.parts[2] != info->parts[2]) { r = 7; }
            ++cache.staleReasons[r];
            if (r != 0 && (cache.sampledMask & (1u << r)) == 0)
            {
                cache.sampledMask |= 1u << r;
                wchar_t msg[512];
                if (r == 7 && entry.fieldHashes.size() == info->fieldHashes.size())
                {
                    size_t fi = 0;
                    while (fi < info->fieldHashes.size() && entry.fieldHashes[fi] == info->fieldHashes[fi]) { ++fi; }
                    const auto& c = commands[pushIndex + 1 + fi / 6];
                    swprintf_s(msg, L"# retained-why r=7 frame=%llu cmd=%zu field=%zu type=%d rect=[%g %g %g %g] op=%g key=%llu gen=%llu\n", cache.frame, fi / 6, fi % 6,
                        static_cast<int>(c.type), c.rect.left, c.rect.top, c.rect.right, c.rect.bottom, c.opacity,
                        static_cast<unsigned long long>(c.key), static_cast<unsigned long long>(c.generation));
                }
                else if (r == 2)
                {
                    const size_t b = badXform - badXform % 6;
                    swprintf_s(msg, L"# retained-why r=2 frame=%llu cmd=%zu type=%d old=[%g %g %g %g %g %g] new=[%g %g %g %g %g %g]\n", cache.frame, b / 6,
                        static_cast<int>(commands[pushIndex + 1 + b / 6].type),
                        entry.xforms[b], entry.xforms[b + 1], entry.xforms[b + 2], entry.xforms[b + 3], entry.xforms[b + 4], entry.xforms[b + 5],
                        info->xforms[b], info->xforms[b + 1], info->xforms[b + 2], info->xforms[b + 3], info->xforms[b + 4], info->xforms[b + 5]);
                }
                else
                {
                    swprintf_s(msg, L"# retained-why r=%d frame=%llu bounds=[%g %g %g %g]->[%g %g %g %g] px=%ux%u->%ux%u scale=%g->%g n=%zu->%zu\n", r, cache.frame,
                        entry.bounds.left, entry.bounds.top, entry.bounds.right, entry.bounds.bottom,
                        info->bounds.left, info->bounds.top, info->bounds.right, info->bounds.bottom,
                        entry.pixelWidth, entry.pixelHeight, info->pixelWidth, info->pixelHeight, entry.rasterScale, info->rasterScale,
                        entry.xforms.size() / 6, info->xforms.size() / 6);
                }
                cache.sample += msg;
            }
        }
        // WINUI_IMMEDIATE_LAYER_DEMOTE[=N]: a layer stale N frames in a row (default 3) draws inline (returning false
        // replays the group in place) until its content signature holds for two frames, then it is rebuilt.
        static const uint32_t demoteAfter = []
        {
            wchar_t buffer[16];
            const DWORD n = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_DEMOTE", buffer, ARRAYSIZE(buffer));
            if (n == 0 || n >= ARRAYSIZE(buffer))
            {
                return 0u;
            }
            const uint32_t v = static_cast<uint32_t>(wcstoul(buffer, nullptr, 10));
            return v <= 1 ? 3u : v;
        }();
        // WINUI_IMMEDIATE_LAYER_DEMOTE_WINDOW[=K]: demote a layer stale in K (default 2, 1..8) of its last 8 uses, which
        // catches intermittently stale layers the consecutive rule misses; promotion then needs 4 stable frames.
        static const uint32_t demoteWindow = []
        {
            wchar_t buffer[16];
            const DWORD n = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_DEMOTE_WINDOW", buffer, ARRAYSIZE(buffer));
            if (n == 0 || n >= ARRAYSIZE(buffer))
            {
                return 0u;
            }
            const uint32_t v = static_cast<uint32_t>(wcstoul(buffer, nullptr, 10));
            return (v == 0 || v > 8) ? 2u : v;
        }();
        if ((demoteAfter != 0 || demoteWindow != 0) && entry.rebuiltFrame != cache.frame)
        {
            const uint32_t promoteAfter = demoteWindow != 0 ? 4u : 2u;
            bool demoteNow = false;
            if (!entry.demoted && entry.signature != 0 && entry.historyFrame != cache.frame)
            {
                entry.historyFrame = cache.frame;
                if (fresh)
                {
                    entry.streak = 0;
                }
                else
                {
                    ++entry.streak;
                }
                entry.staleBits = static_cast<uint8_t>((entry.staleBits << 1) | (fresh ? 0u : 1u));
                uint32_t staleCount = 0;
                for (uint32_t bits = entry.staleBits; bits != 0; bits &= bits - 1)
                {
                    ++staleCount;
                }
                demoteNow = !fresh && ((demoteAfter != 0 && entry.streak >= demoteAfter) ||
                    (demoteWindow != 0 && staleCount >= demoteWindow));
            }
            if (entry.demoted)
            {
                if (info->signature == entry.demotedSig)
                {
                    ++entry.stable;
                }
                else
                {
                    entry.stable = 0;
                    entry.demotedSig = info->signature;
                }
                if (entry.stable < promoteAfter)
                {
                    ++cache.demotedDraws;
                    entry.demotedFrame = cache.frame;
                    return false;
                }
                entry.demoted = false;
                entry.streak = 0;
                entry.staleBits = 0;
                ++cache.promotions;
            }
            else if (demoteNow)
            {
                entry.demoted = true;
                entry.demotedSig = info->signature;
                entry.stable = 0;
                ++cache.demotions;
                ++cache.demotedDraws;
                entry.demotedFrame = cache.frame;
                return false;
            }
        }
        if (prepareOnly && fresh)
        {
            return true;
        }
        const bool rebuiltInPrepass = entry.rebuiltFrame == cache.frame;
        popClip();
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (!fresh)
            {
                // Original (walk-time) commands, rebased into the cache: element space offset by the bounds origin.
                const Command& original = list.commands[pushIndex];
                const size_t first = pushIndex + 1;
                std::vector<Command> local(list.commands.begin() + first, list.commands.begin() + original.index);
                const bool axisAligned = layer->world0.m12 == 0 && layer->world0.m21 == 0;
                const Matrix3x2F toCache = ImmediateIndependent::Multiply(info->toLocal, Matrix3x2F{ 1, 0, 0, 1, -info->bounds.left, -info->bounds.top });
                std::vector<RectF> enclosing;
                RetainedEnclosingClips(list, pushIndex, layer->outerClip, &enclosing);
                bool ok = true;
                for (size_t k = 0; k < local.size() && ok; ++k)
                {
                    Command& lc = local[k];
                    if (IsDrawing(lc.type))
                    {
                        RectF clip;
                        ok = RetainedLocalClip(lc, info->toLocal, layer->outerClip, enclosing[k], axisAligned, &clip);
                        lc.clip = RectsEqual(clip, c_unbounded) ? c_unbounded : OffsetRect(clip, -info->bounds.left, -info->bounds.top);
                    }
                    else
                    {
                        lc.clip = c_unbounded;
                    }
                    if (IsPush(lc.type))
                    {
                        lc.index -= static_cast<uint32_t>(first);
                    }
                    lc.transform = ImmediateIndependent::Multiply(lc.transform, toCache);
                    lc.pinned = false;
                }
                HRESULT beginHr = E_FAIL;
                if (ok)
                {
                    DrawTimer beginTimer(profile, g_layerBeginTicks);
                    beginHr = painter.BeginCachedLayer(key, info->pixelWidth, info->pixelHeight, info->rasterScale);
                }
                if (FAILED(beginHr))
                {
                    break;
                }
                uint32_t originX = 0, originY = 0;
                painter.CachedLayerOrigin(&originX, &originY);
                if (originX != 0 || originY != 0)
                {
                    // Batched prepass: the layer renders straight into its atlas slot at this pixel origin.
                    const float dx = originX / info->rasterScale, dy = originY / info->rasterScale;
                    const Matrix3x2F toSlot{ 1, 0, 0, 1, dx, dy };
                    for (Command& lc : local)
                    {
                        lc.transform = ImmediateIndependent::Multiply(lc.transform, toSlot);
                        if (!RectsEqual(lc.clip, c_unbounded))
                        {
                            lc.clip = OffsetRect(lc.clip, dx, dy);
                        }
                    }
                }
                const std::vector<RectF> none;
                DrawTimer rebuildTimer(profile, g_drawPhase[2], &g_drawPhaseCycles[2]);
                // Diagnostics: rebuild layers without content (setup + clear only) to isolate per-layer overhead.
                static const bool diagNoContent = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_NO_LAYER_CONTENT", nullptr, 0) != 0;
                if (!diagNoContent)
                {
                    ReplayCommands(painter, local, list, c_unbounded, true, none, false, elementsRendered);
                }
                {
                    DrawTimer endTimer(profile, g_layerEndTicks);
                    painter.EndCachedLayer();
                }
                entry.signature = info->signature;
                entry.pixelWidth = info->pixelWidth;
                entry.pixelHeight = info->pixelHeight;
                entry.rasterScale = info->rasterScale;
                std::copy(std::begin(info->parts), std::end(info->parts), std::begin(entry.parts));
                entry.bounds = info->bounds;
                entry.xforms = info->xforms;
                entry.fieldHashes = info->fieldHashes;
                ++cache.rebuilds;
                if (prepareOnly)
                {
                    entry.rebuiltFrame = cache.frame;
                    return true;
                }
            }
            const RectF cachedDest{ entry.bounds.left, entry.bounds.top, entry.bounds.left + info->pixelWidth / info->rasterScale,
                entry.bounds.top + info->pixelHeight / info->rasterScale };
            const bool clipped = !Contains(anchor.clip, islandClip);
            const uint32_t hit = (fresh && !rebuiltInPrepass) ? 1 : 0;
            if (batchLayers && !clipped && push.opacity >= 1.0f && painter.HasCachedLayer(key))
            {
                pendingSprites.push_back({ key, cachedDest, world });
                cache.hits += hit;
                ++elementsRendered;
                return true;
            }
            flushSprites();
            if (clipped)
            {
                setTransform(identity);
                painter.PushAxisAlignedClip(anchor.clip);
            }
            setTransform(world);
            const bool drawn = painter.DrawCachedLayer(key, cachedDest, push.opacity);
            if (clipped)
            {
                painter.PopAxisAlignedClip();
            }
            if (drawn)
            {
                cache.hits += hit;
                ++elementsRendered;
                return true;
            }
            if (!fresh)
            {
                break;
            }
            fresh = false; // stale (device lost): rebuild once
        }
        if (prepareOnly)
        {
            return false; // the main pass retries without batching
        }
        entry = RetainedLayerCache::Entry{};
        entry.lastUsed = cache.frame;
        ++cache.fallbacks;
        return false;
    };
    // WINUI_IMMEDIATE_LAYER_PREPASS=1 (with the sprite-batch atlas): rebuild every stale layer up front in one batched
    // draw directly into the atlas pages, instead of one cache-context BeginDraw/EndDraw (flush) per layer.
    static const bool layerPrepass = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_PREPASS", nullptr, 0) != 0;
    if (layerPrepass && batchLayers)
    {
        DrawTimer prepassTimer(profile, g_drawPhase[1], &g_drawPhaseCycles[1]);
        painter.BeginCachedLayerBatch();
        prepareOnly = true;
        {
            DrawTimer recordTimer(profile, g_prepassRecordTicks);
            for (size_t i = 0; i < commands.size(); ++i)
            {
                const Command& c = commands[i];
                if (!IsPush(c.type))
                {
                    continue;
                }
                if (skipGroups && !intersects(c.deviceBounds))
                {
                    i = c.index;
                    continue;
                }
                if (c.type == CommandType::PushLayer && c.pinned && drawRetained(i, c))
                {
                    i = c.index;
                }
            }
        }
        prepareOnly = false;
        {
            DrawTimer flushTimer(profile, g_prepassFlushTicks, &g_drawPhaseCycles[7]);
            painter.EndCachedLayerBatch();
        }
        ++g_prepassFrames;
    }
    for (size_t i = 0; i < commands.size(); ++i)
    {
        const Command& c = commands[i];
        if (c.type == CommandType::Nop)
        {
            continue;
        }
        if (IsPush(c.type))
        {
            if (skipGroups && !intersects(c.deviceBounds))
            {
                i = c.index; // skip the whole group, including its pop
                continue;
            }
            if (retained != nullptr && c.type == CommandType::PushLayer && c.pinned)
            {
                DrawTimer retainedTimer(profile, g_drawPhase[1]);
                if (drawRetained(i, c))
                {
                    i = c.index;
                    continue;
                }
            }
            flushSprites();
            popClip();
            if (c.type == CommandType::PushLayer)
            {
                // Pinned (independent) layers can reach opacity 1: no layer needed.
                layerPushed.push_back(c.opacity < 1.0f);
                if (c.opacity < 1.0f)
                {
                    // gdilayers: the group's device bounds let GDI+ size the layer to the group, not the window. Only
                    // when they are current: the render thread moves animated layers outside the recorded bounds of
                    // their enclosing groups (see skipGroups), so it pushes unbounded layers.
                    if (skipGroups)
                    {
                        painter.PushOpacityLayerWithBounds(c.opacity, c.deviceBounds);
                    }
                    else
                    {
                        painter.PushOpacityLayer(c.opacity);
                    }
                }
            }
            else if (c.type == CommandType::PushGeometryClip)
            {
                // ---- clips3d ----
                const PathGeometryData& data = list.paths[static_cast<size_t>(c.key)];
                PathData path;
                path.verbs = data.verbs.data();
                path.verbCount = static_cast<uint32_t>(data.verbs.size());
                path.points = data.points.data();
                path.pointCount = static_cast<uint32_t>(data.points.size());
                path.nonZeroFill = data.nonZero;
                setTransform(c.transform);
                DrawTimer clipTimer(profile, g_drawPhase[4]);
                painter.PushGeometryClip(path);
            }
            else if (c.type == CommandType::PushPerspective)
            {
                setTransform(identity);
                const bool clipped = !(c.clip.left <= islandClip.left && c.clip.top <= islandClip.top
                    && c.clip.right >= islandClip.right && c.clip.bottom >= islandClip.bottom);
                perspectiveClipped.push_back(clipped);
                if (clipped)
                {
                    painter.PushAxisAlignedClip(c.clip);
                }
                painter.PushPerspectiveLayer(c.rect, list.perspective[static_cast<size_t>(c.key)]);
            }
            else
            {
                setTransform(c.transform);
                float rx = c.radiusX, ry = c.radiusY;
                if (IsClipLookaheadEnabled() && squareClip(i, c))
                {
                    rx = ry = 0;
                }
                painter.PushRoundedRectangleClip(c.rect, rx, ry);
            }
            continue;
        }
        if (IsPop(c.type))
        {
            flushSprites();
            popClip();
            if (c.type == CommandType::PopLayer)
            {
                if (!layerPushed.empty() && layerPushed.back())
                {
                    painter.PopOpacityLayer();
                }
                if (!layerPushed.empty())
                {
                    layerPushed.pop_back();
                }
            }
            else if (c.type == CommandType::PopGeometryClip)
            {
                DrawTimer clipTimer(profile, g_drawPhase[4]);
                painter.PopGeometryClip();
            }
            else if (c.type == CommandType::PopPerspective)
            {
                // The painter restores the transform active at push (identity).
                painter.PopPerspectiveLayer();
                current = identity;
                if (!perspectiveClipped.empty())
                {
                    if (perspectiveClipped.back())
                    {
                        painter.PopAxisAlignedClip();
                    }
                    perspectiveClipped.pop_back();
                }
            }
            else
            {
                painter.PopRoundedRectangleClip();
            }
            continue;
        }
        if (!intersects(c.deviceBounds))
        {
            continue;
        }
        flushSprites();
        if (c.owner != lastOwner)
        {
            lastOwner = c.owner;
            ++elementsRendered;
        }
        const bool needsClip = !(c.clip.left <= islandClip.left && c.clip.top <= islandClip.top
            && c.clip.right >= islandClip.right && c.clip.bottom >= islandClip.bottom);
        if (clipPushed && (!needsClip || !RectsEqual(currentClip, c.clip)))
        {
            popClip();
        }
        if (needsClip && !clipPushed)
        {
            // Clip rects are in island space; push them untransformed.
            setTransform(identity);
            painter.PushAxisAlignedClip(c.clip);
            clipPushed = true;
            currentClip = c.clip;
        }
        setTransform(c.transform);
        const bool glyph = c.type == CommandType::GlyphRun || c.type == CommandType::BrushGlyphRun;
        g_drawPhase[7] += profile && glyph ? 1 : 0;
        DrawTimer drawTimer(profile, g_drawPhase[glyph ? 3 : 5]);
        switch (c.type)
        {
            case CommandType::FillRect:
                painter.FillRectangle(c.rect, c.color);
                break;
            case CommandType::FillRounded:
                painter.FillRoundedRectangle(c.rect, c.radiusX, c.radiusY, c.color);
                break;
            case CommandType::StrokeRounded:
                painter.StrokeRoundedRectangle(c.rect, c.radiusX, c.radiusY, c.thickness, c.color);
                break;
            case CommandType::Text:
            {
                const std::wstring& text = list.strings[c.index];
                TextStyle style;
                style.fontFamily = list.strings[c.index + 1].c_str();
                style.fontSize = c.fontSize;
                style.fontWeight = c.fontWeight;
                painter.DrawText(text.c_str(), static_cast<uint32_t>(text.size()), style, c.rect, c.color);
                break;
            }
            case CommandType::GlyphRun:
            {
                const GlyphRunData& data = list.glyphRuns[c.index];
                GlyphRunDesc run;
                run.fontFace = data.face.Get();
                run.fontEmSize = data.emSize;
                run.glyphIndices = data.indices.data();
                run.glyphAdvances = data.advances.data();
                run.glyphOffsets = data.offsets.empty() ? nullptr : data.offsets.data();
                run.glyphCount = static_cast<uint32_t>(data.indices.size());
                run.bidiLevel = data.bidiLevel;
                run.useColorFont = data.useColorFont;
                run.clearType = clearTypeRuns != nullptr && c.index < clearTypeRuns->size() && (*clearTypeRuns)[c.index] != 0;
                painter.DrawGlyphRun(run, c.color);
                break;
            }
            case CommandType::Bitmap:
                painter.DrawBitmap(c.key, c.rect, IsEmptyRect(c.sourceRect) ? nullptr : &c.sourceRect, c.opacity);
                break;
            case CommandType::FillPath:
            case CommandType::StrokePath:
            {
                const PathGeometryData& data = list.paths[c.index];
                PathData path;
                path.verbs = data.verbs.data();
                path.verbCount = static_cast<uint32_t>(data.verbs.size());
                path.points = data.points.data();
                path.pointCount = static_cast<uint32_t>(data.points.size());
                path.nonZeroFill = data.nonZero;
                if (c.type == CommandType::FillPath)
                {
                    painter.FillPath(path, c.color);
                }
                else
                {
                    painter.StrokePath(path, c.thickness, c.color);
                }
                break;
            }
            case CommandType::FillGradient:
            case CommandType::FillPathGradient:
            {
                const PathGeometryData& data = list.paths[c.index];
                LinearGradientDesc gradient;
                gradient.start = data.gradientStart;
                gradient.end = data.gradientEnd;
                gradient.stops = data.stops.data();
                gradient.stopCount = static_cast<uint32_t>(data.stops.size());
                gradient.opacity = data.gradientOpacity * c.opacity;
                if (c.type == CommandType::FillGradient)
                {
                    painter.FillRoundedRectangleGradient(c.rect, c.radiusX, c.radiusY, gradient);
                }
                else
                {
                    PathData path;
                    path.verbs = data.verbs.data();
                    path.verbCount = static_cast<uint32_t>(data.verbs.size());
                    path.points = data.points.data();
                    path.pointCount = static_cast<uint32_t>(data.points.size());
                    path.nonZeroFill = data.nonZero;
                    painter.FillPathGradient(path, gradient);
                }
                break;
            }
            case CommandType::Shadow:
                painter.DrawRoundedRectangleShadow(c.rect, c.radiusX, c.radiusY, c.thickness, { c.sourceRect.left, c.sourceRect.top }, c.color);
                break;
            case CommandType::Backdrop:
                painter.BlurBackdrop(c.rect, c.radiusX, c.radiusY, c.thickness);
                break;
            case CommandType::BrushFill:
            case CommandType::BrushStroke:
            {
                const PathGeometryData& data = list.paths[c.index];
                const BrushDesc brush = data.paint->Bind(c.opacity);
                StrokeStyleDesc styleStorage;
                const StrokeStyleDesc* style = data.paint->BindStyle(&styleStorage);
                PathData path;
                path.verbs = data.verbs.data();
                path.verbCount = static_cast<uint32_t>(data.verbs.size());
                path.points = data.points.data();
                path.pointCount = static_cast<uint32_t>(data.points.size());
                path.nonZeroFill = data.nonZero;
                if (c.type == CommandType::BrushFill)
                {
                    data.verbs.empty() ? painter.FillRoundedRectangleBrush(c.rect, c.radiusX, c.radiusY, brush) : painter.FillPathBrush(path, brush);
                }
                else
                {
                    data.verbs.empty() ? painter.StrokeRoundedRectangleBrush(c.rect, c.radiusX, c.radiusY, c.thickness, brush, style)
                                       : painter.StrokePathBrush(path, c.thickness, brush, style);
                }
                break;
            }
            case CommandType::BrushGlyphRun:
            {
                const GlyphRunData& data = list.glyphRuns[c.index];
                GlyphRunDesc run;
                run.fontFace = data.face.Get();
                run.fontEmSize = data.emSize;
                run.glyphIndices = data.indices.data();
                run.glyphAdvances = data.advances.data();
                run.glyphOffsets = data.offsets.empty() ? nullptr : data.offsets.data();
                run.glyphCount = static_cast<uint32_t>(data.indices.size());
                run.bidiLevel = data.bidiLevel;
                painter.DrawGlyphRunBrush(run, data.paint->Bind(c.opacity));
                break;
            }
            case CommandType::InvertRect:
                painter.InvertRectangle(c.rect, c.color);
                break;
            default:
                break;
        }
    }
    flushSprites();
    popClip();
}

_Check_return_ HRESULT ImmediateRenderer::RenderIsland(
    _In_ DCompTreeHost* dcompTreeHost,
    _In_ CXamlIslandRoot* island,
    uint32_t frameNumber)
{
    // ContentIsland.ActualSize is in DIPs; the swapchain is in physical pixels.
    const wf::Size size = island->GetSize();
    float scale = RootScale::GetRasterizationScaleForElement(island);
    if (!(scale > 0))
    {
        scale = 1.0f;
    }
    const uint32_t width = static_cast<uint32_t>(std::ceil(size.Width * scale));
    const uint32_t height = static_cast<uint32_t>(std::ceil(size.Height * scale));
    if (width == 0 || height == 0)
    {
        return S_OK;
    }

    std::lock_guard<std::recursive_mutex> independentLock(m_independent->mutex);
    {
        // Pipeline: the worker may still be painting the previous frame. Overlap it with this frame's walk unless
        // this frame creates/resizes painter resources (single-threaded D2D factory, shared D3D context).
        const auto existing = m_islands.find(island);
        if (existing == m_islands.end() || !existing->second->painter || existing->second->width != width ||
            existing->second->height != height || existing->second->scale != scale)
        {
            m_independent->pipeAccWaitUs += WaitForPipelineIdle();
            CompletePipelineFrame(frameNumber);
        }
    }
    // Dirty flags were cleared unpainted while the island was hidden, so incremental reuse would show stale content.
    const bool wasHidden = m_hiddenSinceUs.erase(island) > 0;
    if (FAILED(m_independent->renderThreadLoss))
    {
        OnDeviceLost(m_independent->renderThreadLoss, frameNumber);
        ReleaseResources();
    }
    CheckTargetChanges(island, frameNumber, width, height, scale);
    BuildAnimationIndex(island);

    auto& slot = m_islands[island];
    if (!slot)
    {
        slot = std::make_unique<IslandState>();
    }
    IslandState& state = *slot;
    if (wasHidden)
    {
        state.fullDamage = true;
    }

    HRESULT hr = EnsureIslandResources(dcompTreeHost, island, state, width, height, scale);
    if (FAILED(hr))
    {
        WaitForPipelineIdle();
        m_islands.erase(island);
        if (IsDeviceLost(hr))
        {
            OnDeviceLost(hr, frameNumber);
            ReleaseResources();
        }
        return hr;
    }
    state.independent.lastUiQpc = QpcMicroseconds();

    const RectF islandClip{ 0, 0, width / scale, height / scale };
    WalkContext root;
    root.clip = islandClip;
    root.contentClip = islandClip;
    root.surface = islandClip;
    root.scale = scale;
    bool fellBack = false;
    hr = RenderSurface(state, frameNumber, reinterpret_cast<uint64_t>(island), root,
        [](ImmediateRenderer* self, void* context, const WalkContext& rootContext, DisplayList& list)
        {
            self->Walk(static_cast<CXamlIslandRoot*>(context), rootContext, list);
        }, island, &fellBack);

    if (!fellBack && SUCCEEDED(hr))
    {
        SyncHitProxies(dcompTreeHost, state);
        // The island's display list is state.previousWalk once presented.
        hr = RenderWindowedPopups(dcompTreeHost, state, state.previousWalk, frameNumber, &fellBack);
    }

    if (fellBack)
    {
        WaitForPipelineIdle();
        // S11/S16: the island switches to Composition for good; free its painter, swap chain and sprite.
        FallBackIsland(dcompTreeHost, island);
        for (auto& entry : state.popups)
        {
            if (entry.surface->sprite)
            {
                DetachWindowedPopupVisual(entry.popup.get(), entry.surface->sprite.Get());
            }
        }
        WaitForPipelineIdle();
        if (state.painter)
        {
            IGNOREHR(state.painter->SetPresentationSwapChain(nullptr));
        }
        m_islands.erase(island);
        return S_OK;
    }
    return hr;
}

namespace
{
    int64_t g_tailProbeUs[ImmediateRenderer::c_tailProbeCount] = {};
    uint64_t g_tailProbeCycles[ImmediateRenderer::c_tailProbeCount] = {};
    int64_t g_tailProbeLast = 0;
    uint64_t g_tailProbeLastCycles = 0;
}

void ImmediateRenderer::MarkTailProbe(uint32_t index) noexcept
{
    if (!GetStatsFile() || index >= c_tailProbeCount)
    {
        return;
    }
    const int64_t now = QpcMicroseconds();
    const uint64_t cycles = ThreadCycles();
    if (index != 0 && g_tailProbeLast)
    {
        g_tailProbeUs[index] += now - g_tailProbeLast;
        g_tailProbeCycles[index] += cycles - g_tailProbeLastCycles;
    }
    g_tailProbeLast = now;
    g_tailProbeLastCycles = cycles;
}

void ImmediateRenderer::MarkFramePhase(FramePhase phase) noexcept
{
    if (!GetStatsFile())
    {
        return;
    }
    const int64_t now = QpcMicroseconds();
    switch (phase)
    {
    case FramePhase::Begin:
        std::fill(std::begin(g_framePhase), std::end(g_framePhase), 0);
        g_renderingCallbackUs = 0;
        g_idleUs = g_prevFrameEnd ? now - g_prevFrameEnd : 0;
        g_prevTailUs = (g_prevFrameEnd && g_lastPaintEnd && g_lastPaintEnd <= g_prevFrameEnd) ? g_prevFrameEnd - g_lastPaintEnd : 0;
        g_lastPaintEnd = 0;
        break;
    case FramePhase::RenderingCallbackEnd:
        if (g_framePhase[static_cast<size_t>(FramePhase::RenderingCallbackBegin)])
        {
            g_renderingCallbackUs += now - g_framePhase[static_cast<size_t>(FramePhase::RenderingCallbackBegin)];
        }
        break;
    case FramePhase::End:
        g_prevFrameEnd = now;
        break;
    default:
        break;
    }
    g_framePhase[static_cast<size_t>(phase)] = now;
    g_framePhaseCycles[static_cast<size_t>(phase)] = ThreadCycles();
}

void ImmediateRenderer::WriteCompositionFrameStats(uint32_t frameNumber, uint32_t visited, uint32_t rendered) noexcept
{
    FILE* const statsFile = GetStatsFile();
    const auto at = [](FramePhase p) { return g_framePhase[static_cast<size_t>(p)]; };
    if (!statsFile || !at(FramePhase::WalkBegin) || at(FramePhase::WalkEnd) < at(FramePhase::WalkBegin))
    {
        return;
    }
    if (g_cyclesPerUs <= 0 || frameNumber % 300 == 0)
    {
        g_cyclesPerUs = MeasureCyclesPerUs();
        fprintf(statsFile, "# cycles-per-us %.1f\n", g_cyclesPerUs);
    }
    const auto diff = [&](FramePhase from, FramePhase to) -> long long
    {
        const int64_t f = at(from);
        const int64_t t = at(to);
        return (f && t >= f) ? static_cast<long long>(t - f) : -1;
    };
    const auto cpu = [&](FramePhase from, FramePhase to) -> long long
    {
        const uint64_t f = at(from) ? g_framePhaseCycles[static_cast<size_t>(from)] : 0;
        const uint64_t t = at(to) ? g_framePhaseCycles[static_cast<size_t>(to)] : 0;
        return (f && t >= f && g_cyclesPerUs > 0) ? static_cast<long long>((t - f) / g_cyclesPerUs) : -1;
    };
    // The frame's UI-thread work ends after the commit, or after the walk when nothing was submitted.
    const FramePhase last = at(FramePhase::CommitEnd) ? FramePhase::CommitEnd : FramePhase::WalkEnd;
    fprintf(statsFile, "# composition frame %u startus %lld tickus %lld layoutus %lld renderingcbus %lld prewalkus %lld walkus %lld "
        "commitus %lld frameus %lld visited %u rendered %u tickcpuus %lld layoutcpuus %lld prewalkcpuus %lld walkcpuus %lld "
        "commitcpuus %lld framecpuus %lld idleus %lld\n",
        frameNumber, static_cast<long long>(at(FramePhase::WalkBegin)), diff(FramePhase::Begin, FramePhase::TickEnd),
        diff(FramePhase::TickEnd, FramePhase::LayoutEnd), static_cast<long long>(g_renderingCallbackUs),
        diff(FramePhase::LayoutEnd, FramePhase::WalkBegin), diff(FramePhase::WalkBegin, FramePhase::WalkEnd),
        diff(FramePhase::CommitBegin, FramePhase::CommitEnd), diff(FramePhase::Begin, last), visited, rendered,
        cpu(FramePhase::Begin, FramePhase::TickEnd), cpu(FramePhase::TickEnd, FramePhase::LayoutEnd),
        cpu(FramePhase::LayoutEnd, FramePhase::WalkBegin), cpu(FramePhase::WalkBegin, FramePhase::WalkEnd),
        cpu(FramePhase::CommitBegin, FramePhase::CommitEnd), cpu(FramePhase::Begin, last), static_cast<long long>(g_idleUs));
}

_Check_return_ HRESULT ImmediateRenderer::RenderSurface(
    _Inout_ IslandState& state,
    uint32_t frameNumber,
    uint64_t surfaceId,
    const WalkContext& root,
    _In_ void (*walkSurface)(_In_ ImmediateRenderer* self, _In_ void* walkContext, const WalkContext& root, _Inout_ DisplayList& list),
    _In_ void* walkContext,
    _Out_ bool* fellBack)
{
    *fellBack = false;
    HRESULT hr = S_OK;
    const uint32_t width = state.width;
    const uint32_t height = state.height;
    const float scale = state.scale;
    const RectF islandClip = root.clip;

    // Pass 1: walk the element tree into a display list (DIPs, island space).
    FILE* const statsFile = GetStatsFile();
    const int64_t walkStart = statsFile ? QpcMicroseconds() : 0;
    const uint64_t walkStartCycles = statsFile ? ThreadCycles() : 0;
    int64_t walkEnd = 0;
    uint64_t walkEndCycles = 0;
    const uint32_t visitedBefore = m_elementsVisited;
    const uint32_t culledBefore = m_elementsCulled;
    const uint32_t renderedBefore = m_elementsRendered;
    const uint32_t reusedBefore = m_subtreesReused;
    DisplayList list;
    list.records.reserve(state.records.size());
    {
        // The previous list is consumed (moved from) by subtree reuse; this frame's list replaces it afterwards.
        DisplayList previous = std::move(state.previousWalk);
        state.previousWalk = DisplayList();
        m_previousWalk = (state.fullDamage || DisableIncrementalWalk()) ? nullptr : &previous;
        auto clearPrevious = wil::scope_exit([&] { m_previousWalk = nullptr; });
        m_pendingFallback = nullptr;
        std::vector<std::pair<std::wstring, std::wstring>> deferredUnsupported;
        m_deferredUnsupported = &deferredUnsupported;
        auto flushUnsupported = wil::scope_exit([&]
        {
            m_deferredUnsupported = nullptr;
            if (m_pendingFallback != nullptr)
            {
                return; // the window falls back; Composition renders that content
            }
            for (const auto& [className, detail] : deferredUnsupported)
            {
                if (m_reportedUnsupported.insert(className + L'|' + detail).second)
                {
                    TraceUnsupportedContent(m_mode, className.c_str(), detail.c_str());
                    if (FILE* stats = GetStatsFile())
                    {
                        fwprintf(stats, L"# unsupported %s %s\n", className.c_str(), detail.c_str());
                    }
                }
            }
        });
        walkSurface(this, walkContext, root, list);
        list.snapshotQpc = QpcMicroseconds();
        if (statsFile)
        {
            walkEnd = list.snapshotQpc;
            walkEndCycles = ThreadCycles();
        }
    }

    // Pipeline: everything below touches the painter, the device context or the retained cache.
    const int64_t pipeWaitUs = WaitForPipelineIdle();
    m_independent->pipeAccWaitUs += pipeWaitUs;
    CompletePipelineFrame(frameNumber);

    if (m_pendingFallback != nullptr)
    {
        *fellBack = true;
        return S_OK;
    }

    const RectF surface{ 0, 0, static_cast<float>(width), static_cast<float>(height) };
    bool fullDamage = state.fullDamage || IsDamageDisabled();

    // Scroll blits: a scroller whose viewport is unchanged and whose content moved by whole pixels moves the
    // viewport's pixels with ScrollPixels; only the exposed strip and changed content are repainted.
    struct Blit
    {
        const CUIElement* presenter;
        RectF rect;       // integer physical pixels
        RectF viewport;   // exact physical pixels
        int32_t dx, dy;
    };
    std::vector<Blit> blits;
    uint32_t scrollRepaints = 0;
    std::unordered_map<const CUIElement*, const ScrollerInfo*> scrollers;
    std::unordered_map<const CUIElement*, std::pair<float, float>> deltas;
    for (const ScrollerInfo& s : list.scrollers)
    {
        scrollers[s.presenter] = &s;
    }
    if (!fullDamage && !IsScrollBlitDisabled())
    {
        for (const ScrollerInfo& s : list.scrollers)
        {
            auto prev = state.scrollers.find(s.presenter);
            if (!s.hasContent || prev == state.scrollers.end() || !prev->second.hasContent)
            {
                continue;
            }
            const float dx = s.offsetX - prev->second.offsetX;
            const float dy = s.offsetY - prev->second.offsetY;
            deltas[s.presenter] = { dx, dy };
            if (!RectsNear(s.viewport, prev->second.viewport))
            {
                continue;
            }
            const RectF v = IntersectRect({ std::ceil(s.viewport.left), std::ceil(s.viewport.top),
                std::floor(s.viewport.right), std::floor(s.viewport.bottom) }, surface);
            int32_t idx = 0, idy = 0;
            const ImmediateRenderingPolicy::ScrollPresentation presentation = IsEmptyRect(v)
                ? ImmediateRenderingPolicy::ScrollPresentation::Repaint
                : ImmediateRenderingPolicy::ClassifyScrollerChange(
                    { prev->second.offsetX, prev->second.offsetY, prev->second.zoom }, { s.offsetX, s.offsetY, s.zoom },
                    v.right - v.left, v.bottom - v.top, &idx, &idy);
            if (presentation != ImmediateRenderingPolicy::ScrollPresentation::Blit)
            {
                // Zoom (pinch, ZoomToFactor), sub-pixel or viewport-sized moves: the moved records repaint the viewport.
                scrollRepaints += presentation == ImmediateRenderingPolicy::ScrollPresentation::Repaint ? 1 : 0;
                continue;
            }
            const float rdx = static_cast<float>(idx);
            const float rdy = static_cast<float>(idy);
            if (std::any_of(blits.begin(), blits.end(), [&](const Blit& b) { return RectsIntersect(b.rect, v); }))
            {
                continue;
            }
            blits.push_back({ s.presenter, v, s.viewport, static_cast<int32_t>(rdx), static_cast<int32_t>(rdy) });
        }
    }

    auto findBlit = [&](const CUIElement* presenter) -> const Blit*
    {
        for (const Blit& b : blits)
        {
            if (b.presenter == presenter) return &b;
        }
        return nullptr;
    };

    // A record moved with a blit if its innermost scroller moved by exactly the delta of the nearest blitted scroller
    // in its scroller chain.
    auto movedWithBlit = [&](const ElementRecord& r) -> bool
    {
        if (blits.empty() || r.scroller == nullptr)
        {
            return false;
        }
        auto delta = deltas.find(r.scroller);
        if (delta == deltas.end())
        {
            return false;
        }
        for (const CUIElement* p = r.scroller; p != nullptr;)
        {
            if (const Blit* b = findBlit(p))
            {
                return std::fabs(delta->second.first - b->dx) < 0.01f && std::fabs(delta->second.second - b->dy) < 0.01f;
            }
            auto found = scrollers.find(p);
            p = found != scrollers.end() ? found->second->parent : nullptr;
        }
        return false;
    };

    // Damage: elements whose drawing changed contribute their old and new bounds.
    std::vector<RectF> damage;
    if (!fullDamage)
    {
        // ---- scrollgaps ---- diagnostic: WINUI_IMMEDIATE_STATS_DAMAGE=1 (with WINUI_IMMEDIATE_STATS) logs raw damage
        // rects larger than a quarter of the island with the element and the reason ("# damage ...").
        static const bool s_logDamage = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_STATS_DAMAGE", nullptr, 0) != 0;
        static const bool s_logAllDamage = []
        {
            wchar_t value[4] = {};
            return GetEnvironmentVariableW(L"WINUI_IMMEDIATE_STATS_DAMAGE", value, ARRAYSIZE(value)) == 1 && value[0] == L'2';
        }();
        const CUIElement* damageOwner = nullptr;
        const char* damageReason = "strip";
        auto add = [&](const RectF& r)
        {
            if (IsEmptyRect(r))
            {
                return;
            }
            if (s_logDamage && statsFile && (s_logAllDamage || (r.right - r.left) * (r.bottom - r.top) * 4 > surface.right * surface.bottom))
            {
                const xstring_ptr name = damageOwner ? damageOwner->GetClassName() : xstring_ptr();
                fwprintf(statsFile, L"# damage %s %S %.0f,%.0f,%.0f,%.0f\n", name.IsNullOrEmpty() ? L"-" : name.GetBuffer(), damageReason,
                    r.left, r.top, r.right, r.bottom);
            }
            if (damage.size() < c_maxRawDamageRects)
            {
                damage.push_back(r);
            }
            else
            {
                fullDamage = true;
            }
        };
        // Old pixels also moved with every blit they overlapped.
        auto addOld = [&](const RectF& r)
        {
            add(r);
            for (const Blit& b : blits)
            {
                if (RectsIntersect(r, b.rect))
                {
                    add(IntersectRect(OffsetRect(r, static_cast<float>(b.dx), static_cast<float>(b.dy)), b.rect));
                }
            }
        };
        // Unchanged, unmoved drawing inside a blitted viewport was moved by the blit except where it is uniform.
        // ---- scrollgaps ---- only the non-uniform part (e.g. a rounded Border's ring), not its whole bounds.
        auto addIfBlitted = [&](const ElementRecord& r)
        {
            for (const Blit& b : blits)
            {
                if (RectsIntersect(r.bounds, b.rect) && !Contains(r.cover, b.rect))
                {
                    RectF parts[8];
                    const uint32_t count = ImmediateRenderingPolicy::GetBlitDamageOutsideCover(r.bounds, r.cover, b.rect, b.dx, b.dy, parts);
                    for (uint32_t i = 0; i < count; i++)
                    {
                        add(parts[i]);
                    }
                }
            }
        };

        for (const Blit& b : blits)
        {
            const RectF& v = b.rect;
            if (b.dx > 0) add({ v.left, v.top, v.left + b.dx, v.bottom });
            if (b.dx < 0) add({ v.right + b.dx, v.top, v.right, v.bottom });
            if (b.dy > 0) add({ v.left, v.top, v.right, v.top + b.dy });
            if (b.dy < 0) add({ v.left, v.bottom + b.dy, v.right, v.bottom });
            // Partial pixels between the exact viewport and the blitted (inner-rounded) rect.
            const RectF outer = IntersectRect({ std::floor(b.viewport.left), std::floor(b.viewport.top),
                std::ceil(b.viewport.right), std::ceil(b.viewport.bottom) }, surface);
            add({ outer.left, outer.top, outer.right, v.top });
            add({ outer.left, v.bottom, outer.right, outer.bottom });
            add({ outer.left, v.top, v.left, v.bottom });
            add({ v.right, v.top, outer.right, v.bottom });
        }

        for (const auto& entry : list.records)
        {
            const ElementRecord& now = entry.second;
            auto found = state.records.find(entry.first);
            const ElementRecord* old = found != state.records.end() ? &found->second : nullptr;
            damageOwner = entry.first;
            damageReason = !s_logDamage ? "" : !old ? "new" : (old->signature != now.signature ? "changed" : (old->scroller != now.scroller ? "scroller"
                : (!RectsEqual(old->relBounds, now.relBounds) ? "relmoved" : (movedWithBlit(now) ? "blitted" : (!RectsEqual(old->bounds, now.bounds) ? "moved" : "unmoved")))));

            if (now.hasContent || (old && old->hasContent))
            {
                if (!old || !old->hasContent)
                {
                    add(now.bounds);
                }
                else if (!now.hasContent)
                {
                    addOld(old->bounds);
                }
                else if (old->signature == now.signature && old->scroller == now.scroller && RectsEqual(old->relBounds, now.relBounds))
                {
                    if (movedWithBlit(now))
                    {
                        // Pixels already moved; newly exposed parts are in the exposed strips.
                    }
                    else if (!RectsEqual(old->bounds, now.bounds))
                    {
                        addOld(old->bounds);
                        add(now.bounds);
                    }
                    else
                    {
                        addIfBlitted(now);
                    }
                }
                else
                {
                    addOld(old->bounds);
                    add(now.bounds);
                }
            }

            if (now.hasGroup || (old && old->hasGroup))
            {
                const bool same = old && old->hasGroup && now.hasGroup && old->groupSignature == now.groupSignature;
                damageReason = s_logDamage ? (same ? "group-corners" : "group") : "";
                if (!same)
                {
                    if (old && old->hasGroup) addOld(old->groupBounds);
                    if (now.hasGroup) add(now.groupBounds);
                }
                else if (!IsEmptyRect(now.roundedClip))
                {
                    // Blitted pixels ignore the rounded corners' mask: repaint the corners inside blitted viewports.
                    for (const Blit& b : blits)
                    {
                        if (!RectsIntersect(now.roundedClip, b.rect))
                        {
                            continue;
                        }
                        const RectF& c = now.roundedClip;
                        const float r = std::ceil(now.roundedRadius) + 1;
                        const RectF corners[] = {
                            { c.left - 1, c.top - 1, c.left + r, c.top + r }, { c.right - r, c.top - 1, c.right + 1, c.top + r },
                            { c.left - 1, c.bottom - r, c.left + r, c.bottom + 1 }, { c.right - r, c.bottom - r, c.right + 1, c.bottom + 1 },
                        };
                        for (const RectF& corner : corners)
                        {
                            add(IntersectRect(corner, b.rect));
                            add(IntersectRect(OffsetRect(corner, static_cast<float>(b.dx), static_cast<float>(b.dy)), b.rect));
                        }
                    }
                }
            }
        }
        damageReason = "removed";
        damageOwner = nullptr; // the element may be gone
        for (const auto& entry : state.records)
        {
            if (list.records.find(entry.first) == list.records.end())
            {
                if (entry.second.hasContent) addOld(entry.second.bounds);
                if (entry.second.hasGroup) addOld(entry.second.groupBounds);
            }
        }
    }

    if (!fullDamage)
    {
        // S13: a backdrop blur (AcrylicBrush) samples what is under it: damage under or near it repaints all of it.
        std::vector<ImmediateRenderingPolicy::BackdropArea> backdrops;
        for (const Command& c : list.commands)
        {
            if (c.type == CommandType::Backdrop)
            {
                backdrops.push_back({ c.deviceBounds, std::ceil(1.5f * c.thickness * scale) });
            }
        }
        if (!backdrops.empty())
        {
            std::vector<RectF> probe = damage;
            for (const Blit& b : blits)
            {
                probe.push_back(b.rect);
            }
            const size_t withBlits = probe.size();
            if (ImmediateRenderingPolicy::ExpandDamageForBackdrops(probe, backdrops.data(), static_cast<uint32_t>(backdrops.size())))
            {
                damage.insert(damage.end(), probe.begin() + withBlits, probe.end());
            }
        }
    }

    AppendIndependentDamage(state, damage, !blits.empty(), fullDamage);
    bool ownFull = fullDamage;
    std::vector<RectF> ownDamage;
    if (!fullDamage)
    {
        for (auto& r : damage)
        {
            r = IntersectRect(r, surface);
        }
        damage.erase(std::remove_if(damage.begin(), damage.end(), [](const RectF& r) { return IsEmptyRect(r); }), damage.end());
        if (damage.empty() && blits.empty())
        {
            state.records = list.records;
            SaveScrollers(state, list);
            state.previousWalk = std::move(list);
            OnIslandPresented(state, frameNumber);
            return S_OK;
        }
        ownDamage = damage;
        for (const Blit& b : blits)
        {
            ownDamage.push_back(b.rect);
        }
        if (statsFile && GetEnvironmentVariableW(L"WINUI_IMMEDIATE_STATS_DAMAGE", nullptr, 0) != 0)
        {
            // ---- scrollgaps ---- diagnostic: every raw damage rect before coalescing.
            fprintf(statsFile, "# raw %zu:", damage.size());
            for (const RectF& r : damage)
            {
                fprintf(statsFile, " %.0f,%.0f,%.0f,%.0f", r.left, r.top, r.right, r.bottom);
            }
            fprintf(statsFile, "\n");
        }
        if (!UnionPresentedDamage())
        {
            CoalesceDamage(damage, c_maxDamageRects);
        }
        else if (state.presentedFull)
        {
            fullDamage = true;
        }
        else
        {
            damage.insert(damage.end(), state.presentedDamage.begin(), state.presentedDamage.end());
            CoalesceDamage(damage, c_maxDamageRects);
        }
    }

    if (!fullDamage)
    {
        for (const Blit& b : blits)
        {
            if (FAILED(state.painter->ScrollPixels(b.rect, b.dx, b.dy)))
            {
                fullDamage = true;
                ownFull = true;
                break;
            }
        }
    }

    // Pass 2: replay commands that intersect the damage.
    // S19: ClearType only where an earlier opaque fill in the same layer fully covers the run (the swap chain is
    // transparent elsewhere, and layers are composited with alpha).
    std::vector<uint8_t> clearTypeRuns(list.glyphRuns.size(), 0);
    {
        std::vector<std::vector<RectF>> opaqueByLayer(1);
        int perspectiveDepth = 0; // clips3d: no ClearType in perspective layers (resampled)
        for (const Command& c : list.commands)
        {
            if (IsPush(c.type))
            {
                opaqueByLayer.emplace_back();
                perspectiveDepth += c.type == CommandType::PushPerspective ? 1 : 0;
            }
            else if (IsPop(c.type))
            {
                if (opaqueByLayer.size() > 1)
                {
                    opaqueByLayer.pop_back();
                }
                perspectiveDepth -= c.type == CommandType::PopPerspective && perspectiveDepth > 0 ? 1 : 0;
            }
            else if ((c.type == CommandType::FillRect || c.type == CommandType::FillRounded) && c.color.a >= 0.999f
                && c.transform.m12 == 0 && c.transform.m21 == 0)
            {
                const float inset = std::ceil(std::max(c.radiusX, c.radiusY) * std::abs(c.transform.m11) * scale);
                const RectF r{ c.deviceBounds.left + inset, c.deviceBounds.top + inset, c.deviceBounds.right - inset, c.deviceBounds.bottom - inset };
                auto& opaque = opaqueByLayer.back();
                if (!IsEmptyRect(r))
                {
                    if (opaque.size() >= 64)
                    {
                        opaque.erase(opaque.begin());
                    }
                    opaque.push_back(r);
                }
            }
            else if (c.type == CommandType::GlyphRun && c.index < clearTypeRuns.size() && perspectiveDepth == 0)
            {
                const auto& opaque = opaqueByLayer.back();
                clearTypeRuns[c.index] = ImmediateRenderingPolicy::IsCoveredByOpaque(c.deviceBounds, opaque.data(), static_cast<uint32_t>(opaque.size())) ? 1 : 0;
            }
        }
    }

    // ---- retained layers ----
    RetainedContext retainedContext{ &state.retained, scale };
    const bool useRetained = IsRetainedLayersEnabled() && state.painter->SupportsCachedLayers();
    if (useRetained)
    {
        ComputeRetainedLayers(list, scale);
        ++state.retained.frame;
    }

    auto paint = [&](IImmediatePainter& painter)
    {
        ReplayCommands(painter, list.commands, list, islandClip, fullDamage, damage, true, m_elementsRendered, &clearTypeRuns,
            useRetained ? &retainedContext : nullptr);
    };

    // Upload decoded images the painter has not seen, and release ones no longer drawn.
    constexpr uint64_t c_bitmapIdleFrames = 120;
    ++state.frames;
    if (useRetained)
    {
        const uint32_t idleFrames = GetRetainedLayerIdleFrames();
        uint64_t retainedBytes = 0;
        for (auto it = state.retained.entries.begin(); it != state.retained.entries.end();)
        {
            if (state.retained.frame - it->second.lastUsed > idleFrames)
            {
                state.painter->ReleaseCachedLayer(reinterpret_cast<uint64_t>(it->first));
                it = state.retained.entries.erase(it);
            }
            else
            {
                retainedBytes += static_cast<uint64_t>(it->second.pixelWidth) * it->second.pixelHeight * 4;
                ++it;
            }
        }
        // Over budget: release least-recently-used layers. Layers drawn last frame are kept (likely drawn again now), so
        // the budget can never force a release/rebuild cycle on layers that are actively animating.
        const uint64_t budget = GetRetainedLayerBudgetBytes();
        while (budget != 0 && retainedBytes > budget)
        {
            auto oldest = state.retained.entries.end();
            for (auto it = state.retained.entries.begin(); it != state.retained.entries.end(); ++it)
            {
                if (it->second.lastUsed + 1 < state.retained.frame &&
                    (oldest == state.retained.entries.end() || it->second.lastUsed < oldest->second.lastUsed))
                {
                    oldest = it;
                }
            }
            if (oldest == state.retained.entries.end())
            {
                break;
            }
            retainedBytes -= static_cast<uint64_t>(oldest->second.pixelWidth) * oldest->second.pixelHeight * 4;
            state.painter->ReleaseCachedLayer(reinterpret_cast<uint64_t>(oldest->first));
            state.retained.entries.erase(oldest);
        }
    }
    for (const BitmapRef& decoded : list.bitmaps)
    {
        const uint64_t key = decoded.key;
        auto found = state.bitmaps.find(key);
        // Generations are unique and increasing; a newer one replaces the uploaded pixels (animated GIF frame,
        // WriteableBitmap.Invalidate, re-decode at another size). Within a frame all commands of a key share the pixels.
        if (found == state.bitmaps.end() || found->second.generation < decoded.generation)
        {
            void* pixels = nullptr;
            XINT32 stride = 0;
            XUINT32 w = 0;
            XUINT32 h = 0;
            if (FAILED(decoded.surface->Lock(&pixels, &stride, &w, &h)))
            {
                continue;
            }
            BitmapSource source;
            source.key = key;
            source.generation = decoded.generation;
            source.width = w;
            source.height = h;
            source.stride = static_cast<uint32_t>(stride);
            source.pixels = static_cast<const uint8_t*>(pixels);
            source.borrowPixels = decoded.borrow;
            const HRESULT ensureHr = state.painter->EnsureBitmap(source);
            IGNOREHR(decoded.surface->Unlock());
            if (FAILED(ensureHr))
            {
                continue;
            }
            if (found == state.bitmaps.end())
            {
                found = state.bitmaps.emplace(key, IslandState::BitmapEntry{}).first;
            }
            // Replaced after the upload so borrowed pixels of the previous generation outlive the painter's use.
            found->second.surface = decoded.surface;
            found->second.generation = decoded.generation;
        }
        found->second.lastUsed = state.frames;
    }
    for (auto it = state.bitmaps.begin(); it != state.bitmaps.end();)
    {
        if (state.frames - it->second.lastUsed > c_bitmapIdleFrames)
        {
            state.painter->ReleaseBitmap(it->first);
            it = state.bitmaps.erase(it);
        }
        else
        {
            ++it;
        }
    }

    // Pipeline: replay + Present run on the worker thread while the UI thread ticks, lays out and walks the next frame.
    // Stats printed below for a pipelined frame carry the previous job's paint numbers (one-frame lag).
    IndependentState& pipe = *m_independent;
    const bool pipelined = IsPipelineEnabled() && state.hwndPresent && !state.windowedPopup && m_mode != Mode::ImmediateGdiPlus &&
        list.windowedPopups.empty() && state.popups.empty() && frameNumber != 0 && !pipe.pipeStop;
    const int64_t paintStart = statsFile ? QpcMicroseconds() : 0;
    const uint64_t paintStartCycles = statsFile ? ThreadCycles() : 0;
    FrameStats paintStats{};
    int64_t latencyWaitUs = 0;
    if (pipelined)
    {
        paintStats = pipe.pipeStats;
    }
    else
    {
        if (state.frameLatencyWaitable.handle)
        {
            // Paired with this frame's Present (the handle is a semaphore); the timeout keeps a lost device from hanging the UI thread.
            const int64_t waitStart = statsFile ? QpcMicroseconds() : 0;
            WaitForSingleObjectEx(state.frameLatencyWaitable.handle, 100, TRUE);
            latencyWaitUs = statsFile ? QpcMicroseconds() - waitStart : 0;
        }
        hr = PaintTracedFrame(*state.painter, frameNumber, surfaceId,
            fullDamage ? nullptr : damage.data(), fullDamage ? 0 : static_cast<uint32_t>(damage.size()), paint, &paintStats);
        hr = ApplyDeviceLostSimulation(hr, frameNumber);
    }
    if (statsFile)
    {
        const int64_t paintEnd = QpcMicroseconds();
        const uint64_t paintEndCycles = ThreadCycles();
        if (g_cyclesPerUs <= 0 || frameNumber % 300 == 0)
        {
            g_cyclesPerUs = MeasureCyclesPerUs();
            fprintf(statsFile, "# cycles-per-us %.1f\n", g_cyclesPerUs);
        }
        const auto cpuUs = [](uint64_t from, uint64_t to) -> long long
        {
            return (from && to >= from && g_cyclesPerUs > 0) ? static_cast<long long>((to - from) / g_cyclesPerUs) : -1;
        };
        const auto phaseCycles = [](ImmediateRenderer::FramePhase p) -> uint64_t
        {
            return g_framePhase[static_cast<size_t>(p)] ? g_framePhaseCycles[static_cast<size_t>(p)] : 0;
        };
        double damagePixels = 0;
        if (fullDamage)
        {
            damagePixels = static_cast<double>(width) * height;
        }
        else
        {
            for (const RectF& d : damage)
            {
                damagePixels += static_cast<double>(d.right - d.left) * (d.bottom - d.top);
            }
        }
        const auto phaseDiff = [](ImmediateRenderer::FramePhase from, int64_t to) -> long long
        {
            const int64_t f = g_framePhase[static_cast<size_t>(from)];
            return (f && to >= f) ? static_cast<long long>(to - f) : -1;
        };
        const int64_t tickEnd = g_framePhase[static_cast<size_t>(FramePhase::TickEnd)];
        const int64_t layoutEnd = g_framePhase[static_cast<size_t>(FramePhase::LayoutEnd)];
        g_lastPaintEnd = QpcMicroseconds();
        fprintf(statsFile, "%u %p %zu %u %u %u %zu %zu %d %d %zu %.0f %d %lld %lld %u %u %u %u %u %u %u %u %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %d %lld %lld\n", frameNumber, reinterpret_cast<void*>(surfaceId),
            list.records.size(), m_elementsVisited - visitedBefore, m_elementsRendered - renderedBefore,
            m_elementsCulled - culledBefore, list.commands.size(), blits.size(), blits.empty() ? 0 : blits[0].dx,
            blits.empty() ? 0 : blits[0].dy, fullDamage ? 0 : damage.size(), damagePixels, fullDamage ? 1 : 0,
            static_cast<long long>(paintStart - walkStart), static_cast<long long>(paintEnd - paintStart),
            m_subtreesReused - reusedBefore, scrollRepaints, state.retained.hits, state.retained.rebuilds, state.retained.bails,
            state.retained.fallbacks, paintStats.endDrawUs, paintStats.presentUs, static_cast<long long>(walkStart),
            phaseDiff(FramePhase::Begin, tickEnd), phaseDiff(FramePhase::TickEnd, layoutEnd),
            static_cast<long long>(g_renderingCallbackUs), phaseDiff(FramePhase::LayoutEnd, walkStart),
            static_cast<long long>(g_idleUs), static_cast<long long>(g_prevTailUs),
            static_cast<long long>(walkEnd ? walkEnd - walkStart : -1), cpuUs(walkStartCycles, walkEndCycles),
            cpuUs(walkEndCycles, paintStartCycles), cpuUs(paintStartCycles, paintEndCycles),
            cpuUs(phaseCycles(FramePhase::Begin), phaseCycles(FramePhase::TickEnd)),
            cpuUs(phaseCycles(FramePhase::TickEnd), phaseCycles(FramePhase::LayoutEnd)),
            cpuUs(phaseCycles(FramePhase::LayoutEnd), walkStartCycles), static_cast<long long>(latencyWaitUs),
            static_cast<long long>(pipeWaitUs), pipelined ? 1 : 0, static_cast<long long>(pipelined ? pipe.pipePaintUs : -1),
            static_cast<long long>(pipelined ? pipe.pipeLatencyUs : -1));
        if (frameNumber % 60 == 0)
        {
            // Memory breakdown (bytes, estimates) of this island for Mode Lab. The previous frame's display list is kept
            // between frames for damage and subtree reuse, so the display list costs about this much once more.
            const auto vecBytes = [](const auto& v) -> uint64_t { return static_cast<uint64_t>(v.capacity()) * sizeof(v[0]); };
            const auto mapBytes = [](const auto& m) -> uint64_t
            {
                return static_cast<uint64_t>(m.size()) * (sizeof(*m.begin()) + 3 * sizeof(void*)) + m.bucket_count() * sizeof(void*);
            };
            uint64_t listBytes = vecBytes(list.commands) + vecBytes(list.strings) + vecBytes(list.glyphRuns) + vecBytes(list.paths) +
                vecBytes(list.bitmaps) + mapBytes(list.records) + vecBytes(list.recordOrder) + vecBytes(list.scrollers) +
                vecBytes(list.spans) + mapBytes(list.spanIndex) + vecBytes(list.layers) + vecBytes(list.retained);
            for (const std::wstring& s : list.strings)
            {
                listBytes += s.capacity() > 7 ? (s.capacity() + 1) * sizeof(wchar_t) : 0;
            }
            for (const GlyphRunData& g : list.glyphRuns)
            {
                listBytes += vecBytes(g.indices) + vecBytes(g.advances) + vecBytes(g.offsets);
            }
            for (const PathGeometryData& p : list.paths)
            {
                listBytes += vecBytes(p.verbs) + vecBytes(p.points) + vecBytes(p.stops);
            }
            const uint64_t swapChainBytes = state.swapChain ? static_cast<uint64_t>(width) * height * 4 * GetSwapChainBufferCount() : 0;
            const auto inv = state.painter->GetResourceInventory();
            fprintf(statsFile, "# mem island %p swapchain %llu surface %llu scratch %llu layers %llu atlas %llu gpubuf %llu caches %llu displaylist %llu\n",
                reinterpret_cast<void*>(surfaceId), static_cast<unsigned long long>(swapChainBytes),
                static_cast<unsigned long long>(inv.surfaceBytes), static_cast<unsigned long long>(inv.scratchBytes),
                static_cast<unsigned long long>(inv.retainedLayerBytes), static_cast<unsigned long long>(inv.glyphAtlasBytes),
                static_cast<unsigned long long>(inv.gpuBufferBytes), static_cast<unsigned long long>(inv.cacheBytes),
                static_cast<unsigned long long>(listBytes));
            fflush(statsFile);
        }
        if (frameNumber % 60 == 0)
        {
            // 1 uia 2 rtb 3 imgupd 4 texsubmit 5 submit 6 connect+rendered 7 rtbdraw 8 decode 9 budget+trim+anim 10 frame-end
            fprintf(statsFile, "# tail-probes (wall/cpu us per 60 frames):");
            for (uint32_t i = 1; i < c_tailProbeCount; ++i)
            {
                fprintf(statsFile, " %u:%lld/%.0f", i, static_cast<long long>(g_tailProbeUs[i]),
                    g_cyclesPerUs > 0 ? g_tailProbeCycles[i] / g_cyclesPerUs : -1.0);
                g_tailProbeUs[i] = 0;
                g_tailProbeCycles[i] = 0;
            }
            fprintf(statsFile, "\n");
        }
        if (frameNumber % 60 == 0 && pipe.pipeAccJobs != 0)
        {
            fprintf(statsFile, "# pipeline jobs %u paint-us %lld cpu-us %.0f ui-wait-us %lld latency-wait-us %lld\n", pipe.pipeAccJobs,
                static_cast<long long>(pipe.pipeAccPaintUs), g_cyclesPerUs > 0 ? pipe.pipeAccPaintCycles / g_cyclesPerUs : -1.0,
                static_cast<long long>(pipe.pipeAccWaitUs), static_cast<long long>(pipe.pipeAccLatencyUs));
            pipe.pipeAccLatencyUs = 0;
            pipe.pipeAccJobs = 0;
            pipe.pipeAccPaintUs = 0;
            pipe.pipeAccPaintCycles = 0;
            pipe.pipeAccWaitUs = 0;
        }
        if (frameNumber % 60 == 0)
        {
            const uint32_t* r = g_reuseReasons;
            fprintf(statsFile, "# reuse-reasons %u %u %u %u %u %u %u %u %u %u %u | cmd: pop %u ink %u clip %u offscreen %u | nopSkipped %u layer %u clip3d %u\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10],
                r[11], r[12], r[13], r[14], r[15], r[16], r[17]);
            std::fill(std::begin(g_reuseReasons), std::end(g_reuseReasons), 0u);
            if (!ReuseByType().empty())
            {
                fprintf(statsFile, "# reuse-by-type (reason:type:count):");
                for (const auto& [k, n] : ReuseByType())
                {
                    fprintf(statsFile, " %u:%u:%u", k >> 16, k & 0xFFFF, n);
                }
                fprintf(statsFile, "\n");
                ReuseByType().clear();
            }
            if (!WalkProfile().empty())
            {
                LARGE_INTEGER freq;
                QueryPerformanceFrequency(&freq);
                fprintf(statsFile, "# walk-profile (type count us) per 60 frames:");
                for (const auto& [t, e] : WalkProfile())
                {
                    fprintf(statsFile, " %u:%u:%.0f", t, e.count, e.ticks * 1e6 / static_cast<double>(freq.QuadPart));
                }
                fprintf(statsFile, "\n");
                WalkProfile().clear();
                fprintf(statsFile, "# walk-phases-border (us per 60 frames):");
                for (uint64_t& p : g_walkPhase)
                {
                    fprintf(statsFile, " %.0f", p * 1e6 / static_cast<double>(freq.QuadPart));
                    p = 0;
                }
                fprintf(statsFile, "\n");
                fprintf(statsFile, "# probe-phases (us per 60 frames):");
                for (int i = 0; i < 5; ++i)
                {
                    fprintf(statsFile, " %.0f", g_probePhase[i] * 1e6 / static_cast<double>(freq.QuadPart));
                }
                fprintf(statsFile, " | hit %llu miss %llu calls %llu", g_probePhase[5], g_probePhase[6], g_probePhase[7]);
                std::fill(std::begin(g_probePhase), std::end(g_probePhase), 0ull);
                fprintf(statsFile, " | draw-phases (top retained rebuild glyph geoclip other flush us; glyphruns):");
                for (int i = 0; i < 7; ++i)
                {
                    fprintf(statsFile, " %.0f", g_drawPhase[i] * 1e6 / static_cast<double>(freq.QuadPart));
                }
                fprintf(statsFile, " %llu", g_drawPhase[7]);
                std::fill(std::begin(g_drawPhase), std::end(g_drawPhase), 0ull);
                if (g_cyclesPerUs > 0)
                {
                    fprintf(statsFile, " | draw-cpu-us total %.0f retained %.0f rebuild %.0f flush %.0f prepassflush %.0f",
                        g_drawPhaseCycles[0] / g_cyclesPerUs, g_drawPhaseCycles[1] / g_cyclesPerUs, g_drawPhaseCycles[2] / g_cyclesPerUs,
                        g_drawPhaseCycles[6] / g_cyclesPerUs, g_drawPhaseCycles[7] / g_cyclesPerUs);
                }
                std::fill(std::begin(g_drawPhaseCycles), std::end(g_drawPhaseCycles), 0ull);
                fprintf(statsFile, " | layer-begin us %.0f allocs %llu end us %.0f", g_layerBeginTicks * 1e6 / static_cast<double>(freq.QuadPart),
                    RenderingBackend::g_layerBitmapAllocs, g_layerEndTicks * 1e6 / static_cast<double>(freq.QuadPart));
                g_layerBeginTicks = 0;
                g_layerEndTicks = 0;
                RenderingBackend::g_layerBitmapAllocs = 0;
                fprintf(statsFile, " | demoted draws %u in %u out %u", state.retained.demotedDraws, state.retained.demotions,
                    state.retained.promotions);
                state.retained.demotedDraws = state.retained.demotions = state.retained.promotions = 0;
                fprintf(statsFile, " | prepass frames %u record us %.0f flush us %.0f", g_prepassFrames,
                    g_prepassRecordTicks * 1e6 / static_cast<double>(freq.QuadPart), g_prepassFlushTicks * 1e6 / static_cast<double>(freq.QuadPart));
                g_prepassFrames = 0;
                g_prepassRecordTicks = g_prepassFlushTicks = 0;
                {
                    uint64_t (&bc)[15] = RenderingBackend::g_batchCounts;
                    fprintf(statsFile, " | batch-calls layers %llu xform %llu redundant %llu clip %llu pushlayer %llu (rounded %llu geometry %llu) dpi %llu target %llu"
                        " | cliperase rounded %llu geometry %llu fallback %llu (xform %llu drawnall %llu overlap %llu)",
                        bc[0], bc[1], bc[2], bc[3], bc[4], bc[7], bc[8], bc[5], bc[6], bc[9], bc[10], bc[11], bc[12], bc[13], bc[14]);
                    std::fill(std::begin(bc), std::end(bc), 0ull);
                    uint64_t (&gc)[21] = RenderingBackend::g_gpuCounts;
                    fprintf(statsFile, " | gpu fill %llu stroke %llu glyph %llu draws %llu d2dflush %llu raster %llu atlasreset %llu fallback shape %llu glyph %llu rclip %llu d2d-in-rclip %llu off-frames %llu (multidamage %llu setup %llu) glyph-why state %llu color %llu xform %llu rclip-nested ok %llu blocked %llu rclip-blocked erase %llu layer %llu state-why [frame %g cached %g persp/overflow %g unknown-clip %g blocked %g damage-layer %g]",
                        gc[0], gc[1], gc[2], gc[3], gc[4], gc[5], gc[6], gc[7], gc[8], gc[9], gc[10], gc[11], gc[12], gc[13], gc[14], gc[15], gc[16], gc[17], gc[18], gc[19], gc[20], RenderingBackend::g_gpuLastGlyphTransform[0], RenderingBackend::g_gpuLastGlyphTransform[1], RenderingBackend::g_gpuLastGlyphTransform[2], RenderingBackend::g_gpuLastGlyphTransform[3], RenderingBackend::g_gpuLastGlyphTransform[4], RenderingBackend::g_gpuLastGlyphTransform[5]);
                    std::fill(std::begin(gc), std::end(gc), 0ull);
                    std::fill(std::begin(RenderingBackend::g_gpuLastGlyphTransform), std::end(RenderingBackend::g_gpuLastGlyphTransform), 0.0f);
                }
                if (IsClipLookaheadEnabled())
                {
                    const uint64_t* cl = g_clipLookahead;
                    fprintf(statsFile, " | cliplook rounded %llu square %llu (blocked fill %llu corner %llu unknown %llu rotated %llu)",
                        cl[0], cl[1], cl[2], cl[3], cl[4], cl[5]);
                    fprintf(statsFile, " types");
                    for (size_t ti = 0; ti < 64; ++ti) { if (g_clipLookBlockType[ti]) { fprintf(statsFile, " %zu%s:%llu", ti & 31, ti >= 32 ? "F" : "", g_clipLookBlockType[ti]); } }
                    fprintf(statsFile, "%s", g_clipLookSample);
                    g_clipLookSample[0] = 0;
                    std::fill(std::begin(g_clipLookBlockType), std::end(g_clipLookBlockType), 0ull);
                    std::fill(std::begin(g_clipLookahead), std::end(g_clipLookahead), 0ull);
                }
                const uint64_t q0 = WalkPhaseTimer::Now();
                for (int i = 0; i < 1000; ++i)
                {
                    (void)WalkPhaseTimer::Now();
                }
                fprintf(statsFile, " | qpc ns %.1f\n", (WalkPhaseTimer::Now() - q0) * 1e6 / static_cast<double>(freq.QuadPart));
            }
        }
        if (state.retained.bails != 0 && frameNumber % 60 == 0)
        {
            const uint32_t* r = state.retained.bailReasons;
            fprintf(statsFile, "# retained-bails %u %u %u %u %u %u %u %u %u %u\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9]);
        }
        if (state.retained.rebuilds != 0 && frameNumber % 60 == 0)
        {
            const uint32_t* r = state.retained.staleReasons;
            fprintf(statsFile, "# retained-stale %u %u %u %u %u %u %u %u %u\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8]);
            if (!state.retained.sample.empty()) { fprintf(statsFile, "%ls", state.retained.sample.c_str()); state.retained.sample.clear(); }
            state.retained.sampledMask = 0;
            std::fill(std::begin(state.retained.staleReasons), std::end(state.retained.staleReasons), 0u);
        }
        std::fill(std::begin(state.retained.bailReasons), std::end(state.retained.bailReasons), 0u);
        state.retained.hits = state.retained.rebuilds = state.retained.bails = state.retained.fallbacks = 0;
        fflush(statsFile);
    }

    if (m_mode == Mode::ImmediateGdiPlus)
    {
        GdiPlus::ResourceChurn churn;
        if (SUCCEEDED(GdiPlus::GetLastFrameResourceChurn(*state.painter, &churn)))
        {
            TraceResourceChurn(m_mode, frameNumber, churn.created, churn.destroyed);
        }
    }

    if (FAILED(hr))
    {
        // ---- coverage ----
        if (statsFile)
        {
            fprintf(statsFile, "# paint-failed frame %u hr 0x%08X\n", frameNumber, static_cast<unsigned int>(hr));
            fflush(statsFile);
        }
        if (IsDeviceLost(hr))
        {
            OnDeviceLost(hr, frameNumber);
            ReleaseResources();
        }
        else
        {
            state.fullDamage = true;
            state.records.clear();
            state.scrollers.clear();
        }
        return hr;
    }

    state.fullDamage = false;
    if (!ownFull)
    {
        CoalesceDamage(ownDamage, c_maxDamageRects);
    }
    state.presentedFull = ownFull;
    state.presentedDamage = ownFull ? std::vector<RectF>() : std::move(ownDamage);
    state.records = list.records;
    SaveScrollers(state, list);
    if (pipelined)
    {
        // The next walk moves reused subtrees out of previousWalk, so the job replays its own copy.
        auto job = std::make_shared<DisplayList>();
        job->commands = list.commands;
        job->strings = list.strings;
        job->glyphRuns = list.glyphRuns;
        job->paths = list.paths;
        job->layers = list.layers;
        job->retained = list.retained;
        job->perspective = list.perspective;
        state.previousWalk = std::move(list);
        OnIslandPresented(state, frameNumber);

        IImmediatePainter* const painter = state.painter.get();
        const HANDLE waitable = state.frameLatencyWaitable.handle;
        RetainedLayerCache* const retainedCache = useRetained ? &state.retained : nullptr;
        auto jobDamage = std::make_shared<std::vector<RectF>>(std::move(damage));
        auto jobClearType = std::make_shared<std::vector<uint8_t>>(std::move(clearTypeRuns));
        {
            std::lock_guard<std::mutex> lock(pipe.pipeMutex);
            pipe.pipeBusy = true;
            pipe.pipeResultPending = true;
            pipe.pipeIsland = &state;
            pipe.pipeFrame = frameNumber;
            pipe.pipeJob = [this, job, jobDamage, jobClearType, painter, waitable, retainedCache, fullDamage, islandClip, scale,
                frameNumber, surfaceId]()
            {
                IndependentState& s = *m_independent;
                const int64_t latencyStart = QpcMicroseconds();
                if (waitable)
                {
                    WaitForSingleObjectEx(waitable, 100, TRUE);
                }
                const int64_t start = QpcMicroseconds();
                s.pipeAccLatencyUs += start - latencyStart;
                const uint64_t startCycles = ThreadCycles();
                RetainedContext ctx{ retainedCache, scale };
                uint32_t rendered = 0;
                auto replay = [&](IImmediatePainter& p)
                {
                    ReplayCommands(p, job->commands, *job, islandClip, fullDamage, *jobDamage, true, rendered, jobClearType.get(),
                        retainedCache ? &ctx : nullptr);
                };
                FrameStats stats{};
                const HRESULT jobHr = PaintTracedFrame(*painter, frameNumber, surfaceId, fullDamage ? nullptr : jobDamage->data(),
                    fullDamage ? 0 : static_cast<uint32_t>(jobDamage->size()), replay, &stats);
                const int64_t end = QpcMicroseconds();
                const uint64_t endCycles = ThreadCycles();
                s.pipeHr = jobHr;
                s.pipeStats = stats;
                s.pipeRendered = rendered;
                s.pipePaintUs = end - start;
                s.pipeLatencyUs = start - latencyStart;
                s.pipePaintCycles = endCycles - startCycles;
                s.pipeAccPaintUs += end - start;
                s.pipeAccPaintCycles += endCycles - startCycles;
                ++s.pipeAccJobs;
                if (FAILED(jobHr))
                {
                    s.pipelineFailed = true;
                }
            };
        }
        if (pipe.pipeThread == nullptr)
        {
            pipe.pipeThread = CreateThread(nullptr, 0, [](void* self) -> DWORD
            {
                static_cast<ImmediateRenderer*>(self)->PipelineThreadMain();
                return 0;
            }, this, 0, nullptr);
            if (pipe.pipeThread == nullptr)
            {
                // No worker: run the job inline.
                std::function<void()> inlineJob;
                {
                    std::lock_guard<std::mutex> lock(pipe.pipeMutex);
                    inlineJob = std::move(pipe.pipeJob);
                    pipe.pipeJob = nullptr;
                }
                inlineJob();
                pipe.pipeBusy = false;
                CompletePipelineFrame(frameNumber);
                return S_OK;
            }
        }
        pipe.pipeCv.notify_one();
        return S_OK;
    }
    state.previousWalk = std::move(list);
    OnIslandPresented(state, frameNumber);

    if (!GetCapturePath().empty() && state.swapChain)
    {
        const std::wstring capturePath = state.windowedPopup ? GetCapturePath() + L".popup.bmp" : GetCapturePath();
        LOG_IF_FAILED(CapturePresentedBuffer(state.swapChain.Get(), capturePath.c_str()));
    }
    return S_OK;
}

_Check_return_ HRESULT ImmediateRenderer::RenderWindowedPopups(
    _In_ DCompTreeHost* dcompTreeHost,
    _Inout_ IslandState& islandState,
    _Inout_ DisplayList& islandList,
    uint32_t frameNumber,
    _Out_ bool* fellBack)
{
    *fellBack = false;
    const auto& open = islandList.windowedPopups;
    auto& popups = islandState.popups;
    auto isOpen = [&](const CPopup* popup)
    {
        return std::any_of(open.begin(), open.end(), [&](const auto& entry) { return entry.first == popup; });
    };
    for (auto it = popups.begin(); it != popups.end();)
    {
        if (!isOpen(it->popup.get()))
        {
            if (it->surface->sprite)
            {
                DetachWindowedPopupVisual(it->popup.get(), it->surface->sprite.Get());
            }
            it = popups.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (const auto& entry : open)
    {
        CPopup* const popup = entry.first;
        auto found = std::find_if(popups.begin(), popups.end(), [&](const auto& p) { return p.popup.get() == popup; });
        if (found == popups.end())
        {
            IslandState::WindowedPopup created;
            created.popup = xref_ptr<CPopup>(popup);
            created.surface = std::make_unique<IslandState>();
            created.surface->windowedPopup = true;
            created.openedUs = QpcMicroseconds();
            popups.push_back(std::move(created));
            found = popups.end() - 1;
        }
        IslandState::WindowedPopup& windowed = *found;
        IslandState& surface = *windowed.surface;

        float scale = RootScale::GetRasterizationScaleForElement(popup);
        if (!(scale > 0))
        {
            scale = 1.0f;
        }
        WindowedPopupGeometry geometry;
        IFC_RETURN(GetWindowedPopupGeometry(popup, scale, &geometry));
        if (geometry.width == 0 || geometry.height == 0)
        {
            continue;
        }
        HRESULT hr = EnsureIslandResources(dcompTreeHost, nullptr, surface, geometry.width, geometry.height, scale);
        if (FAILED(hr))
        {
            if (IsDeviceLost(hr))
            {
                ReleaseResources();
            }
            return hr;
        }
        bool flipped = false;
        IFC_RETURN(AttachWindowedPopupVisual(popup, surface.sprite.Get(), geometry.width, geometry.height, &flipped));
        if (flipped)
        {
            ReportUnsupported(popup, L"Windowed popup RTL flip:approximated");
        }

        // The popup's content in island DIPs, translated so the window's top-left is the surface origin.
        WalkContext root;
        root.clip = { 0, 0, geometry.width / scale, geometry.height / scale };
        root.contentClip = root.clip;
    root.surface = root.clip;
        root.scale = scale;
        CMILMatrix toWindow(true);
        toWindow.SetDx(-geometry.originX);
        toWindow.SetDy(-geometry.originY);
        root.world = entry.second;
        root.world.Append(toWindow);

        bool popupFellBack = false;
        hr = RenderSurface(surface, frameNumber, reinterpret_cast<uint64_t>(popup), root,
            [](ImmediateRenderer* self, void* context, const WalkContext& rootContext, DisplayList& list)
            {
                auto walkPopup = static_cast<CPopup*>(context);
                if (walkPopup->m_unloadingChild)
                {
                    self->Walk(walkPopup->m_unloadingChild.get(), rootContext, list);
                }
                if (walkPopup->m_pChild != nullptr)
                {
                    self->Walk(walkPopup->m_pChild, rootContext, list);
                }
            }, popup, &popupFellBack);
        if (popupFellBack)
        {
            *fellBack = true;
            return S_OK;
        }
        IFC_RETURN(hr); // device lost: ReleaseResources already dropped islandState
        // ---- scrollgaps ---- ScrollPresenters inside the popup hit-test through the popup window's own sprite.
        SyncHitProxies(dcompTreeHost, surface);
        if (!windowed.presented)
        {
            windowed.presented = true;
            if (FILE* statsFile = GetStatsFile())
            {
                fprintf(statsFile, "# popup-first-frame %p %ux%u %lld us\n", static_cast<void*>(popup), geometry.width,
                    geometry.height, static_cast<long long>(QpcMicroseconds() - windowed.openedUs));
                fflush(statsFile);
            }
        }
    }
    return S_OK;
}

HRESULT ImmediateRenderer::CaptureElementCallback(
    _In_ void* element,
    _In_reads_(6) const float* transform,
    uint32_t width,
    uint32_t height,
    _Out_writes_bytes_(stride * height) uint8_t* pixels,
    uint32_t stride,
    _Out_ bool* handled)
{
    *handled = false;
    auto uiElement = static_cast<CUIElement*>(element);
    ImmediateRenderer* self = uiElement->GetContext()->m_immediateRenderer;
    return self != nullptr ? self->CaptureElement(uiElement, transform, width, height, pixels, stride, handled) : S_OK;
}

_Check_return_ HRESULT ImmediateRenderer::CaptureElement(
    _In_ CUIElement* element,
    _In_reads_(6) const float* transform,
    uint32_t width,
    uint32_t height,
    _Out_writes_bytes_(stride * height) uint8_t* pixels,
    uint32_t stride,
    _Out_ bool* handled)
{
    *handled = false;
    if (width == 0 || height == 0 || stride < width * 4)
    {
        return S_OK;
    }
    CXamlIslandRoot* island = VisualTree::GetXamlIslandRootForElement(element);
    if (island == nullptr || IsFallenBack(island))
    {
        // Composition renders this window (its comp nodes exist); let RenderTargetBitmap capture its visual.
        return S_OK;
    }

    WaitForPipelineIdle();
    IFC_RETURN(EnsureDevice());
    IslandState state;
    PainterOptions options;
    options.width = width;
    options.height = height;
    options.dpiScale = 1.0f;
    if (m_mode == Mode::ImmediateGdiPlus)
    {
        IFC_RETURN(CreateGdiPlusPainter(options, state.painter));
    }
    else
    {
        IFC_RETURN(CreateD2DPainter(m_mode, m_device.Get(), options, state.painter));
    }
    state.width = width;
    state.height = height;
    state.scale = 1.0f;
    state.fullDamage = true;

    // The transform maps to RTB pixels (zoom included), so the walk runs at scale 1 with a pixel-sized clip.
    const RectF bounds{ 0, 0, static_cast<float>(width), static_cast<float>(height) };
    WalkContext root;
    root.clip = bounds;
    root.contentClip = bounds;
    root.surface = bounds;
    root.scale = 1.0f;
    root.world.SetM11(transform[0]);
    root.world.SetM12(transform[1]);
    root.world.SetM21(transform[2]);
    root.world.SetM22(transform[3]);
    root.world.SetDx(transform[4]);
    root.world.SetDy(transform[5]);

    // Walk stats belong to the island frames; keep them out of this capture.
    const uint32_t visited = m_elementsVisited;
    const uint32_t rendered = m_elementsRendered;
    const uint32_t culled = m_elementsCulled;
    bool fellBack = false;
    const HRESULT hr = RenderSurface(state, 0, reinterpret_cast<uint64_t>(element), root,
        [](ImmediateRenderer* self, void* context, const WalkContext& rootContext, DisplayList& list)
        {
            self->Walk(static_cast<CUIElement*>(context), rootContext, list);
        }, element, &fellBack);
    m_elementsVisited = visited;
    m_elementsRendered = rendered;
    m_elementsCulled = culled;
    IFC_RETURN(hr);
    if (fellBack)
    {
        // Composition-only content: the island falls back on its next frame; until then the capture fails like
        // Composition's would for an element without a visual (the app may retry).
        m_pendingFallback = nullptr;
        return S_OK;
    }

    IFC_RETURN(state.painter->ReadPixels(pixels, stride, stride * height));
    *handled = true;
    return S_OK;
}

void ImmediateRenderer::SaveScrollers(_Inout_ IslandState& state, const DisplayList& list)
{
    state.scrollers.clear();
    for (const ScrollerInfo& s : list.scrollers)
    {
        state.scrollers[s.presenter] = s;
    }
}

#include "ImmediateRenderer.Independent.inl"
#include "ImmediateRenderer.Connected.inl" // ---- transitions
