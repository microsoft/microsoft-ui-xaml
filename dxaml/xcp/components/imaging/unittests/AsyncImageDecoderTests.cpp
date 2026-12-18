// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

// tests
#include "ImageTestHelper.h"
#include "AsyncImageDecoderTests.h"
#include <TestEvent.h>
#include <CoInitHelper.h>

// imaging
#include "AsyncImageDecoder.h"
#include "WicService.h"
#include "EncodedImageData.h"
#include "ImageDecodeParams.h"
#include "ImageProviderInterfaces.h"
#include "imaginginterfaces.h"
#include "OfferableSoftwareBitmap.h"

// base
#include <weakref_ptr.h>

#include <chrono>
#include <mutex>

class TestImageDecodeCallback : public IImageDecodeCallback
{
public:
    std::function<HRESULT(const xref_ptr<IImageAvailableResponse>& spResponse)> onDecode;

    // IImageDecodeCallback
    _Check_return_ HRESULT OnDecode(
        _In_ xref_ptr<IImageAvailableResponse> spResponse,
        _In_ uint64_t requestId
        ) override
    {
        return onDecode(spResponse);
    }
};

// Wraps a real IImageDecoder to override the reported per-frame delay so playing-state
// tests exercise real timer scheduling/cancellation without racing a short GIF delay.
class DelayOverrideImageDecoder : public IImageDecoder
{
public:
    DelayOverrideImageDecoder(
        std::unique_ptr<IImageDecoder> spInnerDecoder,
        std::chrono::milliseconds frameDelayOverride)
        : m_spInnerDecoder(std::move(spInnerDecoder))
        , m_frameDelayOverride(frameDelayOverride)
    {
    }

    _Check_return_ HRESULT DecodeFrame(
        _In_ EncodedImageData& encodedImageData,
        _In_ const ImageDecodeParams& decodeParams,
        int frameIndex,
        _Out_ wrl::ComPtr<IWICBitmapSource>& bitmapSource,
        _Out_ std::chrono::milliseconds& frameDelay) override
    {
        IFC_RETURN(m_spInnerDecoder->DecodeFrame(
            encodedImageData,
            decodeParams,
            frameIndex,
            bitmapSource,
            frameDelay));
        frameDelay = m_frameDelayOverride;
        return S_OK;
    }

private:
    std::unique_ptr<IImageDecoder> m_spInnerDecoder;
    std::chrono::milliseconds m_frameDelayOverride;
};


using namespace ImageTestHelper;

namespace Windows { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Imaging {

bool AsyncImageDecoderTests::ClassSetup()
{
    CoInitHelper::EnsureCoInitialized();
    return true;
}

void AsyncImageDecoderTests::InitialState()
{
    auto fileName = GetImageResourcesPath() + L"Smiley.bmp";
    auto spEncodedImageData = GetFileEncodedData(fileName);

    auto spAsyncDecoder = std::make_unique<AsyncImageDecoder>(
        WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata()),
        std::move(spEncodedImageData),
        false /* isAutoPlay */,
        xref::get_weakref<IImageDecodeCallback>(nullptr));

    spAsyncDecoder->CleanupDeviceRelatedResources();
}

void AsyncImageDecoderTests::ChangeDecodeSizeStatic()
{
    auto fileName = GetImageResourcesPath() + L"Smiley.bmp";
    auto spEncodedImageData = GetFileEncodedData(fileName);
    auto spDecodeCallback = make_xref<TestImageDecodeCallback>();

    auto onDecodeEvent = std::make_shared<Microsoft::UI::Xaml::Tests::Common::Event>();
    xref_ptr<OfferableSoftwareBitmap> decodedSurface;

    spDecodeCallback->onDecode = [onDecodeEvent,&decodedSurface](const xref_ptr<IImageAvailableResponse>& spResponse)
    {
        VERIFY_SUCCEEDED(spResponse->GetDecodingResult());
        VERIFY_ARE_NOT_EQUAL(nullptr, spResponse->GetSurface());
        decodedSurface = spResponse->GetSurface();
        onDecodeEvent->Set();
        return S_OK;
    };

    auto spAsyncDecoder = std::make_unique<AsyncImageDecoder>(
        WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata()),
        std::move(spEncodedImageData),
        false /* isAutoPlay */,
        xref::get_weakref(spDecodeCallback));

