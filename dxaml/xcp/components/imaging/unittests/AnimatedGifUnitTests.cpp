// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include <wincodec.h>
#include "ImageProviderInterfaces.h"
#include "RawData.h"
#include "ImageMetadata.h"
#include "WicService.h"
#include "OfferableSoftwareBitmap.h"
#include "ImageTestHelper.h"
#include "palgfx.h"
#include "SurfaceDecodeParams.h"
#include "ImageDecodeParams.h"
#include "EncodedImageData.h"
#include "SoftwareBitmapUtility.h"
#include "WicAnimatedGifDecoder.h"
#include "AsyncImageDecoder.h"
#include "AnimatedGifUnitTests.h"
#include "ImagingUtility.h"
#include <CoInitHelper.h>
#include <XamlLogging.h>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>

using namespace ImageTestHelper;

namespace
{
    class CountingRawData final : public IRawData
    {
    public:
        CountingRawData(RawData&& data, size_t& bufferRequests)
            : m_data(std::move(data)), m_bufferRequests(bufferRequests) {}

        const uint8_t* GetData() const override
        {
            ++m_bufferRequests;
            return m_data.GetData();
        }

        size_t GetSize() const override { return m_data.GetSize(); }

    private:
        RawData m_data;
        size_t& m_bufferRequests;
    };

    const uint32_t c_loopedTransparentCrcs[] =
    {
        0xd8fb17ff,
        0xfbfcd13d,
        0x21ab1963,
        0xea54b68b,
        0xd7ad9a40,
        0x7c282001,
        0xd3b97534,
        0xe5f5ca98,
        0xab2aa329,
        0x043ecb69,
        0x4536f086,
        0x49dee7ec,
        0xa5a322a6,
        0xcddbade7,
        0x3743a4c4,
        0x79ec2347,
        0xbdf487f5,
        0xffedf370,
        0x54684931,
        0xfbf91c04,
        0xcdb5a3a8,
        0x836aca19,
        0xea491fdf,
        0x482a8ec1,
        0x272629f9,
        0xa5a322a6,
    };
    const int c_loopedTransparentFrameCount = static_cast<int>(ARRAY_SIZE(c_loopedTransparentCrcs));

    // Long enough that the animation waits after that frame for the rest of the test.
    const std::chrono::milliseconds c_holdFrameDelay = std::chrono::minutes(10);
    const std::chrono::milliseconds c_shortFrameDelay(1);
    const std::chrono::seconds c_waitTimeout(30);

    using FrameDelayPolicy = std::function<std::chrono::milliseconds(int frameIndex)>;

    // A decoded frame whose pixels can't be read, as WIC reports for a damaged GIF frame when it is realized.
    class UnreadableBitmapSource final : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IWICBitmapSource>
    {
    public:
        explicit UnreadableBitmapSource(wrl::ComPtr<IWICBitmapSource> inner) : m_inner(std::move(inner)) {}

        IFACEMETHODIMP GetSize(_Out_ UINT* width, _Out_ UINT* height) override { return m_inner->GetSize(width, height); }
        IFACEMETHODIMP GetPixelFormat(_Out_ WICPixelFormatGUID* format) override { return m_inner->GetPixelFormat(format); }
        IFACEMETHODIMP GetResolution(_Out_ double* dpiX, _Out_ double* dpiY) override { return m_inner->GetResolution(dpiX, dpiY); }
        IFACEMETHODIMP CopyPalette(_In_ IWICPalette* palette) override { return m_inner->CopyPalette(palette); }
        IFACEMETHODIMP CopyPixels(const WICRect* /* rect */, UINT /* stride */, UINT /* bufferSize */, BYTE* /* buffer */) override
        {
            return WINCODEC_ERR_BADIMAGE;
        }

    private:
        wrl::ComPtr<IWICBitmapSource> m_inner;
    };

    // A GIF playback context with test-chosen frame delays. Counts the native decoders the context takes and
    // signals each release. AsyncImageDecoder calls it under its shared state lock.
    //
    // The context's first native decoder is the one EncodedImageData created while parsing, which it hands over
    // without reading the encoded data again (EncodedImageData::CreateWicBitmapDecoder). Every later native decoder
    // reads the encoded data, and nothing else reads it while frames are decoded.
    class GifPlaybackProbe final : public IImageDecoder
    {
    public:
        GifPlaybackProbe(FrameDelayPolicy frameDelay, int unreadableFrame)
            : m_frameDelay(std::move(frameDelay)), m_unreadableFrame(unreadableFrame) {}

