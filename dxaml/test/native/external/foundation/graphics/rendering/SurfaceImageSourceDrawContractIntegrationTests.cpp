// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SurfaceImageSourceDrawContractIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <RenderingProbeTestHelpers.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <D3D11.h>
#include <D2d1_1.h>
#include <thread>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::RenderingProbe;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    // A BGRA D3D11 device (hardware, else WARP) with a D2D device and context on it.
    struct DrawingDevices
    {
        wrl::ComPtr<ID3D11Device> d3d;
        wrl::ComPtr<IDXGIDevice> dxgi;
        wrl::ComPtr<ID2D1Device> d2d;
        wrl::ComPtr<ID2D1DeviceContext> context;

        HRESULT Create(bool multithreadProtected)
        {
            HRESULT hr = E_FAIL;
            for (D3D_DRIVER_TYPE driverType : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP })
            {
                hr = D3D11CreateDevice(nullptr, driverType, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr);
                if (SUCCEEDED(hr)) { break; }
            }
            if (FAILED(hr)) { return hr; }
            if (FAILED(hr = d3d.As(&dxgi))) { return hr; }
            wrl::ComPtr<ID3D10Multithread> multithread;
            if (FAILED(hr = d3d.As(&multithread))) { return hr; }
            multithread->SetMultithreadProtected(multithreadProtected ? TRUE : FALSE);
            D2D1_CREATION_PROPERTIES properties = {};
            properties.threadingMode = multithreadProtected ? D2D1_THREADING_MODE_MULTI_THREADED : D2D1_THREADING_MODE_SINGLE_THREADED;
            if (FAILED(hr = D2D1CreateDevice(dxgi.Get(), &properties, &d2d))) { return hr; }
            return d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context);
        }

        // Clears rect (in surface coordinates offset by 'offset') of a DXGI surface returned by BeginDraw.
        HRESULT Clear(IDXGISurface* surface, const POINT& offset, LONG width, LONG height, const D2D1_COLOR_F& color)
        {
            wrl::ComPtr<ID2D1Bitmap1> bitmap;
            D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            HRESULT hr = context->CreateBitmapFromDxgiSurface(surface, &properties, &bitmap);
            if (FAILED(hr)) { return hr; }
            context->SetTarget(bitmap.Get());
            context->BeginDraw();
            ClearRect(context.Get(), offset, width, height, color);
            hr = context->EndDraw();
            context->SetTarget(nullptr);
            return hr;
        }

        static void ClearRect(ID2D1DeviceContext* target, const POINT& offset, LONG width, LONG height, const D2D1_COLOR_F& color)
        {
            const float left = static_cast<float>(offset.x);
            const float top = static_cast<float>(offset.y);
            target->PushAxisAlignedClip(D2D1::RectF(left, top, left + width, top + height), D2D1_ANTIALIAS_MODE_ALIASED);
            target->Clear(color);
            target->PopAxisAlignedClip();
        }
    };

    // UI thread. Draws color into the whole surface through ISurfaceImageSourceNativeWithD2D with a D2D device context.
    HRESULT DrawWithD2D(ISurfaceImageSourceNativeWithD2D* native, LONG width, LONG height, const D2D1_COLOR_F& color)
    {
        wrl::ComPtr<ID2D1DeviceContext> context;
        POINT offset = {};
        HRESULT hr = native->BeginDraw(RECT{ 0, 0, width, height }, __uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(context.GetAddressOf()), &offset);
        if (FAILED(hr)) { return hr; }
        DrawingDevices::ClearRect(context.Get(), offset, width, height, color);
        return native->EndDraw();
    }

    // UI thread. Draws color into the whole surface through ISurfaceImageSourceNative.
    HRESULT DrawNative(ISurfaceImageSourceNative* native, DrawingDevices& devices, LONG width, LONG height, const D2D1_COLOR_F& color)
    {
        wrl::ComPtr<IDXGISurface> surface;
        POINT offset = {};
        HRESULT hr = native->BeginDraw(RECT{ 0, 0, width, height }, &surface, &offset);
        if (FAILED(hr)) { return hr; }
        hr = devices.Clear(surface.Get(), offset, width, height, color);
        const HRESULT endHr = native->EndDraw();
        return FAILED(hr) ? hr : endHr;
    }

    // UI thread: shows the image sources side by side in 32x32 Images (Stretch None) at x = 0, 40, 80, ... The Canvas
    // has no background, so a capture of it covers its children only: from x = 0 to the right edge of the last Image.
    xaml_controls::Canvas^ ShowSources(std::initializer_list<xaml_media::ImageSource^> sources)
    {
        auto root = ref new xaml_controls::Canvas();
        root->Width = 400;
        root->Height = 100;
        int index = 0;
        for (auto source : sources)
        {
            auto image = ref new xaml_controls::Image();
            image->Stretch = xaml_media::Stretch::None;
            image->Source = source;
            xaml_controls::Canvas::SetLeft(image, 40.0 * index++);
            root->Children->Append(image);
        }
        TestServices::WindowHelper->WindowContent = root;
        return root;
    }
}

bool SurfaceImageSourceDrawContractIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool SurfaceImageSourceDrawContractIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool SurfaceImageSourceDrawContractIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void SurfaceImageSourceDrawContractIntegrationTests::DrawCallsBeforeSetDeviceOrWhileDrawingFail()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    DrawingDevices devices;
    VERIFY_SUCCEEDED(devices.Create(false));

    struct Results
    {
        HRESULT nativeBeginBeforeDevice = S_OK;
        bool nativeSurfaceNull = false;
        HRESULT d2dBeginBeforeDevice = S_OK;
        bool d2dObjectNull = false;
        HRESULT d2dSetDevice = E_PENDING;
        HRESULT d2dBegin = E_PENDING;
        HRESULT d2dSetDeviceWhileDrawing = S_OK;
        HRESULT d2dEnd = E_PENDING;
        HRESULT nativeDraw = E_PENDING;
    } r;

    xaml_controls::Canvas^ root = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { root = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto nativeSource = ref new xaml_imaging::SurfaceImageSource(32, 32);
        auto d2dSource = ref new xaml_imaging::SurfaceImageSource(32, 32);
        wrl::ComPtr<ISurfaceImageSourceNative> native;
        wrl::ComPtr<ISurfaceImageSourceNativeWithD2D> withD2D;
        if (FAILED(reinterpret_cast<IUnknown*>(nativeSource)->QueryInterface(IID_PPV_ARGS(&native))) ||
            FAILED(reinterpret_cast<IUnknown*>(d2dSource)->QueryInterface(IID_PPV_ARGS(&withD2D))))
        {
            return;
        }

        wrl::ComPtr<IDXGISurface> surface;
        POINT offset = {};
        r.nativeBeginBeforeDevice = native->BeginDraw(RECT{ 0, 0, 32, 32 }, &surface, &offset);
        r.nativeSurfaceNull = (surface == nullptr);

        wrl::ComPtr<ID2D1DeviceContext> context;
        r.d2dBeginBeforeDevice = withD2D->BeginDraw(RECT{ 0, 0, 32, 32 }, __uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(context.GetAddressOf()), &offset);
        r.d2dObjectNull = (context == nullptr);

        r.d2dSetDevice = withD2D->SetDevice(devices.d2d.Get());
        r.d2dBegin = withD2D->BeginDraw(RECT{ 0, 0, 32, 32 }, __uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(context.GetAddressOf()), &offset);
        if (SUCCEEDED(r.d2dBegin))
        {
            r.d2dSetDeviceWhileDrawing = withD2D->SetDevice(devices.d2d.Get());
            DrawingDevices::ClearRect(context.Get(), offset, 32, 32, D2D1::ColorF(0.0f, 0.0f, 1.0f, 1.0f));
            r.d2dEnd = withD2D->EndDraw();
        }

        if (SUCCEEDED(native->SetDevice(devices.dxgi.Get())))
        {
            r.nativeDraw = DrawNative(native.Get(), devices, 32, 32, D2D1::ColorF(0.0f, 1.0f, 0.0f, 1.0f));
        }
        root = ShowSources({ nativeSource, d2dSource });
    }));
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"ISurfaceImageSourceNative::BeginDraw before SetDevice: 0x%08x", r.nativeBeginBeforeDevice);
    VERIFY_ARE_EQUAL(E_FAIL, r.nativeBeginBeforeDevice);
    VERIFY_IS_TRUE(r.nativeSurfaceNull);
    LOG_OUTPUT(L"ISurfaceImageSourceNativeWithD2D::BeginDraw before SetDevice: 0x%08x", r.d2dBeginBeforeDevice);
    VERIFY_ARE_EQUAL(E_FAIL, r.d2dBeginBeforeDevice);
    VERIFY_IS_TRUE(r.d2dObjectNull);
    VERIFY_ARE_EQUAL(S_OK, r.d2dSetDevice);
    VERIFY_ARE_EQUAL(S_OK, r.d2dBegin);
    LOG_OUTPUT(L"ISurfaceImageSourceNativeWithD2D::SetDevice while drawing: 0x%08x", r.d2dSetDeviceWhileDrawing);
    VERIFY_ARE_EQUAL(E_FAIL, r.d2dSetDeviceWhileDrawing);
    VERIFY_ARE_EQUAL(S_OK, r.d2dEnd);
    VERIFY_ARE_EQUAL(S_OK, r.nativeDraw);

    // Both surfaces still draw after the rejected calls.
    auto captured = CaptureElementWhen(root, 72, 56, 16, [](uint32_t pixel) { return IsNearColor(pixel, 0xFF0000FF); });
    VERIFY_ARE_EQUAL(72, captured->width);
    VERIFY_ARE_EQUAL(32, captured->height);
    captured->VerifyColor(16, 16, 0xFF00FF00);
    captured->VerifyColor(56, 16, 0xFF0000FF);
}

