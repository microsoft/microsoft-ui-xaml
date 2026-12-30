// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ImageDecodeCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <FileLoader.h>
#include <algorithm>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const uint32_t c_red = 0xFFFF0000;
    const uint32_t c_green = 0xFF00FF00;
    const uint32_t c_blue = 0xFF0000FF;

    Platform::String^ GetImagePath(const wchar_t* fileName)
    {
        return GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\image\\" + ref new Platform::String(fileName);
    }

    // An .ico with one solid 32bpp BMP image (empty AND mask) per { size, color } entry, written in the given order.
    // Each brokenSizes entry adds a directory entry of that size, after the images, whose image data lies past the end
    // of the file.
    wsts::IRandomAccessStream^ CreateIcoStream(const std::vector<std::pair<uint32_t, uint32_t>>& images, const std::vector<uint32_t>& brokenSizes = {})
    {
        std::vector<uint8_t> bytes;
        const auto put = [&bytes](uint32_t value, int size)
        {
            for (int i = 0; i < size; ++i)
            {
                bytes.push_back(static_cast<uint8_t>(value >> (8 * i)));
            }
        };
        const auto maskSize = [](uint32_t size) { return (size + 31) / 32 * 4 * size; };
        const auto dataSizeOf = [&maskSize](uint32_t size) { return 40 + size * size * 4 + maskSize(size); };
        const uint32_t entryCount = static_cast<uint32_t>(images.size() + brokenSizes.size());
        put(0, 2);
        put(1, 2);
        put(entryCount, 2);
        uint32_t offset = 6 + 16 * entryCount;
        for (const auto& image : images)
        {
            const uint32_t dataSize = dataSizeOf(image.first);
            put(image.first, 1); put(image.first, 1); put(0, 2); put(1, 2); put(32, 2); put(dataSize, 4); put(offset, 4);
            offset += dataSize;
        }
        for (const uint32_t brokenSize : brokenSizes)
        {
            put(brokenSize, 1); put(brokenSize, 1); put(0, 2); put(1, 2); put(32, 2); put(dataSizeOf(brokenSize), 4); put(offset + 4096, 4);
        }
        for (const auto& image : images)
        {
            put(40, 4); put(image.first, 4); put(2 * image.first, 4); put(1, 2); put(32, 2);
            bytes.insert(bytes.end(), 24, 0);
            for (uint32_t i = 0; i < image.first * image.first; ++i)
            {
                put(image.second, 4);
            }
            bytes.insert(bytes.end(), maskSize(image.first), 0);
        }

        auto stream = ref new wsts::InMemoryRandomAccessStream();
        auto writer = ref new wsts::DataWriter(stream);
        writer->WriteBytes(Platform::ArrayReference<uint8_t>(bytes.data(), static_cast<unsigned int>(bytes.size())));
        Concurrency::create_task(writer->StoreAsync()).wait();
        writer->DetachStream();
        return stream;
    }

    bool IsGifFrameColor(uint32_t color)
    {
        return IsNearColor(color, c_blue) || IsNearColor(color, c_red);
    }

    // A 100x100 Image showing animated GIFs. XAML objects are created and released on the UI thread.
    class GifHarness
    {
    public:
        void Create()
        {
            RunOnUIThread([&]()
            {
                m_image = ref new xaml_controls::Image();
                m_image->Width = 100;
                m_image->Height = 100;
                m_image->Stretch = xaml_media::Stretch::Fill;
                auto root = ref new xaml_controls::Canvas();
                root->Children->Append(m_image);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // The source is set after the Image is in the tree.
        void Show(const wchar_t* fileName, bool autoPlay)
        {
            LOG_OUTPUT(L"> Showing %s with AutoPlay=%d.", fileName, autoPlay);
            auto state = std::make_shared<ImageLoadState>();
            RunOnUIThread([&]()
            {
                if (m_bitmap)
                {
                    m_bitmap->Stop();
                }
                m_bitmap = CreateObservedBitmapImage(state);
                m_bitmap->AutoPlay = autoPlay;
                m_image->Source = m_bitmap;
                m_bitmap->UriSource = ref new wf::Uri(GetImagePath(fileName));
            });
            WaitForImageOpened(state);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(m_bitmap->IsAnimatedBitmap);
                VERIFY_ARE_EQUAL(autoPlay, m_bitmap->IsPlaying);
            });
        }

        uint32_t Color()
        {
            const uint32_t color = CaptureElement(m_image, 100.0)->At(10, 10);
            LOG_OUTPUT(L"Frame color %08x", color);
            return color;
        }

        bool WaitForColor(const wchar_t* what, const std::function<bool(uint32_t)>& predicate, ULONGLONG timeoutMs)
        {
            const ULONGLONG start = GetTickCount64();
            do
            {
                if (predicate(Color()))
                {
                    LOG_OUTPUT(L"Saw %s after %llu ms", what, GetTickCount64() - start);
                    return true;
                }
                Sleep(50);
            } while (GetTickCount64() - start < timeoutMs);
            LOG_OUTPUT(L"Did not see %s within %llu ms", what, timeoutMs);
            return false;
        }

        // Samples over more than one frame delay: a stopped animation keeps showing the same frame.
        void VerifyStaysColor(uint32_t expected, int samples, DWORD intervalMs)
        {
            for (int i = 0; i < samples; ++i)
            {
                Sleep(intervalMs);
                VERIFY_IS_TRUE(IsNearColor(Color(), expected));
            }
        }

        void Stop()
        {
            LOG_OUTPUT(L"> Stop");
            RunOnUIThread([&]()
            {
                m_bitmap->Stop();
                VERIFY_IS_FALSE(m_bitmap->IsPlaying);
            });
        }

        void Play()
        {
            LOG_OUTPUT(L"> Play");
            RunOnUIThread([&]()
            {
                m_bitmap->Play();
                VERIFY_IS_TRUE(m_bitmap->IsPlaying);
            });
        }

        void VerifyIsPlaying(bool expected)
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(expected, m_bitmap->IsPlaying);
            });
        }

        void Release()
        {
            RunOnUIThread([&]()
            {
                if (m_bitmap)
                {
                    try
                    {
                        m_bitmap->Stop();
                    }
                    catch (Platform::Exception^ e)
                    {
                        LOG_OUTPUT(L"Stop failed with 0x%08x", e->HResult);
                    }
                }
                m_bitmap = nullptr;
                m_image = nullptr;
            });
        }

    private:
        xaml_controls::Image^ m_image = nullptr;
        xaml_imaging::BitmapImage^ m_bitmap = nullptr;
    };
}