        _Check_return_ HRESULT DecodeFrame(
            _In_ EncodedImageData& encodedImageData,
            _In_ const ImageDecodeParams& decodeParams,
            int frameIndex,
            _Out_ wrl::ComPtr<IWICBitmapSource>& bitmapSource,
            _Out_ std::chrono::milliseconds& frameDelay) override
        {
            const size_t readsBefore = m_encodedDataReads;
            IFC_RETURN(m_decoder.DecodeFrame(encodedImageData, decodeParams, frameIndex, bitmapSource, frameDelay));
            if (!m_hasDecoded || m_encodedDataReads != readsBefore)
            {
                ++m_decodersTaken;
            }
            m_hasDecoded = true;
            if (frameIndex == m_unreadableFrame)
            {
                bitmapSource = wrl::Make<UnreadableBitmapSource>(std::move(bitmapSource));
            }
            frameDelay = m_frameDelay(frameIndex);
            return S_OK;
        }

        void ReleaseRetainedResources() override
        {
            m_decoder.ReleaseRetainedResources();

            std::lock_guard<std::mutex> lock(m_mutex);
            ++m_releases;
            m_released.notify_all();
        }

        bool WaitForRelease()
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            const bool released = m_released.wait_for(lock, c_waitTimeout, [this] { return m_releases > 0; });
            m_releases = 0;
            return released;
        }

        size_t GetDecodersTaken() const { return m_decodersTaken; }

        // Counts reads of the encoded image data. Only written while the data is parsed, before playback starts, and
        // by DecodeFrame.
        size_t& EncodedDataReads() { return m_encodedDataReads; }

