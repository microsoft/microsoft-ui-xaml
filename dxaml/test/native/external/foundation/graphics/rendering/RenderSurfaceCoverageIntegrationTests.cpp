// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RenderSurfaceCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <D3D11.h>
#include <D2d1_1.h>
#include <wincodec.h>
#include <collection.h>
#include <set>
#include <wrl/implements.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const uint32_t c_red = 0xFFFF0000;
    const uint32_t c_green = 0xFF00FF00;
    const uint32_t c_blue = 0xFF0000FF;

    xaml_media::SolidColorBrush^ MakeBrush(unsigned char r, unsigned char g, unsigned char b)
    {
        return ref new xaml_media::SolidColorBrush(::Windows::UI::Color{ 255, r, g, b });
    }

    bool AreClose(const xaml_media::Media3D::Matrix3D& a, const xaml_media::Media3D::Matrix3D& b)
    {
        const double lhs[] = { a.M11, a.M12, a.M13, a.M14, a.M21, a.M22, a.M23, a.M24, a.M31, a.M32, a.M33, a.M34, a.OffsetX, a.OffsetY, a.OffsetZ, a.M44 };
        const double rhs[] = { b.M11, b.M12, b.M13, b.M14, b.M21, b.M22, b.M23, b.M24, b.M31, b.M32, b.M33, b.M34, b.OffsetX, b.OffsetY, b.OffsetZ, b.M44 };
        for (size_t i = 0; i < ARRAYSIZE(lhs); ++i)
        {
            if (fabs(lhs[i] - rhs[i]) > 1e-4)
            {
                return false;
            }
        }
        return true;
    }

    // A D3D/D2D device that fills update rects of a (Virtual)SurfaceImageSource with a solid color.
    class SurfacePainter
    {
    public:
        HRESULT Initialize()
        {
            HRESULT hr = E_FAIL;
            for (D3D_DRIVER_TYPE driverType : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP })
            {
                hr = D3D11CreateDevice(nullptr, driverType, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &m_d3dDevice, nullptr, nullptr);
                if (SUCCEEDED(hr))
                {
                    break;
                }
            }
            if (FAILED(hr)) { return hr; }
            if (FAILED(hr = m_d3dDevice.As(&m_dxgiDevice))) { return hr; }

            wrl::ComPtr<ID3D10Multithread> multithread;
            if (SUCCEEDED(m_d3dDevice.As(&multithread)))
            {
                multithread->SetMultithreadProtected(TRUE);
            }
            if (FAILED(hr = D2D1CreateDevice(m_dxgiDevice.Get(), nullptr, &m_d2dDevice))) { return hr; }
            return m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_d2dContext);
        }

        IDXGIDevice* DxgiDevice() const { return m_dxgiDevice.Get(); }

        HRESULT Fill(ISurfaceImageSourceNative* sis, const RECT& rect, const D2D1_COLOR_F& color)
        {
            wrl::ComPtr<IDXGISurface> surface;
            POINT offset = {};
            HRESULT hr = sis->BeginDraw(rect, &surface, &offset);
            if (FAILED(hr)) { return hr; }

            wrl::ComPtr<ID2D1Bitmap1> bitmap;
            hr = m_d2dContext->CreateBitmapFromDxgiSurface(surface.Get(), nullptr, &bitmap);
            if (SUCCEEDED(hr))
            {
                const float left = static_cast<float>(offset.x);
                const float top = static_cast<float>(offset.y);
                m_d2dContext->SetTarget(bitmap.Get());
                m_d2dContext->BeginDraw();
                m_d2dContext->PushAxisAlignedClip(
                    D2D1::RectF(left, top, left + (rect.right - rect.left), top + (rect.bottom - rect.top)),
                    D2D1_ANTIALIAS_MODE_ALIASED);
                m_d2dContext->Clear(color);
                m_d2dContext->PopAxisAlignedClip();
                hr = m_d2dContext->EndDraw();
                m_d2dContext->SetTarget(nullptr);
            }
            const HRESULT endHr = sis->EndDraw();
            return FAILED(hr) ? hr : endHr;
        }

    private:
        wrl::ComPtr<ID3D11Device> m_d3dDevice;
        wrl::ComPtr<IDXGIDevice> m_dxgiDevice;
        wrl::ComPtr<ID2D1Device> m_d2dDevice;
        wrl::ComPtr<ID2D1DeviceContext> m_d2dContext;
    };

    // Records the rects a VirtualSurfaceImageSource requests and fills them. Used on the UI thread only.
    class UpdateRecorder : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IVirtualSurfaceUpdatesCallbackNative>
    {
    public:
        UpdateRecorder(IVirtualSurfaceImageSourceNative* vsis, std::shared_ptr<SurfacePainter> painter)
            : m_vsis(vsis), m_painter(std::move(painter))
        {
        }

        IFACEMETHODIMP UpdatesNeeded() override
        {
            DWORD count = 0;
            HRESULT hr = m_vsis->GetUpdateRectCount(&count);
            std::vector<RECT> rects(SUCCEEDED(hr) ? count : 0);
            if (!rects.empty())
            {
                hr = m_vsis->GetUpdateRects(rects.data(), count);
            }
            for (const RECT& rect : rects)
            {
                if (FAILED(hr)) { break; }
                m_rects.push_back(rect);
                hr = m_painter->Fill(m_vsis, rect, D2D1::ColorF(0.0f, 0.0f, 1.0f, 1.0f));
            }
            if (FAILED(hr))
            {
                m_failure = hr;
            }
            return S_OK;
        }

        std::vector<RECT> TakeRects()
        {
            std::vector<RECT> rects;
            rects.swap(m_rects);
            return rects;
        }

        HRESULT Failure() const { return m_failure; }

    private:
        IVirtualSurfaceImageSourceNative* m_vsis;
        std::shared_ptr<SurfacePainter> m_painter;
        std::vector<RECT> m_rects;
        HRESULT m_failure = S_OK;
    };

    void VerifyRect(const RECT& actual, const RECT& expected)
    {
        LOG_OUTPUT(L"Rect {%d, %d, %d, %d}, expected {%d, %d, %d, %d}",
            actual.left, actual.top, actual.right, actual.bottom, expected.left, expected.top, expected.right, expected.bottom);
        VERIFY_ARE_EQUAL(expected.left, actual.left);
        VERIFY_ARE_EQUAL(expected.top, actual.top);
        VERIFY_ARE_EQUAL(expected.right, actual.right);
        VERIFY_ARE_EQUAL(expected.bottom, actual.bottom);
    }

    long long Area(const RECT& rect)
    {
        return static_cast<long long>(rect.right - rect.left) * (rect.bottom - rect.top);
    }

    // The requested rects don't overlap and together cover exactly the expected rect, except the still valid one.
    void VerifyRequestedArea(const std::vector<RECT>& rects, const RECT& expected, const RECT* stillValid = nullptr)
    {
        VERIFY_IS_FALSE(rects.empty());
        RECT bounds = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };
        long long area = 0;
        for (const RECT& rect : rects)
        {
            LOG_OUTPUT(L"Requested {%d, %d, %d, %d}", rect.left, rect.top, rect.right, rect.bottom);
            bounds.left = (std::min)(bounds.left, rect.left);
            bounds.top = (std::min)(bounds.top, rect.top);
            bounds.right = (std::max)(bounds.right, rect.right);
            bounds.bottom = (std::max)(bounds.bottom, rect.bottom);
            area += Area(rect);
            if (stillValid)
            {
                VERIFY_IS_FALSE((std::max)(rect.left, stillValid->left) < (std::min)(rect.right, stillValid->right) &&
                    (std::max)(rect.top, stillValid->top) < (std::min)(rect.bottom, stillValid->bottom));
            }
        }
        VerifyRect(bounds, expected);
        VERIFY_ARE_EQUAL(Area(expected) - (stillValid ? Area(*stillValid) : 0), area);
    }

    // Points this process's TEMP at a new, empty directory of its own, so files written to %TEMP% while it is alive
    // come only from this process. The destructor restores the previous TEMP value (or its absence) and deletes the
    // directory with everything in it. Directory() is empty if the redirection failed.
    class ScopedTempDirectoryRedirect
    {
    public:
        ScopedTempDirectoryRedirect()
        {
            const DWORD length = GetEnvironmentVariableW(L"TEMP", nullptr, 0);
            m_hadTemp = length != 0;
            if (m_hadTemp)
            {
                std::vector<wchar_t> previous(length);
                const DWORD copied = GetEnvironmentVariableW(L"TEMP", previous.data(), length);
                if (copied == 0 || copied >= length)
                {
                    return;
                }
                m_previousTemp.assign(previous.data(), copied);
            }

            wchar_t tempPath[MAX_PATH + 1] = {};
            if (GetTempPathW(ARRAYSIZE(tempPath), tempPath) == 0)
            {
                return;
            }
            const std::wstring directory = std::wstring(tempPath) + L"MuxDCompSurfaceDump_" + std::to_wstring(GetCurrentProcessId()) +
                L"_" + std::to_wstring(GetTickCount64()) + L"\\";
            if (!CreateDirectoryW(directory.c_str(), nullptr))
            {
                LOG_OUTPUT(L"Could not create %s (%u).", directory.c_str(), GetLastError());
                return;
            }
            m_directory = directory;
            if (!SetEnvironmentVariableW(L"TEMP", m_directory.substr(0, m_directory.size() - 1).c_str()))
            {
                LOG_OUTPUT(L"Could not set TEMP (%u).", GetLastError());
                RemoveDirectoryW(m_directory.c_str());
                m_directory.clear();
                return;
            }
            m_redirected = true;
        }

        ~ScopedTempDirectoryRedirect()
        {
            if (m_redirected && !SetEnvironmentVariableW(L"TEMP", m_hadTemp ? m_previousTemp.c_str() : nullptr))
            {
                LOG_OUTPUT(L"Could not restore TEMP (%u).", GetLastError());
            }
            if (m_directory.empty())
            {
                return;
            }
            WIN32_FIND_DATAW data = {};
            HANDLE find = FindFirstFileW((m_directory + L"*").c_str(), &data);
            if (find != INVALID_HANDLE_VALUE)
            {
                do
                {
                    if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && !DeleteFileW((m_directory + data.cFileName).c_str()))
                    {
                        LOG_OUTPUT(L"Could not delete %s (%u).", data.cFileName, GetLastError());
                    }
                } while (FindNextFileW(find, &data));
                FindClose(find);
            }
            if (!RemoveDirectoryW(m_directory.c_str()))
            {
                LOG_OUTPUT(L"Could not remove %s (%u).", m_directory.c_str(), GetLastError());
            }
        }

        ScopedTempDirectoryRedirect(const ScopedTempDirectoryRedirect&) = delete;
        ScopedTempDirectoryRedirect& operator=(const ScopedTempDirectoryRedirect&) = delete;

        // With a trailing backslash.
        const std::wstring& Directory() const { return m_directory; }

    private:
        bool m_hadTemp = false;
        bool m_redirected = false;
        std::wstring m_previousTemp;
        std::wstring m_directory;
    };

    std::set<std::wstring> FindSurfaceDumps(const std::wstring& directory)
    {
        std::set<std::wstring> names;
        WIN32_FIND_DATAW data = {};
        HANDLE find = FindFirstFileW((directory + L"DCompSurfaceDump_*.png").c_str(), &data);
        if (find != INVALID_HANDLE_VALUE)
        {
            do
            {
                names.insert(data.cFileName);
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        return names;
    }

    bool EndsWith(const std::wstring& value, const std::wstring& suffix)
    {
        return value.size() >= suffix.size() && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    struct DecodedPng
    {
        UINT width = 0;
        UINT height = 0;
        std::vector<uint32_t> pixels;

        void VerifyColor(UINT x, UINT y, uint32_t expected) const
        {
            const bool inside = x < width && y < height && static_cast<size_t>(y) * width + x < pixels.size();
            VERIFY_IS_TRUE(inside);
            if (inside)
            {
                const uint32_t actual = pixels[static_cast<size_t>(y) * width + x];
                LOG_OUTPUT(L"Dump pixel (%u, %u) = %08x, expected %08x", x, y, actual, expected);
                VERIFY_IS_TRUE(IsNearColor(actual, expected));
            }
        }
    };

    HRESULT DecodePng(const std::wstring& path, DecodedPng& result)
    {
        // CLSID_WICImagingFactory1 and GUID_WICPixelFormat32bppBGRA, defined here to avoid linking windowscodecs.lib.
        static const CLSID c_wicFactory = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };
        static const GUID c_bgra = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f } };

        wrl::ComPtr<IWICImagingFactory> factory;
        wrl::ComPtr<IWICBitmapDecoder> decoder;
        wrl::ComPtr<IWICBitmapFrameDecode> frame;
        wrl::ComPtr<IWICFormatConverter> converter;
        HRESULT hr = CoCreateInstance(c_wicFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        if (SUCCEEDED(hr)) { hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder); }
        if (SUCCEEDED(hr)) { hr = decoder->GetFrame(0, &frame); }
        if (SUCCEEDED(hr)) { hr = frame->GetSize(&result.width, &result.height); }
        if (SUCCEEDED(hr)) { hr = factory->CreateFormatConverter(&converter); }
        if (SUCCEEDED(hr)) { hr = converter->Initialize(frame.Get(), c_bgra, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom); }
        if (SUCCEEDED(hr))
        {
            result.pixels.resize(static_cast<size_t>(result.width) * result.height);
            hr = converter->CopyPixels(nullptr, result.width * 4, static_cast<UINT>(result.pixels.size() * 4), reinterpret_cast<BYTE*>(result.pixels.data()));
        }
        return hr;
    }
}

