// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichEditBoxIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TextControlHelper.h>

using namespace Platform;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    bool RichEditBoxIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichEditBoxIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichEditBoxIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichEditBoxIntegrationTests::VerifyContextMenuRaisesCutCopyPasteEvents()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        xaml_controls::CommandBar^ commandBar = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto cuttingToClipboardEvent = std::make_shared<Event>();
        auto copyingToClipboardEvent = std::make_shared<Event>();
        auto pasteEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);
        auto cuttingToClipboardRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, CuttingToClipboard);
        auto copyingToClipboardRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, CopyingToClipboard);
        auto pasteRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Paste);

        RunOnUIThread([&]()
        {
            auto rootStackPanel = ref new xaml_controls::StackPanel();

            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"aaaaaaaaaaa");

            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            cuttingToClipboardRegistration.Attach(richEditBox, [cuttingToClipboardEvent]() { cuttingToClipboardEvent->Set(); });
            copyingToClipboardRegistration.Attach(richEditBox, [copyingToClipboardEvent]() { copyingToClipboardEvent->Set(); });
            pasteRegistration.Attach(richEditBox, [pasteEvent]() { pasteEvent->Set(); });

            rootStackPanel->Children->Append(richEditBox);
            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto flyoutOpenedEvent = std::make_shared<Event>();
        auto flyoutClosedEvent = std::make_shared<Event>();
        auto flyoutOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto flyoutClosedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

        RunOnUIThread([&]()
        {
            flyoutOpenedRegistration.Attach(richEditBox->ContextFlyout, [flyoutOpenedEvent]() { flyoutOpenedEvent->Set(); });
            flyoutClosedRegistration.Attach(richEditBox->ContextFlyout, [flyoutClosedEvent]() { flyoutClosedEvent->Set(); });

            LOG_OUTPUT(L"Select all text in the RichEditBox.");
            richEditBox->Document->Selection->Expand(Microsoft::UI::Text::TextRangeUnit::Story);
        });

        auto rightClickFunc = [richEditBox]()
        {
            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, richEditBox);
        };

        LOG_OUTPUT(L"Open the context menu with a right-click.");
        rightClickFunc();

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::AppBarButton^ cutButton = nullptr;

        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(richEditBox->XamlRoot);
            VERIFY_IS_GREATER_THAN(popups->Size, 0u);

            auto flyoutPresenter = safe_cast<xaml::FrameworkElement^>(popups->GetAt(popups->Size - 1)->Child);
            commandBar = TreeHelper::GetVisualChildByType<xaml_controls::CommandBar>(flyoutPresenter);
            cutButton = safe_cast<xaml_controls::AppBarButton^>(commandBar->SecondaryCommands->GetAt(0));
        });

        LOG_OUTPUT(L"Click on the cut button. The CuttingToClipboard event should be raised.");
        TestServices::InputHelper->LeftMouseClick(cutButton);

        cuttingToClipboardEvent->WaitForDefault();
        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Open the context menu with a right-click again.");
        rightClickFunc();

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::AppBarButton^ pasteButton = nullptr;

        RunOnUIThread([&]()
        {
            pasteButton = safe_cast<xaml_controls::AppBarButton^>(commandBar->SecondaryCommands->GetAt(0));
        });

        LOG_OUTPUT(L"Click on the paste button. The Paste event should be raised.");
        TestServices::InputHelper->LeftMouseClick(pasteButton);

        pasteEvent->WaitForDefault();
        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Select all text and open the context menu with a right-click again.");

        RunOnUIThread([&]()
        {
            richEditBox->Document->Selection->Expand(Microsoft::UI::Text::TextRangeUnit::Story);
        });

        rightClickFunc();

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::AppBarButton^ copyButton = nullptr;

        RunOnUIThread([&]()
        {
            copyButton = safe_cast<xaml_controls::AppBarButton^>(commandBar->SecondaryCommands->GetAt(1));
        });

        LOG_OUTPUT(L"Click on the copy button. The CopyingToClipboard event should be raised.");
        TestServices::InputHelper->LeftMouseClick(copyButton);

        copyingToClipboardEvent->WaitForDefault();
        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void RichEditBoxIntegrationTests::VerifySelectingTextWithTouchShowsSelectionFlyout()
    {
        TextControlHelper::VerifySelectingTextWithTouchShowsSelectionFlyout<xaml_controls::RichEditBox>(
            [](xaml_controls::RichEditBox^ richEditBox) { richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, "aaaaaaaaaa"); });
    }

    void RichEditBoxIntegrationTests::VerifyCtrlTabDefaultAndDisabledBehavior()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ rootPanel = nullptr;
        xaml_controls::RichEditBox^ richEditBox = nullptr;
        xaml_input::KeyboardAccelerator^ ctrlTabAccel = nullptr;
        xaml_input::KeyboardAccelerator^ ctrlShiftTabAccel = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto gotFocusEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, GotFocus);

        int ctrlTabAccelCount = 0;
        int ctrlShiftTabAccelCount = 0;
        int parentKeyDownTabCount = 0;

        RunOnUIThread([&]()
        {
            rootPanel = ref new xaml_controls::StackPanel();
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 300;
            richEditBox->Height = 120;

            VERIFY_IS_TRUE(richEditBox->IsCtrlTabEnabled);
            auto boxedDefault = safe_cast<Platform::IBox<bool>^>(richEditBox->GetValue(xaml_controls::RichEditBox::IsCtrlTabEnabledProperty));
            VERIFY_IS_TRUE(boxedDefault->Value);

            ctrlTabAccel = ref new xaml_input::KeyboardAccelerator();
            ctrlTabAccel->Key = ::Windows::System::VirtualKey::Tab;
            ctrlTabAccel->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            ctrlTabAccel->Invoked += ref new wf::TypedEventHandler<xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^>(
                [&](xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^ args)
                {
                    ++ctrlTabAccelCount;
                    args->Handled = true;
                });

            ctrlShiftTabAccel = ref new xaml_input::KeyboardAccelerator();
            ctrlShiftTabAccel->Key = ::Windows::System::VirtualKey::Tab;
            ctrlShiftTabAccel->Modifiers = ::Windows::System::VirtualKeyModifiers::Control | ::Windows::System::VirtualKeyModifiers::Shift;
            ctrlShiftTabAccel->Invoked += ref new wf::TypedEventHandler<xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^>(
                [&](xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^ args)
                {
                    ++ctrlShiftTabAccelCount;
                    args->Handled = true;
                });

            rootPanel->KeyboardAccelerators->Append(ctrlTabAccel);
            rootPanel->KeyboardAccelerators->Append(ctrlShiftTabAccel);

            rootPanel->KeyDown += ref new xaml_input::KeyEventHandler(
                [&](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                {
                    if (args->Key == ::Windows::System::VirtualKey::Tab)
                    {
                        ++parentKeyDownTabCount;
                    }
                });

            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            gotFocusRegistration.Attach(richEditBox, [gotFocusEvent]() { gotFocusEvent->Set(); });

            rootPanel->Children->Append(richEditBox);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            richEditBox->Focus(xaml::FocusState::Programmatic);
        });
        gotFocusEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto getPlainText = [&]() -> std::wstring
        {
            std::wstring text;
            RunOnUIThread([&]()
            {
                Platform::String^ docText = nullptr;
                richEditBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &docText);
                text = docText ? docText->Data() : L"";
            });
            return text;
        };

        LOG_OUTPUT(L"Step 1: Default IsCtrlTabEnabled=true consumes Ctrl+Tab and inserts a tab character.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_tab#$u$_tab#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        {
            const std::wstring text = getPlainText();
            VERIFY_IS_TRUE(text.find(L'\t') != std::wstring::npos);
            VERIFY_ARE_EQUAL(0, ctrlTabAccelCount);
            VERIFY_ARE_EQUAL(0, parentKeyDownTabCount);
        }

        LOG_OUTPUT(L"Step 2: Toggle IsCtrlTabEnabled=false at runtime while focused; Ctrl+Tab and Ctrl+Shift+Tab invoke parent accelerators without inserting tabs.");
        RunOnUIThread([&]()
        {
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"abc");
            richEditBox->IsCtrlTabEnabled = false;
            VERIFY_IS_FALSE(richEditBox->IsCtrlTabEnabled);
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_tab#$u$_tab#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        {
            const std::wstring text = getPlainText();
            VERIFY_IS_TRUE(text.find(L'\t') == std::wstring::npos);
            VERIFY_ARE_EQUAL(1, ctrlTabAccelCount);
        }

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_shift#$d$_tab#$u$_tab#$u$_shift#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        {
            const std::wstring text = getPlainText();
            VERIFY_IS_TRUE(text.find(L'\t') == std::wstring::npos);
            VERIFY_ARE_EQUAL(1, ctrlShiftTabAccelCount);
        }

        LOG_OUTPUT(L"Step 3: Without accelerators, Ctrl+Tab bubbles to parent KeyDown without inserting a tab.");
        RunOnUIThread([&]()
        {
            rootPanel->KeyboardAccelerators->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_tab#$u$_tab#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        {
            const std::wstring text = getPlainText();
            VERIFY_IS_TRUE(text.find(L'\t') == std::wstring::npos);
            VERIFY_ARE_EQUAL(1, parentKeyDownTabCount);
        }

        LOG_OUTPUT(L"Step 4: ClearValue restores default true and Ctrl+Tab inserts a tab again.");
        RunOnUIThread([&]()
        {
            richEditBox->ClearValue(xaml_controls::RichEditBox::IsCtrlTabEnabledProperty);
            VERIFY_IS_TRUE(richEditBox->IsCtrlTabEnabled);
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_tab#$u$_tab#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        {
            const std::wstring text = getPlainText();
            VERIFY_IS_TRUE(text.find(L'\t') != std::wstring::npos);
            VERIFY_ARE_EQUAL(1, parentKeyDownTabCount);
        }
    }

    void RichEditBoxIntegrationTests::VerifyCtrlTabDisabledInXamlAndParentPivot()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Pivot^ pivot = nullptr;
        xaml_controls::RichEditBox^ editor = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto gotFocusEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, GotFocus);

        RunOnUIThread([&]()
        {
            auto xaml = LR"(
                <Pivot xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                       xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                    <PivotItem Header="Tab 1">
                        <RichEditBox x:Name="Editor" Width="300" Height="120" IsCtrlTabEnabled="False" />
                    </PivotItem>
                    <PivotItem Header="Tab 2">
                        <TextBlock Text="Second tab" />
                    </PivotItem>
                </Pivot>
            )";

            pivot = safe_cast<xaml_controls::Pivot^>(xaml_markup::XamlReader::Load(ref new Platform::String(xaml)));
            editor = safe_cast<xaml_controls::RichEditBox^>(pivot->FindName(L"Editor"));
            VERIFY_IS_NOT_NULL(editor);
            VERIFY_IS_FALSE(editor->IsCtrlTabEnabled);

            loadedRegistration.Attach(editor, [loadedEvent]() { loadedEvent->Set(); });
            gotFocusRegistration.Attach(editor, [gotFocusEvent]() { gotFocusEvent->Set(); });

            TestServices::WindowHelper->WindowContent = pivot;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, pivot->SelectedIndex);
            editor->Focus(xaml::FocusState::Programmatic);
        });
        gotFocusEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_tab#$u$_tab#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, pivot->SelectedIndex);
            Platform::String^ docText = nullptr;
            editor->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &docText);
            const std::wstring text = docText ? docText->Data() : L"";
            VERIFY_IS_TRUE(text.find(L'\t') == std::wstring::npos);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::RichEditBox