void SurfaceImageSourceDrawContractIntegrationTests::OpaqueAndVirtualSurfacesDrawThroughBothInterfaces()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    DrawingDevices devices;
    VERIFY_SUCCEEDED(devices.Create(false));

    // Half-transparent red. Cleared into a premultiplied bitmap over the surface (ISurfaceImageSourceNative) it is
    // 0x80800000, which an opaque surface shows as opaque dark red 0xFF800000. The device context that
    // ISurfaceImageSourceNativeWithD2D hands out for an opaque surface ignores alpha, so the clear writes the color
    // channels unscaled and the surface shows opaque red 0xFFFF0000. A non-opaque surface keeps 0x80800000.
    const D2D1_COLOR_F halfRed = D2D1::ColorF(1.0f, 0.0f, 0.0f, 0.5f);
    HRESULT hrs[5] = { E_PENDING, E_PENDING, E_PENDING, E_PENDING, E_PENDING };
    xaml_controls::Canvas^ root = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { root = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto opaqueNative = ref new xaml_imaging::SurfaceImageSource(32, 32, true);
        auto opaqueD2D = ref new xaml_imaging::SurfaceImageSource(32, 32, true);
        auto translucentNative = ref new xaml_imaging::SurfaceImageSource(32, 32, false);
        auto virtualD2D = ref new xaml_imaging::VirtualSurfaceImageSource(32, 32);

        wrl::ComPtr<ISurfaceImageSourceNative> native;
        if (SUCCEEDED(hrs[0] = reinterpret_cast<IUnknown*>(opaqueNative)->QueryInterface(IID_PPV_ARGS(&native))) &&
            SUCCEEDED(hrs[0] = native->SetDevice(devices.dxgi.Get())))
        {
            hrs[0] = DrawNative(native.Get(), devices, 32, 32, halfRed);
        }

        wrl::ComPtr<ISurfaceImageSourceNativeWithD2D> withD2D;
        if (SUCCEEDED(hrs[1] = reinterpret_cast<IUnknown*>(opaqueD2D)->QueryInterface(IID_PPV_ARGS(&withD2D))) &&
            SUCCEEDED(hrs[1] = withD2D->SetDevice(devices.d2d.Get())))
        {
            hrs[1] = DrawWithD2D(withD2D.Get(), 32, 32, halfRed);
        }

        native.Reset();
        if (SUCCEEDED(hrs[2] = reinterpret_cast<IUnknown*>(translucentNative)->QueryInterface(IID_PPV_ARGS(&native))) &&
            SUCCEEDED(hrs[2] = native->SetDevice(devices.dxgi.Get())))
        {
            hrs[2] = DrawNative(native.Get(), devices, 32, 32, halfRed);
        }

        withD2D.Reset();
        if (SUCCEEDED(hrs[3] = reinterpret_cast<IUnknown*>(virtualD2D)->QueryInterface(IID_PPV_ARGS(&withD2D))) &&
            SUCCEEDED(hrs[3] = withD2D->SetDevice(devices.d2d.Get())))
        {
            // A virtual surface accepts a first update that covers only part of it: the left half.
            hrs[3] = DrawWithD2D(withD2D.Get(), 16, 32, D2D1::ColorF(0.0f, 0.0f, 1.0f, 1.0f));
        }
        root = ShowSources({ opaqueNative, opaqueD2D, translucentNative, virtualD2D });
        hrs[4] = S_OK;
    }));
    TestServices::WindowHelper->WaitForIdle();
    for (int i = 0; i < ARRAYSIZE(hrs); ++i)
    {
        LOG_OUTPUT(L"Step %d: 0x%08x", i, hrs[i]);
        VERIFY_ARE_EQUAL(S_OK, hrs[i]);
    }

    auto captured = CaptureElementWhen(root, 152, 128, 16, [](uint32_t pixel) { return IsNearColor(pixel, 0xFF0000FF); });
    VERIFY_ARE_EQUAL(152, captured->width);
    VERIFY_ARE_EQUAL(32, captured->height);
    LOG_OUTPUT(L"Opaque through ISurfaceImageSourceNative %08x, opaque through ISurfaceImageSourceNativeWithD2D %08x, non-opaque %08x, virtual %08x",
        captured->At(16, 16), captured->At(56, 16), captured->At(96, 16), captured->At(128, 16));
    captured->VerifyColor(16, 16, 0xFF800000);
    captured->VerifyColor(56, 16, 0xFFFF0000);
    captured->VerifyColor(96, 16, 0x80800000);
    // The virtual surface shows its drawn left half; the part that was never drawn stays transparent.
    captured->VerifyColor(128, 16, 0xFF0000FF);
    captured->VerifyColor(144, 16, 0x00000000);
}