bool RenderSurfaceCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool RenderSurfaceCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool RenderSurfaceCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

//------------------------------------------------------------------------
//
// A red 100x100 Border at (50,50) in a green 200x200 Grid, with a PlaneProjection rotated by 30 degrees around the
// vertical axis and 60 degrees around the horizontal axis through its center. The center row (y = 100) only sees the
// vertical-axis rotation and covers about x = 56..144 (the camera is 999 px away); the center column covers about
// y = 100 -/+ 50 * cos(RotationX) (the perspective changes that by less than 6%). Device lost must keep it rendering,
// hit testing and transforming as before, and follow new RotationX and GlobalOffsetX values afterwards.
//
//------------------------------------------------------------------------
void RenderSurfaceCoverageIntegrationTests::VerifyPlaneProjectionSurvivesDeviceLost()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverride(wf::Size(400, 300));
    const double halfHeightAt60 = 25;
    const double halfHeightAt45 = 50 * cos(3.14159265358979 / 4);

    xaml_controls::Grid^ root = nullptr;
    xaml_controls::Border^ projected = nullptr;
    xaml_media::PlaneProjection^ projection = nullptr;
    auto releaseElements = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            root = nullptr;
            projected = nullptr;
            projection = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        projection = ref new xaml_media::PlaneProjection();
        projection->RotationX = 60;
        projection->RotationY = 30;

        projected = ref new xaml_controls::Border();
        projected->Width = 100;
        projected->Height = 100;
        projected->Margin = xaml::ThicknessHelper::FromLengths(50, 50, 0, 0);
        projected->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        projected->VerticalAlignment = xaml::VerticalAlignment::Top;
        projected->Background = MakeBrush(255, 0, 0);
        projected->Projection = projection;

        root = ref new xaml_controls::Grid();
        root->Width = 200;
        root->Height = 200;
        root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        root->VerticalAlignment = xaml::VerticalAlignment::Top;
        root->Background = MakeBrush(0, 255, 0);
        root->Children->Append(projected);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    // Verifies the projection shifted right by offsetX, with the given center column half height, and returns its matrix.
    auto verifyProjection = [&](const wchar_t* phase, double offsetX, double halfHeight)
    {
        LOG_OUTPUT(L"> Verifying the projection %s.", phase);
        const double centerX = 100 + offsetX;
        auto captured = CaptureElement(root, 200.0);
        captured->VerifyColor(centerX, 100, c_red);
        captured->VerifyColor(75 + offsetX, 100, c_red);
        captured->VerifyColor(125 + offsetX, 100, c_red);
        captured->VerifyColor(centerX, 105 - halfHeight, c_red);
        captured->VerifyColor(centerX, 95 + halfHeight, c_red);
        // Inside the unprojected Border, but outside the rotated one.
        captured->VerifyColor(52 + offsetX, 100, c_green);
        captured->VerifyColor(148 + offsetX, 100, c_green);
        captured->VerifyColor(centerX, 95 - halfHeight, c_green);
        captured->VerifyColor(centerX, 105 + halfHeight, c_green);
        captured->VerifyColor(20, 20, c_green);

        xaml_media::Media3D::Matrix3D matrix = {};
        RunOnUIThread([&]()
        {
            auto toRoot = projected->TransformToVisual(root);
            const wf::Point left = toRoot->TransformPoint(wf::Point(0, 50));
            const wf::Point right = toRoot->TransformPoint(wf::Point(100, 50));
            const wf::Point top = toRoot->TransformPoint(wf::Point(50, 0));
            const wf::Point bottom = toRoot->TransformPoint(wf::Point(50, 100));
            LOG_OUTPUT(L"Projected left edge x = %f, right edge x = %f, top edge y = %f, bottom edge y = %f", left.X, right.X, top.Y, bottom.Y);
            VERIFY_IS_TRUE(left.X > 53 + offsetX && left.X < 60 + offsetX);
            VERIFY_IS_TRUE(right.X > 140 + offsetX && right.X < 147 + offsetX);
            VERIFY_IS_TRUE(fabs(top.Y - (100 - halfHeight)) < 0.08 * halfHeight + 0.5);
            VERIFY_IS_TRUE(fabs(bottom.Y - (100 + halfHeight)) < 0.08 * halfHeight + 0.5);

            auto rootToHost = root->TransformToVisual(nullptr);
            xaml::UIElement^ hitTestRoot = root->XamlRoot->Content;
            const wf::Point center = rootToHost->TransformPoint(wf::Point(static_cast<float>(100 + offsetX), 100));
            const wf::Point rotatedAway = rootToHost->TransformPoint(wf::Point(static_cast<float>(52 + offsetX), 100));
            VERIFY_IS_TRUE(ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(center, hitTestRoot), projected));
            VERIFY_IS_FALSE(ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(rotatedAway, hitTestRoot), projected));
            VERIFY_IS_TRUE(ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(rotatedAway, hitTestRoot), root));

            matrix = projection->ProjectionMatrix;
        });
        return matrix;
    };

    const auto before = verifyProjection(L"before device lost", 0, halfHeightAt60);
    xaml_media::Media3D::Matrix3D identity = {};
    identity.M11 = identity.M22 = identity.M33 = identity.M44 = 1;
    VERIFY_IS_FALSE(AreClose(before, identity));

    LOG_OUTPUT(L"> Simulating device lost.");
    wh->SimulateDeviceLost();
    wh->WaitForIdle();

    const auto after = verifyProjection(L"after device lost", 0, halfHeightAt60);
    VERIFY_IS_TRUE(AreClose(before, after));

    LOG_OUTPUT(L"> Changing RotationX and GlobalOffsetX of the recovered projection.");
    RunOnUIThread([&]()
    {
        projection->RotationX = 45;
    });
    wh->WaitForIdle();
    const auto rotated = verifyProjection(L"after setting RotationX", 0, halfHeightAt45);
    VERIFY_IS_FALSE(AreClose(before, rotated));

    RunOnUIThread([&]()
    {
        projection->GlobalOffsetX = 30;
    });
    wh->WaitForIdle();

    const auto moved = verifyProjection(L"after setting GlobalOffsetX", 30, halfHeightAt45);
    VERIFY_IS_FALSE(AreClose(rotated, moved));
}