    VERIFY_SUCCEEDED(spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));
    onDecodeEvent->WaitForDefault();
    VERIFY_IS_TRUE(ValidateImageCrc(
        decodedSurface,
        L"AsyncImageDecoderTests_ChangeDecodeSizeStatic_natural",
        0x92ad67b6));

    onDecodeEvent->Reset();

    // expect the new decode event after each SetDecodeParams
    VERIFY_SUCCEEDED(spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 16, 16, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));
    onDecodeEvent->WaitForDefault();
    VERIFY_IS_TRUE(ValidateImageCrc(
        decodedSurface,
        L"AsyncImageDecoderTests_ChangeDecodeSizeStatic_16x16",
        0xbe119ea4));
}

void AsyncImageDecoderTests::ChangeDecodeSizeAnimatedPlaying()
{
    // Replace decode params between the first and second frames so the second frame is decoded into the new size.
    // Override the GIF frame delay to keep the animation in the playing state (with a live present timer)
    // without racing the 400ms GIF delay under load.

    auto fileName = GetImageResourcesPath() + L"animatedgif\\08bS4.gif";
    auto spEncodedImageData = GetFileEncodedData(fileName);
    auto spDecodeCallback = make_xref<TestImageDecodeCallback>();

    struct DecodeCallbackState
    {
        std::mutex mutex;
        Microsoft::UI::Xaml::Tests::Common::Event onDecodeEvent;
        HRESULT decodingResult = E_PENDING;
        xref_ptr<OfferableSoftwareBitmap> decodedSurface;
    };

    auto callbackState = std::make_shared<DecodeCallbackState>();

    spDecodeCallback->onDecode = [callbackState](const xref_ptr<IImageAvailableResponse>& spResponse)
    {
        std::lock_guard<std::mutex> lock(callbackState->mutex);
        callbackState->decodingResult = spResponse->GetDecodingResult();
        callbackState->decodedSurface = spResponse->GetSurface();
        callbackState->onDecodeEvent.Set();
        return S_OK;
    };

    auto waitAndTakeDecodedSurface = [&callbackState]()
    {
        callbackState->onDecodeEvent.WaitForDefault();
        HRESULT decodingResult = E_FAIL;
        xref_ptr<OfferableSoftwareBitmap> surface;
        {
            std::lock_guard<std::mutex> lock(callbackState->mutex);
            decodingResult = callbackState->decodingResult;
            surface = callbackState->decodedSurface;
            callbackState->onDecodeEvent.Reset();
        }
        VERIFY_SUCCEEDED(decodingResult);
        VERIFY_ARE_NOT_EQUAL(nullptr, surface);
        return surface;
    };

    auto spAsyncDecoder = std::make_unique<AsyncImageDecoder>(
        std::make_unique<DelayOverrideImageDecoder>(
            WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata()),
            std::chrono::minutes(10)),
        std::move(spEncodedImageData),
        true /* isAutoPlay */,
        xref::get_weakref(spDecodeCallback));

    VERIFY_SUCCEEDED(spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));
    auto firstFrameSurface = waitAndTakeDecodedSurface();
    VERIFY_IS_TRUE(ValidateImageCrc(
        firstFrameSurface,
        L"AsyncImageDecoderTests_ChangeDecodeSizeAnimatedPlaying_natural",
        0x2e040a5c));

    // expect the new decode event after each SetDecodeParams
    VERIFY_SUCCEEDED(spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 16, 16, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));

    // Expect the scaled down version of the second frame
    auto secondFrameSurface = waitAndTakeDecodedSurface();
    VERIFY_IS_TRUE(ValidateImageCrc(
        secondFrameSurface,
        L"AsyncImageDecoderTests_ChangeDecodeSizeAnimatedPlaying_16x16",
        0xc1750cdd));
}