void SurfaceImageSourceDrawContractIntegrationTests::OversizedSurfaceImageSourceDrawsSubRect()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    DrawingDevices devices;
    VERIFY_SUCCEEDED(devices.Create(false));

    // Wider than any D3D11 texture (16384): the surface cannot be a regular texture.
    const LONG width = 20000;
    const LONG height = 16;
    HRESULT setDeviceHr = E_PENDING;
    HRESULT beginHr = E_PENDING;
    HRESULT clearHr = E_PENDING;
    HRESULT endHr = E_PENDING;
    xaml_controls::Canvas^ root = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { root = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto source = ref new xaml_imaging::SurfaceImageSource(width, height);
        wrl::ComPtr<ISurfaceImageSourceNative> native;
        if (SUCCEEDED(setDeviceHr = reinterpret_cast<IUnknown*>(source)->QueryInterface(IID_PPV_ARGS(&native))) &&
            SUCCEEDED(setDeviceHr = native->SetDevice(devices.dxgi.Get())))
        {
            // The first update covers the whole surface, so it is first created as a regular (non-virtual) surface.
            wrl::ComPtr<IDXGISurface> surface;
            POINT offset = {};
            beginHr = native->BeginDraw(RECT{ 0, 0, width, height }, &surface, &offset);
            if (SUCCEEDED(beginHr))
            {
                // BeginDraw leaves the contents of the update rectangle undefined, so all of it is written: transparent,
                // then the green strip on the left.
                clearHr = devices.Clear(surface.Get(), offset, width, height, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
                if (SUCCEEDED(clearHr))
                {
                    clearHr = devices.Clear(surface.Get(), offset, 32, height, D2D1::ColorF(0.0f, 1.0f, 0.0f, 1.0f));
                }
                endHr = native->EndDraw();
            }
        }
        root = ShowSources({ source });
    }));
    TestServices::WindowHelper->WaitForIdle();
    LOG_OUTPUT(L"SetDevice 0x%08x, BeginDraw 0x%08x, clear 0x%08x, EndDraw 0x%08x", setDeviceHr, beginHr, clearHr, endHr);
    VERIFY_ARE_EQUAL(S_OK, setDeviceHr);
    VERIFY_ARE_EQUAL(S_OK, beginHr);
    VERIFY_ARE_EQUAL(S_OK, clearHr);
    VERIFY_ARE_EQUAL(S_OK, endHr);

    // The capture of the 20000 pixel wide Image is scaled down to the largest bitmap side (4096 pixels); logical
    // coordinates are scaled by the same factor.
    auto captured = CaptureElementWhen(root, width, 16, 8, [](uint32_t pixel) { return IsNearColor(pixel, 0xFF00FF00); });
    VERIFY_ARE_EQUAL(4096, captured->width);
    captured->VerifyColor(16, 8, 0xFF00FF00);
    captured->VerifyColor(200, 8, 0x00000000);
    captured->VerifyColor(10000, 8, 0x00000000);
    captured->VerifyColor(19900, 8, 0x00000000);
}