    private:
        WicAnimatedGifDecoder m_decoder;
        FrameDelayPolicy m_frameDelay;
        int m_unreadableFrame;
        size_t m_encodedDataReads = 0;
        bool m_hasDecoded = false;
        std::atomic<size_t> m_decodersTaken{ 0 };
        std::mutex m_mutex;
        std::condition_variable m_released;
        size_t m_releases = 0;
    };

    // Collects the frames AsyncImageDecoder presents. OnDecode runs on thread pool threads, or on the calling
    // thread when stopping or cleaning up presents a frame that is already decoded.
    class PresentedFrames : public IImageDecodeCallback
    {
    public:
        _Check_return_ HRESULT OnDecode(
            _In_ xref_ptr<IImageAvailableResponse> spResponse,
            _In_ uint64_t requestId) override
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_results.push_back(spResponse->GetDecodingResult());
            m_surfaces.push_back(spResponse->GetSurface());
            m_presented.notify_all();
            return S_OK;
        }

        // Waits until frameCount frames are presented and returns their decoding results.
        std::vector<HRESULT> WaitForResults(size_t frameCount)
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            VERIFY_IS_TRUE(m_presented.wait_for(lock, c_waitTimeout, [&] { return m_results.size() >= frameCount; }));
            return m_results;
        }

        // Waits until frameCount frames are presented and returns their CRCs.
        std::vector<uint32_t> WaitForFrames(size_t frameCount)
        {
            std::vector<HRESULT> results;
            std::vector<xref_ptr<OfferableSoftwareBitmap>> surfaces;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                VERIFY_IS_TRUE(m_presented.wait_for(lock, c_waitTimeout, [&] { return m_surfaces.size() >= frameCount; }));
                results = m_results;
                surfaces = m_surfaces;
            }

            std::vector<uint32_t> crcs;
            for (size_t i = 0; i < frameCount; ++i)
            {
                VERIFY_SUCCEEDED(results[i]);
                crcs.push_back(GetImageCrc32(surfaces[i]));
            }
            return crcs;
        }

    private:
        std::mutex m_mutex;
        std::condition_variable m_presented;
        std::vector<HRESULT> m_results;
        std::vector<xref_ptr<OfferableSoftwareBitmap>> m_surfaces;
    };

    struct GifPlayback
    {
        xref_ptr<PresentedFrames> frames;
        GifPlaybackProbe* probe = nullptr; // owned by decoder
        std::unique_ptr<AsyncImageDecoder> decoder;
    };

    // Starts autoplay at natural size, as a BitmapImage does. Frame unreadableFrame decodes but can't be realized.
    GifPlayback StartGifPlayback(_In_ const wchar_t* fileName, FrameDelayPolicy frameDelay, int unreadableFrame = -1)
    {
        auto probe = std::make_unique<GifPlaybackProbe>(std::move(frameDelay), unreadableFrame);

        // As GetFileEncodedData, but the probe counts the reads of the encoded data.
        auto rawData = wil::make_unique_failfast<CountingRawData>(
            GetFileData(GetImageResourcesPath() + fileName), probe->EncodedDataReads());
        auto encodedData = std::make_shared<EncodedImageData>(std::move(rawData), 0u);
        VERIFY_SUCCEEDED(encodedData->Parse(nullptr, wf::Size{ 0, 0 }));

        GifPlayback playback;
        playback.frames = make_xref<PresentedFrames>();
        playback.probe = probe.get();
        playback.decoder = std::make_unique<AsyncImageDecoder>(
            std::move(probe),
            std::move(encodedData),
            true /* isAutoPlay */,
            xref::get_weakref(playback.frames));

        VERIFY_SUCCEEDED(playback.decoder->SetDecodeParams(
            make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString()), 0));
        return playback;
    }

    // Expected CRCs for looped_transparent.gif frames [firstFrame, firstFrame + frameCount), wrapping at the last frame.
    std::vector<uint32_t> GetLoopedTransparentCrcs(int firstFrame, int frameCount)
    {
        std::vector<uint32_t> crcs;
        for (int i = firstFrame; i < firstFrame + frameCount; ++i)
        {
            crcs.push_back(c_loopedTransparentCrcs[i % c_loopedTransparentFrameCount]);
        }
        return crcs;
    }

    void AppendCrcs(_Inout_ std::vector<uint32_t>& crcs, const std::vector<uint32_t>& more)
    {
        crcs.insert(crcs.end(), more.begin(), more.end());
    }

    void VerifyFrameCrcs(const std::vector<uint32_t>& expected, const std::vector<uint32_t>& actual)
    {
        WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

        VERIFY_ARE_EQUAL(expected.size(), actual.size());
        for (size_t i = 0; i < expected.size(); ++i)
        {
            if (expected[i] != actual[i])
            {
                LOG_OUTPUT(L"Presented frame %u: expected CRC 0x%08x, actual 0x%08x",
                    static_cast<unsigned int>(i), expected[i], actual[i]);
            }
            VERIFY_ARE_EQUAL(expected[i], actual[i]);
        }
    }
}

