// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include <wincodec.h>
#include "ImageProviderInterfaces.h"
#include "PixelFormat.h"
#include "palgfx.h"
#include "RawData.h"
#include "ImageMetadata.h"
#include "SurfaceDecodeParams.h"
#include "ImageDecodeParams.h"
#include "EncodedImageData.h"
#include "OfferableSoftwareBitmap.h"
#include "WicService.h"
#include "WicSingleImageDecoder.h"
#include "ImageTestHelper.h"
#include "DecodingUnitTests.h"
#include "ImagingUtility.h"
#include <CoInitHelper.h>

#define LOG_OUTPUT(fmt, ...) WEX::Logging::Log::Comment(WEX::Common::String().Format(fmt, __VA_ARGS__))

using namespace ImageTestHelper;

namespace
{
    class RecordingBitmapSource final
        : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IWICBitmapSource>
    {
    public:
        explicit RecordingBitmapSource(IWICBitmapSource* source) : m_source(source) {}

        IFACEMETHODIMP GetSize(UINT* width, UINT* height) override { return m_source->GetSize(width, height); }
        IFACEMETHODIMP GetPixelFormat(WICPixelFormatGUID* format) override { return m_source->GetPixelFormat(format); }
        IFACEMETHODIMP GetResolution(double* dpiX, double* dpiY) override { return m_source->GetResolution(dpiX, dpiY); }
        IFACEMETHODIMP CopyPalette(IWICPalette* palette) override { return m_source->CopyPalette(palette); }

        IFACEMETHODIMP CopyPixels(const WICRect* rect, UINT stride, UINT bufferSize, BYTE* buffer) override
        {
            ++copyCount;
            return m_source->CopyPixels(rect, stride, bufferSize, buffer);
        }

        UINT copyCount = 0;

    private:
        wrl::ComPtr<IWICBitmapSource> m_source;
    };

    class SoftwareBackedTexture final : public HWTexture
    {
    public:
        explicit SoftwareBackedTexture(OfferableSoftwareBitmap* bitmap)
            : HWTexture(nullptr, nullptr), m_bitmap(bitmap) {}

        HRESULT Lock(void** address, int32_t* stride, uint32_t* width, uint32_t* height) override
        {
            return m_bitmap->Lock(address, stride, width, height);
        }

        HRESULT LockRect(const XRECT& rect, void** address, int32_t* stride, uint32_t* width, uint32_t* height) override
        {
            VERIFY_ARE_EQUAL(0, rect.X);
            VERIFY_ARE_EQUAL(0, rect.Y);
            VERIFY_ARE_EQUAL(GetWidth(), static_cast<uint32_t>(rect.Width));
            VERIFY_ARE_EQUAL(GetHeight(), static_cast<uint32_t>(rect.Height));
            return Lock(address, stride, width, height);
        }

        HRESULT Unlock() override { return m_bitmap->Unlock(); }
        HRESULT Unlock(bool) override { return Unlock(); }
        HRESULT QueueUpdate() override { return S_OK; }
        void SetHoldFlush(bool) override {}
        uint32_t GetWidth() const override { return m_bitmap->GetWidth(); }
        uint32_t GetHeight() const override { return m_bitmap->GetHeight(); }
        PixelFormat GetPixelFormat() override { return m_bitmap->GetPixelFormat(); }
        bool IsOpaque() override { return m_bitmap->IsOpaque(); }

    private:
        xref_ptr<OfferableSoftwareBitmap> m_bitmap;
    };
}

namespace Windows { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Imaging {

bool DecodingUnitTests::ClassSetup()
{
    CoInitHelper::EnsureCoInitialized();
    return true;
}

// TODO: Add tests for different file types, different input decoding sizes, different output decoding sizes
//                 Add tests that use color transform and a 90 or 270 rotation
//                 Add a test to validate that different pixel formats fail
//                 Add tests that test for decoding failure (Ideally at different stages in the WIC pipeline)

void DecodingUnitTests::Jpeg()
{
    // JPEG decoding is lossy and the WIC decoder may produce slightly different output
    // across OS versions, so we validate decode succeeds and produces a valid bitmap
    // rather than checking a specific CRC.
    auto spEncodedImageData = GetFileEncodedData(GetImageResourcesPath() + L"rainier_444_2048x1536.jpg");
    auto spWicImageDecoder = WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata());
    auto spDecodeParams = make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString());