void AsyncImageDecoderTests::ChangeDecodeSizeAnimatedStopped()
{
    auto fileName = GetImageResourcesPath() + L"animatedgif\\08bS4.gif";
    auto spEncodedImageData = GetFileEncodedData(fileName);
    auto spDecodeCallback = make_xref<TestImageDecodeCallback>();

    auto onDecodeEvent = std::make_shared<Microsoft::UI::Xaml::Tests::Common::Event>();
    xref_ptr<OfferableSoftwareBitmap> decodedSurface;

    spDecodeCallback->onDecode = [onDecodeEvent, &decodedSurface](const xref_ptr<IImageAvailableResponse>& spResponse)
    {
        VERIFY_SUCCEEDED(spResponse->GetDecodingResult());
        VERIFY_ARE_NOT_EQUAL(nullptr, spResponse->GetSurface());
        decodedSurface = spResponse->GetSurface();
        onDecodeEvent->Set();
        return S_OK;
    };

    auto spAsyncDecoder = std::make_unique<AsyncImageDecoder>(
        WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata()),
        std::move(spEncodedImageData),
        false /* isAutoPlay */,
        xref::get_weakref(spDecodeCallback));

    VERIFY_SUCCEEDED(spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));
    onDecodeEvent->WaitForDefault();
    VERIFY_IS_TRUE(ValidateImageCrc(
        decodedSurface,
        L"AsyncImageDecoderTests_ChangeDecodeSizeAnimatedStopped_natural",
        0x2e040a5c));

    onDecodeEvent->Reset();

    // expect the new decode event after each SetDecodeParams
    VERIFY_SUCCEEDED(spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 16, 16, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));

    // Note that we should receive the scaled down version of the first frame since the decoder is in the stopped state.
    onDecodeEvent->WaitForDefault();
    VERIFY_IS_TRUE(ValidateImageCrc(
        decodedSurface,
        L"AsyncImageDecoderTests_ChangeDecodeSizeAnimatedStopped_16x16",
        0x7d7e5b0d));
}

void AsyncImageDecoderTests::CleanupDeviceRelatedResourcesBeforeDecodeStarts()
{
    auto fileName = GetImageResourcesPath() + L"Smiley.bmp";
    auto spEncodedImageData = GetFileEncodedData(fileName);
    auto spDecodeCallback = make_xref<TestImageDecodeCallback>();

    auto onDecodeEvent = std::make_shared<Microsoft::UI::Xaml::Tests::Common::Event>();
    xref_ptr<OfferableSoftwareBitmap> decodedSurface;

    spDecodeCallback->onDecode = [onDecodeEvent, &decodedSurface](const xref_ptr<IImageAvailableResponse>& spResponse)
    {
        VERIFY_SUCCEEDED(spResponse->GetDecodingResult());
        VERIFY_ARE_NOT_EQUAL(nullptr, spResponse->GetSurface());
        decodedSurface = spResponse->GetSurface();
        onDecodeEvent->Set();
        return S_OK;
    };

    auto spAsyncDecoder = std::make_unique<AsyncImageDecoder>(
        WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata()),
        std::move(spEncodedImageData),
        false /* isAutoPlay */,
        xref::get_weakref(spDecodeCallback));

    // Device-loss cleanup can run before the thread pool starts the queued decode; that decode must still be presented.
    // Verify after cleanup so the logging doesn't give the decode a head start.
    const HRESULT hr = spAsyncDecoder->SetDecodeParams(make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0);
    spAsyncDecoder->CleanupDeviceRelatedResources();
    VERIFY_SUCCEEDED(hr);
    onDecodeEvent->WaitForDefault();
    VERIFY_IS_TRUE(ValidateImageCrc(
        decodedSurface,
        L"AsyncImageDecoderTests_CleanupDeviceRelatedResourcesBeforeDecodeStarts",
        0x92ad67b6));
}


} } } } } }