namespace Windows { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Imaging {

bool AnimatedGifUnitTests::ClassSetup()
{
    CoInitHelper::EnsureCoInitialized();
    return true;
}

void AnimatedGifUnitTests::ReuseDecoderAcrossFramesAndResizes()
{
    size_t bufferRequests = 0;
    auto rawData = wil::make_unique_failfast<CountingRawData>(
        GetFileData(GetImageResourcesPath() + L"animatedgif\\08bS4.gif"), bufferRequests);
    auto encodedData = std::make_shared<EncodedImageData>(std::move(rawData));
    VERIFY_SUCCEEDED(encodedData->Parse(nullptr, {}));
    VERIFY_ARE_NOT_EQUAL(size_t{0}, bufferRequests);
    bufferRequests = 0;

    WicAnimatedGifDecoder decoder;
    struct Frame
    {
        int index;
        uint32_t size;
        uint32_t crc;
    };
    const Frame frames[] =
    {
        {0, 0, 0x2e040a5c},
        {0, 0, 0x2e040a5c},
        {1, 16, 0xc1750cdd},
        {0, 16, 0x7d7e5b0d},
        {1, 16, 0xc1750cdd},
        {0, 0, 0x2e040a5c},
    };
    auto verifyFrame = [&](WicAnimatedGifDecoder& context, const Frame& frame)
    {
        auto params = make_xref<ImageDecodeParams>(
            pixelColor32bpp_A8R8G8B8, frame.size, frame.size, false, 0, xstring_ptr::EmptyString());
        wrl::ComPtr<IWICBitmapSource> source;
        std::chrono::milliseconds delay;
        VERIFY_SUCCEEDED(context.DecodeFrame(*encodedData, *params, frame.index, source, delay));
        xref_ptr<OfferableSoftwareBitmap> output;
        VERIFY_SUCCEEDED(ImagingUtility::RealizeBitmapSource(encodedData->GetMetadata(), source.Get(), *params, output));
        VERIFY_ARE_EQUAL(frame.size == 0 ? 173u : frame.size, output->GetWidth());
        VERIFY_ARE_EQUAL(frame.size == 0 ? 120u : frame.size, output->GetHeight());
        VERIFY_ARE_EQUAL(frame.crc, GetImageCrc32(output));
    };

    for (const auto& frame : frames)
    {
        verifyFrame(decoder, frame);
        VERIFY_ARE_EQUAL(size_t{0}, bufferRequests);
    }

    // A second playback context needs its own native decoder even when encoded data is shared.
    WicAnimatedGifDecoder secondDecoder;
    verifyFrame(secondDecoder, frames[0]);
    VERIFY_ARE_NOT_EQUAL(size_t{0}, bufferRequests);
    const size_t secondContextRequests = bufferRequests;
    verifyFrame(decoder, frames[2]);
    verifyFrame(secondDecoder, frames[0]);
    VERIFY_ARE_EQUAL(secondContextRequests, bufferRequests);
}

void AnimatedGifUnitTests::ReleaseDecoderWhenPlaybackEnds()
{
    // Two frames and no loop count, so it plays once.
    auto playback = StartGifPlayback(L"animatedgif\\2_frames_once.gif", [](int) { return c_shortFrameDelay; });

    playback.frames->WaitForFrames(2);
    VERIFY_IS_TRUE(playback.probe->WaitForRelease());
    VERIFY_ARE_EQUAL(size_t{1}, playback.probe->GetDecodersTaken());
}

void AnimatedGifUnitTests::ReleaseDecoderOnStopAndReplay()
{
    // Wait after every last frame so each loop ends at a known point.
    auto playback = StartGifPlayback(L"animatedgif\\looped_transparent.gif", [](int frameIndex)
    {
        return (frameIndex == c_loopedTransparentFrameCount - 1) ? c_holdFrameDelay : c_shortFrameDelay;
    });

    auto expected = GetLoopedTransparentCrcs(0, c_loopedTransparentFrameCount);
    VerifyFrameCrcs(expected, playback.frames->WaitForFrames(expected.size()));
    VERIFY_ARE_EQUAL(size_t{1}, playback.probe->GetDecodersTaken());

    // Stop presents frame 0 again and releases the native decoder.
    VERIFY_SUCCEEDED(playback.decoder->StopAnimation());
    AppendCrcs(expected, GetLoopedTransparentCrcs(0, 1));
    VerifyFrameCrcs(expected, playback.frames->WaitForFrames(expected.size()));
    VERIFY_IS_TRUE(playback.probe->WaitForRelease());
    VERIFY_ARE_EQUAL(size_t{1}, playback.probe->GetDecodersTaken());

    // The replay takes one new native decoder for all of its frames and composes them as before.
    VERIFY_SUCCEEDED(playback.decoder->PlayAnimation());
    AppendCrcs(expected, GetLoopedTransparentCrcs(0, c_loopedTransparentFrameCount));
    VerifyFrameCrcs(expected, playback.frames->WaitForFrames(expected.size()));
    VERIFY_ARE_EQUAL(size_t{2}, playback.probe->GetDecodersTaken());
}

void AnimatedGifUnitTests::ReleaseDecoderOnSuspendAndDeviceLoss()
{
    // Wait after a middle frame so playback is suspended between two composed frames.
    const int holdFrame = 12;
    auto playback = StartGifPlayback(L"animatedgif\\looped_transparent.gif", [holdFrame](int frameIndex)
    {
        return (frameIndex == holdFrame) ? c_holdFrameDelay : c_shortFrameDelay;
    });

    auto expected = GetLoopedTransparentCrcs(0, holdFrame + 1);
    VerifyFrameCrcs(expected, playback.frames->WaitForFrames(expected.size()));

    // Released once the decode of the next frame finishes.
    playback.decoder->SuspendAnimation();
    VERIFY_IS_TRUE(playback.probe->WaitForRelease());

    // Resume takes one new native decoder, composes the next frames on top of the earlier ones, and keeps it into
    // the next loop.
    VERIFY_SUCCEEDED(playback.decoder->ResumeAnimation());
    AppendCrcs(expected, GetLoopedTransparentCrcs(holdFrame + 1, c_loopedTransparentFrameCount));
    VerifyFrameCrcs(expected, playback.frames->WaitForFrames(expected.size()));
    VERIFY_ARE_EQUAL(size_t{2}, playback.probe->GetDecodersTaken());

    playback.decoder->CleanupDeviceRelatedResources();
    VERIFY_IS_TRUE(playback.probe->WaitForRelease());
}

void AnimatedGifUnitTests::ReleaseDecoderWhenFrameFailsToRealize()
{
    // A looping GIF whose sixth frame decodes but can't be realized, so playback stops there.
    const int unreadableFrame = 5;
    auto playback = StartGifPlayback(L"animatedgif\\looped_transparent.gif", [](int) { return c_shortFrameDelay; }, unreadableFrame);

    const auto results = playback.frames->WaitForResults(unreadableFrame + 1);
    for (int i = 0; i < unreadableFrame; ++i)
    {
        VERIFY_SUCCEEDED(results[i]);
    }
    VERIFY_ARE_EQUAL(WINCODEC_ERR_BADIMAGE, results[unreadableFrame]);

    VERIFY_IS_TRUE(playback.probe->WaitForRelease());
    VERIFY_ARE_EQUAL(size_t{1}, playback.probe->GetDecodersTaken());
}

void AnimatedGifUnitTests::KeepDecoderAcrossLoops()
{
    // Wait after the last frame of the second loop.
    auto playback = StartGifPlayback(L"animatedgif\\looped_transparent.gif", [lastFrameDecodes = 0](int frameIndex) mutable
    {
        return (frameIndex == c_loopedTransparentFrameCount - 1 && ++lastFrameDecodes == 2) ? c_holdFrameDelay : c_shortFrameDelay;
    });

    const auto expected = GetLoopedTransparentCrcs(0, 2 * c_loopedTransparentFrameCount);
    VerifyFrameCrcs(expected, playback.frames->WaitForFrames(expected.size()));
    VERIFY_ARE_EQUAL(size_t{1}, playback.probe->GetDecodersTaken());
}

void AnimatedGifUnitTests::GlobalMetadata1()
{
    auto fileName = GetImageResourcesPath() + L"animatedgif\\08bMAnim2.gif";
    auto fileData = GetFileData(fileName);

    wrl::ComPtr<IWICBitmapDecoder> spBitmapDecoder;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetBitmapDecoder(fileData, spBitmapDecoder));