//------------------------------------------------------------------------
//
// A 2000x2000 VirtualSurfaceImageSource in a 200x200 ScrollViewer. The VSIS asks for the visible tiles (504x504)
// inflated by one tile. Tiles outside that region stay cached while they are younger than two seconds; older ones
// are freed (and trimmed from the DComp surface) on the next frame, so scrolling back requests them again. The far
// viewport straddles the corner of four tiles; the trim must keep all of them, so the viewport stays painted.
//
//------------------------------------------------------------------------
void RenderSurfaceCoverageIntegrationTests::VerifyVirtualSurfaceImageSourceTrimsFreedTiles()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverride(wf::Size(400, 400));

    const int c_size = 2000;
    const int c_viewport = 200;
    const int c_tile = 504;
    const int c_farOffset = 3 * c_tile - c_viewport / 2;
    const RECT topLeftDesired = { 0, 0, 2 * c_tile, 2 * c_tile };
    const RECT farDesired = { c_tile, c_tile, c_size, c_size };
    const RECT farVisible = { c_farOffset, c_farOffset, c_farOffset + c_viewport, c_farOffset + c_viewport };
    // Drawn for the top left and inside the far desired region too: never requested again nor freed.
    const RECT sharedTile = { c_tile, c_tile, 2 * c_tile, 2 * c_tile };

    auto painter = std::make_shared<SurfacePainter>();
    VERIFY_SUCCEEDED(painter->Initialize());

    xaml_controls::ScrollViewer^ scrollViewer = nullptr;
    xaml_controls::Canvas^ content = nullptr;
    xaml_controls::Border^ ticker = nullptr;
    xaml_imaging::VirtualSurfaceImageSource^ vsis = nullptr;
    wrl::ComPtr<IVirtualSurfaceImageSourceNative> vsisNative;
    wrl::ComPtr<UpdateRecorder> recorder;
    auto releaseElements = wil::scope_exit([&]()
    {
        RunOnUIThread([&]()
        {
            if (vsisNative)
            {
                vsisNative->RegisterForUpdatesNeeded(nullptr);
            }
            recorder = nullptr;
            vsisNative = nullptr;
            vsis = nullptr;
            content = nullptr;
            scrollViewer = nullptr;
            ticker = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        content = ref new xaml_controls::Canvas();
        content->Width = c_size;
        content->Height = c_size;

        scrollViewer = ref new xaml_controls::ScrollViewer();
        scrollViewer->Width = c_viewport;
        scrollViewer->Height = c_viewport;
        scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Enabled;
        scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Enabled;
        scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        scrollViewer->Content = content;

        // Changed to force frames without touching the VSIS.
        ticker = ref new xaml_controls::Border();
        ticker->Width = 10;
        ticker->Height = 10;
        ticker->Background = MakeBrush(0, 0, 0);
        xaml_controls::Canvas::SetLeft(ticker, 300);

        auto root = ref new xaml_controls::Canvas();
        root->Children->Append(scrollViewer);
        root->Children->Append(ticker);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    auto takeRequestedRects = [&]()
    {
        std::vector<RECT> rects;
        RunOnUIThread([&]()
        {
            rects = recorder->TakeRects();
            VERIFY_SUCCEEDED(recorder->Failure());
        });
        return rects;
    };

    auto verifyVisibleBounds = [&](const RECT& expected)
    {
        RunOnUIThread([&]()
        {
            RECT visible = {};
            VERIFY_SUCCEEDED(vsisNative->GetVisibleBounds(&visible));
            VerifyRect(visible, expected);
        });
    };

    auto scrollTo = [&](double offset)
    {
        LOG_OUTPUT(L"> Scrolling to (%.0f, %.0f).", offset, offset);
        RunOnUIThread([&]()
        {
            scrollViewer->ChangeView(offset, offset, nullptr, true /*disableAnimation*/);
        });
        wh->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Offsets (%f, %f)", scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset);
            VERIFY_IS_TRUE(fabs(scrollViewer->HorizontalOffset - offset) < 0.5);
            VERIFY_IS_TRUE(fabs(scrollViewer->VerticalOffset - offset) < 0.5);
        });
    };

    // The fills are blue; the trimmed parts of a DComp virtual surface are not rendered anymore.
    auto verifyViewportPainted = [&](const wchar_t* phase)
    {
        LOG_OUTPUT(L"> Verifying the four visible tiles are shown %s.", phase);
        auto captured = CaptureElement(scrollViewer, c_viewport);
        for (const double x : { 20.0, 180.0 })
        {
            for (const double y : { 20.0, 180.0 })
            {
                captured->VerifyColor(x, y, c_blue);
            }
        }
    };

    LOG_OUTPUT(L"> Showing the VSIS at the top left.");
    const ULONGLONG firstDrawStart = GetTickCount64();
    RunOnUIThread([&]()
    {
        vsis = ref new xaml_imaging::VirtualSurfaceImageSource(c_size, c_size);
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(vsis)->QueryInterface(IID_PPV_ARGS(&vsisNative)));
        if (!vsisNative)
        {
            return;
        }
        VERIFY_SUCCEEDED(vsisNative->SetDevice(painter->DxgiDevice()));
        recorder = wrl::Make<UpdateRecorder>(vsisNative.Get(), painter);
        VERIFY_SUCCEEDED(vsisNative->RegisterForUpdatesNeeded(recorder.Get()));

        auto brush = ref new xaml_media::ImageBrush();
        brush->ImageSource = vsis;
        content->Background = brush;
    });
    VERIFY_IS_NOT_NULL(recorder.Get());
    if (!recorder)
    {
        return;
    }
    wh->WaitForIdle();
    VerifyRequestedArea(takeRequestedRects(), topLeftDesired);
    verifyVisibleBounds({ 0, 0, c_viewport, c_viewport });

    scrollTo(c_farOffset);
    VerifyRequestedArea(takeRequestedRects(), farDesired, &sharedTile);
    verifyVisibleBounds(farVisible);
    verifyViewportPainted(L"after drawing them");

    LOG_OUTPUT(L"> Scrolling back right away: the top left tiles are still cached.");
    scrollTo(0);
    const ULONGLONG elapsed = GetTickCount64() - firstDrawStart;
    const std::vector<RECT> cachedRects = takeRequestedRects();
    LOG_OUTPUT(L"%llu ms since the top left tiles were drawn, %zu rects requested", elapsed, cachedRects.size());
    if (elapsed < 1800)
    {
        VERIFY_IS_TRUE(cachedRects.empty());
    }
    else
    {
        LOG_OUTPUT(L"Too slow to rely on the two second tile cache; not checking the cached tiles.");
    }

    LOG_OUTPUT(L"> Scrolling away again and letting the top left tiles get older than two seconds.");
    scrollTo(c_farOffset);
    LOG_OUTPUT(L"%zu rects requested", takeRequestedRects().size());
    Sleep(2600);

    LOG_OUTPUT(L"> Forcing frames: the old tiles are freed and trimmed, the visible ones stay valid and drawn.");
    RunOnUIThread([&]()
    {
        ticker->Opacity = 0.5;
    });
    wh->SynchronouslyTickUIThread(2);
    wh->WaitForIdle();
    VERIFY_IS_TRUE(takeRequestedRects().empty());
    verifyVisibleBounds(farVisible);
    verifyViewportPainted(L"after the trim");

    LOG_OUTPUT(L"> Scrolling back: the freed top left tiles are requested again.");
    scrollTo(0);
    VerifyRequestedArea(takeRequestedRects(), topLeftDesired, &sharedTile);
    verifyVisibleBounds({ 0, 0, c_viewport, c_viewport });
}

