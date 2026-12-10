// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include <ImmediatePainter.h>
#include <D2DPainter.h>
#include <D2DDeviceFactory.h>
#include <GpuTimestampProfiler.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d2d1_3.h>
#include <d2d1effects.h>
#include <dwrite.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <new>
#include <unordered_map>

// Direct2D immediate painter shared by D2D-HW and D2D-SW; the device decides hardware versus WARP.
// Owned by the immediate-rendering-d2d-sw branch.
//
// Device ownership
//   The painter draws with the ID3D11Device it is given (CreateD3DDeviceForMode picks WARP or a hardware adapter) and
//   never creates its own. GetDeviceIdentity reports that device's adapter LUID, WARP flag, and feature level. Drawing
//   goes through ID2D1Factory1 -> ID2D1Device (from the device's IDXGIDevice) -> ID2D1DeviceContext, targeting an
//   ID2D1Bitmap1 over a B8G8R8A8 premultiplied D3D11 texture at physical size; DIPs map to pixels with SetDpi.
//
// Damage
//   BeginFrame clips everything to the damage: one rect is an aliased axis-aligned clip, several rects are a layerless
//   PushLayer whose geometric mask is a (cached) geometry group of the rects. Clear replaces pixels: under the
//   single-rect clip directly, and for several rects by temporarily popping the mask and clearing each rect under its
//   own axis-aligned clip. (Clear issued inside user clips or layers on a multi-rect frame falls back to a COPY-blend
//   fill of the damage, which still composites through the mask, so translucent clear colors blend there.) More than
//   MaxDamageRects rects are merged into their bounding box; that box is repainted from the retained scene.
//
// Copy accounting: ResourceInventory::uploadBytesThisFrame (test plan metric W5)
//   Reset at BeginFrame; describes the frame completed by the last EndFrame.
//   D2D-SW: WARP rasterizes on the CPU straight into the target bitmap, which lives in system memory, so drawing
//     itself uploads nothing. With a swap chain attached the target bitmap wraps the swap chain's back buffer
//     (GetBuffer(0), which flip-sequential keeps pointing at the current back buffer), so there is no painter-owned
//     full-size target and no target-to-back-buffer copy. Present1 hands the damage to DWM as dirty rects. Flip model
//     only fills the new back buffer from the front buffer at the next Present, so before the back buffer is drawn,
//     scrolled, or read the painter copies the previous frame's dirty rects forward from the front buffer (a memcpy
//     inside WARP, the same size as the presented damage). The painter counts the presented pixels DWM
//     consumes from system memory: for a presented frame, uploadBytesThisFrame == sum over damage rects (clipped to
//     the target) of width * height * 4 == FrameStats::damagedPixels * 4 for non-overlapping damage. A frame painted
//     with no swap chain attached (offscreen-only: tests, fidelity capture) draws into a painter-owned texture and
//     reports 0. ReadPixels is a diagnostic readback and is never counted. Copies DWM makes on its own side are
//     outside the process and are measured with the WPR Gpu profile instead.
//   D2D-HW: uploadBytesThisFrame counts CPU-to-GPU uploads the painter issues itself: EnsureBitmap pixel copies
//     (width * height * 4 per creation or refresh). Other primitives (fills, rounded rects, strokes, paths, text,
//     glyph runs) issue none the painter can see: geometry is tessellated into D2D's internal vertex buffers and glyphs
//     into D2D's glyph atlas, neither of which is attributable from outside D2D; use the WPR Gpu profile (DMA packets)
//     for those. Presenting needs no target copy (the back buffer is the target); the presented dirty-rect bytes are
//     exposed separately as ID2DImmediatePainter::GetPresentCopyBytesThisFrame (which on WARP is included in
//     uploadBytesThisFrame).
//   Both: EnsureBitmap copies count in the frame they happen in, or the next frame when made between frames (on WARP the
//     copy is CPU to system memory, on hardware CPU to GPU). ScrollPixels moves pixels inside the target with two
//     device copies through a scratch texture (GPU-local on hardware, a memcpy inside WARP; neither is counted as an
//     upload itself); the moved destination rect is then added to Present1's dirty rects
//     on the next presented frame, so it counts in GetPresentCopyBytesThisFrame (and on WARP in uploadBytesThisFrame)
//     although FrameStats::damagedPixels does not include it.
//
// GPU time (test plan W3)
//   On a hardware device (identity.isWarp == false) every frame, including the back-buffer copy and Present, is
//   bracketed with GpuTimestampProfiler, which emits GpuPaintTime when the result is read back at a later BeginFrame.
//   On WARP the "GPU" is CPU rasterization on WARP's own threads, already covered by CPU sampling, so it is skipped.
//
// Device removal
//   When the device is removed or reset, BeginFrame, EndFrame, Resize, and ReadPixels return the failure
//   (DXGI_ERROR_DEVICE_REMOVED or the device's removed reason) instead of crashing, and the painter emits DeviceLost
//   once. Drawing calls between a failed BeginFrame and EndFrame are no-ops. Recovery (new device, recreate resources)
//   is the caller's decision; the painter stays failed.
//
// Resources (W6)
//   One solid-color brush (SetColor per primitive); text formats cached by family/size/weight; rounded rects drawn with
//   direct calls (no geometry objects); opacity layers and rounded clips are layerless (D2D owns and pools the layer
//   surfaces, so layersCreated stays 0). Rounded clips use an ID2D1RoundedRectangleGeometry mask cached by rect and
//   radii (LRU, MaxClipGeometries); paths are ID2D1PathGeometry objects cached by PathData::cacheKey (LRU,
//   MaxPathGeometries; cacheKey 0 builds one per call); strokes use D2D's default stroke style (flat caps, miter joins).
//   Glyph runs create nothing. Images are ID2D1Bitmap1 objects (96 DPI, premultiplied BGRA) keyed by BitmapSource::key,
//   refreshed in place with CopyFromMemory when only the generation changes; their bytes count in cacheBytes.
//   Creations and destructions are emitted per frame as ResourceChurn; a steady-state frame creates nothing.
//
// S11-S23 primitives
//   Gradients: ID2D1LinearGradientBrush (clamp, gamma 2.2 = sRGB interpolation). Stop collections and their brush are
//     cached by stop content (LRU, MaxGradients entries of at most MaxCachedGradientStops stops; longer stop lists are
//     built per call); start/end/opacity are set per call.
//   Shadows: the knocked-out shadow of a rounded rect is rendered once into an intermediate bitmap by a second
//     (auxiliary) device context: Shadow effect (standard deviation blurRadius/2 DIPs) of a command list holding the
//     shape, then the shape at the caster position erased with DESTINATION_OUT. Bitmaps are cached by shape size, radii,
//     blur, offset, color, device scale, and subpixel phase (position independent; LRU, MaxShadows entries and
//     MaxShadowCacheBytes total); a bitmap larger than MaxShadowEntryBytes is built per call and released. Under
//     axis-aligned positive-scale transforms the bitmap is rasterized at device scale and drawn 1:1 at an integer pixel
//     (exact); other transforms draw it resampled. The bytes count in cacheBytes.
//   Backdrop blur: Flush, copy the blurred area (rect inflated by 3 sigma, device space, clipped to the target) from
//     the target texture into a scratch texture (grow-only, at most the target size; counted in surfaceBytes), then
//     draw back crop -> GaussianBlur (HARD border) blended by an antialiased mask of the rounded rect:
//     original * (1 - mask) + blurred * mask, with SOURCE_COPY under the current clips (and damage clip). Mask command
//     lists are cached (MaxBackdropMasks). Inside an opacity or rounded-clip layer the copy reads the target under
//     the layer, not the layer's own content (known gap).
//   Glyph runs: color fonts go through IDWriteFactory4::TranslateColorGlyphRun (COLR layers with palette index 0xFFFF
//     drawn in the run color, SVG and bitmap glyphs through ID2D1DeviceContext4). ClearType is used only when the run's
//     device bounds lie inside an area the painter filled opaque earlier in this frame, outside any layer; otherwise
//     grayscale.
namespace RenderingBackend
{
    // Retained-layer GPU bitmaps created (per-layer bitmaps and atlas pages); read and reset by the stats writer.
    uint64_t g_layerBitmapAllocs = 0;
    // D2D calls issued inside the prepass layer batch (diagnostics): layers, SetTransform, redundant SetTransform,
    // axis-aligned clips, PushLayer, SetDpi, SetTarget. Read and reset by the stats writer.
    uint64_t g_batchCounts[9] = {}; // [7] rounded-clip layers, [8] geometry-clip layers

    namespace
    {
        using Microsoft::WRL::ComPtr;

        constexpr uint32_t MaxStackDepth = 64;
        constexpr uint32_t MaxDamageRects = 32;
        constexpr uint32_t MaxScrollRects = 8;
        constexpr uint32_t MaxTextFormats = 32;
        constexpr uint32_t MaxClipGeometries = 32;
        constexpr uint32_t MaxPathGeometries = 128;
        constexpr size_t MaxFamilyLength = 64;
        constexpr uint32_t MaxGradients = 32;
        constexpr uint32_t MaxCachedGradientStops = 16;
        constexpr uint32_t MaxShadows = 32;
        constexpr uint64_t MaxShadowCacheBytes = 16 * 1024 * 1024;
        constexpr uint64_t MaxShadowEntryBytes = MaxShadowCacheBytes / 2;
        constexpr uint32_t MaxBackdropMasks = 8;
        constexpr uint32_t MaxOpaqueRects = 16;
        constexpr float MaxEffectStandardDeviation = 250.0f; // D2D's limit for Shadow and GaussianBlur
        constexpr float ShadowPhaseSteps = 8.0f;            // subpixel positions per pixel for cached shadow bitmaps

        // Best-effort sizes for objects whose memory D2D/DWrite do not report.
        constexpr uint64_t BrushBytesEstimate = 64;
        constexpr uint64_t TextFormatBytesEstimate = 4096;
        constexpr uint64_t GeometryBytesEstimate = 256;
        constexpr uint64_t GradientBytesEstimate = 1024 + BrushBytesEstimate; // stop collection (with its ramp) + brush
        constexpr uint64_t EffectBytesEstimate = 2048;
        constexpr uint64_t CommandListBytesEstimate = 512;

        // Local copies of the effect CLSIDs (d2d1effects.h declares them for dxguid.lib, which is not linked).
        constexpr GUID ShadowEffectId = { 0xC67EA361, 0x1863, 0x4e69, { 0x89, 0xDB, 0x69, 0x5D, 0x3E, 0x9A, 0x5B, 0x6B } };
        constexpr GUID GaussianBlurEffectId = { 0x1feb6d69, 0x2fe6, 0x4ac9, { 0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5 } };
        constexpr GUID CropEffectId = { 0xE23F7110, 0x0E9A, 0x4324, { 0xAF, 0x47, 0x6A, 0x2C, 0x0C, 0x46, 0xF3, 0x5B } };
        constexpr GUID CompositeEffectId = { 0x48fc9f51, 0xf6ac, 0x48f1, { 0x8b, 0x58, 0x3b, 0x28, 0xac, 0x46, 0xf7, 0x6d } };
        constexpr GUID AlphaMaskEffectId = { 0xc80ecff0, 0x3fd5, 0x4f05, { 0x83, 0x28, 0xc5, 0xd1, 0x72, 0x4b, 0x4f, 0x0a } };

        struct PixelRect
        {
            uint32_t left = 0, top = 0, right = 0, bottom = 0;

            bool IsEmpty() const noexcept { return right <= left || bottom <= top; }
            uint64_t Area() const noexcept
            {
                return IsEmpty() ? 0 : static_cast<uint64_t>(right - left) * (bottom - top);
            }
            bool operator==(const PixelRect& other) const noexcept
            {
                return left == other.left && top == other.top && right == other.right && bottom == other.bottom;
            }
        };

        uint32_t ClampToExtent(float value, uint32_t extent) noexcept
        {
            if (!(value > 0))
            {
                return 0; // also NaN
            }
            if (value >= static_cast<float>(extent))
            {
                return extent;
            }
            return static_cast<uint32_t>(value);
        }

        PixelRect ToPixelRect(const RectF& rect, uint32_t width, uint32_t height) noexcept
        {
            PixelRect result;
            result.left = ClampToExtent(std::floor(rect.left), width);
            result.top = ClampToExtent(std::floor(rect.top), height);
            result.right = ClampToExtent(std::ceil(rect.right), width);
            result.bottom = ClampToExtent(std::ceil(rect.bottom), height);
            return result;
        }

        D2D1_RECT_F ToD2D(const RectF& rect) noexcept
        {
            return D2D1::RectF(rect.left, rect.top, rect.right, rect.bottom);
        }

        D2D1_COLOR_F ToD2D(const ColorF& color) noexcept
        {
            return D2D1::ColorF(color.r, color.g, color.b, color.a);
        }

        D2D1_MATRIX_3X2_F ToD2D(const Matrix3x2F& m) noexcept
        {
            return D2D1::Matrix3x2F(m.m11, m.m12, m.m21, m.m22, m.dx, m.dy);
        }

        bool IsDeviceLoss(HRESULT hr) noexcept
        {
            return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG ||
                hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR || hr == D2DERR_RECREATE_TARGET;
        }

        enum class StackEntry : uint8_t
        {
            Clip,
            Layer,
            RoundedClip, // a layer with a geometric mask
            // ---- clips3d ----
            GeometryClip,      // a layer with a path mask
            Perspective,       // drawing moved to a pooled offscreen context
            PerspectiveFailed, // an empty axis-aligned clip
        };

        // ---- clips3d ----
        constexpr uint32_t MaxPerspectiveDepth = 4;

        struct ClipGeometryEntry
        {
            RectF rect;
            float radiusX = 0, radiusY = 0;
            uint64_t lastUse = 0;
            ComPtr<ID2D1RoundedRectangleGeometry> geometry;
        };

        struct PathGeometryEntry
        {
            uint64_t key = 0;
            bool nonZeroFill = false;
            uint64_t lastUse = 0;
            RectF bounds;
            ComPtr<ID2D1PathGeometry> geometry;
        };

        struct BitmapEntry
        {
            uint64_t generation = 0;
            uint32_t width = 0, height = 0;
            ComPtr<ID2D1Bitmap1> bitmap;
        };

        struct TextFormatEntry
        {
            wchar_t family[MaxFamilyLength]{};
            float size = 0;
            uint32_t weight = 0;
            ComPtr<IDWriteTextFormat> format;
        };

        struct GradientEntry
        {
            uint64_t hash = 0;
            uint32_t stopCount = 0;
            GradientStop stops[MaxCachedGradientStops]{};
            uint64_t lastUse = 0;
            ComPtr<ID2D1LinearGradientBrush> brush;
        };

        // ---- shapes ----
        constexpr uint32_t MaxShapeGradients = 16;
        constexpr uint32_t MaxStrokeStyles = 16;
        constexpr uint32_t MaxCachedDashes = 16;

        // Stop collection (with its gamma and extend mode) and the brushes over it, created on first use.
        struct ShapeGradientEntry
        {
            uint64_t hash = 0;
            uint32_t stopCount = 0;
            GradientStop stops[MaxCachedGradientStops]{};
            D2D1_GAMMA gamma = D2D1_GAMMA_2_2;
            D2D1_EXTEND_MODE extend = D2D1_EXTEND_MODE_CLAMP;
            uint64_t lastUse = 0;
            ComPtr<ID2D1GradientStopCollection> collection;
            ComPtr<ID2D1LinearGradientBrush> linear;
            ComPtr<ID2D1RadialGradientBrush> radial;
        };

        struct StrokeStyleEntry
        {
            D2D1_STROKE_STYLE_PROPERTIES properties{};
            uint32_t dashCount = 0;
            float dashes[MaxCachedDashes]{};
            uint64_t lastUse = 0;
            ComPtr<ID2D1StrokeStyle> style;
        };

        struct ShadowKey
        {
            float width = 0, height = 0, radiusX = 0, radiusY = 0, blurRadius = 0, offsetX = 0, offsetY = 0;
            ColorF color;
            float scaleX = 0, scaleY = 0;
            int32_t phaseX = 0, phaseY = 0;

            bool operator==(const ShadowKey& o) const noexcept
            {
                return width == o.width && height == o.height && radiusX == o.radiusX && radiusY == o.radiusY &&
                    blurRadius == o.blurRadius && offsetX == o.offsetX && offsetY == o.offsetY && color.r == o.color.r &&
                    color.g == o.color.g && color.b == o.color.b && color.a == o.color.a && scaleX == o.scaleX &&
                    scaleY == o.scaleY && phaseX == o.phaseX && phaseY == o.phaseY;
            }
        };

        struct ShadowEntry
        {
            ShadowKey key;
            uint32_t pixelWidth = 0, pixelHeight = 0;
            uint64_t lastUse = 0;
            ComPtr<ID2D1Bitmap1> bitmap;
        };

        struct BackdropMaskEntry
        {
            RectF rect;
            float radiusX = 0, radiusY = 0;
            Matrix3x2F transform;
            uint32_t originX = 0, originY = 0;
            uint64_t lastUse = 0;
            ComPtr<ID2D1CommandList> commandList;
        };

        struct DeviceRect
        {
            float left = 0, top = 0, right = 0, bottom = 0;

            bool IsEmpty() const noexcept { return !(right > left && bottom > top); }
            bool Contains(const DeviceRect& o) const noexcept
            {
                return o.left >= left && o.top >= top && o.right <= right && o.bottom <= bottom;
            }
            bool Intersects(const DeviceRect& o) const noexcept
            {
                return o.left < right && left < o.right && o.top < bottom && top < o.bottom;
            }
            DeviceRect Intersect(const DeviceRect& o) const noexcept
            {
                return DeviceRect{ (std::max)(left, o.left), (std::max)(top, o.top), (std::min)(right, o.right), (std::min)(bottom, o.bottom) };
            }
        };

        // Device-space clip state for the opaque-fill tracking that gates ClearType.
        struct ClipState
        {
            DeviceRect clip;
            bool known = true;  // false under a clip pushed with a rotating transform
            uint32_t layers = 0; // opacity and rounded-clip layers
        };

        uint64_t HashStops(const GradientStop* stops, uint32_t count) noexcept
        {
            uint64_t hash = 14695981039346656037ull;
            const auto* bytes = reinterpret_cast<const uint8_t*>(stops);
            for (size_t i = 0; i < sizeof(GradientStop) * count; ++i)
            {
                hash = (hash ^ bytes[i]) * 1099511628211ull;
            }
            return hash ^ count;
        }

        class D2DPainter final : public ID2DImmediatePainter
        {
        public:
            ~D2DPainter() override
            {
                if (m_frameActive)
                {
                    UnwindStack();
                    PopDamageClip();
                    m_frameActive = false;
                    m_context->EndDraw();
                    if (m_profileGpu)
                    {
                        m_profiler.EndPaint(m_d3dContext.Get());
                    }
                }
            }

            HRESULT Initialize(Mode mode, ID3D11Device* device, const PainterOptions& options) noexcept
            {
                m_device = device;
                m_device->GetImmediateContext(&m_d3dContext);

                ComPtr<IDXGIDevice> dxgiDevice;
                ComPtr<IDXGIAdapter> adapter;
                ComPtr<IDXGIAdapter1> adapter1;
                DXGI_ADAPTER_DESC1 desc{};
                IFC_RETURN(m_device.As(&dxgiDevice));
                IFC_RETURN(dxgiDevice->GetAdapter(&adapter));
                IFC_RETURN(adapter.As(&adapter1));
                IFC_RETURN(adapter1->GetDesc1(&desc));
                m_identity.mode = mode;
                m_identity.adapterLuid = HardwareAdapter::PackLuid(desc.AdapterLuid);
                // WARP, and the WARP-backed Basic Render Driver, regardless of which mode the caller asked for.
                m_identity.isWarp = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0 ||
                    (desc.VendorId == HardwareAdapter::MicrosoftVendorId && desc.DeviceId == HardwareAdapter::BasicRenderDriverDeviceId);
                m_identity.featureLevel = static_cast<uint32_t>(m_device->GetFeatureLevel());

                D2D1_FACTORY_OPTIONS factoryOptions{};
                IFC_RETURN(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &factoryOptions,
                    reinterpret_cast<void**>(m_factory.ReleaseAndGetAddressOf())));
                IFC_RETURN(m_factory->CreateDevice(dxgiDevice.Get(), &m_d2dDevice));
                {
                    // Opt-in cap on D2D's internal texture cache (gradients, glyph atlases, effect intermediates).
                    wchar_t capMb[16]{};
                    if (GetEnvironmentVariableW(L"WINUI_IMMEDIATE_D2D_TEXTURE_MB", capMb, ARRAYSIZE(capMb)) - 1u < ARRAYSIZE(capMb) - 1u)
                    {
                        const unsigned long mb = wcstoul(capMb, nullptr, 10);
                        if (mb != 0)
                        {
                            m_d2dDevice->SetMaximumTextureMemory(static_cast<UINT64>(mb) * 1024 * 1024);
                        }
                    }
                }
                IFC_RETURN(m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_context));
                IFC_RETURN(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                    reinterpret_cast<IUnknown**>(m_dwriteFactory.ReleaseAndGetAddressOf())));