    ImageMetadata imageMetadata;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetMetadata(spBitmapDecoder, imageMetadata));

    VERIFY_ARE_EQUAL(imageMetadata.width, 107);
    VERIFY_ARE_EQUAL(imageMetadata.height, 35);
    VERIFY_ARE_EQUAL(imageMetadata.frameCount, 15);
    VERIFY_ARE_EQUAL(imageMetadata.loopCount, 1000);
}

void AnimatedGifUnitTests::GlobalMetadata2()
{
    auto fileName = GetImageResourcesPath() + L"animatedgif\\08bS4.gif";
    auto fileData = GetFileData(fileName);

    wrl::ComPtr<IWICBitmapDecoder> spBitmapDecoder;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetBitmapDecoder(fileData, spBitmapDecoder));

    ImageMetadata imageMetadata;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetMetadata(spBitmapDecoder, imageMetadata));

    VERIFY_ARE_EQUAL(imageMetadata.width, 173);
    VERIFY_ARE_EQUAL(imageMetadata.height, 120);
    VERIFY_ARE_EQUAL(imageMetadata.frameCount, 2);
    VERIFY_ARE_EQUAL(imageMetadata.loopCount, 0);
}

void AnimatedGifUnitTests::DeltaFramesImages()
{
    ValidateAllDeltaFrameImages(
        GetImageResourcesPath() + L"animatedgif\\08bSAnim3.gif",
        "08bSAnim3");
}