    wrl::ComPtr<IWICBitmapSource> bitmapSource;
    std::chrono::milliseconds delay;
    VERIFY_SUCCEEDED(spWicImageDecoder->DecodeFrame(
        *spEncodedImageData,
        *spDecodeParams,
        0 /* frameIndex */,
        bitmapSource,
        delay));

    xref_ptr<OfferableSoftwareBitmap> softwareBitmap;
    VERIFY_SUCCEEDED(ImagingUtility::RealizeBitmapSource(
        spEncodedImageData->GetMetadata(),
        bitmapSource.Get(),
        *spDecodeParams,
        softwareBitmap));

    VERIFY_IS_NOT_NULL(softwareBitmap.get());
}

void DecodingUnitTests::Png()
{
    ValidateImage(
        GetImageResourcesPath() + L"windows.png",
        L"DecodingUnitTests_Png",
        0x1214b40e);
}

void DecodingUnitTests::Bmp()
{
    ValidateImage(
        GetImageResourcesPath() + L"Smiley.bmp",
        L"DecodingUnitTests_Bmp",
        0x92ad67b6);
}

void DecodingUnitTests::GifOutOfRange()
{
    ValidateImage(
        GetImageResourcesPath() + L"OutOfRange.gif",
        L"DecodingUnitTests_GifOutOfRange",
        0x604f8340);
}

void DecodingUnitTests::GifOutOfRange2()
{
    ValidateImage(
        GetImageResourcesPath() + L"OutOfRange2.gif",
        L"DecodingUnitTests_GifOutOfRange2",
        0xc71c0011);
}

void DecodingUnitTests::IcoDecodeSize()
{
    // MultiSizeIcon.ico holds solid 16x16 green, 32x32 blue and 48x48 red images. WIC does not expose them
    // in size order, so frame 0 is not the image that fits the requested size.
    VERIFY_ARE_EQUAL(0xff00ff00, DecodeSolidIco(L"MultiSizeIcon.ico", 16, 16)); // the 16x16 image
    VERIFY_ARE_EQUAL(0xff00ff00, DecodeSolidIco(L"MultiSizeIcon.ico", 17, 16)); // DecodeToRenderSize can round one side up
    VERIFY_ARE_EQUAL(0xff0000ff, DecodeSolidIco(L"MultiSizeIcon.ico", 24, 24)); // shrinking 32x32 beats stretching 16x16
    VERIFY_ARE_EQUAL(0xffff0000, DecodeSolidIco(L"MultiSizeIcon.ico", 64, 64)); // nothing is that large, so the largest
}

void DecodingUnitTests::IcoUndecodableImage()
{
    // MultiSizeIconSmallPng.ico holds a solid 16x16 green PNG image next to 32x32 blue and 48x48 red BMP images.
    // WIC lists the PNG image but fails to decode it, so the decode keeps frame 0 instead of failing.
    const uint32_t frame0Pixel = DecodeSolidIco(L"MultiSizeIconSmallPng.ico", 0, 0);
    VERIFY_ARE_EQUAL(frame0Pixel, DecodeSolidIco(L"MultiSizeIconSmallPng.ico", 16, 16));
}

void DecodingUnitTests::HardwareDecodeStripSizeUsesCurrentOrientation()
{
    constexpr uint32_t width = 1024;
    constexpr uint32_t height = 1024;
    constexpr uint32_t stride = width * sizeof(uint32_t);
    std::vector<uint8_t> pixels(stride * height);
    for (size_t i = 0; i < pixels.size(); ++i)
    {
        pixels[i] = static_cast<uint8_t>(i ^ (i >> 12));
    }

    wrl::ComPtr<IWICBitmap> bitmap;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetFactory()->CreateBitmapFromMemory(
        width, height, GUID_WICPixelFormat32bppPBGRA, stride,
        static_cast<UINT>(pixels.size()), pixels.data(), &bitmap));
    auto expected = CreateSoftwareBitmapFromWicBitmapSource(bitmap);

    // Both load orders occur in one test; neither depends on which image another test decoded first.
    for (auto orientation : {
        WICBitmapTransformRotate0, WICBitmapTransformRotate90, WICBitmapTransformRotate0,
        WICBitmapTransformRotate90, WICBitmapTransformRotate0, WICBitmapTransformRotate90})
    {
        auto source = wrl::Make<RecordingBitmapSource>(bitmap.Get());
        auto output = make_xref<OfferableSoftwareBitmap>(pixelColor32bpp_A8R8G8B8, width, height, false);
        auto texture = make_xref<SoftwareBackedTexture>(output.get());
        SurfaceUpdateList surfaces{make_xref<SurfaceDecodeParams>(XRECT{0, 0, width, height}, texture.get())};
        auto params = make_xref<ImageDecodeParams>(
            pixelColor32bpp_A8R8G8B8, width, height, false, surfaces, false, 0, xstring_ptr::EmptyString());
        ImageMetadata metadata{};
        metadata.orientation = orientation;
        xref_ptr<OfferableSoftwareBitmap> softwareOutput;
        VERIFY_SUCCEEDED(ImagingUtility::RealizeBitmapSource(metadata, source.Get(), *params, softwareOutput));

        const UINT expectedCopies = orientation == WICBitmapTransformRotate0 ? 4u : 1u;
        LOG_OUTPUT(L"Orientation %u: %u CopyPixels calls (expected %u)", orientation, source->copyCount, expectedCopies);
        VERIFY_ARE_EQUAL(expectedCopies, source->copyCount);
        VERIFY_IS_NULL(softwareOutput.get());
        VERIFY_IS_TRUE(CompareImages(expected, output));
    }
}

