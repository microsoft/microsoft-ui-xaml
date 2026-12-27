// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxSelectionApiIntegrationTests.h"
#include <TextStringTestHelpers.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>

#include <cmath>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace {

    // GetRectFromCharacterIndex reports whole pixels at scale 1.0; the tolerance only absorbs float conversion.
    const float c_rectTolerance = 0.01f;


    using TextStringTestHelpers::ToStd;

    // Makes root the window content and waits until lastChild is loaded.
    void ShowContent(xaml::UIElement^ root, xaml::FrameworkElement^ lastChild)
    {
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            loadedRegistration.Attach(lastChild, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = root;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    xaml_controls::TextBox^ CreateTextBox(Platform::String^ text)
    {
        auto textBox = ref new xaml_controls::TextBox();
        textBox->Text = text;
        textBox->Width = 300;
        textBox->FontSize = 20;
        textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        return textBox;
    }

    struct SelectionState
    {
        std::wstring text;
        int start = -1;
        int length = -1;
        std::wstring selectedText;
    };

    // Must run on the UI thread.
    SelectionState ReadSelection(xaml_controls::TextBox^ textBox)
    {
        SelectionState state;
        state.text = ToStd(textBox->Text);
        state.start = textBox->SelectionStart;
        state.length = textBox->SelectionLength;
        state.selectedText = ToStd(textBox->SelectedText);
        LOG_OUTPUT(L"Text='%s' SelectionStart=%d SelectionLength=%d SelectedText='%s'", state.text.c_str(), state.start, state.length, state.selectedText.c_str());
        return state;
    }

    // Must run on the UI thread.
    void VerifySelection(xaml_controls::TextBox^ textBox, const wchar_t* text, int start, int length, const wchar_t* selectedText)
    {
        const SelectionState state = ReadSelection(textBox);
        VERIFY_ARE_EQUAL(std::wstring(text), state.text);
        VERIFY_ARE_EQUAL(start, state.start);
        VERIFY_ARE_EQUAL(length, state.length);
        VERIFY_ARE_EQUAL(std::wstring(selectedText), state.selectedText);
    }

    // Must run on the UI thread. Returns the HRESULT of TextBox.Select (S_OK when it does not throw).
    HRESULT TrySelect(xaml_controls::TextBox^ textBox, int start, int length)
    {
        HRESULT hr = S_OK;
        try
        {
            textBox->Select(start, length);
        }
        catch (Platform::Exception^ e)
        {
            hr = e->HResult;
        }
        LOG_OUTPUT(L"Select(%d, %d) -> 0x%08x", start, length, hr);
        return hr;
    }

    struct RectResult
    {
        HRESULT hr = S_OK;
        wf::Rect rect{};
    };

    RectResult GetCharacterRect(xaml_controls::TextBox^ textBox, int index, bool trailingEdge)
    {
        RectResult result;
        RunOnUIThread([&]()
        {
            try
            {
                result.rect = textBox->GetRectFromCharacterIndex(index, trailingEdge);
            }
            catch (Platform::Exception^ e)
            {
                result.hr = e->HResult;
            }
        });
        LOG_OUTPUT(L"GetRectFromCharacterIndex(%d, %d) -> 0x%08x (%.2f, %.2f, %.2f, %.2f)", index, trailingEdge ? 1 : 0, result.hr,
            result.rect.X, result.rect.Y, result.rect.Width, result.rect.Height);
        return result;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    bool TextBoxSelectionApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxSelectionApiIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxSelectionApiIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxSelectionApiIntegrationTests::VerifySelectRejectsNegativeArgumentsAndSelectedTextReplacesSelection()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto releaseControls = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBox = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the controls on the UI thread failed.");
            }
        });
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"Hello World");
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Replacing a selection with a longer string keeps the new text selected.");
            textBox->Select(6, 5);
            VerifySelection(textBox, L"Hello World", 6, 5, L"World");
            textBox->SelectedText = L"There!";
            VerifySelection(textBox, L"Hello There!", 6, 6, L"There!");

            LOG_OUTPUT(L"A negative start or length is rejected and changes nothing.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, TrySelect(textBox, -1, 0));
            VerifySelection(textBox, L"Hello There!", 6, 6, L"There!");
            VERIFY_ARE_EQUAL(E_INVALIDARG, TrySelect(textBox, 0, -1));
            VerifySelection(textBox, L"Hello There!", 6, 6, L"There!");

            LOG_OUTPUT(L"Zero start, zero length and a start at the end of the text are valid.");
            VERIFY_ARE_EQUAL(S_OK, TrySelect(textBox, 0, 0));
            VerifySelection(textBox, L"Hello There!", 0, 0, L"");
            VERIFY_ARE_EQUAL(S_OK, TrySelect(textBox, 12, 0));
            VerifySelection(textBox, L"Hello There!", 12, 0, L"");

            LOG_OUTPUT(L"Assigning SelectedText at a caret inserts the text and selects it.");
            VERIFY_ARE_EQUAL(S_OK, TrySelect(textBox, 0, 0));
            textBox->SelectedText = L"Oh ";
            VerifySelection(textBox, L"Oh Hello There!", 0, 3, L"Oh ");

            LOG_OUTPUT(L"An empty SelectedText deletes the selection and leaves a caret at its start.");
            VERIFY_ARE_EQUAL(S_OK, TrySelect(textBox, 9, 6));
            VerifySelection(textBox, L"Oh Hello There!", 9, 6, L"There!");
            textBox->SelectedText = L"";
            VerifySelection(textBox, L"Oh Hello ", 9, 0, L"");
        });
    }

    void TextBoxSelectionApiIntegrationTests::VerifyGetRectFromCharacterIndexRejectsOutOfRangeIndices()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBox^ emptyTextBox = nullptr;
        auto releaseControls = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBox = nullptr;
                    emptyTextBox = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the controls on the UI thread failed.");
            }
        });
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"abcd");
            emptyTextBox = CreateTextBox(L"");
            root->Children->Append(textBox);
            root->Children->Append(emptyTextBox);
        });
        ShowContent(root, emptyTextBox);

        LOG_OUTPUT(L"Indices outside [0, Text.Length) and any index of an empty TextBox are rejected.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, GetCharacterRect(textBox, -1, false).hr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, GetCharacterRect(textBox, 4, false).hr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, GetCharacterRect(textBox, 4, true).hr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, GetCharacterRect(emptyTextBox, 0, false).hr);

        LOG_OUTPUT(L"The last character (Text.Length - 1) is valid and returns zero-width edges of the line height.");
        const RectResult lastLeading = GetCharacterRect(textBox, 3, false);
        const RectResult lastTrailing = GetCharacterRect(textBox, 3, true);
        VERIFY_ARE_EQUAL(S_OK, lastLeading.hr);
        VERIFY_ARE_EQUAL(S_OK, lastTrailing.hr);
        VERIFY_ARE_EQUAL(0.0f, lastLeading.rect.Width);
        VERIFY_ARE_EQUAL(0.0f, lastTrailing.rect.Width);
        VERIFY_IS_GREATER_THAN(lastLeading.rect.Height, 0.0f);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(lastLeading.rect.Height - lastTrailing.rect.Height), c_rectTolerance);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(lastLeading.rect.Y - lastTrailing.rect.Y), c_rectTolerance);
        VERIFY_IS_GREATER_THAN(lastTrailing.rect.X, lastLeading.rect.X + c_rectTolerance);

        LOG_OUTPUT(L"Without character spacing, a character's leading edge is the previous character's trailing edge.");
        const RectResult firstTrailing = GetCharacterRect(textBox, 0, true);
        const RectResult secondLeading = GetCharacterRect(textBox, 1, false);
        VERIFY_ARE_EQUAL(S_OK, firstTrailing.hr);
        VERIFY_ARE_EQUAL(S_OK, secondLeading.hr);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(firstTrailing.rect.X - secondLeading.rect.X), c_rectTolerance);
        VERIFY_IS_LESS_THAN(secondLeading.rect.X + c_rectTolerance, lastLeading.rect.X);
    }

} } } } } }