//------------------------------------------------------------------------
//
// A 2000x2000 VirtualSurfaceImageSource is the Source of a 1000x1000 Image (Stretch=Fill: one DIP is two VSIS pixels)
// in a 200x200 ScrollViewer. Its visible bounds are the Image's visible part, in VSIS pixels.
//
//------------------------------------------------------------------------
void RenderSurfaceCoverageIntegrationTests::VerifyVirtualSurfaceImageSourceOnImageReportsVisibleBounds()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

    auto painter = std::make_shared<SurfacePainter>();
    VERIFY_SUCCEEDED(painter->Initialize());

    xaml_controls::ScrollViewer^ scrollViewer = nullptr;
    xaml_imaging::VirtualSurfaceImageSource^ vsis = nullptr;
    wrl::ComPtr<IVirtualSurfaceImageSourceNative> vsisNative;
    wrl::ComPtr<UpdateRecorder> recorder;
    auto releaseElements = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (vsisNative)
            {
                vsisNative->RegisterForUpdatesNeeded(nullptr);
            }
            recorder = nullptr;
            vsisNative = nullptr;
            vsis = nullptr;
            scrollViewer = nullptr;
        });
    });

    HRESULT setupResult = E_PENDING;
    RunOnUIThread([&]()
    {
        vsis = ref new xaml_imaging::VirtualSurfaceImageSource(2000, 2000);
        setupResult = reinterpret_cast<IUnknown*>(vsis)->QueryInterface(IID_PPV_ARGS(&vsisNative));
        if (SUCCEEDED(setupResult))
        {
            setupResult = vsisNative->SetDevice(painter->DxgiDevice());
        }
        if (SUCCEEDED(setupResult))
        {
            recorder = wrl::Make<UpdateRecorder>(vsisNative.Get(), painter);
            setupResult = vsisNative->RegisterForUpdatesNeeded(recorder.Get());
        }

        auto image = ref new xaml_controls::Image();
        image->Width = 1000;
        image->Height = 1000;
        image->Stretch = xaml_media::Stretch::Fill;
        image->Source = vsis;

        scrollViewer = ref new xaml_controls::ScrollViewer();
        scrollViewer->Width = 200;
        scrollViewer->Height = 200;
        scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Enabled;
        scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Enabled;
        scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        scrollViewer->Content = image;

        auto root = ref new xaml_controls::Canvas();
        root->Children->Append(scrollViewer);
        wh->WindowContent = root;
    });
    VERIFY_SUCCEEDED(setupResult);
    wh->WaitForIdle();

    auto verifyAt = [&](double offsetX, double offsetY, const RECT& expected)
    {
        LOG_OUTPUT(L"> Scrolling to (%.0f, %.0f).", offsetX, offsetY);
        RunOnUIThread([&]()
        {
            scrollViewer->ChangeView(offsetX, offsetY, nullptr, true /*disableAnimation*/);
        });
        wh->WaitForIdle();
        double horizontalOffset = -1, verticalOffset = -1;
        HRESULT recorderHr = E_PENDING, boundsHr = E_PENDING;
        RECT visible = {};
        RunOnUIThread([&]()
        {
            horizontalOffset = scrollViewer->HorizontalOffset;
            verticalOffset = scrollViewer->VerticalOffset;
            recorderHr = recorder->Failure();
            boundsHr = vsisNative->GetVisibleBounds(&visible);
        });
        VERIFY_IS_TRUE(fabs(horizontalOffset - offsetX) < 0.5);
        VERIFY_IS_TRUE(fabs(verticalOffset - offsetY) < 0.5);
        VERIFY_SUCCEEDED(recorderHr);
        VERIFY_SUCCEEDED(boundsHr);
        VerifyRect(visible, expected);
    };

    verifyAt(0, 0, { 0, 0, 400, 400 });
    verifyAt(100, 150, { 200, 300, 600, 700 });
    verifyAt(800, 800, { 1600, 1600, 2000, 2000 });
}

