// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>
#include <TestEvent.h>

#include <memory>
#include <vector>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common {

// The pixels of an element as RenderTargetBitmap draws it: BGRA, premultiplied, row by row.
struct CapturedPixels
{
    std::vector<uint32_t> pixels;
    int width = 0;
    int height = 0;

    uint32_t At(int x, int y) const
    {
        return pixels[static_cast<size_t>(y) * width + x];
    }
};

inline CapturedPixels CaptureElement(Microsoft::UI::Xaml::UIElement^ element)
{
    struct CaptureState
    {
        Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
        ::Windows::Storage::Streams::IBuffer^ buffer = nullptr;
        bool rendered = false;
    };

    auto state = std::make_shared<CaptureState>();
    auto renderedEvent = std::make_shared<Event>();
    auto pixelsEvent = std::make_shared<Event>();

    RunOnUIThread([&]()
    {
        state->bitmap = ref new Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap();
        auto renderOperation = state->bitmap->RenderAsync(element);
        renderOperation->Completed = ref new ::Windows::Foundation::AsyncActionCompletedHandler(
            [state, renderedEvent](::Windows::Foundation::IAsyncAction^, ::Windows::Foundation::AsyncStatus status)
            {
                state->rendered = (status == ::Windows::Foundation::AsyncStatus::Completed);
                renderedEvent->Set();
            });
    });
    renderedEvent->WaitForDefault();
    VERIFY_IS_TRUE(state->rendered);

    RunOnUIThread([&]()
    {
        auto pixelsOperation = state->bitmap->GetPixelsAsync();
        pixelsOperation->Completed = ref new ::Windows::Foundation::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
            [state, pixelsEvent](::Windows::Foundation::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, ::Windows::Foundation::AsyncStatus status)
            {
                if (status == ::Windows::Foundation::AsyncStatus::Completed)
                {
                    state->buffer = operation->GetResults();
                }
                pixelsEvent->Set();
            });
    });
    pixelsEvent->WaitForDefault();

    CapturedPixels captured;
    RunOnUIThread([&]()
    {
        VERIFY_IS_NOT_NULL(state->buffer);
        captured.width = state->bitmap->PixelWidth;
        captured.height = state->bitmap->PixelHeight;
        VERIFY_ARE_EQUAL(static_cast<unsigned int>(captured.width * captured.height * 4), state->buffer->Length);

        auto bytes = ref new Platform::Array<byte>(state->buffer->Length);
        ::Windows::Storage::Streams::DataReader::FromBuffer(state->buffer)->ReadBytes(bytes);
        captured.pixels.resize(bytes->Length / 4);
        for (unsigned int i = 0; i < bytes->Length; i += 4)
        {
            captured.pixels[i / 4] = (bytes[i + 3] << 24) | (bytes[i + 2] << 16) | (bytes[i + 1] << 8) | bytes[i];
        }
        state->bitmap = nullptr;
        state->buffer = nullptr;
    });
    return captured;
}

} } } } }