void AnimatedGifUnitTests::DeltaFramesCrc32()
{
    // TODO: This can be changed to use Crc32List directly when the compiler supports it.
    const uint32_t expectedFrameCrcValues[] =
    {
        0x7d8c03ea,
        0xe53997cb,
        0xdd084eec,
        0x47ccdb8f,
        0xa24ae118,
        0xac944cc3,
        0x8b7d2fad,
        0xb541dc7b,
        0x8b7d2fad,
        0xac944cc3,
        0xa24ae118,
        0x47ccdb8f,
        0xdd084eec,
        0xe53997cb,
    };

    ValidateAllDeltaFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\08bSAnim3.gif",
        L"AnimatedGifUnitTests_DeltaFramesCrc32",
        Crc32List(expectedFrameCrcValues, expectedFrameCrcValues + ARRAY_SIZE(expectedFrameCrcValues)));
}

void AnimatedGifUnitTests::_08bSAnim3()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0x7d8c03ea,
        0xe53997cb,
        0xdd084eec,
        0x47ccdb8f,
        0xa24ae118,
        0xac944cc3,
        0x8b7d2fad,
        0xb541dc7b,
        0x8b7d2fad,
        0xac944cc3,
        0xa24ae118,
        0x47ccdb8f,
        0xdd084eec,
        0xe53997cb,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\08bSAnim3.gif",
        L"AnimatedGifUnitTests_08bSAnim3",
        crc32List);
}

void AnimatedGifUnitTests::c0()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0x94e85f69,
        0x2f307269,
        0xccc7888f,
        0xe9a1b656,
        0xe5d1aa1f,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\disposalmethod\\c0.gif",
        L"AnimatedGifUnitTests_c0",
        crc32List);
}

void AnimatedGifUnitTests::c1()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0xb56a3479,
        0x0faa1006,
        0x7672b965,
        0xd533c4c6,
        0xab2d5cef,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\disposalmethod\\c1.gif",
        L"AnimatedGifUnitTests_c1",
        crc32List);
}

void AnimatedGifUnitTests::c2()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0x2bdcbf2c,
        0xc21cb914,
        0x59b3d64a,
        0xb0e3ab8f,
        0x5875447f,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\disposalmethod\\c2.gif",
        L"AnimatedGifUnitTests_c2",
        crc32List);
}

void AnimatedGifUnitTests::c3()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0x15268d9c,
        0xc664584f,
        0xf9b3b088,
        0x40283dd1,
        0x678217da,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\disposalmethod\\c3.gif",
        L"AnimatedGifUnitTests_c3",
        crc32List);
}

void AnimatedGifUnitTests::GifTest()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0xfac02ba2,
        0xbd67c8cd,
        0xac2d3371,
        0x51c7508f,
        0x72b2f959,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\disposalmethod\\GifTest.gif",
        L"AnimatedGifUnitTests_GifTest",
        crc32List);
}

void AnimatedGifUnitTests::GifTest2()
{
    const uint32_t expectedFrameCrcValues[] =
    {
        0x2eb9c7e8,
        0x8c1323df,
        0xaeda9049,
        0xae7f071b,
    };
    Crc32List crc32List(std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));
    crc32List.insert(crc32List.end(), std::begin(expectedFrameCrcValues), std::end(expectedFrameCrcValues));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\disposalmethod\\GifTest2.gif",
        L"AnimatedGifUnitTests_GifTest2",
        crc32List);
}

void AnimatedGifUnitTests::LoopedTransparent()
{
    Crc32List crc32List(std::begin(c_loopedTransparentCrcs), std::end(c_loopedTransparentCrcs));
    crc32List.insert(crc32List.end(), std::begin(c_loopedTransparentCrcs), std::end(c_loopedTransparentCrcs));

    ValidateAllFramesCrc32(
        GetImageResourcesPath() + L"animatedgif\\looped_transparent.gif",
        L"AnimatedGifUnitTests_looped_transparent",
        crc32List);
}

