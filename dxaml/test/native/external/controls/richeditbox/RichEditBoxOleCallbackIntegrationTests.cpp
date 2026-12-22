// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichEditBoxOleCallbackIntegrationTests.h"
#include <TextStringTestHelpers.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace std::chrono_literals;

namespace {

    namespace wadt = ::Windows::ApplicationModel::DataTransfer;
    namespace wss = ::Windows::Storage::Streams;

    const std::wstring c_objectPlaceholder(1, L'\xFFFC');

    using TextStringTestHelpers::ToStd;

    bool WaitUntil(const std::function<bool()>& condition, std::chrono::milliseconds timeout = 5s)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!condition())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            ::Sleep(20);
        }
        return true;
    }

    // A 16x16 24-bit red BMP file.
    std::vector<uint8_t> CreateBmpFile()
    {
        const uint32_t width = 16;
        const uint32_t height = 16;
        const uint32_t rowSize = ((width * 3) + 3) & ~3u;
        const uint32_t imageSize = rowSize * height;
        std::vector<uint8_t> bytes(14 + 40 + imageSize, 0);
        auto put16 = [&](size_t at, uint16_t value) { bytes[at] = value & 0xff; bytes[at + 1] = (value >> 8) & 0xff; };
        auto put32 = [&](size_t at, uint32_t value) { for (size_t i = 0; i < 4; ++i) { bytes[at + i] = (value >> (8 * i)) & 0xff; } };
        bytes[0] = 'B';
        bytes[1] = 'M';
        put32(2, static_cast<uint32_t>(bytes.size()));
        put32(10, 14 + 40);
        put32(14, 40);
        put32(18, width);
        put32(22, height);
        put16(26, 1);
        put16(28, 24);
        put32(34, imageSize);
        for (uint32_t y = 0; y < height; ++y)
        {
            for (uint32_t x = 0; x < width; ++x)
            {
                bytes[14 + 40 + y * rowSize + x * 3 + 2] = 0xff;
            }
        }
        return bytes;
    }

    // Puts a bitmap (and no text) on the clipboard; returns false if any step fails.
    bool PutBitmapOnClipboard()
    {
        auto bytes = CreateBmpFile();
        auto stream = ref new wss::InMemoryRandomAccessStream();
        auto writer = ref new wss::DataWriter(stream);
        writer->WriteBytes(Platform::ArrayReference<unsigned char>(bytes.data(), static_cast<unsigned int>(bytes.size())));
        auto stored = std::make_shared<Event>();
        auto storeStatus = std::make_shared<std::atomic<int>>(-1);
        auto operation = writer->StoreAsync();
        operation->Completed = ref new wf::AsyncOperationCompletedHandler<unsigned int>(
            [stored, storeStatus](wf::IAsyncOperation<unsigned int>^, wf::AsyncStatus status)
            {
                *storeStatus = static_cast<int>(status);
                stored->Set();
            });
        if (!stored->WaitForNoThrow(10000ms) || storeStatus->load() != static_cast<int>(wf::AsyncStatus::Completed))
        {
            LOG_OUTPUT(L"Writing the bitmap stream did not complete (status %d).", storeStatus->load());
            return false;
        }
        writer->DetachStream();
        stream->Seek(0);

        bool set = false;
        auto dataPackage = ref new wadt::DataPackage();
        dataPackage->SetBitmap(wss::RandomAccessStreamReference::CreateFromStream(stream));
        RunOnUIThread([&]()
        {
            try
            {
                wadt::Clipboard::SetContent(dataPackage);
                set = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Clipboard::SetContent failed: 0x%08x", e->HResult);
            }
        });
        return set;
    }

    std::wstring ReadDocumentText(xaml_controls::RichEditBox^ richEditBox)
    {
        std::wstring text;
        RunOnUIThread([&]()
        {
            Platform::String^ value = nullptr;
            richEditBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &value);
            text = ToStd(value);
        });
        return text;
    }

    // Waits (bounded) for the document text and verifies it; logs the text with the placeholder made visible.
    void VerifyDocumentText(xaml_controls::RichEditBox^ richEditBox, const std::wstring& expected, const wchar_t* step)
    {
        std::wstring text;
        WaitUntil([&]()
        {
            text = ReadDocumentText(richEditBox);
            return text == expected;
        });
        std::wstring visible;
        for (wchar_t ch : text)
        {
            visible += (ch == L'\xFFFC') ? std::wstring(L"<object>") : (ch == L'\r' ? std::wstring(L"<cr>") : std::wstring(1, ch));
        }
        LOG_OUTPUT(L"%s: document text '%s'", step, visible.c_str());
        VERIFY_ARE_EQUAL(expected, text);
    }

    void SetCaret(xaml_controls::RichEditBox^ richEditBox, int position)
    {
        RunOnUIThread([&]() { richEditBox->Document->Selection->SetRange(position, position); });
        TestServices::WindowHelper->WaitForIdle();
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    bool RichEditBoxOleCallbackIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichEditBoxOleCallbackIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichEditBoxOleCallbackIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichEditBoxOleCallbackIntegrationTests::VerifyPastedBitmapObjectCanBeDeletedAndRestored()
    {
        TestCleanupWrapper cleanup;

        auto clearClipboard = wil::scope_exit([]()
        {
            try
            {
                RunOnUIThread([]() { wadt::Clipboard::Clear(); });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Clearing the clipboard during cleanup failed.");
            }
        });

        // Replacing the default ContextFlyout with null makes the RichEditBox register its RichEdit OLE callback.
        xaml_controls::RichEditBox^ richEditBox = nullptr;
        auto releaseRichEditBox = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { richEditBox = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the RichEditBox on the UI thread failed.");
            }
        });
        bool hadDefaultContextFlyout = false;
        bool contextFlyoutCleared = false;
        auto pasteCount = std::make_shared<std::atomic<int>>(0);
        auto pasteRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Paste);
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 300;
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"ab");
            pasteRegistration.Attach(richEditBox, ref new xaml_controls::TextControlPasteEventHandler(
                [pasteCount](Platform::Object^, xaml_controls::TextControlPasteEventArgs^) { ++(*pasteCount); }));
            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            root->Children->Append(richEditBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Precondition: the loaded RichEditBox has its default ContextFlyout, so assigning null switches the menu mode.
        RunOnUIThread([&]()
        {
            hadDefaultContextFlyout = richEditBox->ContextFlyout != nullptr;
            richEditBox->ContextFlyout = nullptr;
            contextFlyoutCleared = richEditBox->ContextFlyout == nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(hadDefaultContextFlyout);
        VERIFY_IS_TRUE(contextFlyoutCleared);

        const std::wstring withoutObject = L"ab\r";
        const std::wstring withObject = L"a" + c_objectPlaceholder + L"b\r";
        VerifyDocumentText(richEditBox, withoutObject, L"Initial");

        VERIFY_IS_TRUE(PutBitmapOnClipboard());
        TestServices::WindowHelper->WaitForIdle();

        if (!TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
        }
        VERIFY_IS_TRUE(TestServices::WindowHelper->IsFocusedWindow);
        FocusTestHelper::EnsureFocus(richEditBox, xaml::FocusState::Keyboard);

        LOG_OUTPUT(L"Ctrl+V between 'a' and 'b' inserts one object for the bitmap.");
        SetCaret(richEditBox, 1);
        TestServices::KeyboardHelper->Paste();
        VerifyDocumentText(richEditBox, withObject, L"After Ctrl+V");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, pasteCount->load());

        LOG_OUTPUT(L"Delete in front of the object removes only the object.");
        SetCaret(richEditBox, 1);
        TestServices::KeyboardHelper->Delete();
        VerifyDocumentText(richEditBox, withoutObject, L"After Delete");

        LOG_OUTPUT(L"Undo restores the object and Redo removes it again.");
        bool canUndo = false;
        bool canRedo = false;
        RunOnUIThread([&]()
        {
            canUndo = richEditBox->Document->CanUndo();
            richEditBox->Document->Undo();
        });
        VERIFY_IS_TRUE(canUndo);
        VerifyDocumentText(richEditBox, withObject, L"After Undo");
        RunOnUIThread([&]()
        {
            canRedo = richEditBox->Document->CanRedo();
            richEditBox->Document->Redo();
        });
        VERIFY_IS_TRUE(canRedo);
        VerifyDocumentText(richEditBox, withoutObject, L"After Redo");

        LOG_OUTPUT(L"Backspace behind the restored object removes only the object.");
        RunOnUIThread([&]() { richEditBox->Document->Undo(); });
        VerifyDocumentText(richEditBox, withObject, L"After second Undo");
        SetCaret(richEditBox, 2);
        TestServices::KeyboardHelper->Backspace();
        VerifyDocumentText(richEditBox, withoutObject, L"After Backspace");

        VERIFY_ARE_EQUAL(1, pasteCount->load());
        RunOnUIThread([&]() { pasteRegistration.Detach(); });
    }

} } } } } }