bool ImageDecodeCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool ImageDecodeCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool ImageDecodeCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

//------------------------------------------------------------------------
//
// MultiSizeIcon.ico holds solid 16x16 green, 32x32 blue and 48x48 red images. For a decode size the closest image
// is used, where stretching counts twice as much as shrinking (summed over width and height): 21 still uses 16x16
// (distance 20 vs 22), 22 uses 32x32 (20 vs 24), 37 uses 32x32 (20 vs 22) and 38 uses 48x48 (20 vs 24).
// MultiSizeIconSmallPng.ico has the same 32x32 and 48x48 images, but a 16x16 PNG that WIC lists and cannot decode
// next to BMP images, so a 16x16 decode falls back to the image used for the natural size.
//
//------------------------------------------------------------------------
void ImageDecodeCoverageIntegrationTests::VerifyIcoBitmapImageDecodesClosestFrame()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    xaml_controls::Image^ image = nullptr;
    xaml_controls::Image^ smallImage = nullptr;
    auto releaseElements = wil::scope_exit([&]()
    {
        RunOnUIThread([&]()
        {
            image = nullptr;
            smallImage = nullptr;
        });
    });

    // Scale 1 makes decode sizes physical pixels, so the 16x16 Image below is rendered at exactly 16x16 pixels.
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    RunOnUIThread([&]()
    {
        image = ref new xaml_controls::Image();
        image->Width = 40;
        image->Height = 40;
        image->Stretch = xaml_media::Stretch::Fill;
        smallImage = ref new xaml_controls::Image();
        smallImage->Width = 16;
        smallImage->Height = 16;
        smallImage->Stretch = xaml_media::Stretch::Fill;
        xaml_controls::Canvas::SetLeft(smallImage, 100);

        auto root = ref new xaml_controls::Canvas();
        root->Children->Append(image);
        root->Children->Append(smallImage);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    struct Decoded
    {
        uint32_t color;
        int pixelWidth;
        int pixelHeight;
    };

    // Shows the file (or icoStream when set) decoded at the given physical size in the 40x40 Image. Without a decode
    // size, the source is set before the BitmapImage is in the tree, so it is decoded at its natural size.
    wsts::IRandomAccessStream^ icoStream = nullptr;
    auto decode = [&](const wchar_t* fileName, int decodeWidth, int decodeHeight)
    {
        LOG_OUTPUT(L"> %s with DecodePixelWidth=%d DecodePixelHeight=%d", fileName, decodeWidth, decodeHeight);
        const bool naturalSize = (decodeWidth == 0 && decodeHeight == 0);
        auto state = std::make_shared<ImageLoadState>();
        xaml_imaging::BitmapImage^ bitmap = nullptr;
        RunOnUIThread([&]()
        {
            image->Source = nullptr;
            bitmap = CreateObservedBitmapImage(state);
            bitmap->DecodePixelWidth = decodeWidth;
            bitmap->DecodePixelHeight = decodeHeight;
            if (icoStream)
            {
                try
                {
                    bitmap->SetSource(icoStream->CloneStream());
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"SetSource failed with 0x%08x", e->HResult);
                    state->failed = true;
                    state->done->Set();
                }
            }
            else
            {
                bitmap->UriSource = ref new wf::Uri(GetImagePath(fileName));
            }
            if (!naturalSize)
            {
                image->Source = bitmap;
            }
        });
        if (naturalSize)
        {
            wh->WaitForIdle();
            RunOnUIThread([&]()
            {
                image->Source = bitmap;
            });
        }
        WaitForImageOpened(state);
        wh->WaitForIdle();

        auto captured = CaptureElementWhen(image, 40.0, 20, 20, &IsOpaque);
        Decoded result = { captured->At(20, 20), 0, 0 };
        const uint32_t corner = captured->At(3, 36);
        LOG_OUTPUT(L"Center %08x, corner %08x", result.color, corner);
        VERIFY_IS_TRUE(IsNearColor(corner, result.color));

        RunOnUIThread([&]()
        {
            result.pixelWidth = bitmap->PixelWidth;
            result.pixelHeight = bitmap->PixelHeight;
            image->Source = nullptr;
            bitmap = nullptr;
        });
        LOG_OUTPUT(L"PixelWidth %d, PixelHeight %d", result.pixelWidth, result.pixelHeight);
        return result;
    };

    // The natural size decode shows the image whose size BitmapImage reports.
    const auto colorOfImage = [](const Decoded& decoded)
    {
        VERIFY_ARE_EQUAL(decoded.pixelWidth, decoded.pixelHeight);
        return (decoded.pixelWidth == 16) ? c_green : (decoded.pixelWidth == 32) ? c_blue : (decoded.pixelWidth == 48) ? c_red : 0u;
    };
    const Decoded natural = decode(L"MultiSizeIcon.ico", 0, 0);
    VERIFY_ARE_NOT_EQUAL(0u, colorOfImage(natural));
    VERIFY_IS_TRUE(IsNearColor(natural.color, colorOfImage(natural)));

    struct DecodeCase
    {
        int width;
        int height;
        uint32_t color;
    };
    const DecodeCase cases[] =
    {
        { 16, 0, c_green },
        { 17, 16, c_green },
        { 21, 0, c_green },
        { 22, 0, c_blue },
        { 24, 0, c_blue },
        { 32, 0, c_blue },
        { 37, 0, c_blue },
        { 38, 0, c_red },
        { 48, 0, c_red },
        { 64, 0, c_red },
    };
    for (const auto& decodeCase : cases)
    {
        const Decoded decoded = decode(L"MultiSizeIcon.ico", decodeCase.width, decodeCase.height);
        VERIFY_IS_TRUE(IsNearColor(decoded.color, decodeCase.color));
        // PixelWidth/PixelHeight report the natural size whatever the decode size.
        VERIFY_ARE_EQUAL(natural.pixelWidth, decoded.pixelWidth);
        VERIFY_ARE_EQUAL(natural.pixelHeight, decoded.pixelHeight);
    }

    const Decoded smallPngNatural = decode(L"MultiSizeIconSmallPng.ico", 0, 0);
    VERIFY_IS_TRUE(IsNearColor(smallPngNatural.color, colorOfImage(smallPngNatural)));
    const Decoded smallPng16 = decode(L"MultiSizeIconSmallPng.ico", 16, 0);
    VERIFY_IS_TRUE(IsNearColor(smallPng16.color, smallPngNatural.color));
    const Decoded smallPng32 = decode(L"MultiSizeIconSmallPng.ico", 32, 0);
    VERIFY_IS_TRUE(IsNearColor(smallPng32.color, c_blue));

    // 16x16 red and 40x40 green are equally far from 24x24 (2 * 8 vs 16 per side). Frame 0 is only replaced by a
    // closer image, so it stays. WIC does not list .ico images in file order; frame 0 is the one PixelWidth reports.
    // 23x23 is closer to 16x16 (28 vs 34) and 25x25 closer to 40x40 (36 vs 30).
    icoStream = CreateIcoStream({ { 16, c_red }, { 40, c_green } });
    const Decoded tie = decode(L"16x16 red + 40x40 green .ico", 24, 24);
    VERIFY_ARE_EQUAL(tie.pixelWidth, tie.pixelHeight);
    VERIFY_IS_TRUE(tie.pixelWidth == 16 || tie.pixelWidth == 40);
    VERIFY_IS_TRUE(IsNearColor(tie.color, (tie.pixelWidth == 16) ? c_red : c_green));
    VERIFY_IS_TRUE(IsNearColor(decode(L"16x16 red + 40x40 green .ico", 23, 23).color, c_red));
    VERIFY_IS_TRUE(IsNearColor(decode(L"16x16 red + 40x40 green .ico", 25, 25).color, c_green));

    // Entries of 20x20 and 46x46 whose image data lies past the end of the file would be the closest images for 21x21
    // (2 per side, against 2 * 5 for 16x16 and 27 for 48x48) and for 44x44 (2 per side, against 4 for 48x48). They
    // cannot be read, so the closest readable images are used: 16x16 red and 48x48 blue. One of the two is never frame
    // 0, whatever order WIC lists the images in, so keeping frame 0 instead would show the other color.
    icoStream = CreateIcoStream({ { 16, c_red }, { 48, c_blue } }, { 20, 46 });
    const Decoded withBrokenNatural = decode(L"16x16 red + 48x48 blue + unreadable 20x20 and 46x46 .ico", 0, 0);
    VERIFY_IS_TRUE(withBrokenNatural.pixelWidth == 16 || withBrokenNatural.pixelWidth == 48);
    VERIFY_IS_TRUE(IsNearColor(withBrokenNatural.color, (withBrokenNatural.pixelWidth == 16) ? c_red : c_blue));
    VERIFY_IS_TRUE(IsNearColor(decode(L"16x16 red + 48x48 blue + unreadable 20x20 and 46x46 .ico", 21, 21).color, c_red));
    VERIFY_IS_TRUE(IsNearColor(decode(L"16x16 red + 48x48 blue + unreadable 20x20 and 46x46 .ico", 44, 44).color, c_blue));
    icoStream = nullptr;

    LOG_OUTPUT(L"> MultiSizeIcon.ico decoded to the render size of a 16x16 Image.");
    double rasterizationScale = 0;
    auto state = std::make_shared<ImageLoadState>();
    RunOnUIThread([&]()
    {
        rasterizationScale = smallImage->XamlRoot->RasterizationScale;
        auto bitmap = CreateObservedBitmapImage(state);
        smallImage->Source = bitmap;
        bitmap->UriSource = ref new wf::Uri(GetImagePath(L"MultiSizeIcon.ico"));
    });
    WaitForImageOpened(state);
    wh->WaitForIdle();
    const uint32_t renderSizeColor = CaptureElementWhen(smallImage, 16.0, 8, 8, &IsOpaque)->At(8, 8);
    LOG_OUTPUT(L"Rasterization scale %f, color %08x", rasterizationScale, renderSizeColor);
    VERIFY_ARE_EQUAL(1.0, rasterizationScale);
    VERIFY_IS_TRUE(IsNearColor(renderSizeColor, c_green));
}