void AnimatedGifUnitTests::FrameDelay()
{
    auto fileName = GetImageResourcesPath() + L"animatedgif\\08bMAnim2.gif";
    auto encodedImageData = GetFileEncodedData(fileName);
    auto imageDecoder = WicService::GetInstance().CreateDefaultDecoder(encodedImageData->GetMetadata());
    auto decodeParams = make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString());

    VERIFY_ARE_EQUAL(encodedImageData->GetMetadata().frameCount, 15);

    for (int frameIndex = 0; frameIndex < 15; ++frameIndex)
    {
        // Check every frame twice because decoder may cache results
        for (int i = 0; i < 2; i++)
        {
            wrl::ComPtr<IWICBitmapSource> bitmapSource;
            std::chrono::milliseconds delay{ 0xBADBEEF };
            VERIFY_SUCCEEDED(imageDecoder->DecodeFrame(
                *encodedImageData,
                *decodeParams,
                frameIndex,
                bitmapSource,
                delay));

            VERIFY_ARE_EQUAL(delay.count(), 100);
        }
    }
}

void AnimatedGifUnitTests::ValidateAllDeltaFrameImages(
    _In_ const WEX::Common::String& fileName,
    _In_ const WEX::Common::String& imageName
    )
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    auto fileData = GetFileData(fileName);

    wrl::ComPtr<IWICBitmapDecoder> spBitmapDecoder;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetBitmapDecoder(fileData, spBitmapDecoder));

    ImageMetadata imageMetadata;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetMetadata(spBitmapDecoder, imageMetadata));

    auto frameProvider = [&](uint32_t frameIndex)
    {
        WicAnimatedGifDecoder::DeltaFrameInfo gifDeltaFrameInfo;
        wrl::ComPtr<IWICBitmapSource> spBitmapSource;
        VERIFY_SUCCEEDED(WicAnimatedGifDecoder::CreateDeltaFrameSource(
            spBitmapDecoder,
            frameIndex,
            gifDeltaFrameInfo,
            spBitmapSource));

        return CreateSoftwareBitmapFromWicBitmapSource(spBitmapSource);
    };

    ValidateAllBitmaps(
        spBitmapDecoder,
        frameProvider,
        imageName);
}

void AnimatedGifUnitTests::ValidateAllBitmaps(
    _In_ const wrl::ComPtr<IWICBitmapDecoder>& spWicBitmapDecoder,
    _In_ BitmapProvider bitmapProvider,
    _In_ const WEX::Common::String& imageName
    )
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    bool allImagesMatch = true;
    uint32_t frameCount;
    VERIFY_SUCCEEDED(spWicBitmapDecoder->GetFrameCount(&frameCount));

    for (uint32_t frameIndex = 0; frameIndex < frameCount; frameIndex++)
    {
        auto spSoftwareBitmap = bitmapProvider(frameIndex);

        WEX::Common::String imageNameNumber = imageName;
        imageNameNumber.AppendFormat(L".%lu", frameIndex);
        if (!ValidateImage(
            spSoftwareBitmap,
            imageNameNumber))
        {
            allImagesMatch = false;
        }
    }

    VERIFY_IS_TRUE(allImagesMatch);
}

void AnimatedGifUnitTests::ValidateAllDeltaFramesCrc32(
    _In_ const WEX::Common::String& fileName,
    _In_ const WEX::Common::String& imageName,
    _In_ const Crc32List& expectedFrameCrcValues
    )
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    auto fileData = GetFileData(fileName);

    wrl::ComPtr<IWICBitmapDecoder> spBitmapDecoder;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetBitmapDecoder(fileData, spBitmapDecoder));

    ImageMetadata imageMetadata;
    VERIFY_SUCCEEDED(WicService::GetInstance().GetMetadata(spBitmapDecoder, imageMetadata));

    auto frameProvider = [&](uint32_t frameIndex)
    {
        wrl::ComPtr<IWICBitmapSource> spBitmapSource;
        WicAnimatedGifDecoder::DeltaFrameInfo gifDeltaFrameInfo;
        VERIFY_SUCCEEDED(WicAnimatedGifDecoder::CreateDeltaFrameSource(
            spBitmapDecoder,
            frameIndex,
            gifDeltaFrameInfo,
            spBitmapSource));

        return CreateSoftwareBitmapFromWicBitmapSource(spBitmapSource);
    };

    ValidateAllBitmapsCrc32(
        spBitmapDecoder,
        frameProvider,
        imageName,
        expectedFrameCrcValues);
}

