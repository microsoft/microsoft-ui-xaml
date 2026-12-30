// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>
#include <TestEvent.h>

#include <ppltasks.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

// Helpers shared by the text integration test classes in this folder (event counts and RenderTargetBitmap captures).
namespace TextIntegrationTestHelpers {

    // Waits (bounded) until 'counter' reaches 'expected', then for idle, and verifies that it did.
    inline void WaitForCount(const std::atomic<int>& counter, int expected, const wchar_t* what)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (counter.load() < expected)
        {
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline)
            {
                break;
            }
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
            ::Sleep(static_cast<DWORD>((std::min<long long>)(remaining, 20)));
        }
        test_infra::TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"%s: %d (expected at least %d)", what, counter.load(), expected);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(counter.load(), expected, what);
    }

    // BGRA8 pixels of a RenderTargetBitmap capture of an element.
    struct Capture
    {
        int width = 0;
        int height = 0;
        std::vector<BYTE> pixels;

        // Bounds-checked read of the pixel at (x, y): false outside the capture.
        bool TryGetPixel(int x, int y, BYTE& b, BYTE& g, BYTE& r, BYTE& a) const
        {
            if (x < 0 || y < 0 || x >= width || y >= height)
            {
                return false;
            }
            const size_t index = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
            if (index + 3 >= pixels.size())
            {
                return false;
            }
            b = pixels[index];
            g = pixels[index + 1];
            r = pixels[index + 2];
            a = pixels[index + 3];
            return true;
        }
    };

    // Captures 'element' with RenderTargetBitmap. Fails the test if the render did not complete or returned fewer
    // bytes than its pixel size, so the pixels of a returned capture can be trusted (also for absence checks).
    inline Capture CaptureElement(xaml::UIElement^ element)
    {
        using ::Microsoft::UI::Xaml::Tests::Common::Event;
        using ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread;

        auto rendered = std::make_shared<Event>();
        auto renderSucceeded = std::make_shared<std::atomic<bool>>(false);
        auto pixelsRead = std::make_shared<Event>();
        auto pixels = std::make_shared<std::vector<BYTE>>();
        auto bitmap = std::make_shared<xaml_imaging::RenderTargetBitmap^>(nullptr);
        auto releaseBitmap = wil::scope_exit([bitmap]()
        {
            try { RunOnUIThread([bitmap]() { *bitmap = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            *bitmap = ref new xaml_imaging::RenderTargetBitmap();
            // A task-based continuation also runs when RenderAsync fails, so the wait below never hangs.
            concurrency::create_task((*bitmap)->RenderAsync(element)).then([rendered, renderSucceeded](concurrency::task<void> renderTask)
            {
                try
                {
                    renderTask.get();
                    *renderSucceeded = true;
                }
                catch (...)
                {
                }
                rendered->Set();
            });
        });
        rendered->WaitForDefault();
        VERIFY_IS_TRUE(renderSucceeded->load(), L"RenderAsync completed");

        Capture capture;
        RunOnUIThread([&]()
        {
            capture.width = (*bitmap)->PixelWidth;
            capture.height = (*bitmap)->PixelHeight;
            concurrency::create_task((*bitmap)->GetPixelsAsync()).then([pixels, pixelsRead](concurrency::task<::Windows::Storage::Streams::IBuffer^> pixelsTask)
            {
                try
                {
                    auto buffer = pixelsTask.get();
                    pixels->resize(buffer->Length);
                    if (!pixels->empty())
                    {
                        ::Windows::Storage::Streams::DataReader::FromBuffer(buffer)->ReadBytes(Platform::ArrayReference<BYTE>(pixels->data(), static_cast<unsigned int>(pixels->size())));
                    }
                }
                catch (...)
                {
                    pixels->clear();
                }
                pixelsRead->Set();
            });
        });
        pixelsRead->WaitForDefault();
        capture.pixels = std::move(*pixels);
        const size_t expectedBytes = static_cast<size_t>(capture.width) * static_cast<size_t>(capture.height) * 4;
        LOG_OUTPUT(L"Capture %dx%d, %u bytes", capture.width, capture.height, static_cast<unsigned int>(capture.pixels.size()));
        VERIFY_IS_GREATER_THAN(expectedBytes, static_cast<size_t>(0), L"The capture has pixels");
        VERIFY_ARE_EQUAL(expectedBytes, capture.pixels.size(), L"GetPixelsAsync returned every pixel");
        return capture;
    }

    // A Run with the given text.
    inline xaml_docs::Run^ MakeRun(Platform::String^ text)
    {
        auto run = ref new xaml_docs::Run();
        run->Text = text;
        return run;
    }

    // A StackPanel aligned to the top-left corner (so its children keep their natural size).
    inline xaml_controls::StackPanel^ CreateTopLeftPanel()
    {
        auto panel = ref new xaml_controls::StackPanel();
        panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        panel->VerticalAlignment = xaml::VerticalAlignment::Top;
        return panel;
    }

    // An opaque color.
    inline ::Windows::UI::Color OpaqueColor(unsigned char r, unsigned char g, unsigned char b)
    {
        ::Windows::UI::Color color;
        color.A = 255;
        color.R = r;
        color.G = g;
        color.B = b;
        return color;
    }

    // Selection offsets and text of a TextBlock / RichTextBlock (read on the UI thread).
    struct Selection
    {
        int start = -1;
        int end = -1;
        std::wstring text;
    };

    template <typename T>
    Selection ReadSelection(T^ element)
    {
        Selection selection;
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            selection.start = element->SelectionStart->Offset;
            selection.end = element->SelectionEnd->Offset;
            selection.text = element->SelectedText == nullptr ? std::wstring() : std::wstring(element->SelectedText->Data());
        });
        return selection;
    }

    template <typename T>
    void VerifySelection(T^ element, int start, int end, const wchar_t* text, const wchar_t* what)
    {
        const Selection selection = ReadSelection(element);
        LOG_OUTPUT(L"%s: selection %d..%d '%s', expected %d..%d '%s'", what, selection.start, selection.end, selection.text.c_str(), start, end, text);
        VERIFY_ARE_EQUAL(start, selection.start, what);
        VERIFY_ARE_EQUAL(end, selection.end, what);
        VERIFY_ARE_EQUAL(std::wstring(text), selection.text, what);
    }

    // Offset of the content start of 'element'.
    inline int ContentOffset(xaml_docs::TextElement^ element)
    {
        int offset = -1;
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]() { offset = element->ContentStart->Offset; });
        return offset;
    }

    // Number of pixels of 'capture' in columns [left, right) for which 'predicate(b, g, r, a)' is true.
    template <typename TPredicate>
    int CountPixels(const Capture& capture, int left, int right, const TPredicate& predicate)
    {
        int count = 0;
        for (int y = 0; y < capture.height; y++)
        {
            for (int x = (std::max)(left, 0); x < (std::min)(right, capture.width); x++)
            {
                BYTE b = 0, g = 0, r = 0, a = 0;
                if (capture.TryGetPixel(x, y, b, g, r, a) && predicate(b, g, r, a))
                {
                    count++;
                }
            }
        }
        return count;
    }

    // Number of opaque pixels of 'color' (per channel +-8) in a capture of 'element'.
    inline int CountPixelsOfColor(xaml::UIElement^ element, ::Windows::UI::Color color)
    {
        const Capture capture = CaptureElement(element);
        auto isClose = [](BYTE value, BYTE expected) { return std::abs(static_cast<int>(value) - static_cast<int>(expected)) <= 8; };
        const int count = CountPixels(capture, 0, capture.width, [&](BYTE b, BYTE g, BYTE r, BYTE a)
        {
            return a == 255 && isClose(b, color.B) && isClose(g, color.G) && isClose(r, color.R);
        });
        LOG_OUTPUT(L"%d pixels of the color", count);
        return count;
    }

} // namespace TextIntegrationTestHelpers

} } } } } }