//------------------------------------------------------------------------
//
// 08bS4.gif: two frames (blue, then red), 400 ms each, looping. 08bSAnim3.gif: 14 frames of 100 ms, only the first
// one red. Stop must always go back to the first frame and keep showing it.
//
//------------------------------------------------------------------------
void ImageDecodeCoverageIntegrationTests::VerifyAnimatedGifStopReturnsToFirstFrame()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    GifHarness gif;
    bool decodingSuspended = false;
    auto release = wil::scope_exit([&]()
    {
        if (decodingSuspended)
        {
            wh->SetSuspendOffThreadDecoding(false);
        }
        gif.Release();
    });
    gif.Create();

    const auto isRed = [](uint32_t color) { return IsNearColor(color, c_red); };
    const auto isBlue = [](uint32_t color) { return IsNearColor(color, c_blue); };
    const auto isOpaqueNotRed = [](uint32_t color) { return (color >> 24) == 0xFF && !IsNearColor(color, c_red); };

    LOG_OUTPUT(L"Case: Stop before the animation ever played.");
    gif.Show(L"animatedgif\\08bS4.gif", false /*autoPlay*/);
    VERIFY_IS_TRUE(gif.WaitForColor(L"the first frame", isBlue, 3000));
    gif.Stop();
    gif.VerifyStaysColor(c_blue, 3, 400);

    LOG_OUTPUT(L"Case: Stop in the middle of the animation, then Stop again.");
    gif.Show(L"animatedgif\\08bSAnim3.gif", true /*autoPlay*/);
    VERIFY_IS_TRUE(gif.WaitForColor(L"a later frame", isOpaqueNotRed, 5000));
    gif.Stop();
    VERIFY_IS_TRUE(gif.WaitForColor(L"the first frame", isRed, 5000));
    gif.VerifyStaysColor(c_red, 3, 300);
    gif.Stop();
    gif.VerifyStaysColor(c_red, 2, 300);
    gif.Play();
    VERIFY_IS_TRUE(gif.WaitForColor(L"a later frame", isOpaqueNotRed, 5000));

    LOG_OUTPUT(L"Case: Stop while a frame present was held up by suspended decoding.");
    gif.Show(L"animatedgif\\08bS4.gif", true /*autoPlay*/);
    VERIFY_IS_TRUE(gif.WaitForColor(L"the second frame", isRed, 3000));
    // While suspended, the thread presenting the next frame waits with the decoder locked, so the image must not be
    // touched on the UI thread until decoding resumes. After resuming, that present takes 3 more seconds; Stop waits
    // for it and then finds the following frame's decode just queued.
    wh->SetSuspendOffThreadDecoding(true);
    decodingSuspended = true;
    Sleep(1000);
    wh->SetSuspendOffThreadDecoding(false);
    decodingSuspended = false;
    gif.Stop();
    VERIFY_IS_TRUE(gif.WaitForColor(L"the first frame", isBlue, 8000));
    gif.VerifyStaysColor(c_blue, 3, 500);
    gif.Play();
    VERIFY_IS_TRUE(gif.WaitForColor(L"the second frame", isRed, 5000));
}

