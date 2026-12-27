// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextControlReadOnlyMethodPropertyIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>

#include <chrono>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace std::chrono_literals;

namespace {

    namespace wadt = ::Windows::ApplicationModel::DataTransfer;

    struct EditState
    {
        bool canUndo = true;
        bool canRedo = true;
        bool textBoxCanPaste = true;
        bool passwordBoxCanPaste = true;
        std::wstring text;
    };

    bool operator==(const EditState& a, const EditState& b)
    {
        return a.canUndo == b.canUndo && a.canRedo == b.canRedo && a.textBoxCanPaste == b.textBoxCanPaste && a.passwordBoxCanPaste == b.passwordBoxCanPaste && a.text == b.text;
    }

    EditState ReadEditState(xaml_controls::TextBox^ textBox, xaml_controls::PasswordBox^ passwordBox)
    {
        EditState state;
        RunOnUIThread([&]()
        {
            state.canUndo = textBox->CanUndo;
            state.canRedo = textBox->CanRedo;
            state.textBoxCanPaste = textBox->CanPasteClipboardContent;
            state.passwordBoxCanPaste = passwordBox->CanPasteClipboardContent;
            state.text = textBox->Text ? std::wstring(textBox->Text->Data()) : std::wstring();
        });
        return state;
    }