                IFC_RETURN(m_context->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &m_brush));
                ++m_counters.solidBrushesCreated;
                ++m_churnCreated;

                m_width = options.width;
                m_height = options.height;
                m_dpiScale = options.dpiScale;
                m_context->SetDpi(96.0f * m_dpiScale, 96.0f * m_dpiScale);
                IFC_RETURN(CreateTarget());

                m_profileGpu = !m_identity.isWarp && SUCCEEDED(m_profiler.Initialize(m_device.Get()));
                m_forceFullDamage = true;
                return S_OK;
            }

            DeviceIdentity GetDeviceIdentity() const noexcept override
            {
                return m_identity;
            }

            HRESULT GetD3DDevice(_Outptr_ ID3D11Device** device) const noexcept override
            {
                if (device == nullptr)
                {
                    return E_POINTER;
                }
                *device = m_device.Get();
                (*device)->AddRef();
                return S_OK;
            }

            D2DResourceCounters GetResourceCounters() const noexcept override
            {
                return m_counters;
            }

            uint64_t GetPresentCopyBytesThisFrame() const noexcept override
            {
                return m_presentCopyBytes;
            }

            HRESULT Resize(uint32_t width, uint32_t height, float dpiScale) noexcept override
            {
                if (width == 0 || height == 0 || !(dpiScale > 0))
                {
                    return E_INVALIDARG;
                }
                if (m_frameActive)
                {
                    return E_ILLEGAL_METHOD_CALL;
                }
                IFC_RETURN(CheckDevice());

                ReleaseTarget();
                ResetDamageGeometry(); // in DIPs, so it depends on the DPI
                if (dpiScale != m_dpiScale)
                {
                    ReleaseShadows(); // rasterized at the old scale
                }
                m_pendingScrollCount = 0; // the next frame is fully damaged
                m_width = width;
                m_height = height;
                m_dpiScale = dpiScale;
                m_context->SetDpi(96.0f * m_dpiScale, 96.0f * m_dpiScale);
                m_forceFullDamage = true;

                if (m_swapChain)
                {
                    HRESULT hr = ResizeSwapChain();
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                }
                const HRESULT hr = CreateTarget();
                if (FAILED(hr))
                {
                    IFC_RETURN(HandleFailure(hr));
                }
                return S_OK;
            }

            HRESULT BeginFrame(_In_reads_opt_(damageRectCount) const RectF* damageRects, uint32_t damageRectCount) noexcept override
            {
                if (m_frameActive)
                {
                    return E_ILLEGAL_METHOD_CALL;
                }
                ++m_frameNumber;
                m_stats = {};
                m_uploadBytes = 0;
                m_presentCopyBytes = 0;
                IFC_RETURN(CheckDevice());
                if (!m_targetBitmap)
                {
                    return E_UNEXPECTED;
                }
                {
                    const HRESULT hr = CarryForwardBackBuffer();
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                }

                ComputeDamage(damageRects, damageRectCount);
                if (m_damageCount > 1)
                {
                    const HRESULT hr = EnsureDamageGeometry();
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                }

                if (m_profileGpu)
                {
                    m_profiler.Collect(m_d3dContext.Get(), nullptr, 0);
                    m_profiler.BeginPaint(m_d3dContext.Get(), m_frameNumber);
                }
                m_context->BeginDraw();
                m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                m_transform = {};
                m_context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                m_context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                m_context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
                PushDamageClip();
                m_depth = 0;
                m_overflowDepth = 0;
                m_clipState = ClipState{ DeviceRect{ 0, 0, static_cast<float>(m_width), static_cast<float>(m_height) }, true, 0 };
                m_opaqueCount = 0;
                m_perspectiveHr = S_OK;
                m_perspectiveUsed = 0;
                // Bitmap copies made between frames, and areas moved by ScrollPixels, belong to this frame.
                m_uploadBytes = m_pendingUploadBytes;
                m_pendingUploadBytes = 0;
                m_frameScrollCount = m_pendingScrollCount;
                for (uint32_t i = 0; i < m_frameScrollCount; ++i)
                {
                    m_frameScrollRects[i] = m_pendingScrollRects[i];
                }
                m_pendingScrollCount = 0;
                m_frameActive = true;
                return S_OK;
            }

            void Clear(const ColorF& color) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                m_stats.paintedPixels += m_stats.damagedPixels;
                const D2D1_COLOR_F clearColor = ToD2D(color);
                // Clear replaces pixels: only an opaque clear outside layers and clips leaves known-opaque pixels.
                m_opaqueCount = 0;
                if (color.a >= 1 && m_clipState.layers == 0 && m_clipState.known)
                {
                    AddOpaqueRect(m_clipState.clip.Intersect({ static_cast<float>(m_damageBounds.left), static_cast<float>(m_damageBounds.top),
                        static_cast<float>(m_damageBounds.right), static_cast<float>(m_damageBounds.bottom) }));
                }
                if (!m_damageUsesLayer)
                {
                    m_context->Clear(clearColor);
                    return;
                }

                D2D1_MATRIX_3X2_F saved;
                m_context->GetTransform(&saved);
                m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                if (m_depth == 0 && m_overflowDepth == 0)
                {
                    // Clear blends through a layer's mask, so leave the mask and clear each rect under its own clip.
                    m_context->PopLayer();
                    for (uint32_t i = 0; i < m_damageCount; ++i)
                    {
                        m_context->PushAxisAlignedClip(ToDips(m_damage[i]), D2D1_ANTIALIAS_MODE_ALIASED);
                        m_context->Clear(clearColor);
                        m_context->PopAxisAlignedClip();
                    }
                    PushDamageClip();
                }
                else
                {
                    m_brush->SetColor(clearColor);
                    m_context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
                    m_context->FillRectangle(ToDips(m_damageBounds), m_brush.Get());
                    m_context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
                }
                m_context->SetTransform(saved);
            }

            void FillRectangle(const RectF& rect, const ColorF& color) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                m_brush->SetColor(ToD2D(color));
                m_context->FillRectangle(ToD2D(rect), m_brush.Get());
                if (color.a >= 1)
                {
                    RecordOpaqueFill(rect, 0, 0);
                }
                CountPrimitive(rect);
            }

            void FillRoundedRectangle(const RectF& rect, float radiusX, float radiusY, const ColorF& color) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                m_brush->SetColor(ToD2D(color));
                if (radiusX > 0 && radiusY > 0 && !DiagSquareRectsEnabled())
                {
                    m_context->FillRoundedRectangle(D2D1::RoundedRect(ToD2D(rect), radiusX, radiusY), m_brush.Get());
                }
                else
                {
                    m_context->FillRectangle(ToD2D(rect), m_brush.Get());
                }
                if (color.a >= 1)
                {
                    RecordOpaqueFill(rect, radiusX, radiusY);
                }
                CountPrimitive(rect);
            }

            void StrokeRoundedRectangle(const RectF& rect, float radiusX, float radiusY, float thickness, const ColorF& color) noexcept override
            {
                if (!m_frameActive || !(thickness > 0))
                {
                    return;
                }
                m_brush->SetColor(ToD2D(color));
                if (radiusX > 0 && radiusY > 0 && !DiagSquareRectsEnabled())
                {
                    m_context->DrawRoundedRectangle(D2D1::RoundedRect(ToD2D(rect), radiusX, radiusY), m_brush.Get(), thickness);
                }
                else
                {
                    m_context->DrawRectangle(ToD2D(rect), m_brush.Get(), thickness);
                }
                const float half = thickness / 2;
                CountPrimitive({ rect.left - half, rect.top - half, rect.right + half, rect.bottom + half });
            }

            void DrawText(_In_reads_(length) const wchar_t* text, uint32_t length, const TextStyle& style, const RectF& layoutRect, const ColorF& color) noexcept override
            {
                if (!m_frameActive || text == nullptr || length == 0)
                {
                    return;
                }
                ComPtr<IDWriteTextFormat> format = GetTextFormat(style);
                if (!format)
                {
                    return;
                }
                m_brush->SetColor(ToD2D(color));
                m_context->DrawText(text, length, format.Get(), ToD2D(layoutRect), m_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
                CountPrimitive(layoutRect);
            }

            void PushAxisAlignedClip(const RectF& clip) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_depth >= MaxStackDepth)
                {
                    ++m_overflowDepth;
                    return;
                }
                m_context->PushAxisAlignedClip(ToD2D(clip), D2D1_ANTIALIAS_MODE_ALIASED);
                if (InLayerBatch())
                {
                    ++g_batchCounts[3];
                }
                m_savedClipStates[m_depth] = m_clipState;
                if (m_transform.m12 == 0 && m_transform.m21 == 0)
                {
                    m_clipState.clip = m_clipState.clip.Intersect(ToDeviceBounds(clip));
                }
                else
                {
                    m_clipState.known = false;
                }
                m_stack[m_depth++] = StackEntry::Clip;
            }

            void PopAxisAlignedClip() noexcept override
            {
                PopEntry(StackEntry::Clip);
            }

            void SetTransform(const Matrix3x2F& transform) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (InLayerBatch())
                {
                    ++g_batchCounts[1];
                    if (transform.m11 == m_transform.m11 && transform.m12 == m_transform.m12 && transform.m21 == m_transform.m21
                        && transform.m22 == m_transform.m22 && transform.dx == m_transform.dx && transform.dy == m_transform.dy)
                    {
                        ++g_batchCounts[2];
                    }
                }
                m_transform = transform;
                m_context->SetTransform(ToD2D(transform));
            }

            bool InLayerBatch() const noexcept { return m_inCachedLayer && m_layerBatchOpen; }

            void PushOpacityLayer(float opacity) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_depth >= MaxStackDepth)
                {
                    ++m_overflowDepth;
                    return;
                }
                const float clamped = opacity >= 0 ? (opacity <= 1 ? opacity : 1.0f) : 0.0f;
                // Layerless: D2D allocates and pools the intermediate surface, so no ID2D1Layer is created.
                const D2D1_LAYER_PARAMETERS1 parameters = D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr,
                    D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), clamped, nullptr, D2D1_LAYER_OPTIONS1_NONE);
                m_layerSkip[m_depth] = 0;
                if (InLayerBatch() && DiagNoPushLayerEnabled())
                {
                    m_layerSkip[m_depth] = 1;
                }
                else
                {
                    m_context->PushLayer(&parameters, nullptr);
                }
                if (InLayerBatch())
                {
                    ++g_batchCounts[4];
                }
                m_savedClipStates[m_depth] = m_clipState;
                ++m_clipState.layers;
                m_stack[m_depth++] = StackEntry::Layer;
            }

            void PopOpacityLayer() noexcept override
            {
                PopEntry(StackEntry::Layer);
            }

            void PushRoundedRectangleClip(const RectF& clip, float radiusX, float radiusY) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_depth >= MaxStackDepth)
                {
                    ++m_overflowDepth;
                    return;
                }
                // Layerless, like opacity layers. The mask and content bounds are in the current world space. Without a
                // mask (out of memory) the content bounds still clip to the rect.
                ID2D1Geometry* mask = GetClipGeometry(clip, radiusX, radiusY);
                const D2D1_LAYER_PARAMETERS1 parameters = D2D1::LayerParameters1(ToD2D(clip), mask,
                    D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 1.0f, nullptr, D2D1_LAYER_OPTIONS1_NONE);
                m_layerSkip[m_depth] = 0;
                if (InLayerBatch() && DiagNoPushLayerEnabled())
                {
                    m_context->PushAxisAlignedClip(ToD2D(clip), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    m_layerSkip[m_depth] = 2;
                }
                else
                {
                    m_context->PushLayer(&parameters, nullptr);
                }
                if (InLayerBatch())
                {
                    ++g_batchCounts[4];
                    ++g_batchCounts[7];
                }
                m_savedClipStates[m_depth] = m_clipState;
                ++m_clipState.layers;
                m_stack[m_depth++] = StackEntry::RoundedClip;
            }

            void PopRoundedRectangleClip() noexcept override
            {
                PopEntry(StackEntry::RoundedClip);
            }

            // ---- clips3d ----
            void PushGeometryClip(const PathData& path) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_depth >= MaxStackDepth)
                {
                    ++m_overflowDepth;
                    return;
                }
                RectF bounds{};
                ComPtr<ID2D1PathGeometry> geometry = GetPathGeometry(path, &bounds);
                // A malformed path clips everything: an empty content rect, no mask.
                const D2D1_RECT_F content = geometry ? ToD2D(bounds) : D2D1::RectF(0, 0, 0, 0);
                const D2D1_LAYER_PARAMETERS1 parameters = D2D1::LayerParameters1(content, geometry.Get(),
                    D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 1.0f, nullptr, D2D1_LAYER_OPTIONS1_NONE);
                m_layerSkip[m_depth] = 0;
                if (InLayerBatch() && DiagNoPushLayerEnabled())
                {
                    m_context->PushAxisAlignedClip(content, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    m_layerSkip[m_depth] = 2;
                }
                else
                {
                    m_context->PushLayer(&parameters, nullptr);
                }
                if (InLayerBatch())
                {
                    ++g_batchCounts[4];
                    ++g_batchCounts[8];
                }
                m_savedClipStates[m_depth] = m_clipState;
                ++m_clipState.layers;
                m_stack[m_depth++] = StackEntry::GeometryClip;
            }

            void PopGeometryClip() noexcept override
            {
                PopEntry(StackEntry::GeometryClip);
            }

            // Content is drawn by a second device context into a pooled offscreen bitmap (one per nesting depth, sized
            // like the target) clipped to the layer bounds; on pop it is drawn with a 4x4 perspective transform.
            void PushPerspectiveLayer(const RectF& bounds, const Matrix4x4F& matrix) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_depth >= MaxStackDepth)
                {
                    ++m_overflowDepth;
                    return;
                }
                PerspectiveSlot& slot = m_perspectiveSlots[(std::min)(m_perspectiveDepth, MaxPerspectiveDepth - 1)];
                HRESULT hr = m_perspectiveDepth < MaxPerspectiveDepth ? S_OK : E_OUTOFMEMORY;
                if (SUCCEEDED(hr) && !slot.context)
                {
                    hr = m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &slot.context);
                }
                if (SUCCEEDED(hr) && (!slot.bitmap || slot.width != m_width || slot.height != m_height || slot.dpiScale != m_dpiScale))
                {
                    slot.bitmap.Reset();
                    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f * m_dpiScale, 96.0f * m_dpiScale);
                    hr = slot.context->CreateBitmap(D2D1::SizeU(m_width, m_height), nullptr, 0, &properties, &slot.bitmap);
                    if (SUCCEEDED(hr))
                    {
                        slot.width = m_width;
                        slot.height = m_height;
                        slot.dpiScale = m_dpiScale;
                        ++m_churnCreated;
                    }
                }
                if (FAILED(hr))
                {
                    // Nothing inside the layer can be drawn correctly: clip it all away.
                    if (m_perspectiveDepth < MaxPerspectiveDepth)
                    {
                        slot.bitmap.Reset();
                    }
                    m_context->PushAxisAlignedClip(D2D1::RectF(0, 0, 0, 0), D2D1_ANTIALIAS_MODE_ALIASED);
                    m_savedClipStates[m_depth] = m_clipState;
                    m_stack[m_depth++] = StackEntry::PerspectiveFailed;
                    return;
                }

                SavedPerspectiveState& saved = slot.saved;
                saved.context = m_context;
                saved.transform = m_transform;
                saved.clipState = m_clipState;
                saved.damageCount = m_damageCount;
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    saved.damage[i] = m_damage[i];
                }
                saved.damageBounds = m_damageBounds;
                saved.damageUsesLayer = m_damageUsesLayer;
                saved.opaqueCount = m_opaqueCount;
                saved.bounds = bounds;
                saved.matrix = matrix;

                // Layer-space damage: the layer bounds in pixels.
                const float s = m_dpiScale;
                const auto clampEdge = [](float v, uint32_t limit) { return static_cast<uint32_t>((std::min)((std::max)(v, 0.0f), static_cast<float>(limit))); };
                m_damage[0] = { clampEdge(std::floor(bounds.left * s), m_width), clampEdge(std::floor(bounds.top * s), m_height),
                    clampEdge(std::ceil(bounds.right * s), m_width), clampEdge(std::ceil(bounds.bottom * s), m_height) };
                m_damageCount = 1;
                m_damageBounds = m_damage[0];
                m_damageUsesLayer = false;

                // The outer stack entries stay on m_context; the layer context starts a fresh stack above them.
                if (!m_colorInterfacesQueried)
                {
                    m_colorInterfacesQueried = true;
                    m_dwriteFactory.As(&m_dwriteFactory4);
                    m_context.As(&m_context4);
                }
                saved.context4 = m_context4;
                m_context4.Reset();
                slot.context.As(&m_context4);
                m_perspectiveUsed |= 1u << m_perspectiveDepth;
                m_stack[m_depth++] = StackEntry::Perspective;
                ++m_perspectiveDepth;
                m_context = slot.context;
                m_context->SetDpi(96.0f * s, 96.0f * s);
                m_context->SetTarget(slot.bitmap.Get());
                m_context->BeginDraw();
                m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                m_transform = {};
                m_context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                m_context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                m_context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
                m_context->PushAxisAlignedClip(ToDips(m_damageBounds), D2D1_ANTIALIAS_MODE_ALIASED);
                m_context->Clear(D2D1::ColorF(0, 0, 0, 0));
                m_clipState = ClipState{ DeviceRect{ static_cast<float>(m_damageBounds.left), static_cast<float>(m_damageBounds.top),
                    static_cast<float>(m_damageBounds.right), static_cast<float>(m_damageBounds.bottom) }, true, 0 };
                // Opaque fills inside the layer are not opaque on the target.
                m_clipState.layers = 1;
            }

            void PopPerspectiveLayer() noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_overflowDepth > 0)
                {
                    --m_overflowDepth;
                    return;
                }
                if (m_depth > 0 && (m_stack[m_depth - 1] == StackEntry::Perspective || m_stack[m_depth - 1] == StackEntry::PerspectiveFailed))
                {
                    PopEntry(m_stack[m_depth - 1]);
                }
            }

            // Ends the top perspective layer (its stack entry is already popped) and draws it into the outer context.
            void EndPerspective() noexcept
            {
                if (m_perspectiveDepth == 0)
                {
                    return;
                }
                PerspectiveSlot& slot = m_perspectiveSlots[--m_perspectiveDepth];
                m_context->PopAxisAlignedClip();
                const HRESULT hr = m_context->EndDraw();
                m_context->SetTarget(nullptr);
                const SavedPerspectiveState& saved = slot.saved;
                m_context = saved.context;
                m_context4 = saved.context4;
                m_transform = saved.transform;
                m_clipState = saved.clipState;
                m_damageCount = saved.damageCount;
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    m_damage[i] = saved.damage[i];
                }
                m_damageBounds = saved.damageBounds;
                m_damageUsesLayer = saved.damageUsesLayer;
                m_opaqueCount = saved.opaqueCount;
                m_context->SetTransform(ToD2D(m_transform));
                if (FAILED(hr))
                {
                    if (SUCCEEDED(m_perspectiveHr))
                    {
                        m_perspectiveHr = hr;
                    }
                    return;
                }
                const D2D1_RECT_F rect = ToD2D(saved.bounds);
                D2D1_MATRIX_4X4_F perspective;
                static_assert(sizeof(perspective.m) == sizeof(saved.matrix.m), "4x4 layout");
                memcpy(perspective.m, saved.matrix.m, sizeof(perspective.m));
                m_context->DrawBitmap(slot.bitmap.Get(), &rect, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR, &rect, &perspective);
                CountPrimitive(saved.bounds);
            }

            // ---- retained layers ---- Content between BeginCachedLayer and EndCachedLayer is drawn by a second device
            // context into a persistent bitmap of the caller's size and raster scale; DrawCachedLayer composites it.
        private:
            struct CachedLayer;
            struct AtlasSlot;
        public:
            bool SupportsCachedLayers() const noexcept override { return true; }

            HRESULT BeginCachedLayer(uint64_t key, uint32_t pixelWidth, uint32_t pixelHeight, float rasterScale) noexcept override
            {
                if (!m_frameActive || m_inCachedLayer || m_perspectiveDepth > 0 || m_overflowDepth > 0 || pixelWidth == 0
                    || pixelHeight == 0 || !(rasterScale > 0))
                {
                    return E_ILLEGAL_METHOD_CALL;
                }
                HRESULT hr = S_OK;
                if (!m_cacheContext)
                {
                    hr = m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_cacheContext);
                    if (FAILED(hr))
                    {
                        return hr;
                    }
                }
                const bool useAtlas = AtlasEnabled() && pixelWidth <= AtlasMaxLayer && pixelHeight <= AtlasMaxLayer;
                if (m_layerBatchOpen)
                {
                    // Slot allocation (new pages are cleared on m_cacheContext) and non-atlas layers need the batch closed.
                    const uint32_t needW = RoundSlot(pixelWidth + 2), needH = RoundSlot(pixelHeight + 2);
                    const auto existing = m_cachedLayers.find(key);
                    const bool keepsSlot = useAtlas && existing != m_cachedLayers.end() && existing->second.page >= 0
                        && existing->second.slotW >= needW && existing->second.slotH >= needH
                        && existing->second.slotW * existing->second.slotH <= 4 * needW * needH;
                    if (!keepsSlot)
                    {
                        CloseLayerBatch();
                    }
                }
                CachedLayer& layer = m_cachedLayers[key];
                bool atlasReady = false;
                if (useAtlas)
                {
                    const uint32_t slotW = RoundSlot(pixelWidth + 2), slotH = RoundSlot(pixelHeight + 2);
                    // Keep the current slot while the content still fits and the slot is not grossly oversized
                    // (animated bounds change size every frame; exact-size matching fragmented the pages).
                    if (layer.page >= 0 && layer.slotW >= slotW && layer.slotH >= slotH && layer.slotW * layer.slotH <= 4 * slotW * slotH)
                    {
                        atlasReady = true;
                    }
                    else
                    {
                        ReleaseLayerStorage(layer);
                        AtlasSlot slot{};
                        if (AllocateAtlasSlot(slotW, slotH, slot) && EnsureAtlasScratch())
                        {
                            layer.page = slot.page;
                            layer.x = slot.x;
                            layer.y = slot.y;
                            layer.slotW = slot.w;
                            layer.slotH = slot.h;
                            ++m_atlasPages[static_cast<size_t>(slot.page)].live;
                            ++m_churnCreated;
                            atlasReady = true;
                        }
                        else if (slot.page >= 0)
                        {
                            m_atlasFree[(slot.w << 16) | slot.h].push_back(slot);
                        }
                    }
                    layer.width = pixelWidth;
                    layer.height = pixelHeight;
                    layer.scale = rasterScale;
                }
                // WINUI_IMMEDIATE_LAYER_SLACK=1: allocate layer bitmaps rounded up (content + 1 px transparent border) and
                // keep them while the content fits without wasting more than 4x the area, so content whose size changes
                // (e.g. text edits) reuses its texture instead of creating a new one per rebuild.
                const bool slack = LayerSlackEnabled();
                const bool reuse = slack
                    ? (layer.bitmap && layer.scale == rasterScale && layer.allocW >= pixelWidth + 1 && layer.allocH >= pixelHeight + 1
                          && layer.allocW * layer.allocH <= 4 * RoundSlot(pixelWidth + 1) * RoundSlot(pixelHeight + 1))
                    : (layer.bitmap && layer.width == pixelWidth && layer.height == pixelHeight && layer.scale == rasterScale);
                if (!atlasReady && !reuse)
                {
                    ReleaseLayerStorage(layer);
                    const uint32_t allocW = slack ? RoundSlot(pixelWidth + 1) : pixelWidth;
                    const uint32_t allocH = slack ? RoundSlot(pixelHeight + 1) : pixelHeight;
                    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f * rasterScale, 96.0f * rasterScale);
                    hr = m_cacheContext->CreateBitmap(D2D1::SizeU(allocW, allocH), nullptr, 0, &properties, &layer.bitmap);
                    if (FAILED(hr))
                    {
                        m_cachedLayers.erase(key);
                        return hr;
                    }
                    layer.allocW = allocW;
                    layer.allocH = allocH;
                    layer.scale = rasterScale;
                    m_cachedLayerBytes += static_cast<uint64_t>(allocW) * allocH * 4;
                    ++m_churnCreated;
                    ++g_layerBitmapAllocs;
                }
                if (!atlasReady)
                {
                    layer.width = pixelWidth;
                    layer.height = pixelHeight;
                }

                CachedLayerSaved& saved = m_cachedSaved;
                saved.key = key;
                saved.atlas = atlasReady;
                saved.context = m_context;
                if (!m_colorInterfacesQueried)
                {
                    m_colorInterfacesQueried = true;
                    m_dwriteFactory.As(&m_dwriteFactory4);
                    m_context.As(&m_context4);
                }
                saved.context4 = m_context4;
                saved.transform = m_transform;
                saved.clipState = m_clipState;
                saved.damageCount = m_damageCount;
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    saved.damage[i] = m_damage[i];
                }
                saved.damageBounds = m_damageBounds;
                saved.damageUsesLayer = m_damageUsesLayer;
                saved.opaqueCount = m_opaqueCount;
                saved.width = m_width;
                saved.height = m_height;
                saved.dpiScale = m_dpiScale;
                saved.depth = m_depth;
                // Shared: draw on the main context by retargeting it mid-draw (no second EndDraw, which forces a GPU
                // submission per rebuild). Only when nothing but the damage clip is on the main context's stack.
                saved.shared = SharedLayerContextEnabled() && !atlasReady && m_depth == 0 && m_overflowDepth == 0;
                if (saved.shared)
                {
                    saved.target.Reset();
                    m_context->GetTarget(&saved.target);
                    PopDamageClip();
                }

                // Direct (prepass batch): draw into the atlas page at the slot origin; the caller offsets its content.
                saved.direct = m_layerBatch && atlasReady;
                const uint32_t ox = saved.direct ? layer.x + 1 : 0;
                const uint32_t oy = saved.direct ? layer.y + 1 : 0;
                m_layerOriginX = ox;
                m_layerOriginY = oy;
                m_width = ox + pixelWidth;
                m_height = oy + pixelHeight;
                m_dpiScale = rasterScale;
                m_damage[0] = PixelRect{ ox, oy, ox + pixelWidth, oy + pixelHeight };
                m_damageCount = 1;
                m_damageBounds = m_damage[0];
                m_damageUsesLayer = false;
                if (!saved.shared)
                {
                    m_context4.Reset();
                    m_cacheContext.As(&m_context4);
                    m_context = m_cacheContext;
                }
                if (saved.direct)
                {
                    ++g_batchCounts[0];
                    if (!m_layerBatchOpen || m_layerBatchPage != layer.page)
                    {
                        m_context->SetTarget(m_atlasPages[static_cast<size_t>(layer.page)].bitmap.Get());
                        ++g_batchCounts[6];
                    }
                    if (!DiagNoLayerStateEnabled() || !m_layerBatchOpen || m_layerBatchDpi != rasterScale)
                    {
                        m_context->SetDpi(96.0f * rasterScale, 96.0f * rasterScale);
                        m_layerBatchDpi = rasterScale;
                        ++g_batchCounts[5];
                    }
                    if (!m_layerBatchOpen)
                    {
                        m_context->BeginDraw();
                        m_layerBatchOpen = true;
                        m_layerBatchFirstLayer = true;
                    }
                    m_layerBatchPage = layer.page;
                }
                else
                {
                    m_context->SetTarget(atlasReady ? m_atlasScratch.Get() : layer.bitmap.Get());
                    m_context->SetDpi(96.0f * rasterScale, 96.0f * rasterScale);
                    if (!saved.shared)
                    {
                        m_context->BeginDraw();
                    }
                }
                // Diagnostics (batched direct layers only): NO_LAYER_STATE sets identity/AA/blend once per batch instead of
                // per layer; NO_LAYER_CLIP skips the slot clear and the damage clip (output is wrong: stale slot pixels).
                const bool skipState = saved.direct && DiagNoLayerStateEnabled() && !m_layerBatchFirstLayer && !LayerFillClearEnabled();
                saved.noClip = saved.direct && DiagNoLayerClipEnabled();
                m_layerBatchFirstLayer = false;
                if (!skipState || !saved.noClip)
                {
                    m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                }
                m_transform = {};
                bool cleared = saved.noClip;
                if (!saved.noClip && (atlasReady || layer.allocW > pixelWidth || layer.allocH > pixelHeight))
                {
                    // The copied/sampled region includes a transparent right/bottom border column/row.
                    const D2D1_RECT_F slotRect = ToDips(PixelRect{ ox, oy, ox + pixelWidth + 1, oy + pixelHeight + 1 });
                    if (LayerFillClearEnabled())
                    {
                        // One copy-blend fill instead of clip+Clear+pop: fewer D2D batch breaks (each costs a buffer
                        // Map, which is a kernel Lock/Unlock on some drivers). It also covers the content clear below.
                        m_brush->SetColor(D2D1::ColorF(0, 0, 0, 0));
                        m_context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
                        m_context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
                        m_context->FillRectangle(slotRect, m_brush.Get());
                        cleared = true;
                    }
                    else
                    {
                        m_context->PushAxisAlignedClip(slotRect, D2D1_ANTIALIAS_MODE_ALIASED);
                        m_context->Clear(D2D1::ColorF(0, 0, 0, 0));
                        m_context->PopAxisAlignedClip();
                    }
                }
                if (!skipState)
                {
                    m_context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    m_context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                    m_context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
                }
                if (!saved.noClip)
                {
                    m_context->PushAxisAlignedClip(ToDips(m_damageBounds), D2D1_ANTIALIAS_MODE_ALIASED);
                }
                if (!cleared)
                {
                    m_context->Clear(D2D1::ColorF(0, 0, 0, 0));
                }
                m_clipState = ClipState{ DeviceRect{ static_cast<float>(ox), static_cast<float>(oy), static_cast<float>(ox + pixelWidth),
                    static_cast<float>(oy + pixelHeight) }, true, 0 };
                m_clipState.layers = 1;
                m_inCachedLayer = true;
                return S_OK;
            }

            void EndCachedLayer() noexcept override
            {
                if (!m_inCachedLayer)
                {
                    return;
                }
                m_inCachedLayer = false;
                CachedLayerSaved& saved = m_cachedSaved;
                // Unbalanced content (should not happen): unwind it on the cache context.
                while (m_depth > saved.depth)
                {
                    PopEntry(m_stack[m_depth - 1]);
                }
                m_overflowDepth = 0;
                if (!saved.noClip)
                {
                    m_context->PopAxisAlignedClip();
                }
                const HRESULT hr = (saved.shared || saved.direct) ? S_OK : m_context->EndDraw();
                if (saved.direct)
                {
                    m_layerBatchKeys.push_back(saved.key);
                }
                else if (!saved.shared)
                {
                    m_context->SetTarget(nullptr);
                }
                m_layerOriginX = m_layerOriginY = 0;
                HRESULT copyHr = S_OK;
                if (SUCCEEDED(hr) && saved.atlas && !saved.direct)
                {
                    const auto found = m_cachedLayers.find(saved.key);
                    if (found != m_cachedLayers.end() && found->second.page >= 0)
                    {
                        const CachedLayer& layer = found->second;
                        const D2D1_POINT_2U destPoint{ layer.x + 1, layer.y + 1 };
                        const D2D1_RECT_U source{ 0, 0, layer.width + 1, layer.height + 1 };
                        copyHr = m_atlasPages[static_cast<size_t>(layer.page)].bitmap->CopyFromBitmap(&destPoint, m_atlasScratch.Get(), &source);
                    }
                }
                m_context = saved.context;
                m_context4 = saved.context4;
                saved.context.Reset();
                saved.context4.Reset();
                m_transform = saved.transform;
                m_clipState = saved.clipState;
                m_damageCount = saved.damageCount;
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    m_damage[i] = saved.damage[i];
                }
                m_damageBounds = saved.damageBounds;
                m_damageUsesLayer = saved.damageUsesLayer;
                m_opaqueCount = saved.opaqueCount;
                m_width = saved.width;
                m_height = saved.height;
                m_dpiScale = saved.dpiScale;
                if (saved.shared)
                {
                    m_context->SetTarget(saved.target.Get());
                    saved.target.Reset();
                    m_context->SetDpi(96.0f * m_dpiScale, 96.0f * m_dpiScale);
                    m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                    PushDamageClip();
                }
                m_context->SetTransform(ToD2D(m_transform));
                if (FAILED(hr) || FAILED(copyHr))
                {
                    ReleaseCachedLayer(saved.key);
                    if (IsDeviceLoss(hr) && SUCCEEDED(m_perspectiveHr))
                    {
                        m_perspectiveHr = hr;
                    }
                }
            }

            uint64_t m_cachedNearest = 0;
            uint64_t m_cachedCulled = 0;
            bool DrawCachedLayer(uint64_t key, const RectF& destination, float opacity) noexcept override
            {
                if (!m_frameActive || m_inCachedLayer)
                {
                    return false;
                }
                CloseLayerBatch();
                const auto found = m_cachedLayers.find(key);
                if (found == m_cachedLayers.end() || (!found->second.bitmap && found->second.page < 0))
                {
                    return false;
                }
                if (m_overflowDepth > 0)
                {
                    return true;
                }
                static const bool skipDraw = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_SKIP_CACHED_DRAW", nullptr, 0) != 0;
                if (skipDraw)
                {
                    return true;
                }
                const D2D1_RECT_F rect = ToD2D(destination);
                // WINUI_IMMEDIATE_CACHED_NEAREST=1: sample cached layers nearest-neighbor when the device transform is a
                // pixel-aligned translation at the layer's raster scale (WARP's bilinear path is much costlier).
                static const bool nearestOpt = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_CACHED_NEAREST", nullptr, 0) != 0;
                // WINUI_IMMEDIATE_CACHED_CULL=1: skip cached layers whose device bounds miss the frame damage.
                static const bool cullOpt = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_CACHED_CULL", nullptr, 0) != 0;
                if (cullOpt)
                {
                    D2D1_MATRIX_3X2_F cm;
                    m_context->GetTransform(&cm);
                    const float xs[4] = { rect.left, rect.right, rect.left, rect.right };
                    const float ys[4] = { rect.top, rect.top, rect.bottom, rect.bottom };
                    float l = FLT_MAX, tp = FLT_MAX, rr = -FLT_MAX, bt = -FLT_MAX;
                    for (int i = 0; i < 4; ++i)
                    {
                        const float x = (xs[i] * cm._11 + ys[i] * cm._21 + cm._31) * m_dpiScale;
                        const float y = (xs[i] * cm._12 + ys[i] * cm._22 + cm._32) * m_dpiScale;
                        l = (std::min)(l, x); rr = (std::max)(rr, x); tp = (std::min)(tp, y); bt = (std::max)(bt, y);
                    }
                    const PixelRect& d = m_damageBounds;
                    if (rr <= static_cast<float>(d.left) || bt <= static_cast<float>(d.top) || l >= static_cast<float>(d.right)
                        || tp >= static_cast<float>(d.bottom))
                    {
                        ++m_cachedCulled;
                        return true;
                    }
                }
                D2D1_INTERPOLATION_MODE mode = D2D1_INTERPOLATION_MODE_LINEAR;
                if (nearestOpt)
                {
                    D2D1_MATRIX_3X2_F m;
                    m_context->GetTransform(&m);
                    const float s = m_dpiScale;
                    const float px = (m.dx + rect.left * m._11) * s;
                    const float py = (m.dy + rect.top * m._22) * s;
                    const float w = (rect.right - rect.left) * m._11 * s;
                    const float h = (rect.bottom - rect.top) * m._22 * s;
                    const float bw = static_cast<float>(found->second.width);
                    const float bh = static_cast<float>(found->second.height);
                    if (m._12 == 0 && m._21 == 0 && std::fabs(px - std::round(px)) < 0.01f && std::fabs(py - std::round(py)) < 0.01f
                        && std::fabs(w - bw) < 0.01f && std::fabs(h - bh) < 0.01f)
                    {
                        mode = D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
                        ++m_cachedNearest;
                    }
                }
                const float clampedOpacity = (std::min)((std::max)(opacity, 0.0f), 1.0f);
                if (found->second.page >= 0)
                {
                    D2D1_RECT_F expanded, source;
                    AtlasRects(found->second, rect, expanded, source);
                    m_context->DrawBitmap(m_atlasPages[static_cast<size_t>(found->second.page)].bitmap.Get(), &expanded, clampedOpacity,
                        mode, &source, nullptr);
                }
                else if (found->second.allocW > found->second.width || found->second.allocH > found->second.height)
                {
                    const D2D1_RECT_F source = SlackSource(found->second);
                    m_context->DrawBitmap(found->second.bitmap.Get(), &rect, clampedOpacity, mode, &source, nullptr);
                }
                else
                {
                    m_context->DrawBitmap(found->second.bitmap.Get(), &rect, clampedOpacity, mode, nullptr, nullptr);
                }
                CountPrimitive(destination);
                return true;
            }

            // Content rect of a slack-allocated layer bitmap, in the bitmap's DIPs (its DPI is 96 * scale).
            static D2D1_RECT_F SlackSource(const CachedLayer& layer) noexcept
            {
                return D2D1::RectF(0, 0, layer.width / layer.scale, layer.height / layer.scale);
            }

            static bool LayerSlackEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_SLACK", nullptr, 0) != 0;
                return enabled;
            }

            static bool LayerFillClearEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_FILLCLEAR", nullptr, 0) != 0;
                return enabled;
            }

            // Diagnostics only: isolate which primitive drives cached-layer flush cost.
            static bool DiagSkipTextEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_SKIP_TEXT", nullptr, 0) != 0;
                return enabled;
            }

            static bool DiagSquareRectsEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_SQUARE_RECTS", nullptr, 0) != 0;
                return enabled;
            }

            static bool DiagNoLayerStateEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_NO_LAYER_STATE", nullptr, 0) != 0;
                return enabled;
            }

            // Diagnostics: inside the layer batch, skip opacity layers and turn mask layers into axis-aligned clips.
            static bool DiagNoPushLayerEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_NO_PUSHLAYER", nullptr, 0) != 0;
                return enabled;
            }

            static bool DiagNoLayerClipEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_NO_LAYER_CLIP", nullptr, 0) != 0;
                return enabled;
            }

            static bool SharedLayerContextEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_SHARED_CTX", nullptr, 0) != 0;
                return enabled;
            }

            static bool AtlasEnabled() noexcept
            {
                static const bool enabled = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_LAYER_SPRITEBATCH", nullptr, 0) != 0;
                return enabled;
            }

            static uint32_t RoundSlot(uint32_t size) noexcept { return (size + 15u) & ~15u; }

            // Destination expanded by one source pixel on each side, and the matching slot rect (page DPI is 96, so
            // page DIPs are pixels). Sampling the transparent border gives antialiased edges under aliased sprite mode.
            static void AtlasRects(const CachedLayer& layer, const D2D1_RECT_F& rect, D2D1_RECT_F& expanded, D2D1_RECT_F& source) noexcept
            {
                const float ex = (rect.right - rect.left) / static_cast<float>(layer.width);
                const float ey = (rect.bottom - rect.top) / static_cast<float>(layer.height);
                expanded = D2D1::RectF(rect.left - ex, rect.top - ey, rect.right + ex, rect.bottom + ey);
                source = D2D1::RectF(static_cast<float>(layer.x), static_cast<float>(layer.y), static_cast<float>(layer.x + layer.width + 2),
                    static_cast<float>(layer.y + layer.height + 2));
            }

            bool EnsureAtlasScratch() noexcept
            {
                if (m_atlasScratch)
                {
                    return true;
                }
                const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
                if (FAILED(m_cacheContext->CreateBitmap(D2D1::SizeU(AtlasScratchSize, AtlasScratchSize), nullptr, 0, &properties, &m_atlasScratch)))
                {
                    return false;
                }
                m_cachedLayerBytes += static_cast<uint64_t>(AtlasScratchSize) * AtlasScratchSize * 4;
                return true;
            }

            bool AllocateAtlasSlot(uint32_t slotW, uint32_t slotH, AtlasSlot& slot) noexcept
            {
                slot.page = -1;
                // Best fit among free slots that hold the content without wasting more than 4x the area.
                auto best = m_atlasFree.end();
                uint32_t bestArea = UINT32_MAX;
                for (auto it = m_atlasFree.begin(); it != m_atlasFree.end(); ++it)
                {
                    const uint32_t w = it->first >> 16, h = it->first & 0xFFFFu;
                    const uint32_t area = w * h;
                    if (!it->second.empty() && w >= slotW && h >= slotH && area <= 4 * slotW * slotH && area < bestArea)
                    {
                        best = it;
                        bestArea = area;
                    }
                }
                if (best != m_atlasFree.end())
                {
                    slot = best->second.back();
                    best->second.pop_back();
                    return true;
                }
                for (size_t i = 0; i <= m_atlasPages.size() && i < AtlasMaxPages; ++i)
                {
                    if (i == m_atlasPages.size() || !m_atlasPages[i].bitmap)
                    {
                        if (i == m_atlasPages.size())
                        {
                            m_atlasPages.emplace_back();
                        }
                        AtlasPage& page = m_atlasPages[i];
                        const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
                        if (FAILED(m_cacheContext->CreateBitmap(D2D1::SizeU(AtlasPageSize, AtlasPageSize), nullptr, 0, &properties, &page.bitmap)))
                        {
                            return false;
                        }
                        // Slot borders are never written, so the page must start transparent.
                        m_cacheContext->SetTarget(page.bitmap.Get());
                        m_cacheContext->BeginDraw();
                        m_cacheContext->Clear(D2D1::ColorF(0, 0, 0, 0));
                        const HRESULT hr = m_cacheContext->EndDraw();
                        m_cacheContext->SetTarget(nullptr);
                        if (FAILED(hr))
                        {
                            page.bitmap.Reset();
                            return false;
                        }
                        page.cursorX = page.cursorY = page.rowHeight = page.live = 0;
                        m_cachedLayerBytes += static_cast<uint64_t>(AtlasPageSize) * AtlasPageSize * 4;
                        ++g_layerBitmapAllocs;
                    }
                    AtlasPage& page = m_atlasPages[i];
                    if (page.cursorX + slotW > AtlasPageSize)
                    {
                        page.cursorX = 0;
                        page.cursorY += page.rowHeight;
                        page.rowHeight = 0;
                    }
                    if (page.cursorY + slotH > AtlasPageSize)
                    {
                        continue;
                    }
                    slot = AtlasSlot{ static_cast<int32_t>(i), page.cursorX, page.cursorY, slotW, slotH };
                    page.cursorX += slotW;
                    page.rowHeight = (std::max)(page.rowHeight, slotH);
                    return true;
                }
                return false;
            }

            void ReleaseLayerStorage(CachedLayer& layer) noexcept
            {
                if (layer.bitmap)
                {
                    m_cachedLayerBytes -= static_cast<uint64_t>(layer.allocW) * layer.allocH * 4;
                    layer.bitmap.Reset();
                    layer.allocW = layer.allocH = 0;
                    ++m_churnDestroyed;
                }
                if (layer.page >= 0)
                {
                    const size_t index = static_cast<size_t>(layer.page);
                    layer.page = -1;
                    ++m_churnDestroyed;
                    AtlasPage& page = m_atlasPages[index];
                    if (page.live == 1 && m_layerBatchOpen && m_layerBatchPage == static_cast<int32_t>(index))
                    {
                        CloseLayerBatch();
                    }
                    if (--page.live == 0)
                    {
                        // Empty page: drop it and every free slot on it.
                        page.bitmap.Reset();
                        m_cachedLayerBytes -= static_cast<uint64_t>(AtlasPageSize) * AtlasPageSize * 4;
                        for (auto& entry : m_atlasFree)
                        {
                            auto& slots = entry.second;
                            slots.erase(std::remove_if(slots.begin(), slots.end(),
                                [index](const AtlasSlot& s) { return s.page == static_cast<int32_t>(index); }), slots.end());
                        }
                    }
                    else
                    {
                        m_atlasFree[(layer.slotW << 16) | layer.slotH].push_back(AtlasSlot{ static_cast<int32_t>(index), layer.x, layer.y, layer.slotW, layer.slotH });
                    }
                }
            }

            bool SupportsCachedLayerBatch() const noexcept override { return AtlasEnabled(); }

            void BeginCachedLayerBatch() noexcept override
            {
                m_layerBatch = m_frameActive && !m_inCachedLayer && AtlasEnabled();
            }

            void EndCachedLayerBatch() noexcept override
            {
                CloseLayerBatch();
                m_layerBatch = false;
            }

            void CachedLayerOrigin(_Out_ uint32_t* x, _Out_ uint32_t* y) const noexcept override
            {
                *x = m_layerOriginX;
                *y = m_layerOriginY;
            }

            // Ends the open batch draw on m_cacheContext; on failure every layer drawn in it is dropped.
            void CloseLayerBatch() noexcept
            {
                if (!m_layerBatchOpen)
                {
                    return;
                }
                m_layerBatchOpen = false;
                m_layerBatchPage = -1;
                const HRESULT hr = m_cacheContext->EndDraw();
                m_cacheContext->SetTarget(nullptr);
                std::vector<uint64_t> keys;
                keys.swap(m_layerBatchKeys);
                if (FAILED(hr))
                {
                    for (const uint64_t key : keys)
                    {
                        ReleaseCachedLayer(key);
                    }
                    if (IsDeviceLoss(hr) && SUCCEEDED(m_perspectiveHr))
                    {
                        m_perspectiveHr = hr;
                    }
                }
                keys.clear();
                keys.swap(m_layerBatchKeys);
            }

            bool HasCachedLayer(uint64_t key) const noexcept override
            {
                if (!m_frameActive || m_inCachedLayer)
                {
                    return false;
                }
                const auto found = m_cachedLayers.find(key);
                return found != m_cachedLayers.end() && (found->second.bitmap || found->second.page >= 0);
            }

            void DrawCachedLayerBatch(const CachedLayerSprite* sprites, uint32_t count) noexcept override
            {
                if (!m_frameActive || m_inCachedLayer || m_overflowDepth > 0 || count == 0)
                {
                    return;
                }
                CloseLayerBatch();
                static const bool skipDraw = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_DIAG_SKIP_CACHED_DRAW", nullptr, 0) != 0;
                static const bool cullOpt = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_CACHED_CULL", nullptr, 0) != 0;
                if (skipDraw)
                {
                    return;
                }
                if (m_context3Owner != m_context.Get())
                {
                    m_context3Owner = m_context.Get();
                    m_context3.Reset();
                    m_spriteBatch.Reset();
                    m_context.As(&m_context3);
                }
                const Matrix3x2F savedTransform = m_transform;
                int32_t runPage = -1;
                auto flushRun = [&]
                {
                    if (runPage < 0 || m_spriteDest.empty())
                    {
                        return;
                    }
                    ID2D1Bitmap1* page = m_atlasPages[static_cast<size_t>(runPage)].bitmap.Get();
                    const uint32_t n = static_cast<uint32_t>(m_spriteDest.size());
                    bool batched = false;
                    if (m_context3 && (m_spriteBatch || SUCCEEDED(m_context3->CreateSpriteBatch(&m_spriteBatch))))
                    {
                        m_spriteBatch->Clear();
                        if (SUCCEEDED(m_spriteBatch->AddSprites(n, m_spriteDest.data(), m_spriteSource.data(), nullptr, m_spriteTransform.data(),
                                sizeof(D2D1_RECT_F), sizeof(D2D1_RECT_U), 0, sizeof(D2D1_MATRIX_3X2_F))))
                        {
                            const D2D1_ANTIALIAS_MODE aa = m_context->GetAntialiasMode();
                            m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                            m_context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED); // required by DrawSpriteBatch
                            m_context3->DrawSpriteBatch(m_spriteBatch.Get(), page, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                                D2D1_SPRITE_OPTIONS_CLAMP_TO_SOURCE_RECTANGLE);
                            m_context->SetAntialiasMode(aa);
                            ++m_spriteBatches;
                            batched = true;
                        }
                    }
                    if (!batched)
                    {
                        for (uint32_t i = 0; i < n; ++i)
                        {
                            const D2D1_RECT_U& s = m_spriteSource[i];
                            const D2D1_RECT_F source = D2D1::RectF(static_cast<float>(s.left), static_cast<float>(s.top),
                                static_cast<float>(s.right), static_cast<float>(s.bottom));
                            m_context->SetTransform(m_spriteTransform[i]);
                            m_context->DrawBitmap(page, &m_spriteDest[i], 1.0f, D2D1_INTERPOLATION_MODE_LINEAR, &source, nullptr);
                        }
                    }
                    m_spriteDest.clear();
                    m_spriteSource.clear();
                    m_spriteTransform.clear();
                };
                for (uint32_t i = 0; i < count; ++i)
                {
                    const CachedLayerSprite& sprite = sprites[i];
                    const auto found = m_cachedLayers.find(sprite.key);
                    if (found == m_cachedLayers.end() || (!found->second.bitmap && found->second.page < 0))
                    {
                        continue;
                    }
                    const CachedLayer& layer = found->second;
                    const D2D1_RECT_F rect = ToD2D(sprite.destination);
                    m_transform = sprite.transform;
                    if (cullOpt)
                    {
                        const Matrix3x2F& m = sprite.transform;
                        const float xs[4] = { rect.left, rect.right, rect.left, rect.right };
                        const float ys[4] = { rect.top, rect.top, rect.bottom, rect.bottom };
                        float l = FLT_MAX, tp = FLT_MAX, rr = -FLT_MAX, bt = -FLT_MAX;
                        for (int k = 0; k < 4; ++k)
                        {
                            const float x = (xs[k] * m.m11 + ys[k] * m.m21 + m.dx) * m_dpiScale;
                            const float y = (xs[k] * m.m12 + ys[k] * m.m22 + m.dy) * m_dpiScale;
                            l = (std::min)(l, x); rr = (std::max)(rr, x); tp = (std::min)(tp, y); bt = (std::max)(bt, y);
                        }
                        const PixelRect& d = m_damageBounds;
                        if (rr <= static_cast<float>(d.left) || bt <= static_cast<float>(d.top) || l >= static_cast<float>(d.right)
                            || tp >= static_cast<float>(d.bottom))
                        {
                            ++m_cachedCulled;
                            continue;
                        }
                    }
                    if (layer.page < 0)
                    {
                        flushRun();
                        m_context->SetTransform(ToD2D(sprite.transform));
                        const bool slackLayer = layer.allocW > layer.width || layer.allocH > layer.height;
                        const D2D1_RECT_F slackSource = SlackSource(layer);
                        m_context->DrawBitmap(layer.bitmap.Get(), &rect, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR,
                            slackLayer ? &slackSource : nullptr, nullptr);
                        CountPrimitive(sprite.destination);
                        continue;
                    }
                    if (layer.page != runPage)
                    {
                        flushRun();
                        runPage = layer.page;
                    }
                    D2D1_RECT_F expanded, source;
                    AtlasRects(layer, rect, expanded, source);
                    m_spriteDest.push_back(expanded);
                    m_spriteSource.push_back(D2D1::RectU(layer.x, layer.y, layer.x + layer.width + 2, layer.y + layer.height + 2));
                    m_spriteTransform.push_back(ToD2D(sprite.transform));
                    CountPrimitive(sprite.destination);
                }
                flushRun();
                m_transform = savedTransform;
                m_context->SetTransform(ToD2D(savedTransform));
            }

            void ReleaseCachedLayer(uint64_t key) noexcept override
            {
                const auto found = m_cachedLayers.find(key);
                if (found == m_cachedLayers.end())
                {
                    return;
                }
                ReleaseLayerStorage(found->second);
                m_cachedLayers.erase(found);
            }

            void FillPath(const PathData& path, const ColorF& color) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                RectF bounds;
                ComPtr<ID2D1PathGeometry> geometry = GetPathGeometry(path, &bounds);
                if (!geometry)
                {
                    return;
                }
                m_brush->SetColor(ToD2D(color));
                m_context->FillGeometry(geometry.Get(), m_brush.Get());
                CountPrimitive(bounds);
            }

            void StrokePath(const PathData& path, float thickness, const ColorF& color) noexcept override
            {
                if (!m_frameActive || !(thickness > 0))
                {
                    return;
                }
                RectF bounds;
                ComPtr<ID2D1PathGeometry> geometry = GetPathGeometry(path, &bounds);
                if (!geometry)
                {
                    return;
                }
                m_brush->SetColor(ToD2D(color));
                // A null stroke style is D2D's default: solid, flat caps, miter joins (miter limit 10).
                m_context->DrawGeometry(geometry.Get(), m_brush.Get(), thickness, nullptr);
                const float half = thickness / 2;
                CountPrimitive({ bounds.left - half, bounds.top - half, bounds.right + half, bounds.bottom + half });
            }

            void DrawGlyphRun(const GlyphRunDesc& run, const ColorF& color) noexcept override
            {
                static_assert(sizeof(GlyphOffset) == sizeof(DWRITE_GLYPH_OFFSET), "GlyphOffset must match DWRITE_GLYPH_OFFSET");
                if (!m_frameActive || run.fontFace == nullptr || !(run.fontEmSize > 0) || run.glyphCount == 0 ||
                    run.glyphIndices == nullptr || run.glyphAdvances == nullptr)
                {
                    return;
                }
                DWRITE_GLYPH_RUN glyphRun{};
                glyphRun.fontFace = run.fontFace;
                glyphRun.fontEmSize = run.fontEmSize;
                glyphRun.glyphCount = run.glyphCount;
                glyphRun.glyphIndices = run.glyphIndices;
                glyphRun.glyphAdvances = run.glyphAdvances;
                glyphRun.glyphOffsets = reinterpret_cast<const DWRITE_GLYPH_OFFSET*>(run.glyphOffsets);
                glyphRun.isSideways = FALSE;
                glyphRun.bidiLevel = run.bidiLevel;

                float advance = 0;
                for (uint32_t i = 0; i < run.glyphCount; ++i)
                {
                    advance += run.glyphAdvances[i];
                }
                DWRITE_FONT_METRICS metrics{};
                run.fontFace->GetMetrics(&metrics);
                const float unitsPerEm = metrics.designUnitsPerEm != 0 ? metrics.designUnitsPerEm : 1.0f;
                const float ascent = run.fontEmSize * metrics.ascent / unitsPerEm;
                const float descent = run.fontEmSize * metrics.descent / unitsPerEm;
                const float x = run.baselineOrigin.x;
                const bool rightToLeft = (run.bidiLevel & 1) != 0;
                const RectF bounds{ rightToLeft ? x - advance : x, run.baselineOrigin.y - ascent,
                    rightToLeft ? x : x + advance, run.baselineOrigin.y + descent };

                // ClearType only over pixels known to be opaque (premultiplied target); grayscale otherwise.
                const bool clearType = run.clearType && IsOverOpaqueFill(bounds);
                if (clearType)
                {
                    m_context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
                }
                m_brush->SetColor(ToD2D(color));
                const D2D1_POINT_2F origin = D2D1::Point2F(run.baselineOrigin.x, run.baselineOrigin.y);
                if (DiagSkipTextEnabled())
                {
                }
                else if (!run.useColorFont || !DrawColorGlyphRun(origin, glyphRun, color))
                {
                    m_context->DrawGlyphRun(origin, &glyphRun, m_brush.Get(), DWRITE_MEASURING_MODE_NATURAL);
                }
                if (clearType)
                {
                    m_context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                }
                CountPrimitive(bounds);
            }

            HRESULT EnsureBitmap(const BitmapSource& source) noexcept override
            {
                if (source.pixels == nullptr || source.width == 0 || source.height == 0 ||
                    source.stride < static_cast<uint64_t>(source.width) * 4)
                {
                    return E_INVALIDARG;
                }
                IFC_RETURN(CheckDevice());

                const auto found = m_bitmaps.find(source.key);
                if (found != m_bitmaps.end() && found->second.generation == source.generation)
                {
                    return S_OK;
                }

                HRESULT hr = S_OK;
                const uint64_t bytes = static_cast<uint64_t>(source.width) * source.height * 4;
                if (found != m_bitmaps.end() && found->second.width == source.width && found->second.height == source.height)
                {
                    hr = found->second.bitmap->CopyFromMemory(nullptr, source.pixels, source.stride);
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                    found->second.generation = source.generation;
                }
                else
                {
                    ComPtr<ID2D1Bitmap1> bitmap;
                    // 96 DPI: DrawBitmap source rects are in bitmap DIPs, which then equal bitmap pixels.
                    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
                    hr = m_context->CreateBitmap(D2D1::SizeU(source.width, source.height), source.pixels, source.stride,
                        &properties, &bitmap);
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                    ++m_counters.bitmapsCreated;
                    ++m_churnCreated;

                    if (found != m_bitmaps.end())
                    {
                        m_bitmapBytes -= static_cast<uint64_t>(found->second.width) * found->second.height * 4;
                        ++m_churnDestroyed;
                        found->second = BitmapEntry{ source.generation, source.width, source.height, bitmap };
                    }
                    else
                    {
                        // Built without exceptions: allocation failure fails fast, like the other std containers here.
                        m_bitmaps.emplace(source.key, BitmapEntry{ source.generation, source.width, source.height, bitmap });
                    }
                    m_bitmapBytes += bytes;
                }

                ++m_counters.bitmapUploads;
                if (m_frameActive)
                {
                    m_uploadBytes += bytes;
                }
                else
                {
                    m_pendingUploadBytes += bytes;
                }
                return S_OK;
            }

            void DrawBitmap(uint64_t key, const RectF& destination, _In_opt_ const RectF* sourceRect, float opacity) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                const auto found = m_bitmaps.find(key);
                if (found == m_bitmaps.end())
                {
                    return;
                }
                const float clamped = opacity >= 0 ? (opacity <= 1 ? opacity : 1.0f) : 0.0f;
                D2D1_RECT_F source{};
                if (sourceRect != nullptr)
                {
                    source = ToD2D(*sourceRect);
                }
                const D2D1_RECT_F destinationRect = ToD2D(destination);
                m_context->DrawBitmap(found->second.bitmap.Get(), &destinationRect, clamped, D2D1_INTERPOLATION_MODE_LINEAR,
                    sourceRect != nullptr ? &source : nullptr, nullptr);
                CountPrimitive(destination);
            }

            void ReleaseBitmap(uint64_t key) noexcept override
            {
                const auto found = m_bitmaps.find(key);
                if (found == m_bitmaps.end())
                {
                    return;
                }
                m_bitmapBytes -= static_cast<uint64_t>(found->second.width) * found->second.height * 4;
                ++m_churnDestroyed;
                m_bitmaps.erase(found);
            }

            void FillRoundedRectangleGradient(const RectF& rect, float radiusX, float radiusY, const LinearGradientDesc& gradient) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                ComPtr<ID2D1LinearGradientBrush> brush = GetGradientBrush(gradient);
                if (!brush)
                {
                    return;
                }
                if (radiusX > 0 && radiusY > 0)
                {
                    m_context->FillRoundedRectangle(D2D1::RoundedRect(ToD2D(rect), radiusX, radiusY), brush.Get());
                }
                else
                {
                    m_context->FillRectangle(ToD2D(rect), brush.Get());
                }
                if (IsOpaqueGradient(gradient))
                {
                    RecordOpaqueFill(rect, radiusX, radiusY);
                }
                CountPrimitive(rect);
            }

            void FillPathGradient(const PathData& path, const LinearGradientDesc& gradient) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                RectF bounds;
                ComPtr<ID2D1PathGeometry> geometry = GetPathGeometry(path, &bounds);
                if (!geometry)
                {
                    return;
                }
                ComPtr<ID2D1LinearGradientBrush> brush = GetGradientBrush(gradient);
                if (!brush)
                {
                    return;
                }
                m_context->FillGeometry(geometry.Get(), brush.Get());
                CountPrimitive(bounds);
            }

            void DrawRoundedRectangleShadow(const RectF& rect, float radiusX, float radiusY, float blurRadius, const PointF& offset, const ColorF& color) noexcept override
            {
                const float width = rect.right - rect.left;
                const float height = rect.bottom - rect.top;
                if (!m_frameActive || !(width > 0) || !(height > 0) || !(color.a > 0) || !std::isfinite(offset.x) ||
                    !std::isfinite(offset.y))
                {
                    return;
                }
                const float blur = blurRadius > 0 ? (std::min)(blurRadius, 2 * MaxEffectStandardDeviation) : 0.0f;
                const float margin = std::ceil(3 * blur / 2) + 1; // DIPs around the shadow shape
                const RectF bounds{ rect.left + offset.x - margin, rect.top + offset.y - margin,
                    rect.right + offset.x + margin, rect.bottom + offset.y + margin };

                ShadowKey key;
                key.width = width;
                key.height = height;
                key.radiusX = radiusX > 0 && radiusY > 0 ? radiusX : 0.0f;
                key.radiusY = radiusX > 0 && radiusY > 0 ? radiusY : 0.0f;
                key.blurRadius = blur;
                key.offsetX = offset.x;
                key.offsetY = offset.y;
                key.color = color;

                // Axis-aligned positive scale: rasterize at device scale and draw 1:1 at an integer device pixel, with
                // the subpixel remainder baked into the bitmap (quantized). Otherwise rasterize at DPI scale and resample.
                const Matrix3x2F& m = m_transform;
                const bool exact = m.m12 == 0 && m.m21 == 0 && m.m11 > 0 && m.m22 > 0;
                float deviceX = 0, deviceY = 0;
                if (exact)
                {
                    key.scaleX = m.m11 * m_dpiScale;
                    key.scaleY = m.m22 * m_dpiScale;
                    const float originX = (bounds.left * m.m11 + m.dx) * m_dpiScale;
                    const float originY = (bounds.top * m.m22 + m.dy) * m_dpiScale;
                    deviceX = std::floor(originX);
                    deviceY = std::floor(originY);
                    key.phaseX = static_cast<int32_t>(std::floor((originX - deviceX) * ShadowPhaseSteps + 0.5f));
                    key.phaseY = static_cast<int32_t>(std::floor((originY - deviceY) * ShadowPhaseSteps + 0.5f));
                }
                else
                {
                    key.scaleX = m_dpiScale;
                    key.scaleY = m_dpiScale;
                }

                ComPtr<ID2D1Bitmap1> bitmap;
                uint32_t pixelWidth = 0, pixelHeight = 0;
                if (FAILED(GetShadowBitmap(key, margin, &bitmap, &pixelWidth, &pixelHeight)))
                {
                    return;
                }

                if (exact)
                {
                    m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                    const D2D1_RECT_F destination = D2D1::RectF(deviceX / m_dpiScale, deviceY / m_dpiScale,
                        (deviceX + pixelWidth) / m_dpiScale, (deviceY + pixelHeight) / m_dpiScale);
                    m_context->DrawBitmap(bitmap.Get(), &destination, 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr, nullptr);
                    m_context->SetTransform(ToD2D(m_transform));
                }
                else
                {
                    const D2D1_RECT_F destination = D2D1::RectF(bounds.left, bounds.top,
                        bounds.left + pixelWidth / key.scaleX, bounds.top + pixelHeight / key.scaleY);
                    m_context->DrawBitmap(bitmap.Get(), &destination, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR, nullptr, nullptr);
                }
                CountPrimitive(bounds);
            }

            void BlurBackdrop(const RectF& rect, float radiusX, float radiusY, float blurRadius) noexcept override
            {
                // Inside a perspective layer the backdrop is not in the layer: skipped (reported by the walk).
                if (!m_frameActive || !(rect.right > rect.left) || !(rect.bottom > rect.top) || !(blurRadius > 0) || m_perspectiveDepth > 0 || m_inCachedLayer)
                {
                    return;
                }
                const float sigma = (std::min)(blurRadius / 2, MaxEffectStandardDeviation);
                const float inflate = 3 * sigma;
                const DeviceRect deviceBounds = ToDeviceBounds({ rect.left - inflate, rect.top - inflate,
                    rect.right + inflate, rect.bottom + inflate });
                const PixelRect region = ToPixelRect({ deviceBounds.left, deviceBounds.top, deviceBounds.right, deviceBounds.bottom },
                    m_width, m_height);
                const DeviceRect shapeDevice = ToDeviceBounds(rect);
                const PixelRect shapePixels = ToPixelRect({ shapeDevice.left, shapeDevice.top, shapeDevice.right, shapeDevice.bottom },
                    m_width, m_height);
                if (region.IsEmpty() || shapePixels.IsEmpty())
                {
                    return;
                }

                if (FAILED(EnsureBackdropResources(region.right - region.left, region.bottom - region.top)))
                {
                    return;
                }
                ID2D1CommandList* mask = GetBackdropMask(rect, radiusX, radiusY, region.left, region.top);
                if (mask == nullptr)
                {
                    return;
                }

                // Everything drawn so far must be in the texture before it is copied.
                HRESULT hr = m_context->Flush();
                if (FAILED(hr))
                {
                    HandleFailure(hr);
                    return;
                }
                const D3D11_BOX box{ region.left, region.top, 0, region.right, region.bottom, 1 };
                m_d3dContext->CopySubresourceRegion(m_backdropTexture.Get(), 0, 0, 0, 0, m_targetTexture.Get(), 0, &box);

                const float regionWidth = static_cast<float>(region.right - region.left) / m_dpiScale;
                const float regionHeight = static_cast<float>(region.bottom - region.top) / m_dpiScale;
                m_backdropCrop->SetValue(D2D1_CROP_PROP_RECT, D2D1::Vector4F(0, 0, regionWidth, regionHeight));
                m_backdropBlur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, sigma);
                m_backdropMasked->SetInput(1, mask);
                m_backdropHoled->SetInput(1, mask);

                ComPtr<ID2D1Image> output;
                m_backdropResult->GetOutput(&output);
                // Only the shape's device bounds can change; the rest of the region is copied back unchanged.
                const PixelRect drawn{ (std::max)(region.left, shapePixels.left), (std::max)(region.top, shapePixels.top),
                    (std::min)(region.right, shapePixels.right), (std::min)(region.bottom, shapePixels.bottom) };
                const D2D1_RECT_F imageRect = D2D1::RectF(
                    static_cast<float>(drawn.left - region.left) / m_dpiScale, static_cast<float>(drawn.top - region.top) / m_dpiScale,
                    static_cast<float>(drawn.right - region.left) / m_dpiScale, static_cast<float>(drawn.bottom - region.top) / m_dpiScale);
                m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                // The image rect's top-left lands at the target offset; BOUNDED copy leaves pixels outside it alone.
                m_context->DrawImage(output.Get(),
                    D2D1::Point2F(static_cast<float>(drawn.left) / m_dpiScale, static_cast<float>(drawn.top) / m_dpiScale), imageRect,
                    D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_BOUNDED_SOURCE_COPY);
                m_context->SetTransform(ToD2D(m_transform));
                m_backdropMasked->SetInput(1, nullptr);
                m_backdropHoled->SetInput(1, nullptr);

                // The blur can make opaque pixels translucent near the target's edges.
                ForgetOpaqueFills({ static_cast<float>(drawn.left), static_cast<float>(drawn.top),
                    static_cast<float>(drawn.right), static_cast<float>(drawn.bottom) });
                CountPrimitive(rect);
            }

            // ---- text ----
            // The rect is recorded (current transform, antialiased) into a command list and composited with MASK_INVERT;
            // the context's clips and layers apply as for any draw. One small command list per call (the caret).
            void InvertRectangle(const RectF& rect, const ColorF& color) noexcept override
            {
                if (!m_frameActive || !(rect.right > rect.left) || !(rect.bottom > rect.top) || !(color.a > 0))
                {
                    return;
                }
                ComPtr<ID2D1CommandList> shape;
                if (FAILED(RecordShape(ToD2D(rect), 0, 0, ToD2D(m_transform), &shape, ToD2D(color))))
                {
                    return;
                }
                m_context->SetTransform(D2D1::Matrix3x2F::Identity());
                m_context->DrawImage(shape.Get(), D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_MASK_INVERT);
                m_context->SetTransform(ToD2D(m_transform));
                ++m_churnDestroyed;
                CountPrimitive(rect);
            }

            HRESULT ScrollPixels(const RectF& rect, int32_t dx, int32_t dy) noexcept override
            {
                if (m_frameActive)
                {
                    return E_ILLEGAL_METHOD_CALL;
                }
                IFC_RETURN(CheckDevice());
                if (!m_targetTexture)
                {
                    return E_UNEXPECTED;
                }
                const PixelRect area = ToPixelRect(rect, m_width, m_height);
                if (area.IsEmpty() || (dx == 0 && dy == 0))
                {
                    return S_OK;
                }
                {
                    const HRESULT hr = CarryForwardBackBuffer();
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                }

                // Destination: area intersected with area moved by (dx, dy); everything else scrolls out of rect.
                const int64_t left = (std::max)(static_cast<int64_t>(area.left), static_cast<int64_t>(area.left) + dx);
                const int64_t top = (std::max)(static_cast<int64_t>(area.top), static_cast<int64_t>(area.top) + dy);
                const int64_t right = (std::min)(static_cast<int64_t>(area.right), static_cast<int64_t>(area.right) + dx);
                const int64_t bottom = (std::min)(static_cast<int64_t>(area.bottom), static_cast<int64_t>(area.bottom) + dy);
                if (right <= left || bottom <= top)
                {
                    return S_OK;
                }
                const PixelRect destination{ static_cast<uint32_t>(left), static_cast<uint32_t>(top),
                    static_cast<uint32_t>(right), static_cast<uint32_t>(bottom) };
                const D3D11_BOX sourceBox{ static_cast<UINT>(left - dx), static_cast<UINT>(top - dy), 0,
                    static_cast<UINT>(right - dx), static_cast<UINT>(bottom - dy), 1 };

                if (!m_scrollScratch)
                {
                    D3D11_TEXTURE2D_DESC desc{};
                    m_targetTexture->GetDesc(&desc);
                    desc.BindFlags = 0;
                    desc.MiscFlags = 0;
                    const HRESULT hr = m_device->CreateTexture2D(&desc, nullptr, &m_scrollScratch);
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                    ++m_counters.scratchSurfacesCreated;
                    ++m_churnCreated;
                }

                // One copy cannot overlap its source, so go through the scratch texture at the same coordinates.
                // Both copies stay on the device: GPU-local on hardware, a memcpy inside WARP.
                m_d3dContext->CopySubresourceRegion(m_scrollScratch.Get(), 0, sourceBox.left, sourceBox.top, 0,
                    m_targetTexture.Get(), 0, &sourceBox);
                m_d3dContext->CopySubresourceRegion(m_targetTexture.Get(), 0, destination.left, destination.top, 0,
                    m_scrollScratch.Get(), 0, &sourceBox);

                AddPendingScrollRect(destination);
                return S_OK;
            }

            HRESULT EndFrame(_Out_ FrameStats* stats) noexcept override
            {
                if (stats != nullptr)
                {
                    *stats = {};
                }
                if (!m_frameActive)
                {
                    return m_lost ? m_lostHr : E_ILLEGAL_METHOD_CALL;
                }

                EndCachedLayer();
                EndCachedLayerBatch();
                UnwindStack();
                PopDamageClip();
                m_frameActive = false;
                m_lastFrameMs = GetTickCount64();
                m_trimmed = false;
                const auto qpcUs = []() noexcept
                {
                    LARGE_INTEGER now{};
                    LARGE_INTEGER frequency{};
                    QueryPerformanceCounter(&now);
                    QueryPerformanceFrequency(&frequency);
                    return now.QuadPart * 1000000 / frequency.QuadPart;
                };
                const int64_t endDrawStart = qpcUs();
                HRESULT hr = m_context->EndDraw();
                const int64_t endDrawEnd = qpcUs();
                m_stats.endDrawUs = static_cast<uint32_t>(endDrawEnd - endDrawStart);
                m_stats.presentUs = 0;
                // ---- clips3d ----
                if (SUCCEEDED(hr) && FAILED(m_perspectiveHr) && IsDeviceLoss(m_perspectiveHr))
                {
                    hr = m_perspectiveHr;
                }
                ReleaseUnusedPerspectiveSlots();
                if (SUCCEEDED(hr) && m_swapChain)
                {
                    const int64_t presentStart = qpcUs();
                    hr = PresentDamage();
                    m_stats.presentUs = static_cast<uint32_t>(qpcUs() - presentStart);
                }
                if (m_profileGpu)
                {
                    m_profiler.EndPaint(m_d3dContext.Get());
                }
                if (SUCCEEDED(hr))
                {
                    m_forceFullDamage = false;
                }
                EmitChurn();
                if (stats != nullptr)
                {
                    *stats = m_stats;
                }
                if (FAILED(hr))
                {
                    IFC_RETURN(HandleFailure(hr));
                }
                return S_OK;
            }

            HRESULT ReadPixels(_Out_writes_bytes_(bufferSize) uint8_t* buffer, uint32_t stride, uint32_t bufferSize) noexcept override
            {
                if (buffer == nullptr)
                {
                    return E_POINTER;
                }
                const uint64_t rowBytes = static_cast<uint64_t>(m_width) * 4;
                if (stride < rowBytes || bufferSize < static_cast<uint64_t>(stride) * (m_height - 1) + rowBytes)
                {
                    return E_INVALIDARG;
                }
                if (m_frameActive)
                {
                    return E_ILLEGAL_METHOD_CALL;
                }
                IFC_RETURN(CheckDevice());

                HRESULT hr = CarryForwardBackBuffer();
                if (FAILED(hr))
                {
                    IFC_RETURN(HandleFailure(hr));
                }
                if (!m_staging)
                {
                    D3D11_TEXTURE2D_DESC desc{};
                    m_targetTexture->GetDesc(&desc);
                    desc.Usage = D3D11_USAGE_STAGING;
                    desc.BindFlags = 0;
                    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                    desc.MiscFlags = 0;
                    hr = m_device->CreateTexture2D(&desc, nullptr, &m_staging);
                    if (FAILED(hr))
                    {
                        IFC_RETURN(HandleFailure(hr));
                    }
                    ++m_churnCreated;
                }

                m_d3dContext->CopyResource(m_staging.Get(), m_targetTexture.Get());
                D3D11_MAPPED_SUBRESOURCE mapped{};
                hr = m_d3dContext->Map(m_staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
                if (FAILED(hr))
                {
                    IFC_RETURN(HandleFailure(hr));
                }
                const uint8_t* source = static_cast<const uint8_t*>(mapped.pData);
                for (uint32_t y = 0; y < m_height; ++y)
                {
                    memcpy(buffer + static_cast<size_t>(y) * stride, source + static_cast<size_t>(y) * mapped.RowPitch, static_cast<size_t>(rowBytes));
                }
                m_d3dContext->Unmap(m_staging.Get(), 0);
                return S_OK;
            }

            // Opt-in (WINUI_IMMEDIATE_TRIM_IDLE=ms): once the island has not painted for that long, drop the full-size
            // scratch textures and D2D's internal caches, and let the driver release its pooled allocations.
            uint32_t TrimTransientResources(uint64_t nowMs) noexcept override
            {
                static const uint32_t idleMs = []() noexcept
                {
                    wchar_t value[16]{};
                    const DWORD length = GetEnvironmentVariableW(L"WINUI_IMMEDIATE_TRIM_IDLE", value, ARRAYSIZE(value));
                    return (length > 0 && length < ARRAYSIZE(value)) ? static_cast<uint32_t>(wcstoul(value, nullptr, 10)) : 0u;
                }();
                if (idleMs == 0 || m_trimmed || m_frameActive || m_lost || m_lastFrameMs == 0)
                {
                    return 0;
                }
                const uint64_t idle = nowMs - m_lastFrameMs;
                if (idle < idleMs)
                {
                    return static_cast<uint32_t>(idleMs - idle);
                }
                m_churnDestroyed += (m_staging ? 1 : 0) + (m_scrollScratch ? 1 : 0);
                m_staging.Reset();
                m_scrollScratch.Reset();
                if (m_atlasScratch)
                {
                    m_atlasScratch.Reset();
                    m_cachedLayerBytes -= static_cast<uint64_t>(AtlasScratchSize) * AtlasScratchSize * 4;
                }
                m_spriteBatch.Reset();
                m_d2dDevice->ClearResources(0);
                m_d3dContext->ClearState();
                m_d3dContext->Flush();
                ComPtr<IDXGIDevice3> dxgiDevice;
                if (SUCCEEDED(m_device.As(&dxgiDevice)))
                {
                    dxgiDevice->Trim();
                }
                m_trimmed = true;
                return 0;
            }

            ResourceInventory GetResourceInventory() const noexcept override
            {
                ResourceInventory inventory;
                const uint64_t targetBytes = static_cast<uint64_t>(m_width) * m_height * 4;
                // An attached swap chain's buffers are the target; they belong to the swap chain, not the painter.
                inventory.surfaceBytes = (m_targetTexture && !m_swapChain ? targetBytes : 0) + (m_staging ? targetBytes : 0) +
                    (m_scrollScratch ? targetBytes : 0) + static_cast<uint64_t>(m_backdropWidth) * m_backdropHeight * 4;
                for (const PerspectiveSlot& slot : m_perspectiveSlots)
                {
                    inventory.surfaceBytes += slot.bitmap ? static_cast<uint64_t>(slot.width) * slot.height * 4 : 0;
                }
                inventory.surfaceBytes += m_cachedLayerBytes;
                const uint32_t brushes = (m_brush ? 1 : 0) + (m_auxBrush ? 1 : 0);
                const uint32_t bitmaps = static_cast<uint32_t>(m_bitmaps.size());
                const uint32_t effects = (m_shadowEffect ? 1 : 0) + (m_backdropCrop ? 5 : 0);
                inventory.cachedObjectCount = brushes + m_textFormatCount + m_damageGeometryObjects + m_clipGeometryCount +
                    m_pathGeometryCount + bitmaps + m_gradientCount * 2 + m_shadowCount + effects + m_backdropMaskCount;
                inventory.cacheBytes = brushes * BrushBytesEstimate + m_textFormatCount * TextFormatBytesEstimate +
                    (static_cast<uint64_t>(m_damageGeometryObjects) + m_clipGeometryCount + m_pathGeometryCount) * GeometryBytesEstimate +
                    m_bitmapBytes + m_gradientCount * GradientBytesEstimate + m_shadowBytes + effects * EffectBytesEstimate +
                    m_backdropMaskCount * CommandListBytesEstimate;
                // ---- shapes: gradient stop collections with their brushes, stroke styles ----
                uint32_t shapeObjects = m_strokeStyleCount + (m_uncachedStrokeStyle ? 1 : 0);
                for (uint32_t i = 0; i < m_shapeGradientCount; ++i)
                {
                    shapeObjects += 1 + (m_shapeGradients[i].linear ? 1 : 0) + (m_shapeGradients[i].radial ? 1 : 0);
                }
                inventory.cachedObjectCount += shapeObjects;
                inventory.cacheBytes += m_shapeGradientCount * GradientBytesEstimate + (m_strokeStyleCount + (m_uncachedStrokeStyle ? 1 : 0)) * BrushBytesEstimate;
                inventory.uploadBytesThisFrame = m_uploadBytes;
                return inventory;
            }

            HRESULT SetPresentationSwapChain(_In_opt_ IDXGISwapChain1* swapChain) noexcept override
            {
                if (m_frameActive)
                {
                    return E_ILLEGAL_METHOD_CALL;
                }
                if (swapChain == nullptr)
                {
                    return m_swapChain ? DetachSwapChain() : S_OK;
                }

                ComPtr<ID3D11Device> swapChainDevice;
                ComPtr<IUnknown> swapChainIdentity;
                ComPtr<IUnknown> painterIdentity;
                DXGI_SWAP_CHAIN_DESC1 desc{};
                if (FAILED(swapChain->GetDevice(IID_PPV_ARGS(&swapChainDevice))) ||
                    FAILED(swapChainDevice.As(&swapChainIdentity)) ||
                    FAILED(m_device.As(&painterIdentity)) ||
                    swapChainIdentity.Get() != painterIdentity.Get() ||
                    FAILED(swapChain->GetDesc1(&desc)) ||
                    desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM)
                {
                    return E_INVALIDARG;
                }
                IFC_RETURN(CheckDevice());

                // Draw straight into the swap chain's back buffer: no painter-owned full-size target.
                ReleaseTarget();
                m_backBufferStale = false;
                m_staleValid = 0;
                m_swapChain = swapChain;
                HRESULT hr = S_OK;
                if (desc.Width != m_width || desc.Height != m_height)
                {
                    hr = ResizeSwapChain();
                }
                if (SUCCEEDED(hr))
                {
                    hr = CreateTarget();
                }
                if (FAILED(hr))
                {
                    m_swapChain.Reset();
                    ReleaseTarget();
                    IGNOREHR(CreateTarget());
                    IFC_RETURN(HandleFailure(hr));
                }
                m_forceFullDamage = true;
                return S_OK;
            }

            // ---- shapes (F1 shapes and strokes, F2 brushes) ----

            void FillRoundedRectangleBrush(const RectF& rect, float radiusX, float radiusY, const BrushDesc& brush) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                ComPtr<ID2D1Brush> d2dBrush = GetShapeBrush(brush);
                if (!d2dBrush)
                {
                    return;
                }
                if (radiusX > 0 && radiusY > 0)
                {
                    m_context->FillRoundedRectangle(D2D1::RoundedRect(ToD2D(rect), radiusX, radiusY), d2dBrush.Get());
                }
                else
                {
                    m_context->FillRectangle(ToD2D(rect), d2dBrush.Get());
                }
                if (IsOpaqueShapeBrush(brush))
                {
                    RecordOpaqueFill(rect, radiusX, radiusY);
                }
                CountPrimitive(rect);
            }

            void FillPathBrush(const PathData& path, const BrushDesc& brush) noexcept override
            {
                if (!m_frameActive)
                {
                    return;
                }
                RectF bounds;
                ComPtr<ID2D1PathGeometry> geometry = GetPathGeometry(path, &bounds);
                ComPtr<ID2D1Brush> d2dBrush = geometry ? GetShapeBrush(brush) : nullptr;
                if (!d2dBrush)
                {
                    return;
                }
                m_context->FillGeometry(geometry.Get(), d2dBrush.Get());
                CountPrimitive(bounds);
            }

            ComPtr<ID2D1PathGeometry> CreateBezierEllipse(const D2D1_ELLIPSE& e) noexcept
            {
                constexpr float k = 0.5522847498f;
                const float cx = e.point.x, cy = e.point.y, rx = e.radiusX, ry = e.radiusY;
                ComPtr<ID2D1PathGeometry> geometry;
                ComPtr<ID2D1GeometrySink> sink;
                if (FAILED(m_factory->CreatePathGeometry(&geometry)) || FAILED(geometry->Open(&sink)))
                {
                    return nullptr;
                }
                sink->BeginFigure(D2D1::Point2F(cx + rx, cy), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx + rx, cy + k * ry), D2D1::Point2F(cx + k * rx, cy + ry), D2D1::Point2F(cx, cy + ry)));
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx - k * rx, cy + ry), D2D1::Point2F(cx - rx, cy + k * ry), D2D1::Point2F(cx - rx, cy)));
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx - rx, cy - k * ry), D2D1::Point2F(cx - k * rx, cy - ry), D2D1::Point2F(cx, cy - ry)));
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx + k * rx, cy - ry), D2D1::Point2F(cx + rx, cy - k * ry), D2D1::Point2F(cx + rx, cy)));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                return SUCCEEDED(sink->Close()) ? geometry : nullptr;
            }

            void StrokeRoundedRectangleBrush(const RectF& rect, float radiusX, float radiusY, float thickness, const BrushDesc& brush,
                _In_opt_ const StrokeStyleDesc* style) noexcept override
            {
                if (!m_frameActive || !(thickness > 0))
                {
                    return;
                }
                ComPtr<ID2D1Brush> d2dBrush = GetShapeBrush(brush);
                if (!d2dBrush)
                {
                    return;
                }
                ID2D1StrokeStyle* strokeStyle = GetStrokeStyle(style, thickness);
                const float width = rect.right - rect.left, height = rect.bottom - rect.top;
                if (radiusX > 0 && radiusY > 0 && radiusX * 2 >= width && radiusY * 2 >= height)
                {
                    const D2D1_ELLIPSE ellipse = D2D1::Ellipse(D2D1::Point2F((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2), width / 2, height / 2);
                    ComPtr<ID2D1PathGeometry> bezierEllipse = style != nullptr && style->dashCount > 0 ? CreateBezierEllipse(ellipse) : nullptr;
                    if (bezierEllipse)
                    {
                        // Dashes follow the four-Bezier outline Composition strokes (from the rightmost point,
                        // clockwise): D2D's analytic ellipse distributes dash lengths slightly differently.
                        m_context->DrawGeometry(bezierEllipse.Get(), d2dBrush.Get(), thickness, strokeStyle);
                    }
                    else
                    {
                        // An ellipse geometry (like Composition's ellipse), so a dash pattern starts at the rightmost point.
                        m_context->DrawEllipse(ellipse, d2dBrush.Get(), thickness, strokeStyle);
                    }
                }
                else if (radiusX > 0 && radiusY > 0)
                {
                    m_context->DrawRoundedRectangle(D2D1::RoundedRect(ToD2D(rect), radiusX, radiusY), d2dBrush.Get(), thickness, strokeStyle);
                }
                else
                {
                    m_context->DrawRectangle(ToD2D(rect), d2dBrush.Get(), thickness, strokeStyle);
                }
                CountPrimitive(InflateStroke(rect, thickness, style));
            }

            void StrokePathBrush(const PathData& path, float thickness, const BrushDesc& brush, _In_opt_ const StrokeStyleDesc* style) noexcept override
            {
                if (!m_frameActive || !(thickness > 0))
                {
                    return;
                }
                RectF bounds;
                ComPtr<ID2D1PathGeometry> geometry = GetPathGeometry(path, &bounds);
                ComPtr<ID2D1Brush> d2dBrush = geometry ? GetShapeBrush(brush) : nullptr;
                if (!d2dBrush)
                {
                    return;
                }
                m_context->DrawGeometry(geometry.Get(), d2dBrush.Get(), thickness, GetStrokeStyle(style, thickness));
                CountPrimitive(InflateStroke(bounds, thickness, style));
            }

            void DrawGlyphRunBrush(const GlyphRunDesc& run, const BrushDesc& brush) noexcept override
            {
                if (!m_frameActive || run.fontFace == nullptr || !(run.fontEmSize > 0) || run.glyphCount == 0 ||
                    run.glyphIndices == nullptr || run.glyphAdvances == nullptr)
                {
                    return;
                }
                ComPtr<ID2D1Brush> d2dBrush = GetShapeBrush(brush);
                if (!d2dBrush)
                {
                    return;
                }
                DWRITE_GLYPH_RUN glyphRun{};
                glyphRun.fontFace = run.fontFace;
                glyphRun.fontEmSize = run.fontEmSize;
                glyphRun.glyphCount = run.glyphCount;
                glyphRun.glyphIndices = run.glyphIndices;
                glyphRun.glyphAdvances = run.glyphAdvances;
                glyphRun.glyphOffsets = reinterpret_cast<const DWRITE_GLYPH_OFFSET*>(run.glyphOffsets);
                glyphRun.bidiLevel = run.bidiLevel;
                m_context->DrawGlyphRun(D2D1::Point2F(run.baselineOrigin.x, run.baselineOrigin.y), &glyphRun, d2dBrush.Get(),
                    DWRITE_MEASURING_MODE_NATURAL);

                float advance = 0;
                for (uint32_t i = 0; i < run.glyphCount; ++i)
                {
                    advance += run.glyphAdvances[i];
                }
                const float x = run.baselineOrigin.x;
                const bool rightToLeft = (run.bidiLevel & 1) != 0;
                CountPrimitive({ rightToLeft ? x - advance : x, run.baselineOrigin.y - run.fontEmSize,
                    rightToLeft ? x : x + advance, run.baselineOrigin.y + run.fontEmSize / 2 });
            }

            // Back to an offscreen target, keeping the last frame so "outside the damage keeps the previous frame" holds.
            HRESULT DetachSwapChain() noexcept
            {
                IGNOREHR(CarryForwardBackBuffer());
                m_backBufferStale = false;
                ComPtr<ID3D11Texture2D> current = m_targetTexture;
                ReleaseTarget();
                m_swapChain.Reset();
                HRESULT hr = CreateTarget();
                if (SUCCEEDED(hr) && current)
                {
                    m_d3dContext->CopyResource(m_targetTexture.Get(), current.Get());
                }
                return FAILED(hr) ? HandleFailure(hr) : S_OK;
            }

        private:
            HRESULT CreateTarget() noexcept
            {
                if (m_swapChain)
                {
                    // Flip model on D3D11: this reference always names the current back buffer across Present calls.
                    IFC_RETURN(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&m_targetTexture)));
                }
                else
                {
                    D3D11_TEXTURE2D_DESC desc{};
                    desc.Width = m_width;
                    desc.Height = m_height;
                    desc.MipLevels = 1;
                    desc.ArraySize = 1;
                    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                    desc.SampleDesc.Count = 1;
                    desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                    IFC_RETURN(m_device->CreateTexture2D(&desc, nullptr, &m_targetTexture));
                    ++m_churnCreated;
                }

                ComPtr<IDXGISurface> surface;
                IFC_RETURN(m_targetTexture.As(&surface));
                const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
                    D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                    96.0f * m_dpiScale, 96.0f * m_dpiScale);
                IFC_RETURN(m_context->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &m_targetBitmap));
                ++m_counters.targetBitmapsCreated;
                ++m_churnCreated;
                m_context->SetTarget(m_targetBitmap.Get());
                return S_OK;
            }

            void ReleaseTarget() noexcept
            {
                m_context->SetTarget(nullptr);
                m_churnDestroyed += (m_targetBitmap ? 1 : 0) + (m_targetTexture && !m_swapChain ? 1 : 0) + (m_staging ? 1 : 0) + (m_scrollScratch ? 1 : 0);
                m_targetBitmap.Reset();
                m_targetTexture.Reset();
                m_staging.Reset();
                m_scrollScratch.Reset();
                ReleaseBackdrop();
                m_perspectiveUsed = 0;
                ReleaseUnusedPerspectiveSlots();
            }

            // ---- clips3d ----
            // Perspective layers keep their target-sized bitmap only while every frame uses them.
            void ReleaseUnusedPerspectiveSlots() noexcept
            {
                for (uint32_t i = 0; i < MaxPerspectiveDepth; ++i)
                {
                    if ((m_perspectiveUsed & (1u << i)) == 0 && m_perspectiveSlots[i].bitmap)
                    {
                        m_perspectiveSlots[i].bitmap.Reset();
                        ++m_churnDestroyed;
                    }
                }
            }

            HRESULT ResizeSwapChain() noexcept
            {
                m_backBufferStale = false; // contents are discarded; the next frame is fully damaged
                m_staleValid = 0;
                m_d3dContext->Flush(); // drop deferred references to the old back buffers
                DXGI_SWAP_CHAIN_DESC1 desc{};
                IFC_RETURN(m_swapChain->GetDesc1(&desc));
                IFC_RETURN(m_swapChain->ResizeBuffers(0, m_width, m_height, DXGI_FORMAT_UNKNOWN, desc.Flags));
                return S_OK;
            }

            // Flip model copies the previous frame into the back buffer only at the next Present, so before the back
            // buffer is drawn, scrolled, or read, bring forward what the last Present changed from the front buffer.
            HRESULT CarryForwardBackBuffer() noexcept
            {
                if (!m_swapChain || !m_backBufferStale)
                {
                    return S_OK;
                }
                DXGI_SWAP_CHAIN_DESC1 desc{};
                IFC_RETURN(m_swapChain->GetDesc1(&desc));
                ComPtr<ID3D11Texture2D> front;
                IFC_RETURN(m_swapChain->GetBuffer(desc.BufferCount - 1, IID_PPV_ARGS(&front)));
                const uint32_t needed = (std::min)(desc.BufferCount > 1 ? desc.BufferCount - 1 : 1u, MaxStaleHistory);
                bool full = m_staleValid < needed || desc.BufferCount - 1 > MaxStaleHistory;
                for (uint32_t h = 0; !full && h < needed; ++h)
                {
                    full = m_stale[h].full;
                }
                if (full)
                {
                    m_d3dContext->CopyResource(m_targetTexture.Get(), front.Get());
                }
                else
                {
                    for (uint32_t h = 0; h < needed; ++h)
                    {
                        for (uint32_t i = 0; i < m_stale[h].count; ++i)
                        {
                            const PixelRect& rect = m_stale[h].rects[i];
                            const D3D11_BOX box{ rect.left, rect.top, 0, rect.right, rect.bottom, 1 };
                            m_d3dContext->CopySubresourceRegion(m_targetTexture.Get(), 0, rect.left, rect.top, 0, front.Get(), 0, &box);
                        }
                    }
                }
                m_backBufferStale = false;
                return S_OK;
            }

            // The frame was drawn straight into the back buffer: present it with the damage as dirty rects.
            HRESULT PresentDamage() noexcept
            {
                if (m_damageCount == 0 && m_frameScrollCount == 0)
                {
                    return S_OK;
                }

                RECT dirty[MaxDamageRects + MaxScrollRects];
                uint32_t dirtyCount = 0;
                uint64_t copyBytes = 0;
                const auto addDirty = [&](const PixelRect& rect)
                {
                    dirty[dirtyCount++] = RECT{ static_cast<LONG>(rect.left), static_cast<LONG>(rect.top), static_cast<LONG>(rect.right), static_cast<LONG>(rect.bottom) };
                    copyBytes += rect.Area() * 4;
                };
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    addDirty(m_damage[i]);
                }
                // Areas moved by ScrollPixels are presented without being repainted (a full-damage frame covers them).
                if (!m_frameFullDamage)
                {
                    for (uint32_t i = 0; i < m_frameScrollCount; ++i)
                    {
                        addDirty(m_frameScrollRects[i]);
                    }
                }

                // Outside the dirty rects, flip-model Present1 carries the previous frame forward into the new buffer.
                DXGI_PRESENT_PARAMETERS parameters{};
                if (!m_frameFullDamage)
                {
                    parameters.DirtyRectsCount = dirtyCount;
                    parameters.pDirtyRects = dirty;
                }
                IFC_RETURN(m_swapChain->Present1(0, 0, &parameters));

                // The new back buffer holds an older frame until the next Present; remember what to bring forward.
                for (uint32_t h = MaxStaleHistory - 1; h > 0; --h)
                {
                    m_stale[h] = m_stale[h - 1];
                }
                StaleSet& newest = m_stale[0];
                newest.full = m_frameFullDamage;
                newest.count = 0;
                for (uint32_t i = 0; !newest.full && i < dirtyCount; ++i)
                {
                    newest.rects[newest.count++] = PixelRect{ static_cast<uint32_t>(dirty[i].left), static_cast<uint32_t>(dirty[i].top),
                        static_cast<uint32_t>(dirty[i].right), static_cast<uint32_t>(dirty[i].bottom) };
                }
                m_staleValid = (std::min)(m_staleValid + 1, MaxStaleHistory);
                m_backBufferStale = true;

                m_presentCopyBytes = copyBytes;
                m_uploadBytes += m_identity.isWarp ? copyBytes : 0;
                return S_OK;
            }

            void ComputeDamage(_In_reads_opt_(count) const RectF* rects, uint32_t count) noexcept
            {
                m_damageCount = 0;
                m_damageBounds = {};
                m_frameFullDamage = m_forceFullDamage || rects == nullptr || count == 0;
                if (m_frameFullDamage)
                {
                    m_damage[0] = PixelRect{ 0, 0, m_width, m_height };
                    m_damageCount = 1;
                }
                else
                {
                    for (uint32_t i = 0; i < count; ++i)
                    {
                        const PixelRect rect = ToPixelRect(rects[i], m_width, m_height);
                        if (rect.IsEmpty())
                        {
                            continue;
                        }
                        if (m_damageCount == MaxDamageRects)
                        {
                            // Too many rects for one mask: merge everything into the bounding box.
                            PixelRect bounds = m_damage[0];
                            for (uint32_t j = 1; j < m_damageCount; ++j)
                            {
                                bounds = Union(bounds, m_damage[j]);
                            }
                            for (uint32_t j = i; j < count; ++j)
                            {
                                const PixelRect more = ToPixelRect(rects[j], m_width, m_height);
                                if (!more.IsEmpty())
                                {
                                    bounds = Union(bounds, more);
                                }
                            }
                            m_damage[0] = bounds;
                            m_damageCount = 1;
                            break;
                        }
                        m_damage[m_damageCount++] = rect;
                    }
                }

                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    m_damageBounds = i == 0 ? m_damage[0] : Union(m_damageBounds, m_damage[i]);
                    m_stats.damagedPixels += m_damage[i].Area();
                }
                m_stats.damageRectCount = m_damageCount;
            }

            static PixelRect Union(const PixelRect& a, const PixelRect& b) noexcept
            {
                return PixelRect{ (std::min)(a.left, b.left), (std::min)(a.top, b.top), (std::max)(a.right, b.right), (std::max)(a.bottom, b.bottom) };
            }

            D2D1_RECT_F ToDips(const PixelRect& rect) const noexcept
            {
                return D2D1::RectF(static_cast<float>(rect.left) / m_dpiScale, static_cast<float>(rect.top) / m_dpiScale,
                    static_cast<float>(rect.right) / m_dpiScale, static_cast<float>(rect.bottom) / m_dpiScale);
            }

            HRESULT EnsureDamageGeometry() noexcept
            {
                if (m_damageGeometry && m_damageGeometryRectCount == m_damageCount)
                {
                    bool same = true;
                    for (uint32_t i = 0; i < m_damageCount && same; ++i)
                    {
                        same = m_damageGeometryRects[i] == m_damage[i];
                    }
                    if (same)
                    {
                        return S_OK;
                    }
                }
                ResetDamageGeometry();

                ComPtr<ID2D1RectangleGeometry> rectangles[MaxDamageRects];
                ID2D1Geometry* geometries[MaxDamageRects]{};
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    IFC_RETURN(m_factory->CreateRectangleGeometry(ToDips(m_damage[i]), &rectangles[i]));
                    geometries[i] = rectangles[i].Get();
                    ++m_counters.geometriesCreated;
                    ++m_churnCreated;
                }
                IFC_RETURN(m_factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, geometries, m_damageCount, &m_damageGeometry));
                ++m_counters.geometriesCreated;
                ++m_churnCreated;
                m_damageGeometryObjects = m_damageCount + 1;
                m_damageGeometryRectCount = m_damageCount;
                for (uint32_t i = 0; i < m_damageCount; ++i)
                {
                    m_damageGeometryRects[i] = m_damage[i];
                }
                return S_OK;
            }

            void ResetDamageGeometry() noexcept
            {
                m_churnDestroyed += m_damageGeometryObjects;
                m_damageGeometry.Reset();
                m_damageGeometryObjects = 0;
                m_damageGeometryRectCount = 0;
            }

            // Expects an identity transform.
            void PushDamageClip() noexcept
            {
                m_damageUsesLayer = m_damageCount > 1;
                if (m_damageUsesLayer)
                {
                    const D2D1_LAYER_PARAMETERS1 parameters = D2D1::LayerParameters1(D2D1::InfiniteRect(), m_damageGeometry.Get(),
                        D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), 1.0f, nullptr, D2D1_LAYER_OPTIONS1_NONE);
                    m_context->PushLayer(&parameters, nullptr);
                }
                else
                {
                    // m_damage[0] is empty when all damage fell outside the target: everything is clipped away.
                    const PixelRect rect = m_damageCount == 1 ? m_damage[0] : PixelRect{};
                    m_context->PushAxisAlignedClip(ToDips(rect), D2D1_ANTIALIAS_MODE_ALIASED);
                }
            }

            void PopDamageClip() noexcept
            {
                if (m_damageUsesLayer)
                {
                    m_context->PopLayer();
                }
                else
                {
                    m_context->PopAxisAlignedClip();
                }
            }

            void PopEntry(StackEntry expected) noexcept
            {
                if (!m_frameActive)
                {
                    return;
                }
                if (m_overflowDepth > 0)
                {
                    --m_overflowDepth;
                    return;
                }
                if (m_depth == 0 || m_stack[m_depth - 1] != expected)
                {
                    return; // unbalanced pop; ignored rather than corrupting D2D's stack
                }
                --m_depth;
                if (expected == StackEntry::Perspective)
                {
                    EndPerspective();
                    return;
                }
                m_clipState = m_savedClipStates[m_depth];
                if (expected == StackEntry::Layer || expected == StackEntry::RoundedClip || expected == StackEntry::GeometryClip)
                {
                    const uint8_t skip = m_layerSkip[m_depth];
                    m_layerSkip[m_depth] = 0;
                    if (skip != 0)
                    {
                        if (skip == 2)
                        {
                            m_context->PopAxisAlignedClip();
                        }
                        return;
                    }
                }
                if (expected == StackEntry::Clip || expected == StackEntry::PerspectiveFailed)
                {
                    m_context->PopAxisAlignedClip();
                }
                else
                {
                    m_context->PopLayer();
                }
            }

            void UnwindStack() noexcept
            {
                m_overflowDepth = 0;
                while (m_depth > 0)
                {
                    PopEntry(m_stack[m_depth - 1]);
                }
            }

            // Overdraw estimate: the primitive's transformed bounds, in pixels, clipped to the damage bounds.
            void CountPrimitive(const RectF& rect) noexcept
            {
                ++m_stats.primitiveCount;
                const Matrix3x2F& m = m_transform;
                const float xs[] = { rect.left, rect.right };
                const float ys[] = { rect.top, rect.bottom };
                double minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY;
                for (const float x : xs)
                {
                    for (const float y : ys)
                    {
                        const double px = (static_cast<double>(x) * m.m11 + static_cast<double>(y) * m.m21 + m.dx) * m_dpiScale;
                        const double py = (static_cast<double>(x) * m.m12 + static_cast<double>(y) * m.m22 + m.dy) * m_dpiScale;
                        minX = std::fmin(minX, px);
                        maxX = std::fmax(maxX, px);
                        minY = std::fmin(minY, py);
                        maxY = std::fmax(maxY, py);
                    }
                }
                minX = std::fmax(minX, m_damageBounds.left);
                minY = std::fmax(minY, m_damageBounds.top);
                maxX = std::fmin(maxX, m_damageBounds.right);
                maxY = std::fmin(maxY, m_damageBounds.bottom);
                if (maxX > minX && maxY > minY)
                {
                    m_stats.paintedPixels += static_cast<uint64_t>((maxX - minX) * (maxY - minY) + 0.5);
                }
            }

            ComPtr<IDWriteTextFormat> GetTextFormat(const TextStyle& style) noexcept
            {
                const wchar_t* family = style.fontFamily != nullptr && style.fontFamily[0] != L'\0' ? style.fontFamily : L"Segoe UI";
                if (!(style.fontSize > 0))
                {
                    return nullptr;
                }
                const uint32_t weight = style.fontWeight < 1 ? 1 : (style.fontWeight > 999 ? 999 : style.fontWeight);
                const bool cacheable = wcsnlen(family, MaxFamilyLength) < MaxFamilyLength;
                if (cacheable)
                {
                    for (uint32_t i = 0; i < m_textFormatCount; ++i)
                    {
                        const TextFormatEntry& entry = m_textFormats[i];
                        if (entry.size == style.fontSize && entry.weight == weight && wcscmp(entry.family, family) == 0)
                        {
                            return entry.format;
                        }
                    }
                }

                ComPtr<IDWriteTextFormat> format;
                if (FAILED(m_dwriteFactory->CreateTextFormat(family, nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, style.fontSize, L"en-us", &format)))
                {
                    return nullptr;
                }
                ++m_counters.textFormatsCreated;
                ++m_churnCreated;
                if (!cacheable)
                {
                    ++m_churnDestroyed; // used for this call only
                    return format;
                }

                uint32_t slot = m_textFormatCount;
                if (slot == MaxTextFormats)
                {
                    slot = m_nextTextFormatEviction;
                    m_nextTextFormatEviction = (m_nextTextFormatEviction + 1) % MaxTextFormats;
                    ++m_churnDestroyed;
                }
                else
                {
                    ++m_textFormatCount;
                }
                TextFormatEntry& entry = m_textFormats[slot];
                wcscpy_s(entry.family, family);
                entry.size = style.fontSize;
                entry.weight = weight;
                entry.format = format;
                return format;
            }

            // Rounded-clip masks, cached by rect and radii (LRU). Returns nullptr only if creation fails.
            ID2D1Geometry* GetClipGeometry(const RectF& rect, float radiusX, float radiusY) noexcept
            {
                const float rx = radiusX > 0 ? radiusX : 0.0f;
                const float ry = radiusY > 0 ? radiusY : 0.0f;
                ++m_cacheTick;
                for (uint32_t i = 0; i < m_clipGeometryCount; ++i)
                {
                    ClipGeometryEntry& entry = m_clipGeometries[i];
                    if (entry.rect.left == rect.left && entry.rect.top == rect.top && entry.rect.right == rect.right &&
                        entry.rect.bottom == rect.bottom && entry.radiusX == rx && entry.radiusY == ry)
                    {
                        entry.lastUse = m_cacheTick;
                        return entry.geometry.Get();
                    }
                }

                ComPtr<ID2D1RoundedRectangleGeometry> geometry;
                if (FAILED(m_factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect(ToD2D(rect), rx, ry), &geometry)))
                {
                    return nullptr;
                }
                ++m_counters.geometriesCreated;
                ++m_churnCreated;

                uint32_t slot = m_clipGeometryCount;
                if (slot == MaxClipGeometries)
                {
                    slot = 0;
                    for (uint32_t i = 1; i < MaxClipGeometries; ++i)
                    {
                        slot = m_clipGeometries[i].lastUse < m_clipGeometries[slot].lastUse ? i : slot;
                    }
                    ++m_churnDestroyed; // D2D keeps it alive while a pushed layer still references it
                }
                else
                {
                    ++m_clipGeometryCount;
                }
                ClipGeometryEntry& entry = m_clipGeometries[slot];
                entry.rect = rect;
                entry.radiusX = rx;
                entry.radiusY = ry;
                entry.lastUse = m_cacheTick;
                entry.geometry = geometry;
                return entry.geometry.Get();
            }

            // Path geometries: cached by (cacheKey, fill mode) when cacheKey != 0 (LRU), built per call otherwise.
            ComPtr<ID2D1PathGeometry> GetPathGeometry(const PathData& path, _Out_ RectF* bounds) noexcept
            {
                *bounds = {};
                ++m_cacheTick;
                if (path.cacheKey != 0)
                {
                    for (uint32_t i = 0; i < m_pathGeometryCount; ++i)
                    {
                        PathGeometryEntry& entry = m_pathGeometries[i];
                        if (entry.key == path.cacheKey && entry.nonZeroFill == path.nonZeroFill)
                        {
                            entry.lastUse = m_cacheTick;
                            *bounds = entry.bounds;
                            return entry.geometry;
                        }
                    }
                }

                ComPtr<ID2D1PathGeometry> geometry;
                if (FAILED(BuildPathGeometry(path, &geometry, bounds)))
                {
                    return nullptr;
                }
                ++m_counters.geometriesCreated;
                ++m_counters.pathGeometriesCreated;
                ++m_churnCreated;
                if (path.cacheKey == 0)
                {
                    ++m_churnDestroyed; // used for this call only
                    return geometry;
                }

                uint32_t slot = m_pathGeometryCount;
                if (slot == MaxPathGeometries)
                {
                    slot = 0;
                    for (uint32_t i = 1; i < MaxPathGeometries; ++i)
                    {
                        slot = m_pathGeometries[i].lastUse < m_pathGeometries[slot].lastUse ? i : slot;
                    }
                    ++m_churnDestroyed;
                }
                else
                {
                    ++m_pathGeometryCount;
                }
                PathGeometryEntry& entry = m_pathGeometries[slot];
                entry.key = path.cacheKey;
                entry.nonZeroFill = path.nonZeroFill;
                entry.lastUse = m_cacheTick;
                entry.bounds = *bounds;
                entry.geometry = geometry;
                return geometry;
            }

            // MoveTo starts a figure (ending an open one); LineTo/CubicTo without a figure start one at the current
            // point; Close ends the figure closed and returns to its start. Fills treat open figures as closed.
            // bounds is the control-point bounding box (an overestimate for curves), used for overdraw accounting.
            HRESULT BuildPathGeometry(const PathData& path, _Outptr_ ID2D1PathGeometry** result, _Out_ RectF* bounds) noexcept
            {
                *result = nullptr;
                if (path.verbCount == 0 || path.verbs == nullptr || (path.pointCount > 0 && path.points == nullptr))
                {
                    return E_INVALIDARG;
                }
                uint32_t needed = 0;
                for (uint32_t i = 0; i < path.verbCount; ++i)
                {
                    switch (path.verbs[i])
                    {
                    case PathVerb::MoveTo:
                    case PathVerb::LineTo: needed += 1; break;
                    case PathVerb::CubicTo: needed += 3; break;
                    case PathVerb::Close: break;
                    default: return E_INVALIDARG;
                    }
                }
                if (needed == 0 || needed > path.pointCount)
                {
                    return E_INVALIDARG;
                }

                ComPtr<ID2D1PathGeometry> geometry;
                ComPtr<ID2D1GeometrySink> sink;
                IFC_RETURN(m_factory->CreatePathGeometry(&geometry));
                IFC_RETURN(geometry->Open(&sink));
                sink->SetFillMode(path.nonZeroFill ? D2D1_FILL_MODE_WINDING : D2D1_FILL_MODE_ALTERNATE);

                float minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY;
                uint32_t next = 0;
                const auto take = [&]()
                {
                    const PointF& p = path.points[next++];
                    minX = std::fmin(minX, p.x);
                    maxX = std::fmax(maxX, p.x);
                    minY = std::fmin(minY, p.y);
                    maxY = std::fmax(maxY, p.y);
                    return D2D1::Point2F(p.x, p.y);
                };
                bool open = false;
                D2D1_POINT_2F start{}, current{};
                const auto ensureFigure = [&]()
                {
                    if (!open)
                    {
                        sink->BeginFigure(current, D2D1_FIGURE_BEGIN_FILLED);
                        start = current;
                        open = true;
                    }
                };
                for (uint32_t i = 0; i < path.verbCount; ++i)
                {
                    switch (path.verbs[i])
                    {
                    case PathVerb::MoveTo:
                        if (open)
                        {
                            sink->EndFigure(D2D1_FIGURE_END_OPEN);
                            open = false;
                        }
                        current = take();
                        ensureFigure();
                        break;
                    case PathVerb::LineTo:
                    {
                        ensureFigure();
                        current = take();
                        sink->AddLine(current);
                        break;
                    }
                    case PathVerb::CubicTo:
                    {
                        ensureFigure();
                        const D2D1_POINT_2F c1 = take();
                        const D2D1_POINT_2F c2 = take();
                        current = take();
                        sink->AddBezier(D2D1::BezierSegment(c1, c2, current));
                        break;
                    }
                    case PathVerb::Close:
                        if (open)
                        {
                            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                            open = false;
                            current = start;
                        }
                        break;
                    }
                }
                if (open)
                {
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                }
                IFC_RETURN(sink->Close());
                *bounds = RectF{ minX, minY, maxX, maxY };
                *result = geometry.Detach();
                return S_OK;
            }

            DeviceRect ToDeviceBounds(const RectF& rect) const noexcept
            {
                const Matrix3x2F& m = m_transform;
                const float xs[] = { rect.left, rect.right };
                const float ys[] = { rect.top, rect.bottom };
                DeviceRect result{ INFINITY, INFINITY, -INFINITY, -INFINITY };
                for (const float x : xs)
                {
                    for (const float y : ys)
                    {
                        const float px = (x * m.m11 + y * m.m21 + m.dx) * m_dpiScale;
                        const float py = (x * m.m12 + y * m.m22 + m.dy) * m_dpiScale;
                        result.left = std::fmin(result.left, px);
                        result.right = std::fmax(result.right, px);
                        result.top = std::fmin(result.top, py);
                        result.bottom = std::fmax(result.bottom, py);
                    }
                }
                return result;
            }

            // Remembers the fully covered pixels of an opaque fill (for ClearType). Only outside layers, under known
            // axis-aligned clips and an axis-aligned transform; rounded rects contribute their inscribed rectangle.
            void RecordOpaqueFill(const RectF& rect, float radiusX, float radiusY) noexcept
            {
                if (m_clipState.layers != 0 || !m_clipState.known || m_transform.m12 != 0 || m_transform.m21 != 0)
                {
                    return;
                }
                RectF inner = rect;
                if (radiusX > 0 && radiusY > 0)
                {
                    constexpr float Inset = 0.29289322f; // 1 - 1/sqrt(2)
                    inner = { rect.left + radiusX * Inset, rect.top + radiusY * Inset, rect.right - radiusX * Inset, rect.bottom - radiusY * Inset };
                }
                const DeviceRect device = ToDeviceBounds(inner);
                // Antialiased edges are partially covered; keep whole pixels only.
                AddOpaqueRect(m_clipState.clip.Intersect({ std::ceil(device.left), std::ceil(device.top), std::floor(device.right), std::floor(device.bottom) }));
            }

            void AddOpaqueRect(const DeviceRect& rect) noexcept
            {
                if (rect.IsEmpty())
                {
                    return;
                }
                const auto area = [](const DeviceRect& r) { return (r.right - r.left) * (r.bottom - r.top); };
                uint32_t smallest = 0;
                for (uint32_t i = 0; i < m_opaqueCount; ++i)
                {
                    if (m_opaque[i].Contains(rect))
                    {
                        return;
                    }
                    if (rect.Contains(m_opaque[i]))
                    {
                        m_opaque[i] = rect;
                        return;
                    }
                    smallest = area(m_opaque[i]) < area(m_opaque[smallest]) ? i : smallest;
                }
                if (m_opaqueCount < MaxOpaqueRects)
                {
                    m_opaque[m_opaqueCount++] = rect;
                }
                else if (area(rect) > area(m_opaque[smallest]))
                {
                    m_opaque[smallest] = rect;
                }
            }

            void ForgetOpaqueFills(const DeviceRect& rect) noexcept
            {
                uint32_t kept = 0;
                for (uint32_t i = 0; i < m_opaqueCount; ++i)
                {
                    if (!m_opaque[i].Intersects(rect))
                    {
                        m_opaque[kept++] = m_opaque[i];
                    }
                }
                m_opaqueCount = kept;
            }

            bool IsOverOpaqueFill(const RectF& bounds) const noexcept
            {
                if (m_clipState.layers != 0)
                {
                    return false; // layer contents start transparent
                }
                DeviceRect device = ToDeviceBounds(bounds);
                device = { std::floor(device.left) - 1, std::floor(device.top) - 1, std::ceil(device.right) + 1, std::ceil(device.bottom) + 1 };
                // Pixels outside the target are never drawn.
                device = device.Intersect({ 0, 0, static_cast<float>(m_width), static_cast<float>(m_height) });
                for (uint32_t i = 0; i < m_opaqueCount; ++i)
                {
                    if (m_opaque[i].Contains(device))
                    {
                        return true;
                    }
                }
                return false;
            }

            static bool IsOpaqueGradient(const LinearGradientDesc& gradient) noexcept
            {
                if (!(gradient.opacity >= 1) || gradient.stopCount == 0 || gradient.stops == nullptr)
                {
                    return false;
                }
                for (uint32_t i = 0; i < gradient.stopCount; ++i)
                {
                    if (!(gradient.stops[i].color.a >= 1))
                    {
                        return false;
                    }
                }
                return true;
            }

            // Linear gradient brushes cached by stop content (LRU); start, end, and opacity are set per call.
            ComPtr<ID2D1LinearGradientBrush> GetGradientBrush(const LinearGradientDesc& gradient) noexcept
            {
                if (gradient.stopCount == 0 || gradient.stops == nullptr)
                {
                    return nullptr;
                }
                const float opacity = gradient.opacity >= 0 ? (gradient.opacity <= 1 ? gradient.opacity : 1.0f) : 0.0f;
                const bool cacheable = gradient.stopCount <= MaxCachedGradientStops;
                const uint64_t hash = cacheable ? HashStops(gradient.stops, gradient.stopCount) : 0;
                ++m_cacheTick;

                ComPtr<ID2D1LinearGradientBrush> brush;
                if (cacheable)
                {
                    for (uint32_t i = 0; i < m_gradientCount; ++i)
                    {
                        GradientEntry& entry = m_gradients[i];
                        if (entry.hash == hash && entry.stopCount == gradient.stopCount &&
                            memcmp(entry.stops, gradient.stops, sizeof(GradientStop) * gradient.stopCount) == 0)
                        {
                            entry.lastUse = m_cacheTick;
                            brush = entry.brush;
                            break;
                        }
                    }
                }

                if (!brush)
                {
                    D2D1_GRADIENT_STOP local[MaxCachedGradientStops];
                    std::unique_ptr<D2D1_GRADIENT_STOP[]> heap;
                    D2D1_GRADIENT_STOP* stops = local;
                    if (!cacheable)
                    {
                        heap.reset(new (std::nothrow) D2D1_GRADIENT_STOP[gradient.stopCount]);
                        if (!heap)
                        {
                            return nullptr;
                        }
                        stops = heap.get();
                    }
                    for (uint32_t i = 0; i < gradient.stopCount; ++i)
                    {
                        stops[i] = D2D1::GradientStop(gradient.stops[i].offset, ToD2D(gradient.stops[i].color));
                    }
                    ComPtr<ID2D1GradientStopCollection> collection;
                    // Gamma 2.2 interpolates in sRGB, like Composition.
                    if (FAILED(static_cast<ID2D1RenderTarget*>(m_context.Get())->CreateGradientStopCollection(stops,
                        gradient.stopCount, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection)) ||
                        FAILED(m_context->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(), D2D1::Point2F()),
                            D2D1::BrushProperties(), collection.Get(), &brush)))
                    {
                        return nullptr;
                    }
                    ++m_counters.gradientBrushesCreated;
                    m_churnCreated += 2;
                    if (!cacheable)
                    {
                        m_churnDestroyed += 2; // used for this call only
                    }
                    else
                    {
                        uint32_t slot = m_gradientCount;
                        if (slot == MaxGradients)
                        {
                            slot = 0;
                            for (uint32_t i = 1; i < MaxGradients; ++i)
                            {
                                slot = m_gradients[i].lastUse < m_gradients[slot].lastUse ? i : slot;
                            }
                            m_churnDestroyed += 2;
                        }
                        else
                        {
                            ++m_gradientCount;
                        }
                        GradientEntry& entry = m_gradients[slot];
                        entry.hash = hash;
                        entry.stopCount = gradient.stopCount;
                        memcpy(entry.stops, gradient.stops, sizeof(GradientStop) * gradient.stopCount);
                        entry.lastUse = m_cacheTick;
                        entry.brush = brush;
                    }
                }
                brush->SetStartPoint(D2D1::Point2F(gradient.start.x, gradient.start.y));
                brush->SetEndPoint(D2D1::Point2F(gradient.end.x, gradient.end.y));
                brush->SetOpacity(opacity);
                return brush;
            }

            // ---- shapes ----

            static D2D1_CAP_STYLE ToD2DCap(LineCap cap) noexcept
            {
                switch (cap)
                {
                case LineCap::Square: return D2D1_CAP_STYLE_SQUARE;
                case LineCap::Round: return D2D1_CAP_STYLE_ROUND;
                case LineCap::Triangle: return D2D1_CAP_STYLE_TRIANGLE;
                default: return D2D1_CAP_STYLE_FLAT;
                }
            }

            static bool IsOpaqueShapeBrush(const BrushDesc& brush) noexcept
            {
                if (!(brush.opacity >= 1))
                {
                    return false;
                }
                if (brush.kind == BrushKind::Solid)
                {
                    return brush.color.a >= 1;
                }
                if (brush.stops == nullptr || brush.stopCount == 0)
                {
                    return false;
                }
                for (uint32_t i = 0; i < brush.stopCount; ++i)
                {
                    if (!(brush.stops[i].color.a >= 1))
                    {
                        return false;
                    }
                }
                return true;
            }

            // Conservative bounds of a stroke for statistics: miter joins reach miterLimit half-thicknesses out.
            static RectF InflateStroke(const RectF& bounds, float thickness, const StrokeStyleDesc* style) noexcept
            {
                float reach = thickness / 2;
                if (style == nullptr || style->lineJoin == LineJoin::Miter)
                {
                    reach *= std::max(style ? style->miterLimit : 10.0f, 1.5f);
                }
                else
                {
                    reach *= 1.5f;
                }
                return { bounds.left - reach, bounds.top - reach, bounds.right + reach, bounds.bottom + reach };
            }

            // Brush for a BrushDesc: the shared solid brush, or a cached gradient brush with this call's geometry,
            // transform and opacity. nullptr draws nothing.
            ComPtr<ID2D1Brush> GetShapeBrush(const BrushDesc& desc) noexcept
            {
                const float opacity = desc.opacity >= 0 ? (desc.opacity <= 1 ? desc.opacity : 1.0f) : 0.0f;
                if (desc.kind == BrushKind::Solid)
                {
                    D2D1_COLOR_F color = ToD2D(desc.color);
                    color.a *= opacity;
                    m_brush->SetColor(color);
                    return m_brush;
                }
                if (desc.stops == nullptr || desc.stopCount == 0)
                {
                    return nullptr;
                }
                const D2D1_GAMMA gamma = desc.interpolation == GradientInterpolation::Linear ? D2D1_GAMMA_1_0 : D2D1_GAMMA_2_2;
                const D2D1_EXTEND_MODE extend = desc.spread == GradientSpread::Reflect ? D2D1_EXTEND_MODE_MIRROR :
                    desc.spread == GradientSpread::Repeat ? D2D1_EXTEND_MODE_WRAP : D2D1_EXTEND_MODE_CLAMP;
                const bool cacheable = desc.stopCount <= MaxCachedGradientStops;
                const uint64_t hash = cacheable ? HashStops(desc.stops, desc.stopCount) : 0;
                ++m_cacheTick;

                ShapeGradientEntry* entry = nullptr;
                ShapeGradientEntry uncached;
                if (cacheable)
                {
                    for (uint32_t i = 0; i < m_shapeGradientCount; ++i)
                    {
                        ShapeGradientEntry& candidate = m_shapeGradients[i];
                        if (candidate.hash == hash && candidate.stopCount == desc.stopCount && candidate.gamma == gamma &&
                            candidate.extend == extend && memcmp(candidate.stops, desc.stops, sizeof(GradientStop) * desc.stopCount) == 0)
                        {
                            entry = &candidate;
                            break;
                        }
                    }
                }
                if (!entry)
                {
                    std::unique_ptr<D2D1_GRADIENT_STOP[]> stops(new (std::nothrow) D2D1_GRADIENT_STOP[desc.stopCount]);
                    if (!stops)
                    {
                        return nullptr;
                    }
                    for (uint32_t i = 0; i < desc.stopCount; ++i)
                    {
                        stops[i] = D2D1::GradientStop(desc.stops[i].offset, ToD2D(desc.stops[i].color));
                    }
                    ComPtr<ID2D1GradientStopCollection> collection;
                    if (FAILED(static_cast<ID2D1RenderTarget*>(m_context.Get())->CreateGradientStopCollection(stops.get(),
                        desc.stopCount, gamma, extend, &collection)))
                    {
                        return nullptr;
                    }
                    ++m_churnCreated;
                    if (cacheable)
                    {
                        uint32_t slot = m_shapeGradientCount;
                        if (slot == MaxShapeGradients)
                        {
                            slot = 0;
                            for (uint32_t i = 1; i < MaxShapeGradients; ++i)
                            {
                                slot = m_shapeGradients[i].lastUse < m_shapeGradients[slot].lastUse ? i : slot;
                            }
                            const ShapeGradientEntry& victim = m_shapeGradients[slot];
                            m_churnDestroyed += 1 + (victim.linear ? 1 : 0) + (victim.radial ? 1 : 0);
                            m_shapeGradients[slot] = ShapeGradientEntry();
                        }
                        else
                        {
                            ++m_shapeGradientCount;
                        }
                        entry = &m_shapeGradients[slot];
                        entry->hash = hash;
                        entry->stopCount = desc.stopCount;
                        memcpy(entry->stops, desc.stops, sizeof(GradientStop) * desc.stopCount);
                        entry->gamma = gamma;
                        entry->extend = extend;
                    }
                    else
                    {
                        entry = &uncached;
                        m_churnDestroyed += 2; // collection and brush live for this call only
                    }
                    entry->collection = collection;
                }
                entry->lastUse = m_cacheTick;

                ComPtr<ID2D1Brush> result;
                if (desc.kind == BrushKind::Linear)
                {
                    if (!entry->linear)
                    {
                        if (FAILED(m_context->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(), D2D1::Point2F()),
                            D2D1::BrushProperties(), entry->collection.Get(), &entry->linear)))
                        {
                            return nullptr;
                        }
                        ++m_counters.gradientBrushesCreated;
                        ++m_churnCreated;
                    }
                    entry->linear->SetStartPoint(D2D1::Point2F(desc.start.x, desc.start.y));
                    entry->linear->SetEndPoint(D2D1::Point2F(desc.end.x, desc.end.y));
                    result = entry->linear;
                }
                else
                {
                    if (!entry->radial)
                    {
                        if (FAILED(m_context->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(), D2D1::Point2F(), 0, 0),
                            D2D1::BrushProperties(), entry->collection.Get(), &entry->radial)))
                        {
                            return nullptr;
                        }
                        ++m_counters.gradientBrushesCreated;
                        ++m_churnCreated;
                    }
                    entry->radial->SetCenter(D2D1::Point2F(desc.center.x, desc.center.y));
                    entry->radial->SetGradientOriginOffset(D2D1::Point2F(desc.origin.x - desc.center.x, desc.origin.y - desc.center.y));
                    entry->radial->SetRadiusX(std::max(desc.radiusX, 0.0f));
                    entry->radial->SetRadiusY(std::max(desc.radiusY, 0.0f));
                    result = entry->radial;
                }
                result->SetTransform(ToD2D(desc.transform));
                result->SetOpacity(opacity);
                return result;
            }

            // Stroke style for a StrokeStyleDesc (D2D dash lengths and offset are in thicknesses), cached by content
            // (LRU, MaxStrokeStyles; dash arrays longer than MaxCachedDashes are built per call). nullptr: D2D's default.
            ID2D1StrokeStyle* GetStrokeStyle(const StrokeStyleDesc* desc, float thickness) noexcept
            {
                if (desc == nullptr)
                {
                    return nullptr;
                }
                bool dashed = desc->dashes != nullptr && desc->dashCount > 0 && thickness > 0;
                float total = 0;
                for (uint32_t i = 0; dashed && i < desc->dashCount; ++i)
                {
                    dashed = std::isfinite(desc->dashes[i]) && desc->dashes[i] >= 0;
                    total += desc->dashes[i];
                }
                dashed = dashed && total > 0 && std::isfinite(desc->dashOffset);

                D2D1_STROKE_STYLE_PROPERTIES properties = D2D1::StrokeStyleProperties(ToD2DCap(desc->startCap), ToD2DCap(desc->endCap),
                    ToD2DCap(desc->dashCap), desc->lineJoin == LineJoin::Bevel ? D2D1_LINE_JOIN_BEVEL :
                    desc->lineJoin == LineJoin::Round ? D2D1_LINE_JOIN_ROUND : D2D1_LINE_JOIN_MITER,
                    std::isfinite(desc->miterLimit) ? std::max(desc->miterLimit, 1.0f) : 10.0f,
                    dashed ? D2D1_DASH_STYLE_CUSTOM : D2D1_DASH_STYLE_SOLID, dashed ? desc->dashOffset / thickness : 0.0f);
                // An odd pattern repeats to even length (SVG / XAML semantics), independent of how D2D treats odd arrays.
                const uint32_t dashCount = dashed ? desc->dashCount * (desc->dashCount % 2 == 0 ? 1 : 2) : 0;
                std::unique_ptr<float[]> heap;
                float local[MaxCachedDashes];
                float* dashes = local;
                if (dashCount > MaxCachedDashes)
                {
                    heap.reset(new (std::nothrow) float[dashCount]);
                    if (!heap)
                    {
                        return nullptr;
                    }
                    dashes = heap.get();
                }
                for (uint32_t i = 0; i < dashCount; ++i)
                {
                    dashes[i] = desc->dashes[i % desc->dashCount] / thickness;
                }

                ++m_cacheTick;
                if (dashCount <= MaxCachedDashes)
                {
                    for (uint32_t i = 0; i < m_strokeStyleCount; ++i)
                    {
                        StrokeStyleEntry& entry = m_strokeStyles[i];
                        if (entry.dashCount == dashCount && memcmp(&entry.properties, &properties, sizeof(properties)) == 0 &&
                            memcmp(entry.dashes, dashes, sizeof(float) * dashCount) == 0)
                        {
                            entry.lastUse = m_cacheTick;
                            return entry.style.Get();
                        }
                    }
                }
                ComPtr<ID2D1StrokeStyle> style;
                if (FAILED(m_factory->CreateStrokeStyle(properties, dashCount ? dashes : nullptr, dashCount, &style)))
                {
                    return nullptr;
                }
                ++m_churnCreated;
                if (dashCount > MaxCachedDashes)
                {
                    ++m_churnDestroyed;
                    m_uncachedStrokeStyle = style; // kept until the next uncached style
                    return style.Get();
                }
                uint32_t slot = m_strokeStyleCount;
                if (slot == MaxStrokeStyles)
                {
                    slot = 0;
                    for (uint32_t i = 1; i < MaxStrokeStyles; ++i)
                    {
                        slot = m_strokeStyles[i].lastUse < m_strokeStyles[slot].lastUse ? i : slot;
                    }
                    ++m_churnDestroyed;
                }
                else
                {
                    ++m_strokeStyleCount;
                }
                StrokeStyleEntry& entry = m_strokeStyles[slot];
                entry.properties = properties;
                entry.dashCount = dashCount;
                memcpy(entry.dashes, dashes, sizeof(float) * dashCount);
                entry.lastUse = m_cacheTick;
                entry.style = style;
                return entry.style.Get();
            }

            // Second device context on the same ID2D1Device, for rendering intermediates while the main context is
            // inside BeginDraw with clips and layers pushed.
            HRESULT EnsureAuxContext() noexcept
            {
                if (m_auxContext)
                {
                    return S_OK;
                }
                ComPtr<ID2D1DeviceContext> context;
                ComPtr<ID2D1SolidColorBrush> brush;
                IFC_RETURN(m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context));
                IFC_RETURN(context->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &brush));
                ++m_counters.solidBrushesCreated;
                m_churnCreated += 2;
                m_auxContext = context;
                m_auxBrush = brush;
                return S_OK;
            }

            // Records a filled rounded rect (rectangle when a radius is 0) under transform into a new command list.
            HRESULT RecordShape(const D2D1_RECT_F& rect, float radiusX, float radiusY, const D2D1_MATRIX_3X2_F& transform,
                _Outptr_ ID2D1CommandList** result, const D2D1_COLOR_F& color = D2D1::ColorF(0, 0, 0, 1)) noexcept
            {
                *result = nullptr;
                IFC_RETURN(EnsureAuxContext());
                ComPtr<ID2D1CommandList> commandList;
                IFC_RETURN(m_auxContext->CreateCommandList(&commandList));
                ++m_counters.commandListsCreated;
                ++m_churnCreated;
                m_auxContext->SetTarget(commandList.Get());
                m_auxContext->BeginDraw();
                m_auxContext->SetTransform(transform);
                m_auxBrush->SetColor(color);
                if (radiusX > 0 && radiusY > 0)
                {
                    m_auxContext->FillRoundedRectangle(D2D1::RoundedRect(rect, radiusX, radiusY), m_auxBrush.Get());
                }
                else
                {
                    m_auxContext->FillRectangle(rect, m_auxBrush.Get());
                }
                HRESULT hr = m_auxContext->EndDraw();
                m_auxContext->SetTarget(nullptr);
                if (SUCCEEDED(hr))
                {
                    hr = commandList->Close();
                }
                if (FAILED(hr))
                {
                    ++m_churnDestroyed;
                    return HandleFailure(hr);
                }
                *result = commandList.Detach();
                return S_OK;
            }

            // Knocked-out shadow bitmaps, cached by ShadowKey (LRU, bounded by count and bytes).
            HRESULT GetShadowBitmap(const ShadowKey& key, float margin, _Outptr_ ID2D1Bitmap1** result, _Out_ uint32_t* pixelWidth,
                _Out_ uint32_t* pixelHeight) noexcept
            {
                *result = nullptr;
                *pixelWidth = *pixelHeight = 0;
                ++m_cacheTick;
                for (uint32_t i = 0; i < m_shadowCount; ++i)
                {
                    ShadowEntry& entry = m_shadows[i];
                    if (entry.key == key)
                    {
                        entry.lastUse = m_cacheTick;
                        *pixelWidth = entry.pixelWidth;
                        *pixelHeight = entry.pixelHeight;
                        *result = entry.bitmap.Get();
                        (*result)->AddRef();
                        return S_OK;
                    }
                }

                // One extra pixel holds the subpixel phase.
                const double width = std::ceil((static_cast<double>(key.width) + 2 * margin) * key.scaleX) + 1;
                const double height = std::ceil((static_cast<double>(key.height) + 2 * margin) * key.scaleY) + 1;
                const double maxSize = m_context->GetMaximumBitmapSize();
                if (!(width >= 1 && height >= 1 && width <= maxSize && height <= maxSize))
                {
                    return E_INVALIDARG;
                }
                const uint32_t w = static_cast<uint32_t>(width);
                const uint32_t h = static_cast<uint32_t>(height);
                const uint64_t bytes = static_cast<uint64_t>(w) * h * 4;

                ComPtr<ID2D1Effect> shadow;
                ComPtr<ID2D1CommandList> shape;
                ComPtr<ID2D1Bitmap1> bitmap;
                IFC_RETURN(EnsureAuxContext());
                if (!m_shadowEffect)
                {
                    HRESULT hr = m_auxContext->CreateEffect(ShadowEffectId, &m_shadowEffect);
                    if (FAILED(hr))
                    {
                        return HandleFailure(hr);
                    }
                    ++m_counters.effectsCreated;
                    ++m_churnCreated;
                    m_shadowEffect->SetValue(D2D1_SHADOW_PROP_OPTIMIZATION, D2D1_SHADOW_OPTIMIZATION_QUALITY);
                }
                const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f * key.scaleX, 96.0f * key.scaleY);
                HRESULT hr = m_auxContext->CreateBitmap(D2D1::SizeU(w, h), nullptr, 0, &properties, &bitmap);
                if (FAILED(hr))
                {
                    return HandleFailure(hr);
                }
                ++m_counters.intermediateBitmapsCreated;
                ++m_churnCreated;
                IFC_RETURN(RecordShape(D2D1::RectF(0, 0, key.width, key.height), key.radiusX, key.radiusY, D2D1::Matrix3x2F::Identity(), &shape));

                const float phaseX = key.phaseX / ShadowPhaseSteps / key.scaleX;
                const float phaseY = key.phaseY / ShadowPhaseSteps / key.scaleY;
                m_auxContext->SetDpi(96.0f * key.scaleX, 96.0f * key.scaleY);
                m_auxContext->SetTarget(bitmap.Get());
                m_auxContext->BeginDraw();
                m_auxContext->SetTransform(D2D1::Matrix3x2F::Identity());
                m_auxContext->Clear(D2D1::ColorF(0, 0, 0, 0));
                m_shadowEffect->SetInput(0, shape.Get());
                m_shadowEffect->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, key.blurRadius / 2);
                m_shadowEffect->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1::Vector4F(key.color.r, key.color.g, key.color.b, key.color.a));
                const D2D1_POINT_2F shadowOrigin = D2D1::Point2F(margin + phaseX, margin + phaseY);
                m_auxContext->DrawImage(m_shadowEffect.Get(), &shadowOrigin, nullptr, D2D1_INTERPOLATION_MODE_LINEAR,
                    D2D1_COMPOSITE_MODE_SOURCE_OVER);
                // Knockout: erase the caster's own area.
                const D2D1_POINT_2F casterOrigin = D2D1::Point2F(margin - key.offsetX + phaseX, margin - key.offsetY + phaseY);
                m_auxContext->DrawImage(shape.Get(), &casterOrigin, nullptr, D2D1_INTERPOLATION_MODE_LINEAR,
                    D2D1_COMPOSITE_MODE_DESTINATION_OUT);
                hr = m_auxContext->EndDraw();
                m_auxContext->SetTarget(nullptr);
                m_shadowEffect->SetInput(0, nullptr);
                ++m_churnDestroyed; // the shape command list
                if (FAILED(hr))
                {
                    ++m_churnDestroyed;
                    return HandleFailure(hr);
                }

                *pixelWidth = w;
                *pixelHeight = h;
                if (bytes > MaxShadowEntryBytes)
                {
                    ++m_churnDestroyed; // too large to keep: used for this call only
                    *result = bitmap.Detach();
                    return S_OK;
                }
                while (m_shadowCount > 0 && (m_shadowCount == MaxShadows || m_shadowBytes + bytes > MaxShadowCacheBytes))
                {
                    uint32_t oldest = 0;
                    for (uint32_t i = 1; i < m_shadowCount; ++i)
                    {
                        oldest = m_shadows[i].lastUse < m_shadows[oldest].lastUse ? i : oldest;
                    }
                    m_shadowBytes -= static_cast<uint64_t>(m_shadows[oldest].pixelWidth) * m_shadows[oldest].pixelHeight * 4;
                    m_shadows[oldest] = m_shadows[--m_shadowCount];
                    m_shadows[m_shadowCount] = ShadowEntry{};
                    ++m_churnDestroyed;
                }
                ShadowEntry& entry = m_shadows[m_shadowCount++];
                entry.key = key;
                entry.pixelWidth = w;
                entry.pixelHeight = h;
                entry.lastUse = m_cacheTick;
                entry.bitmap = bitmap;
                m_shadowBytes += bytes;
                *result = bitmap.Detach();
                return S_OK;
            }

            void ReleaseShadows() noexcept
            {
                m_churnDestroyed += m_shadowCount;
                for (uint32_t i = 0; i < m_shadowCount; ++i)
                {
                    m_shadows[i] = ShadowEntry{};
                }
                m_shadowCount = 0;
                m_shadowBytes = 0;
            }

            // Scratch texture (grow-only, at most the target size) and the effect graph:
            //   result = (crop(scratch) DESTINATION_OUT mask) PLUS AlphaMask(GaussianBlur(crop(scratch)), mask)
            HRESULT EnsureBackdropResources(uint32_t width, uint32_t height) noexcept
            {
                HRESULT hr = S_OK;
                if (!m_backdropCrop)
                {
                    ComPtr<ID2D1Effect> crop, blur, masked, holed, result;
                    if (FAILED(hr = m_context->CreateEffect(CropEffectId, &crop)) ||
                        FAILED(hr = m_context->CreateEffect(GaussianBlurEffectId, &blur)) ||
                        FAILED(hr = m_context->CreateEffect(AlphaMaskEffectId, &masked)) ||
                        FAILED(hr = m_context->CreateEffect(CompositeEffectId, &holed)) ||
                        FAILED(hr = m_context->CreateEffect(CompositeEffectId, &result)))
                    {
                        return HandleFailure(hr);
                    }
                    m_counters.effectsCreated += 5;
                    m_churnCreated += 5;
                    crop->SetValue(D2D1_CROP_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
                    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
                    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION, D2D1_GAUSSIANBLUR_OPTIMIZATION_QUALITY);
                    blur->SetInputEffect(0, crop.Get());
                    masked->SetInputEffect(0, blur.Get());
                    holed->SetValue(D2D1_COMPOSITE_PROP_MODE, D2D1_COMPOSITE_MODE_DESTINATION_OUT);
                    holed->SetInputEffect(0, crop.Get());
                    result->SetValue(D2D1_COMPOSITE_PROP_MODE, D2D1_COMPOSITE_MODE_PLUS);
                    result->SetInputEffect(0, holed.Get());
                    result->SetInputEffect(1, masked.Get());
                    m_backdropCrop = crop;
                    m_backdropBlur = blur;
                    m_backdropMasked = masked;
                    m_backdropHoled = holed;
                    m_backdropResult = result;
                }

                if (m_backdropTexture && m_backdropWidth >= width && m_backdropHeight >= height)
                {
                    return S_OK;
                }
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = (std::max)(width, m_backdropWidth);
                desc.Height = (std::max)(height, m_backdropHeight);
                desc.MipLevels = 1;
                desc.ArraySize = 1;
                desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.Usage = D3D11_USAGE_DEFAULT;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                ComPtr<ID3D11Texture2D> texture;
                ComPtr<IDXGISurface> surface;
                ComPtr<ID2D1Bitmap1> bitmap;
                if (FAILED(hr = m_device->CreateTexture2D(&desc, nullptr, &texture)) || FAILED(hr = texture.As(&surface)))
                {
                    return HandleFailure(hr);
                }
                const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f * m_dpiScale, 96.0f * m_dpiScale);
                if (FAILED(hr = m_context->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &bitmap)))
                {
                    return HandleFailure(hr);
                }
                m_counters.intermediateBitmapsCreated += 1;
                m_churnCreated += 2;
                m_churnDestroyed += m_backdropTexture ? 2 : 0;
                m_backdropTexture = texture;
                m_backdropBitmap = bitmap;
                m_backdropWidth = desc.Width;
                m_backdropHeight = desc.Height;
                m_backdropCrop->SetInput(0, m_backdropBitmap.Get());
                return S_OK;
            }

            void ReleaseBackdrop() noexcept
            {
                if (m_backdropCrop)
                {
                    m_backdropCrop->SetInput(0, nullptr);
                }
                m_churnDestroyed += (m_backdropTexture ? 2 : 0) + m_backdropMaskCount;
                m_backdropTexture.Reset();
                m_backdropBitmap.Reset();
                m_backdropWidth = 0;
                m_backdropHeight = 0;
                for (uint32_t i = 0; i < m_backdropMaskCount; ++i)
                {
                    m_backdropMasks[i] = BackdropMaskEntry{};
                }
                m_backdropMaskCount = 0;
            }

            // Antialiased coverage of the rounded rect in scratch image space (origin = region's top-left pixel),
            // cached by shape, transform, and origin (LRU).
            ID2D1CommandList* GetBackdropMask(const RectF& rect, float radiusX, float radiusY, uint32_t originX, uint32_t originY) noexcept
            {
                ++m_cacheTick;
                const float rx = radiusX > 0 && radiusY > 0 ? radiusX : 0.0f;
                const float ry = radiusX > 0 && radiusY > 0 ? radiusY : 0.0f;
                for (uint32_t i = 0; i < m_backdropMaskCount; ++i)
                {
                    BackdropMaskEntry& entry = m_backdropMasks[i];
                    if (memcmp(&entry.rect, &rect, sizeof(RectF)) == 0 && entry.radiusX == rx && entry.radiusY == ry &&
                        memcmp(&entry.transform, &m_transform, sizeof(Matrix3x2F)) == 0 && entry.originX == originX &&
                        entry.originY == originY)
                    {
                        entry.lastUse = m_cacheTick;
                        return entry.commandList.Get();
                    }
                }

                const Matrix3x2F& m = m_transform;
                const D2D1_MATRIX_3X2_F transform = D2D1::Matrix3x2F(m.m11, m.m12, m.m21, m.m22, m.dx, m.dy) *
                    D2D1::Matrix3x2F::Translation(-static_cast<float>(originX) / m_dpiScale, -static_cast<float>(originY) / m_dpiScale);
                ComPtr<ID2D1CommandList> commandList;
                if (FAILED(RecordShape(ToD2D(rect), rx, ry, transform, &commandList)))
                {
                    return nullptr;
                }
                uint32_t slot = m_backdropMaskCount;
                if (slot == MaxBackdropMasks)
                {
                    slot = 0;
                    for (uint32_t i = 1; i < MaxBackdropMasks; ++i)
                    {
                        slot = m_backdropMasks[i].lastUse < m_backdropMasks[slot].lastUse ? i : slot;
                    }
                    ++m_churnDestroyed;
                }
                else
                {
                    ++m_backdropMaskCount;
                }
                BackdropMaskEntry& entry = m_backdropMasks[slot];
                entry.rect = rect;
                entry.radiusX = rx;
                entry.radiusY = ry;
                entry.transform = m_transform;
                entry.originX = originX;
                entry.originY = originY;
                entry.lastUse = m_cacheTick;
                entry.commandList = commandList;
                return entry.commandList.Get();
            }

            // Draws a color-font run layer by layer. Returns false (nothing drawn) when the face has no color glyphs
            // in this run or the color interfaces are unavailable; the caller then draws it as a plain run.
            bool DrawColorGlyphRun(const D2D1_POINT_2F& origin, const DWRITE_GLYPH_RUN& glyphRun, const ColorF& color) noexcept
            {
                ComPtr<IDWriteFontFace2> face2;
                if (FAILED(glyphRun.fontFace->QueryInterface(IID_PPV_ARGS(&face2))) || !face2->IsColorFont())
                {
                    return false;
                }
                if (!m_colorInterfacesQueried)
                {
                    m_colorInterfacesQueried = true;
                    m_dwriteFactory.As(&m_dwriteFactory4);
                    m_context.As(&m_context4);
                }
                if (!m_dwriteFactory4)
                {
                    return false;
                }

                DWRITE_GLYPH_IMAGE_FORMATS formats = DWRITE_GLYPH_IMAGE_FORMATS_TRUETYPE | DWRITE_GLYPH_IMAGE_FORMATS_CFF |
                    DWRITE_GLYPH_IMAGE_FORMATS_COLR;
                if (m_context4)
                {
                    formats = formats | DWRITE_GLYPH_IMAGE_FORMATS_SVG | DWRITE_GLYPH_IMAGE_FORMATS_PNG |
                        DWRITE_GLYPH_IMAGE_FORMATS_JPEG | DWRITE_GLYPH_IMAGE_FORMATS_TIFF |
                        DWRITE_GLYPH_IMAGE_FORMATS_PREMULTIPLIED_B8G8R8A8;
                }
                const Matrix3x2F& m = m_transform;
                const DWRITE_MATRIX worldToDevice{ m.m11 * m_dpiScale, m.m12 * m_dpiScale, m.m21 * m_dpiScale,
                    m.m22 * m_dpiScale, m.dx * m_dpiScale, m.dy * m_dpiScale };
                ComPtr<IDWriteColorGlyphRunEnumerator1> layers;
                if (FAILED(m_dwriteFactory4->TranslateColorGlyphRun(origin, &glyphRun, nullptr, formats,
                    DWRITE_MEASURING_MODE_NATURAL, &worldToDevice, 0, &layers)))
                {
                    return false; // includes DWRITE_E_NOCOLOR
                }

                const D2D1_COLOR_F runColor = ToD2D(color);
                BOOL hasRun = FALSE;
                while (SUCCEEDED(layers->MoveNext(&hasRun)) && hasRun)
                {
                    const DWRITE_COLOR_GLYPH_RUN1* layer = nullptr;
                    if (FAILED(layers->GetCurrentRun(&layer)))
                    {
                        break;
                    }
                    const D2D1_POINT_2F layerOrigin = D2D1::Point2F(layer->baselineOriginX, layer->baselineOriginY);
                    switch (layer->glyphImageFormat)
                    {
                    case DWRITE_GLYPH_IMAGE_FORMATS_PNG:
                    case DWRITE_GLYPH_IMAGE_FORMATS_JPEG:
                    case DWRITE_GLYPH_IMAGE_FORMATS_TIFF:
                    case DWRITE_GLYPH_IMAGE_FORMATS_PREMULTIPLIED_B8G8R8A8:
                        m_context4->DrawColorBitmapGlyphRun(layer->glyphImageFormat, layerOrigin, &layer->glyphRun,
                            layer->measuringMode, D2D1_COLOR_BITMAP_GLYPH_SNAP_OPTION_DEFAULT);
                        break;
                    case DWRITE_GLYPH_IMAGE_FORMATS_SVG:
                        m_brush->SetColor(runColor);
                        m_context4->DrawSvgGlyphRun(layerOrigin, &layer->glyphRun, m_brush.Get(), nullptr, 0, layer->measuringMode);
                        break;
                    default:
                        // COLR layers use their palette color; 0xFFFF (and non-color glyphs) use the run color.
                        m_brush->SetColor(layer->paletteIndex == 0xFFFF ? runColor :
                            D2D1::ColorF(layer->runColor.r, layer->runColor.g, layer->runColor.b, layer->runColor.a));
                        m_context->DrawGlyphRun(layerOrigin, &layer->glyphRun, m_brush.Get(), layer->measuringMode);
                        break;
                    }
                }
                return true;
            }

            void AddPendingScrollRect(const PixelRect& rect) noexcept
            {
                if (m_pendingScrollCount == MaxScrollRects)
                {
                    PixelRect bounds = rect;
                    for (uint32_t i = 0; i < m_pendingScrollCount; ++i)
                    {
                        bounds = Union(bounds, m_pendingScrollRects[i]);
                    }
                    m_pendingScrollRects[0] = bounds;
                    m_pendingScrollCount = 1;
                    return;
                }
                m_pendingScrollRects[m_pendingScrollCount++] = rect;
            }

            HRESULT CheckDevice() noexcept
            {
                if (!m_lost)
                {
                    const HRESULT removed = m_device->GetDeviceRemovedReason();
                    if (FAILED(removed))
                    {
                        MarkDeviceLost(removed);
                    }
                }
                return m_lost ? m_lostHr : S_OK;
            }

            // Classifies a failed call: device loss makes the painter permanently failed; anything else is returned as is.
            HRESULT HandleFailure(HRESULT hr) noexcept
            {
                if (!m_lost && (IsDeviceLoss(hr) || FAILED(m_device->GetDeviceRemovedReason())))
                {
                    MarkDeviceLost(hr);
                }
                return m_lost ? m_lostHr : hr;
            }

            void MarkDeviceLost(HRESULT observed) noexcept
            {
                const HRESULT removedReason = m_device->GetDeviceRemovedReason();
                m_lost = true;
                m_lostHr = FAILED(removedReason) ? removedReason : (FAILED(observed) && observed != D2DERR_RECREATE_TARGET ? observed : DXGI_ERROR_DEVICE_REMOVED);
                TraceDeviceLost(m_identity.mode, observed, removedReason, m_frameNumber);
            }

            void EmitChurn() noexcept
            {
                if (m_churnCreated != 0 || m_churnDestroyed != 0)
                {
                    TraceResourceChurn(m_identity.mode, m_frameNumber, m_churnCreated, m_churnDestroyed);
                    m_churnCreated = 0;
                    m_churnDestroyed = 0;
                }
            }

            ComPtr<ID3D11Device> m_device;
            ComPtr<ID3D11DeviceContext> m_d3dContext;
            ComPtr<ID2D1Factory1> m_factory;
            ComPtr<ID2D1Device> m_d2dDevice;
            // ---- clips3d ----
            struct SavedPerspectiveState
            {
                ComPtr<ID2D1DeviceContext> context;
                ComPtr<ID2D1DeviceContext4> context4;
                Matrix3x2F transform{};
                ClipState clipState;
                PixelRect damage[MaxDamageRects]{};
                uint32_t damageCount = 0;
                PixelRect damageBounds{};
                bool damageUsesLayer = false;
                uint32_t opaqueCount = 0;
                RectF bounds{};
                Matrix4x4F matrix;
            };
            struct PerspectiveSlot
            {
                ComPtr<ID2D1DeviceContext> context;
                ComPtr<ID2D1Bitmap1> bitmap;
                uint32_t width = 0, height = 0;
                float dpiScale = 0;
                SavedPerspectiveState saved;
            };
            PerspectiveSlot m_perspectiveSlots[MaxPerspectiveDepth];
            uint32_t m_perspectiveDepth = 0;
            uint32_t m_perspectiveUsed = 0; // bit per slot, this frame
            HRESULT m_perspectiveHr = S_OK;
            // ---- retained layers ----
            struct CachedLayer
            {
                ComPtr<ID2D1Bitmap1> bitmap;
                uint32_t width = 0, height = 0;
                // Allocated bitmap size (>= content size under WINUI_IMMEDIATE_LAYER_SLACK).
                uint32_t allocW = 0, allocH = 0;
                float scale = 0;
                // Atlas slot (page >= 0): content at (x + 1, y + 1), surrounded by a transparent 1 px border.
                int32_t page = -1;
                uint32_t x = 0, y = 0, slotW = 0, slotH = 0;
            };
            // WINUI_IMMEDIATE_LAYER_SPRITEBATCH atlas.
            static constexpr uint32_t AtlasPageSize = 1024;
            static constexpr uint32_t AtlasMaxPages = 16;
            static constexpr uint32_t AtlasMaxLayer = 510; // content + 2 px border fits a 512 slot
            static constexpr uint32_t AtlasScratchSize = 512;
            struct AtlasPage
            {
                ComPtr<ID2D1Bitmap1> bitmap;
                uint32_t cursorX = 0, cursorY = 0, rowHeight = 0;
                uint32_t live = 0;
            };
            struct AtlasSlot
            {
                int32_t page;
                uint32_t x, y;
                uint32_t w, h;
            };
            std::vector<AtlasPage> m_atlasPages;
            std::unordered_map<uint32_t, std::vector<AtlasSlot>> m_atlasFree; // key: slotW << 16 | slotH
            ComPtr<ID2D1Bitmap1> m_atlasScratch;
            ComPtr<ID2D1DeviceContext3> m_context3;
            ID2D1DeviceContext* m_context3Owner = nullptr;
            ComPtr<ID2D1SpriteBatch> m_spriteBatch;
            std::vector<D2D1_RECT_F> m_spriteDest;
            std::vector<D2D1_RECT_U> m_spriteSource;
            std::vector<D2D1_MATRIX_3X2_F> m_spriteTransform;
            uint64_t m_spriteBatches = 0;
            struct CachedLayerSaved
            {
                uint64_t key = 0;
                bool atlas = false;
                ComPtr<ID2D1DeviceContext> context;
                ComPtr<ID2D1DeviceContext4> context4;
                Matrix3x2F transform{};
                ClipState clipState;
                PixelRect damage[MaxDamageRects]{};
                uint32_t damageCount = 0;
                PixelRect damageBounds{};
                bool damageUsesLayer = false;
                uint32_t opaqueCount = 0;
                uint32_t width = 0, height = 0;
                float dpiScale = 1;
                uint32_t depth = 0;
                bool shared = false;
                bool direct = false; // WINUI_IMMEDIATE_LAYER_PREPASS: rendered straight into the atlas slot
                bool noClip = false; // WINUI_IMMEDIATE_DIAG_NO_LAYER_CLIP: no damage clip was pushed
                ComPtr<ID2D1Image> target;
            };
            // WINUI_IMMEDIATE_LAYER_PREPASS batch: m_cacheContext stays in BeginDraw on an atlas page across layers.
            bool m_layerBatch = false;
            bool m_layerBatchOpen = false;
            int32_t m_layerBatchPage = -1;
            float m_layerBatchDpi = 0; // WINUI_IMMEDIATE_DIAG_NO_LAYER_STATE: last DPI set in the open batch
            bool m_layerBatchFirstLayer = false;
            std::vector<uint64_t> m_layerBatchKeys;
            uint32_t m_layerOriginX = 0, m_layerOriginY = 0;
            ComPtr<ID2D1DeviceContext> m_cacheContext;
            std::unordered_map<uint64_t, CachedLayer> m_cachedLayers;
            uint64_t m_cachedLayerBytes = 0;
            bool m_inCachedLayer = false;
            CachedLayerSaved m_cachedSaved;
            ComPtr<ID2D1DeviceContext> m_context;
            ComPtr<IDWriteFactory> m_dwriteFactory;
            ComPtr<ID2D1SolidColorBrush> m_brush;
            ComPtr<ID3D11Texture2D> m_targetTexture;
            ComPtr<ID2D1Bitmap1> m_targetBitmap;
            ComPtr<ID3D11Texture2D> m_staging;
            ComPtr<ID3D11Texture2D> m_scrollScratch;
            ComPtr<IDXGISwapChain1> m_swapChain;
            bool m_backBufferStale = false;
            // Dirty rects of the most recent presents (newest first). With N flip buffers the back buffer is N-1 presents
            // old, so bringing it forward needs the union of the last N-1 presents' dirty rects.
            struct StaleSet
            {
                bool full = false;
                uint32_t count = 0;
                PixelRect rects[MaxDamageRects + MaxScrollRects]{};
            };
            static constexpr uint32_t MaxStaleHistory = 3; // up to 4 swap chain buffers
            StaleSet m_stale[MaxStaleHistory]{};
            uint32_t m_staleValid = 0; // presents recorded since the buffers were (re)created

            DeviceIdentity m_identity;
            uint32_t m_width = 0;
            uint32_t m_height = 0;
            float m_dpiScale = 1.0f;

            GpuTimestampProfiler m_profiler;
            bool m_profileGpu = false;

            bool m_lost = false;
            HRESULT m_lostHr = S_OK;

            bool m_frameActive = false;
            uint64_t m_lastFrameMs = 0;
            bool m_trimmed = false;
            bool m_forceFullDamage = true; // after creation, attach, and Resize
            bool m_frameFullDamage = false;
            uint32_t m_frameNumber = 0;
            FrameStats m_stats;
            Matrix3x2F m_transform;
            uint64_t m_uploadBytes = 0;
            uint64_t m_pendingUploadBytes = 0; // EnsureBitmap copies made outside a frame
            uint64_t m_presentCopyBytes = 0;

            PixelRect m_pendingScrollRects[MaxScrollRects];
            uint32_t m_pendingScrollCount = 0;
            PixelRect m_frameScrollRects[MaxScrollRects];
            uint32_t m_frameScrollCount = 0;

            uint64_t m_cacheTick = 0;
            ClipGeometryEntry m_clipGeometries[MaxClipGeometries];
            uint32_t m_clipGeometryCount = 0;
            PathGeometryEntry m_pathGeometries[MaxPathGeometries];
            uint32_t m_pathGeometryCount = 0;
            std::unordered_map<uint64_t, BitmapEntry> m_bitmaps;
            uint64_t m_bitmapBytes = 0;

            PixelRect m_damage[MaxDamageRects];
            uint32_t m_damageCount = 0;
            PixelRect m_damageBounds;
            bool m_damageUsesLayer = false;
            ComPtr<ID2D1GeometryGroup> m_damageGeometry;
            PixelRect m_damageGeometryRects[MaxDamageRects];
            uint32_t m_damageGeometryRectCount = 0;
            uint32_t m_damageGeometryObjects = 0;

            StackEntry m_stack[MaxStackDepth]{};
            uint8_t m_layerSkip[MaxStackDepth]{}; // diagnostics: 1 = layer skipped, 2 = replaced by an axis-aligned clip
            uint32_t m_depth = 0;
            uint32_t m_overflowDepth = 0;

            TextFormatEntry m_textFormats[MaxTextFormats];
            uint32_t m_textFormatCount = 0;
            uint32_t m_nextTextFormatEviction = 0;

            D2DResourceCounters m_counters;
            uint32_t m_churnCreated = 0;
            uint32_t m_churnDestroyed = 0;

            ComPtr<ID2D1DeviceContext> m_auxContext;
            ComPtr<ID2D1SolidColorBrush> m_auxBrush;
            ComPtr<IDWriteFactory4> m_dwriteFactory4;
            ComPtr<ID2D1DeviceContext4> m_context4;
            bool m_colorInterfacesQueried = false;

            GradientEntry m_gradients[MaxGradients];
            uint32_t m_gradientCount = 0;

            ComPtr<ID2D1Effect> m_shadowEffect;
            ShadowEntry m_shadows[MaxShadows];
            uint32_t m_shadowCount = 0;
            uint64_t m_shadowBytes = 0;

            ComPtr<ID3D11Texture2D> m_backdropTexture;
            ComPtr<ID2D1Bitmap1> m_backdropBitmap;
            uint32_t m_backdropWidth = 0;
            uint32_t m_backdropHeight = 0;
            ComPtr<ID2D1Effect> m_backdropCrop;
            ComPtr<ID2D1Effect> m_backdropBlur;
            ComPtr<ID2D1Effect> m_backdropMasked;
            ComPtr<ID2D1Effect> m_backdropHoled;
            ComPtr<ID2D1Effect> m_backdropResult;
            BackdropMaskEntry m_backdropMasks[MaxBackdropMasks];
            uint32_t m_backdropMaskCount = 0;

            ClipState m_clipState;
            ClipState m_savedClipStates[MaxStackDepth];
            DeviceRect m_opaque[MaxOpaqueRects];
            uint32_t m_opaqueCount = 0;

            // ---- shapes ----
            ShapeGradientEntry m_shapeGradients[MaxShapeGradients];
            uint32_t m_shapeGradientCount = 0;
            StrokeStyleEntry m_strokeStyles[MaxStrokeStyles];
            uint32_t m_strokeStyleCount = 0;
            ComPtr<ID2D1StrokeStyle> m_uncachedStrokeStyle;
        };
    }

    HRESULT CreateD2DPainter(Mode mode, ID3D11Device* device, const PainterOptions& options, std::unique_ptr<ID2DImmediatePainter>& painter) noexcept
    {
        painter.reset();
        if ((mode != Mode::ImmediateD2DHardware && mode != Mode::ImmediateD2DSoftware) || device == nullptr ||
            options.width == 0 || options.height == 0 || !(options.dpiScale > 0))
        {
            return E_INVALIDARG;
        }

        std::unique_ptr<D2DPainter> created(new (std::nothrow) D2DPainter());
        if (!created)
        {
            return E_OUTOFMEMORY;
        }
        IFC_RETURN(created->Initialize(mode, device, options));
        painter = std::move(created);
        return S_OK;
    }

    HRESULT CreateD2DPainter(Mode mode, ID3D11Device* device, const PainterOptions& options, std::unique_ptr<IImmediatePainter>& painter) noexcept
    {
        std::unique_ptr<ID2DImmediatePainter> d2dPainter;
        const HRESULT hr = CreateD2DPainter(mode, device, options, d2dPainter);
        painter = std::move(d2dPainter);
        return hr;
    }
}