//------------------------------------------------------------------------
//
// 08bS4.gif alternates blue and red every 400 ms. Right after a new frame shows up, the next one is decoded and
// waits for its present time; a device lost then must present it rather than leave the image blank.
//
//------------------------------------------------------------------------
void ImageDecodeCoverageIntegrationTests::VerifyAnimatedGifDeviceLostWithPendingFrame()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    GifHarness gif;
    auto release = wil::scope_exit([&]()
    {
        gif.Release();
    });
    gif.Create();
    gif.Show(L"animatedgif\\08bS4.gif", true /*autoPlay*/);

    uint32_t shown = 0;
    VERIFY_IS_TRUE(gif.WaitForColor(L"a frame", [&shown](uint32_t color) { shown = color; return IsGifFrameColor(color); }, 3000));
    VERIFY_IS_TRUE(gif.WaitForColor(L"the next frame", [shown](uint32_t color) { return IsGifFrameColor(color) && !IsNearColor(color, shown); }, 3000));

    LOG_OUTPUT(L"> Simulating device lost.");
    wh->SimulateDeviceLost();
    wh->WaitForIdle();

    gif.VerifyIsPlaying(true);
    VERIFY_IS_TRUE(gif.WaitForColor(L"a frame after device lost", IsGifFrameColor, 2000));

    // The image never goes blank while the device recovers. Whether the frames keep alternating afterwards is not
    // checked: after a device lost, AsyncImageDecoder::CleanupDeviceRelatedResources leaves the decoder suspended and
    // only a render walk of the image resumes playback, so the animation can stay on one frame for good while
    // IsPlaying stays true. Once that is fixed, also verify the frames keep alternating (blue, then red).
    for (int sample = 0; sample < 3; ++sample)
    {
        Sleep(300);
        VERIFY_IS_TRUE(IsGifFrameColor(gif.Color()));
    }
    gif.VerifyIsPlaying(true);
}