void AnimatedGifUnitTests::ValidateAllFramesCrc32(
    _In_ const WEX::Common::String& fileName,
    _In_ const WEX::Common::String& imageName,
    _In_ const Crc32List& expectedFrameCrcValues
    )
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    auto spEncodedImageData = GetFileEncodedData(fileName);

    auto spWicImageDecoder = WicService::GetInstance().CreateDefaultDecoder(spEncodedImageData->GetMetadata());

    auto frameProvider = [&](uint32_t frameIndex)
    {
        auto decodeParams = make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 0, 0, false, 0 /* imageId */, xstring_ptr::EmptyString());
        wrl::ComPtr<IWICBitmapSource> bitmapSource;
        std::chrono::milliseconds delay;
        VERIFY_SUCCEEDED(spWicImageDecoder->DecodeFrame(
            *spEncodedImageData,
            *decodeParams,
            frameIndex % spEncodedImageData->GetMetadata().frameCount,
            bitmapSource,
            delay));

        xref_ptr<OfferableSoftwareBitmap> spSoftwareBitmap;
        VERIFY_SUCCEEDED(ImagingUtility::RealizeBitmapSource(
            spEncodedImageData->GetMetadata(),
            bitmapSource.Get(),
            *decodeParams,
            spSoftwareBitmap));

        return spSoftwareBitmap;
    };

    wrl::ComPtr<IWICBitmapDecoder> spWicBitmapDecoder;
    VERIFY_SUCCEEDED(spEncodedImageData->CreateWicBitmapDecoder(spWicBitmapDecoder));

    ValidateAllBitmapsCrc32(
        spWicBitmapDecoder,
        frameProvider,
        imageName,
        expectedFrameCrcValues);
}


// This algorithm iterates through all frames, checks if there is a CRC mismatch.  If there is,
// it will output a list of all frame CRC's (which can be copy pasted into code as reference).
// It also has an optional outputImages parameter to output images for visual validation.
// TODO: During testing phase, consider moving this to a file for master verification.
void AnimatedGifUnitTests::ValidateAllBitmapsCrc32(
    _In_ const wrl::ComPtr<IWICBitmapDecoder>& spWicBitmapDecoder,
    _In_ BitmapProvider bitmapProvider,
    _In_ const WEX::Common::String& imageName,
    _In_ const Crc32List& expectedFrameCrcValues
    )
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    bool allImagesMatch = true;
    std::vector<uint32_t> actualFrameCrcValues;

    uint32_t frameCount;
    VERIFY_SUCCEEDED(spWicBitmapDecoder->GetFrameCount(&frameCount));

    if (frameCount < expectedFrameCrcValues.size())
    {
        // For looping validation
        frameCount = static_cast<uint32_t>(expectedFrameCrcValues.size());
    }

    for (uint32_t frameIndex = 0; frameIndex < frameCount; frameIndex++)
    {
        auto spSoftwareBitmap = bitmapProvider(frameIndex);

        auto actualFrameCrc32 = GetImageCrc32(spSoftwareBitmap);
        actualFrameCrcValues.push_back(actualFrameCrc32);

        auto match = true;
        if (frameIndex >= expectedFrameCrcValues.size() ||
            actualFrameCrc32 != expectedFrameCrcValues[frameIndex])
        {
            allImagesMatch = false;
            match = false;
        }

        if (!match)
        {
            WEX::Common::String imageNameNumber = GetImageOutputPath() + imageName;
            imageNameNumber.AppendFormat(L".%lu.png", frameIndex);
            SaveImageToPngFile(spSoftwareBitmap, imageNameNumber);
        }
    }

    if (!allImagesMatch)
    {
        WEX::Common::String actualCrcList = "{\n";
        for (auto actualFrameCrcValue : actualFrameCrcValues)
        {
            actualCrcList.AppendFormat(L"    0x%08lx,\n", actualFrameCrcValue);
        }
        actualCrcList += "}\n";

        LOG_OUTPUT(L"Image mismatch, Frame CRC list:");
        LOG_OUTPUT(L"%s", actualCrcList.GetBuffer());
    }

    VERIFY_IS_TRUE(allImagesMatch);
}

} } } } } }