    // Clipboard and undo state changes are reported asynchronously, so poll (bounded) before verifying.
    void VerifyEditState(xaml_controls::TextBox^ textBox, xaml_controls::PasswordBox^ passwordBox, const EditState& expected, const wchar_t* step)
    {
        TestServices::WindowHelper->WaitForIdle();
        EditState state = ReadEditState(textBox, passwordBox);
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!(state == expected) && std::chrono::steady_clock::now() < deadline)
        {
            ::Sleep(50);
            state = ReadEditState(textBox, passwordBox);
        }
        LOG_OUTPUT(L"%s: Text='%s' CanUndo=%d CanRedo=%d TextBox.CanPasteClipboardContent=%d PasswordBox.CanPasteClipboardContent=%d", step,
            state.text.c_str(), state.canUndo ? 1 : 0, state.canRedo ? 1 : 0, state.textBoxCanPaste ? 1 : 0, state.passwordBoxCanPaste ? 1 : 0);
        VERIFY_ARE_EQUAL(expected.text, state.text);
        VERIFY_ARE_EQUAL(expected.canUndo, state.canUndo);
        VERIFY_ARE_EQUAL(expected.canRedo, state.canRedo);
        VERIFY_ARE_EQUAL(expected.textBoxCanPaste, state.textBoxCanPaste);
        VERIFY_ARE_EQUAL(expected.passwordBoxCanPaste, state.passwordBoxCanPaste);
    }

    void SetClipboardText(Platform::String^ text)
    {
        RunOnUIThread([&]()
        {
            if (text)
            {
                auto dataPackage = ref new wadt::DataPackage();
                dataPackage->SetText(text);
                wadt::Clipboard::SetContent(dataPackage);
            }
            else
            {
                wadt::Clipboard::Clear();
            }
        });
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    bool TextControlReadOnlyMethodPropertyIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextControlReadOnlyMethodPropertyIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextControlReadOnlyMethodPropertyIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextControlReadOnlyMethodPropertyIntegrationTests::VerifyStyleSettersCannotOverrideReadOnlyEditState()
    {
        TestCleanupWrapper cleanup;

        auto clearClipboard = wil::scope_exit([]()
        {
            try
            {
                SetClipboardText(nullptr);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Clearing the clipboard during cleanup failed.");
            }
        });
        SetClipboardText(nullptr);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::PasswordBox^ passwordBox = nullptr;
        auto releaseControls = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBox = nullptr;
                    passwordBox = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the controls on the UI thread failed.");
            }
        });
        HRESULT loadHr = E_PENDING;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        {
            // The rejected setter values are reported as errors while the styles are applied.
            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                try
                {
                    root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(LR"(
                        <StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                            <StackPanel.Resources>
                                <Style x:Key='textBoxStyle' TargetType='TextBox'>
                                    <Setter Property='CanUndo' Value='True'/>
                                    <Setter Property='CanRedo' Value='True'/>
                                    <Setter Property='CanPasteClipboardContent' Value='True'/>
                                    <Setter Property='Tag' Value='textBoxStyleApplied'/>
                                </Style>
                                <Style x:Key='passwordBoxStyle' TargetType='PasswordBox'>
                                    <Setter Property='CanPasteClipboardContent' Value='True'/>
                                    <Setter Property='Tag' Value='passwordBoxStyleApplied'/>
                                </Style>
                            </StackPanel.Resources>
                            <TextBox x:Name='textBox' Width='300' Style='{StaticResource textBoxStyle}'/>
                            <PasswordBox x:Name='passwordBox' Width='300' Style='{StaticResource passwordBoxStyle}'/>
                        </StackPanel>)"));
                    loadHr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    loadHr = e->HResult;
                }
                if (root)
                {
                    textBox = safe_cast<xaml_controls::TextBox^>(root->FindName(L"textBox"));
                    passwordBox = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"passwordBox"));
                    loadedRegistration.Attach(passwordBox, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = root;
                }
            });
            VERIFY_ARE_EQUAL(S_OK, loadHr);
            VERIFY_IS_NOT_NULL(textBox);
            VERIFY_IS_NOT_NULL(passwordBox);
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        // Positive control: a settable setter placed after the rejected ones is applied, so the styles were processed.
        std::wstring textBoxTag;
        std::wstring passwordBoxTag;
        RunOnUIThread([&]()
        {
            auto textBoxTagString = dynamic_cast<Platform::String^>(textBox->Tag);
            auto passwordBoxTagString = dynamic_cast<Platform::String^>(passwordBox->Tag);
            textBoxTag = textBoxTagString ? std::wstring(textBoxTagString->Data()) : std::wstring(L"<none>");
            passwordBoxTag = passwordBoxTagString ? std::wstring(passwordBoxTagString->Data()) : std::wstring(L"<none>");
        });
        LOG_OUTPUT(L"TextBox.Tag='%s' PasswordBox.Tag='%s'", textBoxTag.c_str(), passwordBoxTag.c_str());
        VERIFY_ARE_EQUAL(std::wstring(L"textBoxStyleApplied"), textBoxTag);
        VERIFY_ARE_EQUAL(std::wstring(L"passwordBoxStyleApplied"), passwordBoxTag);

        LOG_OUTPUT(L"Fresh controls with an empty clipboard report the real state, not the setter values.");
        EditState expected;
        expected.canUndo = false;
        expected.canRedo = false;
        expected.textBoxCanPaste = false;
        expected.passwordBoxCanPaste = false;
        expected.text = L"";
        VerifyEditState(textBox, passwordBox, expected, L"Fresh");

        if (!TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
        }
        VERIFY_IS_TRUE(TestServices::WindowHelper->IsFocusedWindow);
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        LOG_OUTPUT(L"Typing makes CanUndo true.");
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        expected.text = L"a";
        expected.canUndo = true;
        VerifyEditState(textBox, passwordBox, expected, L"After typing");

        LOG_OUTPUT(L"Ctrl+Z undoes the typing and makes CanRedo true.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan#$d$_z#$u$_z#$u$_ctrlscan");
        expected.text = L"";
        expected.canUndo = false;
        expected.canRedo = true;
        VerifyEditState(textBox, passwordBox, expected, L"After Ctrl+Z");

        LOG_OUTPUT(L"Text on the clipboard makes CanPasteClipboardContent true on both controls; clearing it makes it false again.");
        SetClipboardText(L"clip");
        expected.textBoxCanPaste = true;
        expected.passwordBoxCanPaste = true;
        VerifyEditState(textBox, passwordBox, expected, L"Clipboard text");
        SetClipboardText(nullptr);
        expected.textBoxCanPaste = false;
        expected.passwordBoxCanPaste = false;
        VerifyEditState(textBox, passwordBox, expected, L"Clipboard cleared");
    }

} } } } } }