//------------------------------------------------------------------------
//
// Images under a collapsed StackPanel are in the live tree but never measured, so their actual size comes from the
// 100x40 source and whichever of Width and Height is set: with Stretch=None the other dimension is the natural one,
// otherwise it follows the 5:2 aspect ratio.
//
//------------------------------------------------------------------------
void ImageDecodeCoverageIntegrationTests::VerifyStretchNoneImageWithoutLayoutUsesNaturalSize()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    struct SizeCase
    {
        const wchar_t* description;
        xaml_media::Stretch stretch;
        double width; // 0: not set
        double height; // 0: not set
        double expectedWidth;
        double expectedHeight;
    };
    const SizeCase cases[] =
    {
        { L"Stretch=None, only Height set", xaml_media::Stretch::None, 0, 20, 100, 20 },
        { L"Stretch=None, only Width set", xaml_media::Stretch::None, 50, 0, 50, 40 },
        { L"Stretch=Uniform, only Height set", xaml_media::Stretch::Uniform, 0, 20, 50, 20 },
        { L"Stretch=Uniform, only Width set", xaml_media::Stretch::Uniform, 50, 0, 50, 20 },
    };

    std::vector<xaml_controls::Image^> images;
    auto releaseElements = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            images.clear();
        });
    });

    RunOnUIThread([&]()
    {
        auto source = ref new xaml_imaging::WriteableBitmap(100, 40);
        auto collapsed = ref new xaml_controls::StackPanel();
        collapsed->Visibility = xaml::Visibility::Collapsed;
        for (const auto& sizeCase : cases)
        {
            auto image = ref new xaml_controls::Image();
            image->Stretch = sizeCase.stretch;
            if (sizeCase.width > 0)
            {
                image->Width = sizeCase.width;
            }
            if (sizeCase.height > 0)
            {
                image->Height = sizeCase.height;
            }
            image->Source = source;
            collapsed->Children->Append(image);
            images.push_back(image);
        }
        auto root = ref new xaml_controls::Canvas();
        root->Children->Append(collapsed);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    // The images compute their size when they update their state before a frame: tick the UI thread until they have.
    bool sized = false;
    for (int attempt = 0; attempt < 20 && !sized; ++attempt)
    {
        RunOnUIThread([&]()
        {
            sized = std::all_of(images.begin(), images.end(), [](xaml_controls::Image^ image) { return image->ActualWidth > 0 && image->ActualHeight > 0; });
        });
        if (!sized)
        {
            wh->SynchronouslyTickUIThread(1);
        }
    }

    struct Observed { float desiredWidth; float desiredHeight; double actualWidth; double actualHeight; };
    std::vector<Observed> observed;
    RunOnUIThread([&]()
    {
        for (auto image : images)
        {
            observed.push_back({ image->DesiredSize.Width, image->DesiredSize.Height, image->ActualWidth, image->ActualHeight });
        }
    });

    VERIFY_ARE_EQUAL(ARRAYSIZE(cases), observed.size());
    for (size_t i = 0; i < observed.size() && i < ARRAYSIZE(cases); ++i)
    {
        const auto& sizeCase = cases[i];
        LOG_OUTPUT(L"%s: actual size %.1f x %.1f, desired size %.1f x %.1f.", sizeCase.description,
            observed[i].actualWidth, observed[i].actualHeight, observed[i].desiredWidth, observed[i].desiredHeight);
        // Never measured.
        VERIFY_ARE_EQUAL(0.0f, observed[i].desiredWidth);
        VERIFY_ARE_EQUAL(0.0f, observed[i].desiredHeight);
        VERIFY_ARE_EQUAL(sizeCase.expectedWidth, observed[i].actualWidth);
        VERIFY_ARE_EQUAL(sizeCase.expectedHeight, observed[i].actualHeight);
    }
}

//------------------------------------------------------------------------
//
// With includeAllElements, hit testing skips the bounds checks and asks every element whether its content is hit. An
// Image hit-tests the rectangle that draws its source: a sourced Image is found where it is drawn and not elsewhere,
// and an Image without a source is not found at all, while its parent Border (no background) is.
//
//------------------------------------------------------------------------
void ImageDecodeCoverageIntegrationTests::VerifyImageHitTestingIncludesAllElements()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    xaml_controls::Canvas^ root = nullptr;
    xaml_controls::Image^ sourced = nullptr;
    xaml_controls::Border^ frame = nullptr;
    xaml_controls::Image^ sourceless = nullptr;
    auto releaseElements = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            sourceless = nullptr;
            frame = nullptr;
            sourced = nullptr;
            root = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        sourced = ref new xaml_controls::Image();
        sourced->Width = 50;
        sourced->Height = 50;
        sourced->Stretch = xaml_media::Stretch::Fill;
        sourced->Source = ref new xaml_imaging::WriteableBitmap(50, 50);
        xaml_controls::Canvas::SetLeft(sourced, 10);
        xaml_controls::Canvas::SetTop(sourced, 10);

        sourceless = ref new xaml_controls::Image();
        sourceless->Width = 40;
        sourceless->Height = 40;
        sourceless->Stretch = xaml_media::Stretch::Fill;
        frame = ref new xaml_controls::Border();
        frame->Width = 60;
        frame->Height = 60;
        frame->Child = sourceless;
        xaml_controls::Canvas::SetLeft(frame, 100);
        xaml_controls::Canvas::SetTop(frame, 10);

        root = ref new xaml_controls::Canvas();
        root->Children->Append(sourced);
        root->Children->Append(frame);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    wf::Point sourcedOrigin;
    wf::Point sourcelessOrigin;
    RunOnUIThread([&]()
    {
        sourcedOrigin = sourced->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0));
        sourcelessOrigin = sourceless->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0));
    });
    LOG_OUTPUT(L"Sourced image at (%.0f, %.0f), sourceless image at (%.0f, %.0f).", sourcedOrigin.X, sourcedOrigin.Y, sourcelessOrigin.X, sourcelessOrigin.Y);

    struct Hits
    {
        bool sourced = false;
        bool frame = false;
        bool sourceless = false;
    };
    // Hit tests a 10x10 rect (or its top-left point) at an offset from an element origin, including all elements.
    auto hitTest = [&](const wchar_t* description, const wf::Point& origin, float dx, float dy, bool usePoint)
    {
        Hits hits;
        RunOnUIThread([&]()
        {
            const wf::Point point(origin.X + dx, origin.Y + dy);
            auto elements = usePoint ?
                xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(point, root, true /*includeAllElements*/) :
                xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(wf::Rect(point.X, point.Y, 10, 10), root, true /*includeAllElements*/);
            hits.sourced = ContainsElement(elements, sourced);
            hits.frame = ContainsElement(elements, frame);
            hits.sourceless = ContainsElement(elements, sourceless);
        });
        LOG_OUTPUT(L"%s: sourced image %d, border %d, sourceless image %d.", description, hits.sourced, hits.frame, hits.sourceless);
        return hits;
    };

    Hits hits = hitTest(L"Rect inside the sourced image", sourcedOrigin, 20, 20, false);
    VERIFY_IS_TRUE(hits.sourced);
    VERIFY_IS_FALSE(hits.frame);

    hits = hitTest(L"Rect below the sourced image", sourcedOrigin, 0, 60, false);
    VERIFY_IS_FALSE(hits.sourced);
    VERIFY_IS_FALSE(hits.frame);

    hits = hitTest(L"Point inside the sourceless image", sourcelessOrigin, 20, 20, true);
    VERIFY_IS_TRUE(hits.frame);
    VERIFY_IS_FALSE(hits.sourceless);
    VERIFY_IS_FALSE(hits.sourced);

    hits = hitTest(L"Rect inside the sourceless image", sourcelessOrigin, 15, 15, false);
    VERIFY_IS_TRUE(hits.frame);
    VERIFY_IS_FALSE(hits.sourceless);

    LOG_OUTPUT(L"> Giving the sourceless image a source.");
    RunOnUIThread([&]()
    {
        sourceless->Source = ref new xaml_imaging::WriteableBitmap(40, 40);
    });
    wh->WaitForIdle();

    hits = hitTest(L"Point inside the image with its new source", sourcelessOrigin, 20, 20, true);
    VERIFY_IS_TRUE(hits.sourceless);
    VERIFY_IS_TRUE(hits.frame);

    hits = hitTest(L"Rect inside the image with its new source", sourcelessOrigin, 15, 15, false);
    VERIFY_IS_TRUE(hits.sourceless);
}

} } } } } }