void DecodingUnitTests::ValidateImage(
    const WEX::Common::String& fileName,
    const WEX::Common::String& testIdentifier,
    uint32_t expectedCrc32
    )
{
    auto spEncodedImageData = GetFileEncodedData(fileName);

    auto spWicImageDecoder = WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata());

    auto spDecodeParams = make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString());

    wrl::ComPtr<IWICBitmapSource> bitmapSource;
    std::chrono::milliseconds delay;
    VERIFY_SUCCEEDED(spWicImageDecoder->DecodeFrame(
        *spEncodedImageData,
        *spDecodeParams,
        0 /* frameIndex */,
        bitmapSource,
        delay));

    xref_ptr<OfferableSoftwareBitmap> softwareBitmap;
    VERIFY_SUCCEEDED(ImagingUtility::RealizeBitmapSource(
        spEncodedImageData->GetMetadata(),
        bitmapSource.Get(),
        *spDecodeParams,
        softwareBitmap));

    VERIFY_IS_TRUE(ValidateImageCrc(
        softwareBitmap,
        testIdentifier,
        expectedCrc32));
}

uint32_t DecodingUnitTests::DecodeSolidIco(
    const wchar_t* fileName,
    uint32_t decodeWidth,
    uint32_t decodeHeight
    )
{
    auto spEncodedImageData = GetFileEncodedData(GetImageResourcesPath() + fileName);

    auto spWicImageDecoder = WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata());

    auto spDecodeParams = make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, decodeWidth, decodeHeight, false, 0 /* imageId */, xstring_ptr::EmptyString());

    wrl::ComPtr<IWICBitmapSource> bitmapSource;
    std::chrono::milliseconds delay;
    VERIFY_SUCCEEDED(spWicImageDecoder->DecodeFrame(
        *spEncodedImageData,
        *spDecodeParams,
        0 /* frameIndex */,
        bitmapSource,
        delay));

    xref_ptr<OfferableSoftwareBitmap> softwareBitmap;
    VERIFY_SUCCEEDED(ImagingUtility::RealizeBitmapSource(
        spEncodedImageData->GetMetadata(),
        bitmapSource.Get(),
        *spDecodeParams,
        softwareBitmap));

    if (decodeWidth != 0)
    {
        VERIFY_ARE_EQUAL(decodeWidth, softwareBitmap->GetWidth());
        VERIFY_ARE_EQUAL(decodeHeight, softwareBitmap->GetHeight());
    }

    // Each image is a single color, so every decoded pixel identifies the image it came from.
    const uint32_t firstPixel = *static_cast<const uint32_t*>(softwareBitmap->GetBuffer());
    uint32_t mismatchedPixels = 0;
    auto row = static_cast<const uint8_t*>(softwareBitmap->GetBuffer());
    for (uint32_t y = 0; y < softwareBitmap->GetHeight(); ++y, row += softwareBitmap->GetStride())
    {
        auto pixels = reinterpret_cast<const uint32_t*>(row);
        for (uint32_t x = 0; x < softwareBitmap->GetWidth(); ++x)
        {
            mismatchedPixels += (pixels[x] != firstPixel) ? 1 : 0;
        }
    }

    LOG_OUTPUT(L"%s at %ux%u: pixel 0x%08x", fileName, decodeWidth, decodeHeight, firstPixel);
    VERIFY_ARE_EQUAL(0u, mismatchedPixels);
    return firstPixel;
}


} } } } } }
