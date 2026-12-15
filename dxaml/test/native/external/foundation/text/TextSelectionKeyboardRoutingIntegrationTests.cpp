// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextSelectionKeyboardRoutingIntegrationTests.h"

#include <XamlTailored.h>
#include <CommonTestSetupHelper.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>
#include "TextIntegrationTestHelpers.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <functional>
#include <memory>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        using LogicalDirection = xaml_docs::LogicalDirection;
        using TextIntegrationTestHelpers::CountPixelsOfColor;
        using TextIntegrationTestHelpers::WaitForCount;
        using TextIntegrationTestHelpers::ContentOffset;
        using TextIntegrationTestHelpers::CreateTopLeftPanel;
        using TextIntegrationTestHelpers::MakeRun;
        using TextIntegrationTestHelpers::OpaqueColor;
        using TextIntegrationTestHelpers::ReadSelection;
        using TextIntegrationTestHelpers::Selection;
        using TextIntegrationTestHelpers::VerifySelection;

        const wchar_t c_ctrlA[] = L"$d$_ctrl#$d$_a#$u$_a#$u$_ctrl";

        // Event counts recorded by handlers that can run after a failed check: shared and captured by value.
        struct EventCounts
        {
            std::atomic<int> keyDown{ 0 };
            std::atomic<int> keyUp{ 0 };
            std::atomic<int> rightTapped{ 0 };
            std::atomic<int> contextMenuOpening{ 0 };
            std::atomic<int> click{ 0 };
            std::atomic<int> selectionChanged{ 0 };
            std::atomic<int> opened{ 0 };
            std::atomic<int> closed{ 0 };
        };

        // Counts KeyDown/KeyUp events that reach 'element', including handled ones. UI thread.
        void CountKeyEvents(xaml::UIElement^ element, std::shared_ptr<EventCounts> counts)
        {
            element->AddHandler(xaml::UIElement::KeyDownEvent, ref new xaml_input::KeyEventHandler(
                [counts](Platform::Object^, xaml_input::KeyRoutedEventArgs^) { counts->keyDown++; }), true);
            element->AddHandler(xaml::UIElement::KeyUpEvent, ref new xaml_input::KeyEventHandler(
                [counts](Platform::Object^, xaml_input::KeyRoutedEventArgs^) { counts->keyUp++; }), true);
            element->AddHandler(xaml::UIElement::RightTappedEvent, ref new xaml_input::RightTappedEventHandler(
                [counts](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^) { counts->rightTapped++; }), true);
        }

        // Presses 'keys' (each key goes down and up) and waits until 'keyUps' more KeyUp events reached the counted element.
        void PressKeys(const wchar_t* keys, const std::shared_ptr<EventCounts>& counts, int keyUps)
        {
            const int before = counts->keyUp.load();
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(keys));
            WaitForCount(counts->keyUp, before + keyUps, L"KeyUp events");
        }

        // Number of caret pixels in columns [left, right) of a capture of 'element'. The caret browsing caret inverts
        // what is under it, so with the red text on black used by the caret test it is the only content that has
        // strong green and blue.
        int CaretPixels(xaml::UIElement^ element, int left, int right)
        {
            const TextIntegrationTestHelpers::Capture capture = TextIntegrationTestHelpers::CaptureElement(element);
            return TextIntegrationTestHelpers::CountPixels(capture, left, right, [](BYTE b, BYTE g, BYTE, BYTE a) { return a == 255 && g >= 100 && b >= 100; });
        }

        // How long to watch for a blinking caret: one full blink cycle (system caret blink time on, then off) plus a
        // margin, capped for systems that turn blinking off.
        std::chrono::milliseconds CaretBlinkCycle()
        {
            const UINT blinkTime = ::GetCaretBlinkTime();
            const UINT halfCycle = (blinkTime == 0 || blinkTime > 1000) ? 1000 : blinkTime;
            return std::chrono::milliseconds(2 * halfCycle + 200);
        }

        // The caret blinks: polls (bounded) until caret pixels show in columns [left, right) of 'element'.
        void VerifyCaretShown(xaml::UIElement^ element, int left, int right, const wchar_t* what)
        {
            const auto deadline = std::chrono::steady_clock::now() + 2 * CaretBlinkCycle();
            int pixels = CaretPixels(element, left, right);
            while (pixels == 0 && std::chrono::steady_clock::now() < deadline)
            {
                pixels = CaretPixels(element, left, right);
            }
            LOG_OUTPUT(L"%s: %d caret pixels", what, pixels);
            VERIFY_IS_GREATER_THAN(pixels, 0, what);
        }

        // Captures columns [left, right) of 'element' for a full blink cycle and verifies that no capture shows caret
        // pixels, so a caret that is shown but in its "off" phase is not missed.
        void VerifyNoCaret(xaml::UIElement^ element, int left, int right, const wchar_t* what)
        {
            const auto end = std::chrono::steady_clock::now() + CaretBlinkCycle();
            int samples = 0;
            int maxPixels = 0;
            do
            {
                maxPixels = (std::max)(maxPixels, CaretPixels(element, left, right));
                samples++;
            } while (std::chrono::steady_clock::now() < end);
            LOG_OUTPUT(L"%s: at most %d caret pixels in %d captures", what, maxPixels, samples);
            VERIFY_ARE_EQUAL(0, maxPixels, what);
        }
    }

    bool TextSelectionKeyboardRoutingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextSelectionKeyboardRoutingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextSelectionKeyboardRoutingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a RichTextBlock selection manager that processes KeyDown/KeyUp already handled by a hosted control:
    // Ctrl+A handled by the hosted TextBox would also select all RichTextBlock text, and Shift+F10 (key down) or the
    // context menu key (key up) handled by the hosted Button would raise the RichTextBlock's ContextMenuOpening.
    void TextSelectionKeyboardRoutingIntegrationTests::VerifyHandledKeysFromEmbeddedControlsDoNotReachSelection()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 400), 1.0f);

        const wchar_t shiftF10[] = L"$d$_shift#$d$_f10#$u$_f10#$u$_shift";
        const wchar_t contextMenuKey[] = L"$d$_apps#$u$_apps";
        auto counts = std::make_shared<EventCounts>();
        auto buttonHandlesKeys = std::make_shared<std::atomic<bool>>(false);
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_docs::Run^ run = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ button = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    richTextBlock = nullptr;
                    run = nullptr;
                    textBox = nullptr;
                    button = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->FontSize = 20;
            richTextBlock->Width = 650;
            richTextBlock->IsTextSelectionEnabled = true;
            // Without a ContextFlyout the selection manager raises ContextMenuOpening for the context menu keys.
            richTextBlock->ContextFlyout = nullptr;
            auto paragraph = ref new xaml_docs::Paragraph();
            run = MakeRun(L"alpha beta gamma ");
            paragraph->Inlines->Append(run);
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 150;
            textBox->Text = L"inner text";
            auto textBoxContainer = ref new xaml_docs::InlineUIContainer();
            textBoxContainer->Child = textBox;
            paragraph->Inlines->Append(textBoxContainer);
            paragraph->Inlines->Append(MakeRun(L" "));
            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"B");
            auto buttonContainer = ref new xaml_docs::InlineUIContainer();
            buttonContainer->Child = button;
            paragraph->Inlines->Append(buttonContainer);
            paragraph->Inlines->Append(MakeRun(L" tail"));
            richTextBlock->Blocks->Append(paragraph);

            CountKeyEvents(richTextBlock, counts);
            richTextBlock->ContextMenuOpening += ref new xaml_controls::ContextMenuOpeningEventHandler([counts](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
            {
                counts->contextMenuOpening++;
                args->Handled = true;
            });
            button->Click += ref new xaml::RoutedEventHandler([counts](Platform::Object^, xaml::RoutedEventArgs^) { counts->click++; });
            // While 'buttonHandlesKeys' is set, the Button handles every key it receives.
            button->KeyDown += ref new xaml_input::KeyEventHandler([buttonHandlesKeys](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
            {
                if (buttonHandlesKeys->load())
                {
                    args->Handled = true;
                }
            });
            button->KeyUp += ref new xaml_input::KeyEventHandler([buttonHandlesKeys](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
            {
                if (buttonHandlesKeys->load())
                {
                    args->Handled = true;
                }
            });

            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        const int runStart = ContentOffset(run);
        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Programmatic);
        RunOnUIThread([&]()
        {
            richTextBlock->Select(run->ContentStart->GetPositionAtOffset(6, LogicalDirection::Forward), run->ContentStart->GetPositionAtOffset(10, LogicalDirection::Forward));
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifySelection(richTextBlock, runStart + 6, runStart + 10, L"beta", L"Programmatic selection");

        LOG_OUTPUT(L"Ctrl+A in the hosted TextBox.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        PressKeys(c_ctrlA, counts, 2);
        std::wstring textBoxSelection;
        RunOnUIThread([&]() { textBoxSelection = textBox->SelectedText == nullptr ? std::wstring() : std::wstring(textBox->SelectedText->Data()); });
        VERIFY_ARE_EQUAL(std::wstring(L"inner text"), textBoxSelection, L"Ctrl+A selected the TextBox text");
        VerifySelection(richTextBlock, runStart + 6, runStart + 10, L"beta", L"The RichTextBlock selection is unchanged");

        LOG_OUTPUT(L"Space on the hosted Button.");
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        PressKeys(L"$d$_ #$u$_ ", counts, 1);
        WaitForCount(counts->click, 1, L"Button.Click");
        VERIFY_ARE_EQUAL(1, counts->click.load(), L"Space raised Click once");
        VerifySelection(richTextBlock, runStart + 6, runStart + 10, L"beta", L"The RichTextBlock selection is unchanged");

        LOG_OUTPUT(L"Shift+F10 and the context menu key, handled by the hosted Button.");
        *buttonHandlesKeys = true;
        PressKeys(shiftF10, counts, 2);
        PressKeys(contextMenuKey, counts, 1);
        *buttonHandlesKeys = false;
        VERIFY_ARE_EQUAL(0, counts->contextMenuOpening.load(), L"Keys handled by the Button raise no RichTextBlock ContextMenuOpening");
        VerifySelection(richTextBlock, runStart + 6, runStart + 10, L"beta", L"The RichTextBlock selection is unchanged");

        // Positive control: the same keys on the RichTextBlock itself raise ContextMenuOpening for its selection, once
        // per key (Shift+F10 on key down, the context menu key on key up).
        LOG_OUTPUT(L"Shift+F10 and the context menu key on the RichTextBlock.");
        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        PressKeys(shiftF10, counts, 2);
        WaitForCount(counts->contextMenuOpening, 1, L"ContextMenuOpening for Shift+F10");
        VERIFY_ARE_EQUAL(1, counts->contextMenuOpening.load(), L"Shift+F10 raised ContextMenuOpening once");
        PressKeys(contextMenuKey, counts, 1);
        WaitForCount(counts->contextMenuOpening, 2, L"ContextMenuOpening for the context menu key");
        VERIFY_ARE_EQUAL(2, counts->contextMenuOpening.load(), L"The context menu key raised ContextMenuOpening once");
        VerifySelection(richTextBlock, runStart + 6, runStart + 10, L"beta", L"The context menu keys keep the selection");

        // Positive control: Ctrl+A on the RichTextBlock itself selects all of its text.
        LOG_OUTPUT(L"Ctrl+A on the RichTextBlock.");
        PressKeys(c_ctrlA, counts, 2);
        int contentStart = -1;
        RunOnUIThread([&]() { contentStart = richTextBlock->ContentStart->Offset; });
        const Selection all = ReadSelection(richTextBlock);
        LOG_OUTPUT(L"RichTextBlock Ctrl+A: %d..%d '%s'", all.start, all.end, all.text.c_str());
        VERIFY_ARE_EQUAL(contentStart, all.start, L"The selection starts at the content start");
        VERIFY_ARE_EQUAL(std::wstring(L"alpha beta gamma   tail"), all.text, L"All runs are selected; hosted elements add no text");

        // With an empty selection the context menu keys raise no ContextMenuOpening.
        LOG_OUTPUT(L"Shift+F10 and the context menu key with an empty selection.");
        RunOnUIThread([&]() { richTextBlock->Select(richTextBlock->ContentStart, richTextBlock->ContentStart); });
        TestServices::WindowHelper->WaitForIdle();
        PressKeys(shiftF10, counts, 2);
        PressKeys(contextMenuKey, counts, 1);
        VERIFY_ARE_EQUAL(2, counts->contextMenuOpening.load(), L"No ContextMenuOpening for an empty selection");
    }

    // Catches SelectAll/Select implementations that skip the "nothing changed" check (an extra SelectionChanged) or
    // compare only one end of the range (the changed range is not applied).
    void TextSelectionKeyboardRoutingIntegrationTests::VerifyRepeatedSelectAllAndSameRangeSelectRaiseNoSelectionChanged()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto textBlockCounts = std::make_shared<EventCounts>();
        auto richCounts = std::make_shared<EventCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_docs::Run^ textBlockRun = nullptr;
        xaml_docs::Run^ richRun = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBlock = nullptr;
                    richTextBlock = nullptr;
                    textBlockRun = nullptr;
                    richRun = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->IsTextSelectionEnabled = true;
            textBlockRun = MakeRun(L"alpha beta gamma");
            textBlock->Inlines->Append(textBlockRun);
            richTextBlock = ref new xaml_controls::RichTextBlock();
            auto paragraph = ref new xaml_docs::Paragraph();
            richRun = MakeRun(L"one two three");
            paragraph->Inlines->Append(richRun);
            richTextBlock->Blocks->Append(paragraph);
            textBlock->SelectionChanged += ref new xaml::RoutedEventHandler([textBlockCounts](Platform::Object^, xaml::RoutedEventArgs^) { textBlockCounts->selectionChanged++; });
            richTextBlock->SelectionChanged += ref new xaml::RoutedEventHandler([richCounts](Platform::Object^, xaml::RoutedEventArgs^) { richCounts->selectionChanged++; });
            CountKeyEvents(textBlock, textBlockCounts);
            CountKeyEvents(richTextBlock, richCounts);
            root = CreateTopLeftPanel();
            root->Children->Append(textBlock);
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        const int textStart = ContentOffset(textBlockRun);
        const int richStart = ContentOffset(richRun);
        // SelectionChanged is raised asynchronously, so each count is read after the UI thread went idle.
        auto apply = [&](std::function<void()> action)
        {
            RunOnUIThread([&]() { action(); });
            TestServices::WindowHelper->WaitForIdle();
        };
        auto selectInTextBlock = [&](int start, int end)
        {
            apply([&]()
            {
                textBlock->Select(textBlockRun->ContentStart->GetPositionAtOffset(start, LogicalDirection::Forward), textBlockRun->ContentStart->GetPositionAtOffset(end, LogicalDirection::Forward));
            });
        };
        int contentStart = -1;
        RunOnUIThread([&]() { contentStart = textBlock->ContentStart->Offset; });
        auto verifyAllSelected = [&](const wchar_t* what)
        {
            const Selection selection = ReadSelection(textBlock);
            LOG_OUTPUT(L"%s: selection %d..%d '%s'", what, selection.start, selection.end, selection.text.c_str());
            VERIFY_ARE_EQUAL(contentStart, selection.start, what);
            VERIFY_IS_GREATER_THAN(selection.end, textStart + 16, what);
            VERIFY_ARE_EQUAL(std::wstring(L"alpha beta gamma"), selection.text, what);
        };
        auto verifyCount = [](const std::shared_ptr<EventCounts>& counts, int expected, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: SelectionChanged count %d, expected %d", what, counts->selectionChanged.load(), expected);
            VERIFY_ARE_EQUAL(expected, counts->selectionChanged.load(), what);
        };

        apply([&]() { textBlock->SelectAll(); });
        verifyCount(textBlockCounts, 1, L"TextBlock.SelectAll");
        verifyAllSelected(L"TextBlock.SelectAll");
        apply([&]() { textBlock->SelectAll(); });
        verifyCount(textBlockCounts, 1, L"TextBlock.SelectAll with everything selected");
        verifyAllSelected(L"TextBlock.SelectAll again");

        selectInTextBlock(2, 5);
        verifyCount(textBlockCounts, 2, L"TextBlock.Select(2, 5)");
        VerifySelection(textBlock, textStart + 2, textStart + 5, L"pha", L"TextBlock.Select(2, 5)");
        selectInTextBlock(2, 5);
        verifyCount(textBlockCounts, 2, L"TextBlock.Select of the selected range");
        selectInTextBlock(2, 8);
        verifyCount(textBlockCounts, 3, L"TextBlock.Select with the same start");
        VerifySelection(textBlock, textStart + 2, textStart + 8, L"pha be", L"TextBlock.Select(2, 8)");
        selectInTextBlock(3, 8);
        verifyCount(textBlockCounts, 4, L"TextBlock.Select with the same end");
        VerifySelection(textBlock, textStart + 3, textStart + 8, L"ha be", L"TextBlock.Select(3, 8)");

        int richContentStart = -1;
        RunOnUIThread([&]() { richContentStart = richTextBlock->ContentStart->Offset; });
        auto verifyRichAllSelected = [&](const wchar_t* what)
        {
            const Selection selection = ReadSelection(richTextBlock);
            LOG_OUTPUT(L"%s: selection %d..%d '%s'", what, selection.start, selection.end, selection.text.c_str());
            VERIFY_ARE_EQUAL(richContentStart, selection.start, what);
            VERIFY_IS_GREATER_THAN(selection.end, richStart + 12, what);
            VERIFY_ARE_EQUAL(std::wstring(L"one two three"), selection.text, what);
        };
        auto selectInRichTextBlock = [&](int start, int end)
        {
            apply([&]()
            {
                richTextBlock->Select(richRun->ContentStart->GetPositionAtOffset(start, LogicalDirection::Forward), richRun->ContentStart->GetPositionAtOffset(end, LogicalDirection::Forward));
            });
        };

        apply([&]() { richTextBlock->SelectAll(); });
        verifyCount(richCounts, 1, L"RichTextBlock.SelectAll");
        verifyRichAllSelected(L"RichTextBlock.SelectAll");
        apply([&]() { richTextBlock->SelectAll(); });
        verifyCount(richCounts, 1, L"RichTextBlock.SelectAll with everything selected");
        selectInRichTextBlock(1, 3);
        verifyCount(richCounts, 2, L"RichTextBlock.Select(1, 3)");
        VerifySelection(richTextBlock, richStart + 1, richStart + 3, L"ne", L"RichTextBlock.Select(1, 3)");
        selectInRichTextBlock(1, 3);
        verifyCount(richCounts, 2, L"RichTextBlock.Select of the selected range");
        selectInRichTextBlock(1, 5);
        verifyCount(richCounts, 3, L"RichTextBlock.Select with the same start");
        VerifySelection(richTextBlock, richStart + 1, richStart + 5, L"ne t", L"RichTextBlock.Select(1, 5)");
        selectInRichTextBlock(2, 5);
        verifyCount(richCounts, 4, L"RichTextBlock.Select with the same end");
        VerifySelection(richTextBlock, richStart + 2, richStart + 5, L"e t", L"RichTextBlock.Select(2, 5)");

        // Ctrl+A goes through the same path as SelectAll.
        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Keyboard);
        selectInTextBlock(0, 0);
        const int beforeKeys = textBlockCounts->selectionChanged.load();
        PressKeys(c_ctrlA, textBlockCounts, 2);
        verifyCount(textBlockCounts, beforeKeys + 1, L"TextBlock Ctrl+A");
        verifyAllSelected(L"TextBlock Ctrl+A");
        PressKeys(c_ctrlA, textBlockCounts, 2);
        verifyCount(textBlockCounts, beforeKeys + 1, L"TextBlock Ctrl+A with everything selected");
        // The TextBlock's selection changes never reached the RichTextBlock handler.
        verifyCount(richCounts, 4, L"RichTextBlock count after the TextBlock key presses");

        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        selectInRichTextBlock(0, 0);
        verifyCount(richCounts, 5, L"RichTextBlock.Select(0, 0)");
        PressKeys(c_ctrlA, richCounts, 2);
        verifyCount(richCounts, 6, L"RichTextBlock Ctrl+A");
        verifyRichAllSelected(L"RichTextBlock Ctrl+A");
        PressKeys(c_ctrlA, richCounts, 2);
        verifyCount(richCounts, 6, L"RichTextBlock Ctrl+A with everything selected");
        verifyCount(textBlockCounts, beforeKeys + 1, L"TextBlock count after the RichTextBlock key presses");
    }
    // Catches caret browsing key handling that keeps the selection on Right/Left instead of collapsing it to its
    // end/start, an End that goes to the end of the content, a caret kept for a non-empty selection or left at its
    // old position, and a caret left on an overflow that leaves the tree (it would come back with the overflow).
    void TextSelectionKeyboardRoutingIntegrationTests::VerifyCaretBrowsingCollapsesSelectionsAndFollowsOverflowRemoval()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 600), 1.0f);

        auto counts = std::make_shared<EventCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Border^ textBlockBorder = nullptr;
        xaml_controls::Border^ richTextBlockBorder = nullptr;
        xaml_controls::Border^ overflowBorder = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Run^ firstRun = nullptr;
        xaml_docs::Run^ secondRun = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_docs::Run^ firstParagraphRun = nullptr;
        xaml_docs::Paragraph^ lastParagraph = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBlockBorder = nullptr;
                    richTextBlockBorder = nullptr;
                    overflowBorder = nullptr;
                    textBlock = nullptr;
                    firstRun = nullptr;
                    secondRun = nullptr;
                    richTextBlock = nullptr;
                    overflow = nullptr;
                    firstParagraphRun = nullptr;
                    lastParagraph = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            // Red text on black: the caret, which inverts what is under it, is the only content with green and blue.
            auto black = ref new xaml_media::SolidColorBrush(OpaqueColor(0, 0, 0));
            auto red = ref new xaml_media::SolidColorBrush(OpaqueColor(255, 0, 0));
            auto createBorder = [black](xaml::UIElement^ child)
            {
                auto border = ref new xaml_controls::Border();
                border->Background = black;
                border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                border->Child = child;
                return border;
            };

            textBlock = ref new xaml_controls::TextBlock();
            textBlock->FontSize = 20;
            textBlock->Foreground = red;
            textBlock->IsTextSelectionEnabled = true;
            firstRun = MakeRun(L"first line");
            secondRun = MakeRun(L"second line");
            textBlock->Inlines->Append(firstRun);
            textBlock->Inlines->Append(ref new xaml_docs::LineBreak());
            textBlock->Inlines->Append(secondRun);

            // Consolas with a fixed 30 px line height: the 45 px RichTextBlock shows the first paragraph and the
            // overflow the second one.
            richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->Width = 300;
            richTextBlock->Height = 45;
            richTextBlock->FontSize = 20;
            richTextBlock->Foreground = red;
            richTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            richTextBlock->IsTextSelectionEnabled = true;
            auto firstParagraph = ref new xaml_docs::Paragraph();
            firstParagraphRun = MakeRun(L"line one");
            firstParagraph->Inlines->Append(firstParagraphRun);
            richTextBlock->Blocks->Append(firstParagraph);
            lastParagraph = ref new xaml_docs::Paragraph();
            lastParagraph->Inlines->Append(MakeRun(L"line two"));
            richTextBlock->Blocks->Append(lastParagraph);
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 45;
            richTextBlock->OverflowContentTarget = overflow;

            textBlockBorder = createBorder(textBlock);
            richTextBlockBorder = createBorder(richTextBlock);
            overflowBorder = createBorder(overflow);
            overflowBorder->Width = 300;
            overflowBorder->Height = 45;
            root = CreateTopLeftPanel();
            root->Children->Append(textBlockBorder);
            root->Children->Append(richTextBlockBorder);
            root->Children->Append(overflowBorder);
            CountKeyEvents(root, counts);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto isFocused = [&](xaml::UIElement^ element)
        {
            bool focused = false;
            RunOnUIThread([&]()
            {
                focused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), element);
            });
            return focused;
        };
        int firstStart = -1, firstEnd = -1, secondStart = -1, secondEnd = -1;
        int firstStartX = -1, firstEndX = -1, selectionStartX = -1;
        RunOnUIThread([&]()
        {
            firstStart = firstRun->ContentStart->Offset;
            firstEnd = firstRun->ContentEnd->Offset;
            secondStart = secondRun->ContentStart->Offset;
            secondEnd = secondRun->ContentEnd->Offset;
            firstStartX = static_cast<int>(firstRun->ContentStart->GetCharacterRect(LogicalDirection::Forward).X);
            firstEndX = static_cast<int>(firstRun->ContentEnd->GetCharacterRect(LogicalDirection::Backward).X);
            selectionStartX = static_cast<int>(firstRun->ContentStart->GetPositionAtOffset(6, LogicalDirection::Forward)->GetCharacterRect(LogicalDirection::Forward).X);
        });
        LOG_OUTPUT(L"Caret columns: first character %d, end of the first line %d, 'line' %d", firstStartX, firstEndX, selectionStartX);
        VERIFY_IS_GREATER_THAN(firstEndX, selectionStartX + 4, L"'line' has a measurable width");
        VERIFY_IS_GREATER_THAN(selectionStartX, firstStartX + 8, L"'first ' has a measurable width");

        // Caret browsing is a process-wide setting with no getter: start from the off state that the other caret
        // browsing tests use and go back to it on every exit path.
        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        auto caretBrowsingOff = wil::scope_exit([]()
        {
            try { TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false); } catch (...) {}
        });

        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        VerifySelection(textBlock, firstStart, firstStart, L"", L"Keyboard focus puts the caret at the first character");
        VerifyCaretShown(textBlockBorder, firstStartX - 2, firstStartX + 4, L"Caret shown at the first character");

        RunOnUIThread([&]()
        {
            textBlock->Select(firstRun->ContentStart->GetPositionAtOffset(6, LogicalDirection::Forward), firstRun->ContentStart->GetPositionAtOffset(10, LogicalDirection::Forward));
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNoCaret(textBlockBorder, 0, selectionStartX - 1, L"No caret left of a non-empty selection");
        PressKeys(L"$d$_right#$u$_right", counts, 1);
        VerifySelection(textBlock, firstStart + 10, firstStart + 10, L"", L"Right collapses the selection to its end");
        VerifyCaretShown(textBlockBorder, firstEndX - 2, firstEndX + 4, L"Caret shown at the end of the collapsed selection");
        VerifyNoCaret(textBlockBorder, firstStartX - 2, firstStartX + 4, L"No caret left at the first character");

        RunOnUIThread([&]()
        {
            textBlock->Select(secondRun->ContentStart->GetPositionAtOffset(0, LogicalDirection::Forward), secondRun->ContentStart->GetPositionAtOffset(6, LogicalDirection::Forward));
        });
        TestServices::WindowHelper->WaitForIdle();
        PressKeys(L"$d$_left#$u$_left", counts, 1);
        VerifySelection(textBlock, secondStart, secondStart, L"", L"Left collapses the selection to its start");

        PressKeys(c_ctrlA, counts, 2);
        const Selection all = ReadSelection(textBlock);
        VERIFY_IS_GREATER_THAN(all.end, secondEnd - 1, L"Ctrl+A selected the whole text");
        // Known product issue: Left after Ctrl+A collapses the caret to the container start, and
        // TextSelectionManager::UpdateCaretElement then decrements that offset for backward gravity, which terminates
        // the host on chk builds. Only Right is pressed after Ctrl+A here; once fixed, also press Left after Ctrl+A and
        // verify that the caret collapses to the start of the text.
        PressKeys(L"$d$_right#$u$_right", counts, 1);
        VerifySelection(textBlock, all.end, all.end, L"", L"Right after Ctrl+A goes to the end of the selection");

        PressKeys(L"$d$_ctrl#$d$_home#$u$_home#$u$_ctrl", counts, 2);
        VerifySelection(textBlock, firstStart, firstStart, L"", L"Ctrl+Home");
        PressKeys(L"$d$_end#$u$_end", counts, 1);
        VerifySelection(textBlock, firstEnd, firstEnd, L"", L"End goes to the end of the first line, not of the text");
        PressKeys(L"$d$_home#$u$_home", counts, 1);
        VerifySelection(textBlock, firstStart, firstStart, L"", L"Home goes back to the start of the line");
        PressKeys(L"$d$_down#$u$_down", counts, 1);
        PressKeys(L"$d$_end#$u$_end", counts, 1);
        VerifySelection(textBlock, secondEnd, secondEnd, L"", L"End on the second line");

        // RichTextBlock with an overflow: Ctrl+End moves the caret and focus into the overflow.
        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        int richStart = -1, richEnd = -1;
        RunOnUIThread([&]()
        {
            richStart = firstParagraphRun->ContentStart->Offset;
            // Ctrl+End goes to the last insertion position of the content: the end of the last paragraph.
            richEnd = lastParagraph->ContentEnd->Offset;
        });
        VerifySelection(richTextBlock, richStart, richStart, L"", L"Keyboard focus puts the caret at the first character");
        VerifyCaretShown(richTextBlockBorder, 0, INT_MAX, L"Caret in the RichTextBlock");
        VerifyNoCaret(overflowBorder, 0, INT_MAX, L"No caret in the overflow");
        PressKeys(L"$d$_ctrl#$d$_end#$u$_end#$u$_ctrl", counts, 2);
        VerifySelection(richTextBlock, richEnd, richEnd, L"", L"Ctrl+End");
        VERIFY_IS_TRUE(isFocused(overflow), L"Focus moved to the overflow");
        VerifyCaretShown(overflowBorder, 0, INT_MAX, L"Caret in the overflow");
        VerifyNoCaret(richTextBlockBorder, 0, INT_MAX, L"No caret left in the RichTextBlock");

        // Removing the overflow that shows the caret removes the caret: it neither moves to the RichTextBlock nor comes
        // back with the overflow.
        RunOnUIThread([&]() { overflowBorder->Child = nullptr; });
        TestServices::WindowHelper->WaitForIdle();
        VerifySelection(richTextBlock, richEnd, richEnd, L"", L"The caret position is kept");
        VerifyNoCaret(richTextBlockBorder, 0, INT_MAX, L"The caret did not move to the RichTextBlock");
        RunOnUIThread([&]() { overflowBorder->Child = overflow; });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNoCaret(overflowBorder, 0, INT_MAX, L"The overflow came back without a caret");

        // Afterwards the caret keys move the caret between the RichTextBlock and the overflow again.
        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        PressKeys(L"$d$_ctrl#$d$_home#$u$_home#$u$_ctrl", counts, 2);
        VerifySelection(richTextBlock, richStart, richStart, L"", L"Ctrl+Home");
        VERIFY_IS_TRUE(isFocused(richTextBlock), L"The RichTextBlock has focus");
        VerifyCaretShown(richTextBlockBorder, 0, INT_MAX, L"Caret in the RichTextBlock again");
        VerifyNoCaret(overflowBorder, 0, INT_MAX, L"No caret in the overflow");
        PressKeys(L"$d$_ctrl#$d$_end#$u$_end#$u$_ctrl", counts, 2);
        VerifySelection(richTextBlock, richEnd, richEnd, L"", L"Ctrl+End with the overflow back");
        VERIFY_IS_TRUE(isFocused(overflow), L"Focus moved to the overflow again");
        VerifyCaretShown(overflowBorder, 0, INT_MAX, L"Caret in the overflow again");
        VerifyNoCaret(richTextBlockBorder, 0, INT_MAX, L"No caret left in the RichTextBlock");
    }

    // Catches a flyout close path that leaves the forced "focused" selection highlight of a TextBlock that lost focus
    // to its context flyout and then to another control (the highlight would stay drawn while unfocused).
    void TextSelectionKeyboardRoutingIntegrationTests::VerifyContextFlyoutClosedAfterFocusMovedKeepsSelectionAndHidesHighlight()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto counts = std::make_shared<EventCounts>();
        const ::Windows::UI::Color highlight = OpaqueColor(255, 0, 255);
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_primitives::FlyoutBase^ flyout = nullptr;
        auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                // Detach marshals the removal to the UI thread itself.
                if (openedRegistration.IsAttached())
                {
                    openedRegistration.Detach();
                }
                if (closedRegistration.IsAttached())
                {
                    closedRegistration.Detach();
                }
                RunOnUIThread([&]()
                {
                    if (flyout != nullptr)
                    {
                        flyout->Hide();
                    }
                    root = nullptr;
                    textBlock = nullptr;
                    button = nullptr;
                    flyout = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->FontSize = 30;
            textBlock->IsTextSelectionEnabled = true;
            textBlock->Text = L"select this text";
            textBlock->SelectionHighlightColor = ref new xaml_media::SolidColorBrush(highlight);
            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"Other");
            CountKeyEvents(textBlock, counts);
            flyout = textBlock->ContextFlyout;
            if (flyout != nullptr)
            {
                openedRegistration.Attach(flyout, [counts]() { counts->opened++; });
                closedRegistration.Attach(flyout, [counts]() { counts->closed++; });
            }
            root = CreateTopLeftPanel();
            root->Children->Append(textBlock);
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(flyout, L"A selectable TextBlock has a default context flyout");

        auto textBlockFocusState = [&]()
        {
            xaml::FocusState state = xaml::FocusState::Unfocused;
            RunOnUIThread([&]() { state = textBlock->FocusState; });
            return state;
        };
        auto isFocused = [&](xaml::UIElement^ element)
        {
            bool focused = false;
            RunOnUIThread([&]()
            {
                focused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), element);
            });
            return focused;
        };

        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Programmatic);
        RunOnUIThread([&]() { textBlock->SelectAll(); });
        TestServices::WindowHelper->WaitForIdle();
        const int focusedHighlight = CountPixelsOfColor(textBlock, highlight);
        VERIFY_IS_GREATER_THAN(focusedHighlight, 0, L"The selection is highlighted while the TextBlock has focus");

        LOG_OUTPUT(L"Right-click opens the context flyout; it takes focus.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, textBlock);
        WaitForCount(counts->opened, 1, L"Flyout Opened");
        VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, textBlockFocusState(), L"The flyout took focus");
        VERIFY_ARE_EQUAL(focusedHighlight, CountPixelsOfColor(textBlock, highlight), L"The highlight stays while the flyout has focus");

        LOG_OUTPUT(L"Focus moves to the Button, then the flyout closes.");
        RunOnUIThread([&]() { button->Focus(xaml::FocusState::Programmatic); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(isFocused(button), L"The Button has focus");
        RunOnUIThread([&]() { flyout->Hide(); });
        WaitForCount(counts->closed, 1, L"Flyout Closed");
        VERIFY_IS_TRUE(isFocused(button), L"Closing the flyout keeps focus on the Button");
        VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, textBlockFocusState(), L"The TextBlock stays unfocused");
        VERIFY_ARE_EQUAL(std::wstring(L"select this text"), ReadSelection(textBlock).text, L"The selection is kept");
        VERIFY_ARE_EQUAL(0, CountPixelsOfColor(textBlock, highlight), L"The unfocused selection is no longer highlighted");

        // Positive control: when Esc closes the flyout, focus returns to the TextBlock and the highlight stays.
        LOG_OUTPUT(L"Control: Esc closes the flyout and focus returns to the TextBlock.");
        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Programmatic);
        ::Sleep(::GetDoubleClickTime() + 100);
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, textBlock);
        WaitForCount(counts->opened, 2, L"Flyout Opened");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");

        WaitForCount(counts->closed, 2, L"Flyout Closed");
        VERIFY_ARE_NOT_EQUAL(xaml::FocusState::Unfocused, textBlockFocusState(), L"Focus returned to the TextBlock");
        VERIFY_ARE_EQUAL(focusedHighlight, CountPixelsOfColor(textBlock, highlight), L"The focused selection is highlighted again");
    }

    // Catches a caret browsing caret that keeps blinking after the energy-saving timeout (the timeout handler does not
    // pause the blink storyboard) and a caret move that does not restart the blinking.
    void TextSelectionKeyboardRoutingIntegrationTests::VerifyCaretBrowsingCaretStopsBlinkingAfterTimeout()
    {
        TestCleanupWrapper cleanup;

        const UINT blinkTime = ::GetCaretBlinkTime();
        if (!::GetSystemMetrics(SM_CARETBLINKINGENABLED) || blinkTime == 0 || blinkTime > 1000)
        {
            LOG_OUTPUT(L"Caret blinking is off or slower than 1 s on this machine (blink time %u ms); there is no blinking to time out.", blinkTime);
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
            return;
        }

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto counts = std::make_shared<EventCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Border^ border = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Run^ run = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    border = nullptr;
                    textBlock = nullptr;
                    run = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            // Red text on black: the caret, which inverts what is under it, is the only content with green and blue.
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->FontSize = 20;
            textBlock->Foreground = ref new xaml_media::SolidColorBrush(OpaqueColor(255, 0, 0));
            textBlock->IsTextSelectionEnabled = true;
            run = MakeRun(L"caret timeout");
            textBlock->Inlines->Append(run);
            border = ref new xaml_controls::Border();
            border->Background = ref new xaml_media::SolidColorBrush(OpaqueColor(0, 0, 0));
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->Child = textBlock;
            root = CreateTopLeftPanel();
            root->Children->Append(border);
            CountKeyEvents(root, counts);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        const int runStart = ContentOffset(run);

        // Caret browsing is a process-wide setting with no getter: start from the off state that the other caret
        // browsing tests use and go back to it on every exit path.
        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        auto caretBrowsingOff = wil::scope_exit([]()
        {
            try { TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false); } catch (...) {}
        });

        // Samples the caret for 'duration' and reports whether captures with and without caret pixels were seen.
        auto sampleCaret = [&](std::chrono::milliseconds duration, bool& sawShown, bool& sawHidden, const wchar_t* what)
        {
            sawShown = false;
            sawHidden = false;
            int samples = 0;
            const auto end = std::chrono::steady_clock::now() + duration;
            do
            {
                const int pixels = CaretPixels(border, 0, INT_MAX);
                sawShown = sawShown || pixels > 0;
                sawHidden = sawHidden || pixels == 0;
                samples++;
            } while (std::chrono::steady_clock::now() < end);
            LOG_OUTPUT(L"%s: %d captures, caret shown in some %d, hidden in some %d", what, samples, sawShown ? 1 : 0, sawHidden ? 1 : 0);
        };

        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Keyboard);
        const auto caretPlaced = std::chrono::steady_clock::now();
        TestServices::WindowHelper->WaitForIdle();
        VerifySelection(textBlock, runStart, runStart, L"", L"Keyboard focus puts the caret at the first character");

        bool sawShown = false;
        bool sawHidden = false;
        sampleCaret(2 * CaretBlinkCycle(), sawShown, sawHidden, L"Right after the caret is placed");
        VERIFY_IS_TRUE(sawShown && sawHidden, L"The caret blinks");

        // TextSelectionManager stops the blinking after 5 s, rounded down to whole blink periods. The blink storyboard
        // shows the caret for the first half of each period, so the caret stops in its shown state.
        const auto timeout = std::chrono::milliseconds(5000) + CaretBlinkCycle();
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - caretPlaced);
        if (elapsed < timeout)
        {
            ::Sleep(static_cast<DWORD>((timeout - elapsed).count()));
        }
        sampleCaret(2 * CaretBlinkCycle(), sawShown, sawHidden, L"After the blink timeout");
        VERIFY_IS_TRUE(sawShown, L"The caret is still shown after the timeout");
        VERIFY_IS_FALSE(sawHidden, L"The caret no longer blinks after the timeout");
        VerifySelection(textBlock, runStart, runStart, L"", L"The caret position is kept");

        // Moving the caret restarts the blinking at the new position.
        PressKeys(L"$d$_right#$u$_right", counts, 1);
        VerifySelection(textBlock, runStart + 1, runStart + 1, L"", L"Right moves the caret by one character");
        sampleCaret(2 * CaretBlinkCycle(), sawShown, sawHidden, L"After Right");
        VERIFY_IS_TRUE(sawShown && sawHidden, L"The caret blinks again after it moved");
    }

} } } } } }