void SurfaceImageSourceDrawContractIntegrationTests::BackgroundThreadDrawWithD3DDeviceSuspendsAndResumes()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    auto protectedDevices = std::make_shared<DrawingDevices>();
    auto unprotectedDevices = std::make_shared<DrawingDevices>();
    VERIFY_SUCCEEDED(protectedDevices->Create(true));
    VERIFY_SUCCEEDED(unprotectedDevices->Create(false));

    // Shared with the background thread by value.
    struct ThreadState
    {
        wrl::ComPtr<ISurfaceImageSourceNativeWithD2D> drawn;
        wrl::ComPtr<ISurfaceImageSourceNativeWithD2D> rejected;
        std::shared_ptr<DrawingDevices> devices;
        std::shared_ptr<Event> done = std::make_shared<Event>();
        std::atomic<bool> threadStarted{ false };
        HRESULT begin = E_PENDING;
        HRESULT clear = E_PENDING;
        HRESULT suspend = E_PENDING;
        HRESULT resume = E_PENDING;
        HRESULT endOffThread = E_PENDING;
        HRESULT rejectedBegin = E_PENDING;
        bool rejectedObjectNull = false;
    };
    auto state = std::make_shared<ThreadState>();
    state->devices = protectedDevices;
    // The interfaces are used on the background thread; release them on the UI thread unless that thread was started and
    // is still running (then it keeps them alive through its copy of the state).
    auto releaseInterfaces = wil::scope_exit([state]()
    {
        try
        {
            if (!state->threadStarted || state->done->HasFired())
            {
                ReleaseOnUIThread([state]() { state->drawn.Reset(); state->rejected.Reset(); });
            }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Releasing the native interfaces failed.");
        }
    });

    HRESULT setDevices[2] = { E_PENDING, E_PENDING };
    xaml_controls::Canvas^ root = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { root = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto drawnSource = ref new xaml_imaging::SurfaceImageSource(32, 32);
        auto rejectedSource = ref new xaml_imaging::SurfaceImageSource(32, 32);
        if (SUCCEEDED(setDevices[0] = reinterpret_cast<IUnknown*>(drawnSource)->QueryInterface(IID_PPV_ARGS(&state->drawn))))
        {
            // An ID3D11Device rather than an ID2D1Device.
            setDevices[0] = state->drawn->SetDevice(protectedDevices->d3d.Get());
        }
        if (SUCCEEDED(setDevices[1] = reinterpret_cast<IUnknown*>(rejectedSource)->QueryInterface(IID_PPV_ARGS(&state->rejected))))
        {
            setDevices[1] = state->rejected->SetDevice(unprotectedDevices->d3d.Get());
        }
        root = ShowSources({ drawnSource, rejectedSource });
    }));
    VERIFY_ARE_EQUAL(S_OK, setDevices[0]);
    VERIFY_ARE_EQUAL(S_OK, setDevices[1]);

    std::thread drawThread([state]()
    {
        wrl::ComPtr<IDXGISurface> surface;
        POINT offset = {};
        state->begin = state->drawn->BeginDraw(RECT{ 0, 0, 32, 32 }, __uuidof(IDXGISurface), reinterpret_cast<void**>(surface.GetAddressOf()), &offset);
        if (SUCCEEDED(state->begin))
        {
            state->clear = state->devices->Clear(surface.Get(), offset, 32, 32, D2D1::ColorF(1.0f, 0.0f, 0.0f, 1.0f));
            state->suspend = state->drawn->SuspendDraw();
            state->resume = state->drawn->ResumeDraw();
            // EndDraw is only allowed on the UI thread; the update stays open.
            state->endOffThread = state->drawn->EndDraw();
        }

        wrl::ComPtr<IDXGISurface> rejectedSurface;
        state->rejectedBegin = state->rejected->BeginDraw(RECT{ 0, 0, 32, 32 }, __uuidof(IDXGISurface), reinterpret_cast<void**>(rejectedSurface.GetAddressOf()), &offset);
        state->rejectedObjectNull = (rejectedSurface == nullptr);
        state->done->Set();
    });
    state->threadStarted = true;
    drawThread.detach();

    VERIFY_IS_TRUE(state->done->WaitForNoThrow(std::chrono::milliseconds(15000)));
    LOG_OUTPUT(L"Background thread: BeginDraw 0x%08x, clear 0x%08x, SuspendDraw 0x%08x, ResumeDraw 0x%08x, EndDraw 0x%08x; not multithread protected BeginDraw 0x%08x",
        state->begin, state->clear, state->suspend, state->resume, state->endOffThread, state->rejectedBegin);
    VERIFY_ARE_EQUAL(S_OK, state->begin);
    VERIFY_ARE_EQUAL(S_OK, state->clear);
    VERIFY_ARE_EQUAL(S_OK, state->suspend);
    VERIFY_ARE_EQUAL(S_OK, state->resume);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, state->endOffThread);
    VERIFY_ARE_EQUAL(E_FAIL, state->rejectedBegin);
    VERIFY_IS_TRUE(state->rejectedObjectNull);

    // The update drawn on the background thread is completed on the UI thread.
    HRESULT endHr = E_PENDING;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { endHr = state->drawn->EndDraw(); }));
    VERIFY_ARE_EQUAL(S_OK, endHr);

    TestServices::WindowHelper->WaitForIdle();
    auto captured = CaptureElementWhen(root, 72, 16, 16, [](uint32_t pixel) { return IsNearColor(pixel, 0xFFFF0000); });
    captured->VerifyColor(16, 16, 0xFFFF0000);
    captured->VerifyColor(56, 16, 0x00000000);
}

} } } } } }