//------------------------------------------------------------------------
//
// With TraceDCompSurfaces and TraceDCompSurfaceUpdates on, every DComp surface drawn in a frame is saved after the
// commit as %TEMP%\DCompSurfaceDump_<frame>_<surface>_Whole.png, plus one file per update rect named
// ..._<left>_<top>_<width>X<height>.png. TEMP points at a new directory of this test for the duration, so no other
// process adds dumps to it or loses its own to the cleanup. A 70x30 SurfaceImageSource is filled green, then a red
// 20x10 rect at (10,5) is drawn in the same frame.
//
//------------------------------------------------------------------------
void RenderSurfaceCoverageIntegrationTests::VerifyDCompSurfaceTraceFeatureDumpsSurfaces()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    // The dump path is expanded from %temp% for every dump. Declared before the feature overrides, so tracing is off
    // again before TEMP is restored and the directory is deleted.
    ScopedTempDirectoryRedirect tempRedirect;
    const std::wstring tempDirectory = tempRedirect.Directory();
    VERIFY_IS_FALSE(tempDirectory.empty());
    if (tempDirectory.empty())
    {
        return;
    }
    VERIFY_IS_TRUE(FindSurfaceDumps(tempDirectory).empty());

    RuntimeEnabledFeatureOverride traceSurfaces(RuntimeFeatureBehavior::RuntimeEnabledFeature::TraceDCompSurfaces, true);
    RuntimeEnabledFeatureOverride traceUpdates(RuntimeFeatureBehavior::RuntimeEnabledFeature::TraceDCompSurfaceUpdates, true);

    auto painter = std::make_shared<SurfacePainter>();
    VERIFY_SUCCEEDED(painter->Initialize());

    xaml_imaging::SurfaceImageSource^ sis = nullptr;
    wrl::ComPtr<ISurfaceImageSourceNative> sisNative;
    auto releaseElements = wil::scope_exit([&]()
    {
        RunOnUIThread([&]()
        {
            sisNative = nullptr;
            sis = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        sis = ref new xaml_imaging::SurfaceImageSource(70, 30);
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(sis)->QueryInterface(IID_PPV_ARGS(&sisNative)));
        if (!sisNative)
        {
            return;
        }
        VERIFY_SUCCEEDED(sisNative->SetDevice(painter->DxgiDevice()));

        auto image = ref new xaml_controls::Image();
        image->Width = 70;
        image->Height = 30;
        image->Stretch = xaml_media::Stretch::None;
        image->Source = sis;
        // Text is rasterized into its own DComp surface, which is traced as well.
        auto text = ref new xaml_controls::TextBlock();
        text->Text = L"Traced text";
        text->FontSize = 20;
        xaml_controls::Canvas::SetTop(text, 50);
        auto root = ref new xaml_controls::Canvas();
        root->Children->Append(image);
        root->Children->Append(text);
        wh->WindowContent = root;
    });
    VERIFY_IS_NOT_NULL(sisNative.Get());
    if (!sisNative)
    {
        return;
    }
    wh->WaitForIdle();

    LOG_OUTPUT(L"> Drawing the SurfaceImageSource.");
    RunOnUIThread([&]()
    {
        VERIFY_SUCCEEDED(painter->Fill(sisNative.Get(), { 0, 0, 70, 30 }, D2D1::ColorF(0.0f, 1.0f, 0.0f, 1.0f)));
        VERIFY_SUCCEEDED(painter->Fill(sisNative.Get(), { 10, 5, 30, 15 }, D2D1::ColorF(1.0f, 0.0f, 0.0f, 1.0f)));
    });
    wh->WaitForIdle();

    std::wstring fullRectDump;
    std::wstring partialRectDump;
    std::set<std::wstring> newDumps;
    for (const auto& name : FindSurfaceDumps(tempDirectory))
    {
        LOG_OUTPUT(L"New dump: %s", name.c_str());
        newDumps.insert(name);
        if (EndsWith(name, L"_0_0_70X30.png")) { fullRectDump = name; }
        if (EndsWith(name, L"_10_5_20X10.png")) { partialRectDump = name; }
    }
    VERIFY_IS_FALSE(fullRectDump.empty());
    VERIFY_IS_FALSE(partialRectDump.empty());
    if (fullRectDump.empty() || partialRectDump.empty())
    {
        return;
    }

    // Both update rects belong to the same surface and frame, which also has a whole-surface dump.
    const std::wstring prefix = fullRectDump.substr(0, fullRectDump.size() - wcslen(L"_0_0_70X30.png"));
    VERIFY_IS_TRUE(prefix == partialRectDump.substr(0, partialRectDump.size() - wcslen(L"_10_5_20X10.png")));
    const std::wstring wholeDump = prefix + L"_Whole.png";
    VERIFY_IS_TRUE(newDumps.find(wholeDump) != newDumps.end());

    // Names are DCompSurfaceDump_<frame>_<surface>_...; the text surface gets whole-surface dumps of its own.
    const auto surfaceOf = [](const std::wstring& name)
    {
        const size_t frameEnd = name.find(L'_', wcslen(L"DCompSurfaceDump_"));
        const size_t surfaceEnd = (frameEnd == std::wstring::npos) ? std::wstring::npos : name.find(L'_', frameEnd + 1);
        return (surfaceEnd == std::wstring::npos) ? std::wstring() : name.substr(frameEnd + 1, surfaceEnd - frameEnd - 1);
    };
    const std::wstring sisSurface = surfaceOf(wholeDump);
    VERIFY_IS_FALSE(sisSurface.empty());
    bool otherSurfaceDumped = false;
    for (const auto& name : newDumps)
    {
        const std::wstring surface = surfaceOf(name);
        otherSurfaceDumped = otherSurfaceDumped || (EndsWith(name, L"_Whole.png") && !surface.empty() && surface != sisSurface);
    }
    VERIFY_IS_TRUE(otherSurfaceDumped);

    // Every dump holds the whole surface as it is after the frame's updates.
    for (const auto& name : { wholeDump, partialRectDump })
    {
        LOG_OUTPUT(L"> Decoding %s.", name.c_str());
        DecodedPng png;
        VERIFY_SUCCEEDED(DecodePng(tempDirectory + name, png));
        VERIFY_ARE_EQUAL(70u, png.width);
        VERIFY_ARE_EQUAL(30u, png.height);
        png.VerifyColor(20, 10, c_red);
        png.VerifyColor(10, 5, c_red);
        png.VerifyColor(29, 14, c_red);
        png.VerifyColor(9, 5, c_green);
        png.VerifyColor(30, 14, c_green);
        png.VerifyColor(50, 20, c_green);
        png.VerifyColor(0, 0, c_green);
        png.VerifyColor(69, 29, c_green);
    }
}

} } } } } }
