// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "BitmapIconMonochromeIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <RenderingProbeTestHelpers.h>
#include <wincodec.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::RenderingProbe;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    // A file name in the temp folder for this process' PNG.
    std::wstring GetAlphaColumnsPngPath()
    {
        wchar_t tempPath[MAX_PATH + 1] = {};
        VERIFY_IS_GREATER_THAN(GetTempPathW(ARRAYSIZE(tempPath), tempPath), 0UL);
        return std::wstring(tempPath) + L"MuxBitmapIconAlpha_" + std::to_wstring(GetCurrentProcessId()) + L".png";
    }

    // Writes a 30x10 PNG to path whose three 10 pixel wide columns have alpha 0, 128 and 255.
    void WriteAlphaColumnsPng(const std::wstring& path)
    {
        wrl::ComPtr<IWICImagingFactory> factory;
        VERIFY_SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
        wrl::ComPtr<IWICStream> stream;
        VERIFY_SUCCEEDED(factory->CreateStream(&stream));
        VERIFY_SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
        wrl::ComPtr<IWICBitmapEncoder> encoder;
        VERIFY_SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
        VERIFY_SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        wrl::ComPtr<IWICBitmapFrameEncode> frame;
        VERIFY_SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr));
        VERIFY_SUCCEEDED(frame->Initialize(nullptr));
        const UINT width = 30;
        const UINT height = 10;
        VERIFY_SUCCEEDED(frame->SetSize(width, height));
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        VERIFY_SUCCEEDED(frame->SetPixelFormat(&format));
        VERIFY_IS_TRUE(IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA));

        std::vector<BYTE> pixels(width * height * 4);
        for (UINT y = 0; y < height; ++y)
        {
            for (UINT x = 0; x < width; ++x)
            {
                BYTE* p = &pixels[(y * width + x) * 4];
                p[0] = 0x40; p[1] = 0x80; p[2] = 0xC0; // straight (not premultiplied) BGR, replaced by the Foreground
                p[3] = x < 10 ? 0 : (x < 20 ? 128 : 255);
            }
        }
        VERIFY_SUCCEEDED(frame->WritePixels(height, width * 4, static_cast<UINT>(pixels.size()), pixels.data()));
        VERIFY_SUCCEEDED(frame->Commit());
        VERIFY_SUCCEEDED(encoder->Commit());
    }
}

bool BitmapIconMonochromeIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool BitmapIconMonochromeIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool BitmapIconMonochromeIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void BitmapIconMonochromeIntegrationTests::MonochromeBitmapIconPremultipliesForegroundByPixelAlpha()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    // The cleanup is registered before the file is written, so a partly written file is deleted too.
    const std::wstring path = GetAlphaColumnsPngPath();
    auto deleteFile = wil::scope_exit([path]()
    {
        if (!DeleteFileW(path.c_str()))
        {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND)
            {
                LOG_OUTPUT(L"Deleting %s failed with error %u.", path.c_str(), error);
            }
        }
    });
    WriteAlphaColumnsPng(path);
    std::wstring uri = L"file:///" + path;
    std::replace(uri.begin(), uri.end(), L'\\', L'/');

    xaml_controls::BitmapIcon^ icon = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { icon = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        icon = ref new xaml_controls::BitmapIcon();
        icon->Width = 30;
        icon->Height = 10;
        icon->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        icon->UriSource = ref new wf::Uri(ref new Platform::String(uri.c_str()));
        auto root = ref new xaml_controls::Canvas();
        xaml_controls::Canvas::SetLeft(icon, 10);
        xaml_controls::Canvas::SetTop(icon, 10);
        root->Children->Append(icon);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();
    bool showAsMonochrome = false;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { showAsMonochrome = icon->ShowAsMonochrome; }));
    VERIFY_IS_TRUE(showAsMonochrome, L"Precondition: BitmapIcon shows as monochrome by default");

    // Premultiplied BGRA as a little-endian uint32 (0xAARRGGBB): color channels are scaled by the pixel's alpha.
    auto captured = CaptureElementWhen(icon, 30, 25, 5, [](uint32_t pixel) { return IsOpaque(pixel); }, 5000);
    LOG_OUTPUT(L"Red foreground");
    captured->VerifyColor(5, 5, 0x00000000);
    captured->VerifyColor(15, 5, 0x80800000);
    captured->VerifyColor(25, 5, 0xFFFF0000);

    LOG_OUTPUT(L"Blue foreground");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { icon->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue); }));
    TestServices::WindowHelper->WaitForIdle();
    captured = CaptureElementWhen(icon, 30, 25, 5, [](uint32_t pixel) { return IsNearColor(pixel, 0xFF0000FF); }, 5000);
    captured->VerifyColor(5, 5, 0x00000000);
    captured->VerifyColor(15, 5, 0x80000080);
    captured->VerifyColor(25, 5, 0xFF0000FF);
}

} } } } } }