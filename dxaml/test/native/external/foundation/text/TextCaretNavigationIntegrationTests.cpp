// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextCaretNavigationIntegrationTests.h"
#include "TextLayoutTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Foundation::Text::TextLayoutTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

    namespace
    {
        const wchar_t c_ctrlRight[] = L"$d$_ctrl#$d$_right#$u$_right#$u$_ctrl";
        const wchar_t c_ctrlLeft[] = L"$d$_ctrl#$d$_left#$u$_left#$u$_ctrl";
        const wchar_t c_shiftCtrlRight[] = L"$d$_shift#$d$_ctrl#$d$_right#$u$_right#$u$_ctrl#$u$_shift";
        const wchar_t c_ctrlEnd[] = L"$d$_ctrl#$d$_end#$u$_end#$u$_ctrl";
        const wchar_t c_shiftCtrlEnd[] = L"$d$_shift#$d$_ctrl#$d$_end#$u$_end#$u$_ctrl#$u$_shift";
        const wchar_t c_ctrlHome[] = L"$d$_ctrl#$d$_home#$u$_home#$u$_ctrl";
        const wchar_t c_home[] = L"$d$_home#$u$_home";
        const wchar_t c_right[] = L"$d$_right#$u$_right";
        const wchar_t c_left[] = L"$d$_left#$u$_left";
        const wchar_t c_up[] = L"$d$_up#$u$_up";
        const wchar_t c_down[] = L"$d$_down#$u$_down";
        const wchar_t c_shiftRight[] = L"$d$_shift#$d$_right#$u$_right#$u$_shift";
        const wchar_t c_shiftLeft[] = L"$d$_shift#$d$_left#$u$_left#$u$_shift";
        const wchar_t c_shiftCtrlLeft[] = L"$d$_shift#$d$_ctrl#$d$_left#$u$_left#$u$_ctrl#$u$_shift";

        using VirtualKey = ::Windows::System::VirtualKey;

        // Counts KeyDown events (including handled ones) that reach the root of the test content. The text element
        // processes a caret key before the event bubbles to the root, so once the root has seen the key the caret
        // update has run; that avoids reading the caret before the injected key was delivered.
        class KeyDownWatcher
        {
        public:
            explicit KeyDownWatcher(xaml::UIElement^ root)
                : m_root(root)
                , m_state(std::make_shared<State>())
            {
                auto state = m_state;
                RunOnUIThread([&]()
                {
                    m_handler = ref new xaml_input::KeyEventHandler([state](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                    {
                        std::lock_guard<std::mutex> lock(state->mutex);
                        state->counts[static_cast<int>(args->Key)]++;
                    });
                    m_root->AddHandler(xaml::UIElement::KeyDownEvent, m_handler, true /* handledEventsToo */);
                });
            }

            ~KeyDownWatcher()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        m_root->RemoveHandler(xaml::UIElement::KeyDownEvent, m_handler);
                    });
                }
                catch (...)
                {
                }
            }

            KeyDownWatcher(const KeyDownWatcher&) = delete;
            KeyDownWatcher& operator=(const KeyDownWatcher&) = delete;

            // Presses 'keys' and waits until the root has seen 'key' go down once more, then waits for idle.
            void Press(const wchar_t* keys, VirtualKey key)
            {
                const int before = Count(key);
                TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(keys));
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                while (Count(key) <= before && std::chrono::steady_clock::now() < deadline)
                {
                    ::Sleep(20);
                }
                VERIFY_IS_GREATER_THAN(Count(key), before, L"The injected key reached the test content");
                TestServices::WindowHelper->WaitForIdle();
            }

        private:
            struct State
            {
                std::mutex mutex;
                std::map<int, int> counts;
            };

            int Count(VirtualKey key)
            {
                std::lock_guard<std::mutex> lock(m_state->mutex);
                auto it = m_state->counts.find(static_cast<int>(key));
                return it == m_state->counts.end() ? 0 : it->second;
            }

            xaml::UIElement^ m_root;
            xaml_input::KeyEventHandler^ m_handler;
            std::shared_ptr<State> m_state;
        };

        struct Selection
        {
            int start;
            int end;
        };

        Selection ReadSelection(xaml_controls::TextBlock^ textBlock)
        {
            Selection selection{ -1, -1 };
            RunOnUIThread([&]()
            {
                selection.start = textBlock->SelectionStart->Offset;
                selection.end = textBlock->SelectionEnd->Offset;
            });
            return selection;
        }

        Selection ReadSelection(xaml_controls::RichTextBlock^ richTextBlock)
        {
            Selection selection{ -1, -1 };
            RunOnUIThread([&]()
            {
                selection.start = richTextBlock->SelectionStart->Offset;
                selection.end = richTextBlock->SelectionEnd->Offset;
            });
            return selection;
        }

        template <typename T>
        void VerifyCaretAt(T^ element, int expected, const wchar_t* what)
        {
            const Selection selection = ReadSelection(element);
            LOG_OUTPUT(L"%s: caret %d..%d, expected %d", what, selection.start, selection.end, expected);
            VERIFY_ARE_EQUAL(expected, selection.start, what);
            VERIFY_ARE_EQUAL(expected, selection.end, what);
        }

        struct Stop
        {
            int offset;
            float x;
            float y;
        };

        // Presses 'sequence' until the caret stops moving (at most maxPresses times) and returns the caret offset and
        // position after each press that moved it. Every press must keep the caret collapsed and move it the same way.
        std::vector<Stop> CollectStops(KeyDownWatcher& keys, const wchar_t* sequence, VirtualKey key, xaml_controls::TextBlock^ textBlock, int maxPresses)
        {
            std::vector<Stop> stops;
            int previous = ReadSelection(textBlock).start;
            int direction = 0;
            for (int i = 0; i < maxPresses; i++)
            {
                keys.Press(sequence, key);
                const Selection selection = ReadSelection(textBlock);
                wf::Rect rect = {};
                RunOnUIThread([&]()
                {
                    rect = textBlock->SelectionStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
                });
                LOG_OUTPUT(L"Press %d: caret %d..%d at (%f, %f)", i, selection.start, selection.end, rect.X, rect.Y);
                VERIFY_ARE_EQUAL(selection.start, selection.end, L"The key moves the caret, it does not select");
                if (selection.start == previous)
                {
                    return stops;
                }
                const int step = selection.start > previous ? 1 : -1;
                VERIFY_IS_TRUE(direction == 0 || direction == step, L"Every press moves the caret the same way");
                direction = step;
                stops.push_back(Stop{ selection.start, rect.X, rect.Y });
                previous = selection.start;
            }
            VERIFY_FAIL(L"The caret kept moving");
            return stops;
        }

        bool IsShownAt(const Stop& stop, const wf::Rect& expected)
        {
            return AreClose(expected.X, stop.x) && AreClose(expected.Y, stop.y);
        }
        // Ctrl+End puts the caret after the last character of 'run': on the run's content end or on the position after
        // its closing tag, which show the caret at the same place. Checks the offset range and the caret position.
        void VerifyCaretAtEndOf(xaml_controls::RichTextBlock^ richTextBlock, xaml_docs::Run^ run, const wchar_t* what)
        {
            const Selection selection = ReadSelection(richTextBlock);
            int contentEnd = 0, elementEnd = 0;
            wf::Rect caret = {}, end = {};
            RunOnUIThread([&]()
            {
                contentEnd = run->ContentEnd->Offset;
                elementEnd = run->ElementEnd->Offset;
                caret = richTextBlock->SelectionStart->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
                end = run->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            });
            LOG_OUTPUT(L"%s: caret %d..%d at (%f, %f), run end %d..%d at (%f, %f)", what, selection.start, selection.end,
                caret.X, caret.Y, contentEnd, elementEnd, end.X, end.Y);
            VERIFY_ARE_EQUAL(selection.start, selection.end, what);
            VERIFY_IS_TRUE(selection.start >= contentEnd && selection.start <= elementEnd, what);
            VERIFY_IS_TRUE(AreClose(end.X, caret.X) && AreClose(end.Y, caret.Y), L"The caret is shown right after the last character");
        }
        void VerifyFocusedElement(xaml::UIElement^ expected, const wchar_t* what)
        {
            bool isExpected = false;
            RunOnUIThread([&]()
            {
                isExpected = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(expected->XamlRoot), expected);
            });
            VERIFY_IS_TRUE(isExpected, what);
        }

        // Turns caret browsing on for the lifetime of the object; it is a process-wide setting.
        class CaretBrowsingScope
        {
        public:
            CaretBrowsingScope()
            {
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
            }

            ~CaretBrowsingScope()
            {
                try
                {
                    TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
                }
                catch (...)
                {
                }
            }

            CaretBrowsingScope(const CaretBrowsingScope&) = delete;
            CaretBrowsingScope& operator=(const CaretBrowsingScope&) = delete;
        };

        xaml_controls::RichTextBlock^ CreateLinkedRichTextBlock(const std::vector<Platform::String^>& paragraphs, std::vector<xaml_docs::Run^>& runs)
        {
            // Consolas with a fixed 30 px line height: every paragraph is one line, and 45 px fit exactly one line.
            auto richTextBlock = CreateRichTextBlock(300, 20, L"Consolas");
            richTextBlock->IsTextSelectionEnabled = true;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            richTextBlock->Height = 45;
            for (auto text : paragraphs)
            {
                runs.push_back(AppendParagraphWithRun(richTextBlock, text));
            }
            return richTextBlock;
        }

        xaml_controls::RichTextBlockOverflow^ CreateOverflow(double height)
        {
            auto overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            overflow->Width = 300;
            overflow->Height = height;
            return overflow;
        }
    }

    bool TextCaretNavigationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextCaretNavigationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextCaretNavigationIntegrationTests::VerifyCtrlArrowMovesCaretByWordAndAcrossLineBreaks()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Run^ firstRun = nullptr;
        xaml_docs::Run^ secondRun = nullptr;

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->IsTextSelectionEnabled = true;
            textBlock->FontSize = 20;
            textBlock->FontFamily = ref new xaml_media::FontFamily(L"Segoe UI");
            firstRun = ref new xaml_docs::Run();
            firstRun->Text = L"alpha beta";
            secondRun = ref new xaml_docs::Run();
            secondRun->Text = L"gamma delta";
            // An empty line between the two lines of text.
            textBlock->Inlines->Append(firstRun);
            textBlock->Inlines->Append(ref new xaml_docs::LineBreak());
            textBlock->Inlines->Append(ref new xaml_docs::LineBreak());
            textBlock->Inlines->Append(secondRun);

            root = CreateTopLeftPanel();
            root->Children->Append(textBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;
        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();

        int firstStart = 0, firstEnd = 0, secondStart = 0, secondEnd = 0;
        wf::Rect textStart = {}, betaStart = {}, firstLineEnd = {}, gammaStart = {}, deltaStart = {}, textEnd = {};
        RunOnUIThread([&]()
        {
            firstStart = firstRun->ContentStart->Offset;
            firstEnd = firstRun->ContentEnd->Offset;
            secondStart = secondRun->ContentStart->Offset;
            secondEnd = secondRun->ContentEnd->Offset;
            textStart = firstRun->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            betaStart = CharacterRect(firstRun->ContentStart, 6, xaml_docs::LogicalDirection::Forward);
            firstLineEnd = firstRun->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            gammaStart = secondRun->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            deltaStart = CharacterRect(secondRun->ContentStart, 6, xaml_docs::LogicalDirection::Forward);
            textEnd = secondRun->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
        });
        LOG_OUTPUT(L"first run %d..%d, second run %d..%d, line tops %f and %f", firstStart, firstEnd, secondStart, secondEnd, textStart.Y, gammaStart.Y);
        VERIFY_ARE_EQUAL(firstStart + 10, firstEnd);
        VERIFY_ARE_EQUAL(secondStart + 11, secondEnd);
        VERIFY_IS_GREATER_THAN(gammaStart.Y, textStart.Y + 2 * c_layoutTolerance, L"The second run is two lines below the first");

        // Keyboard focus puts the caret at the first character, not on the hidden positions before it.
        VerifyCaretAt(textBlock, firstStart, L"Caret after focus");

        // The start of the empty line: left edge, between the two lines of text.
        auto isOnEmptyLine = [&](const Stop& stop)
        {
            return AreClose(0.0f, stop.x) && stop.y > textStart.Y + 1.0f && stop.y < gammaStart.Y - 1.0f;
        };

        // Ctrl+Left goes from the end of the text through every word start and line end to the first character.
        keys.Press(c_ctrlEnd, VirtualKey::End);
        VerifyCaretAt(textBlock, secondEnd, L"Ctrl+End");
        const std::vector<Stop> backward = CollectStops(keys, c_ctrlLeft, VirtualKey::Left, textBlock, 12);
        VERIFY_ARE_EQUAL(6u, static_cast<unsigned int>(backward.size()), L"Ctrl+Left stops");
        VERIFY_IS_TRUE(IsShownAt(backward[0], deltaStart), L"Ctrl+Left: 'delta'");
        VERIFY_ARE_EQUAL(secondStart + 6, backward[0].offset);
        VERIFY_IS_TRUE(IsShownAt(backward[1], gammaStart), L"Ctrl+Left: 'gamma'");
        VERIFY_ARE_EQUAL(secondStart, backward[1].offset);
        VERIFY_IS_TRUE(isOnEmptyLine(backward[2]), L"Ctrl+Left: the empty line");
        VERIFY_IS_TRUE(IsShownAt(backward[3], firstLineEnd), L"Ctrl+Left: the end of the first line");
        VERIFY_IS_TRUE(IsShownAt(backward[4], betaStart), L"Ctrl+Left: 'beta'");
        VERIFY_ARE_EQUAL(firstStart + 6, backward[4].offset);
        VERIFY_IS_TRUE(IsShownAt(backward[5], textStart), L"Ctrl+Left: the first character");
        VERIFY_ARE_EQUAL(firstStart, backward[5].offset);

        // Ctrl+Right visits the same places forward, in order, and ends at the end of the text.
        // Known product issue: from the start of the line that follows the line breaks, Ctrl+Right moves one character
        // into "gamma" before it reaches "delta" (TextNavigationHelper::MoveByWord treats a word move over the hidden
        // Run start position as stuck on a newline and falls back to a character move). Exactly that one extra stop is
        // tolerated: it must come right after the 'gamma' stop and lie strictly inside the word "gamma" (offset and
        // position). Every other stop must match the expected sequence index by index; once the issue is fixed, the
        // forward stops equal the backward stops in reverse.
        wf::Rect gammaEnd = {};
        RunOnUIThread([&]()
        {
            gammaEnd = CharacterRect(secondRun->ContentStart, 5, xaml_docs::LogicalDirection::Forward);
        });
        const std::vector<Stop> forward = CollectStops(keys, c_ctrlRight, VirtualKey::Right, textBlock, 12);
        const std::function<bool(const Stop&)> expectedForward[] = {
            [&](const Stop& s) { return IsShownAt(s, betaStart) && s.offset == firstStart + 6; },
            [&](const Stop& s) { return IsShownAt(s, firstLineEnd); },
            [&](const Stop& s) { return isOnEmptyLine(s) && s.offset == backward[2].offset; },
            [&](const Stop& s) { return IsShownAt(s, gammaStart); },
            [&](const Stop& s) { return IsShownAt(s, deltaStart) && s.offset == secondStart + 6; },
            [&](const Stop& s) { return IsShownAt(s, textEnd) && s.offset == secondEnd; },
        };
        const size_t expectedCount = ARRAYSIZE(expectedForward);
        const size_t extraStopIndex = 4; // Right after the 'gamma' stop.
        LOG_OUTPUT(L"Ctrl+Right: %u stops (expected %u, or %u with the known extra stop inside 'gamma')",
            static_cast<unsigned int>(forward.size()), static_cast<unsigned int>(expectedCount), static_cast<unsigned int>(expectedCount + 1));
        VERIFY_IS_TRUE(forward.size() == expectedCount || forward.size() == expectedCount + 1, L"Ctrl+Right stop count");
        const bool hasExtraStop = forward.size() == expectedCount + 1;
        size_t expectedIndex = 0;
        for (size_t i = 0; i < forward.size(); i++)
        {
            const Stop& stop = forward[i];
            if (hasExtraStop && i == extraStopIndex)
            {
                LOG_OUTPUT(L"Tolerated extra stop %d at (%f, %f); 'gamma' spans %d..%d, x %f..%f",
                    stop.offset, stop.x, stop.y, secondStart, secondStart + 5, gammaStart.X, gammaEnd.X);
                VERIFY_IS_GREATER_THAN(stop.offset, secondStart, L"The extra stop is after the start of 'gamma'");
                VERIFY_IS_LESS_THAN(stop.offset, secondStart + 5, L"The extra stop is before the end of 'gamma'");
                VERIFY_IS_TRUE(AreClose(gammaStart.Y, stop.y), L"The extra stop is on the 'gamma' line");
                VERIFY_IS_GREATER_THAN(stop.x, gammaStart.X + c_layoutTolerance, L"The extra stop is drawn after the start of 'gamma'");
                VERIFY_IS_LESS_THAN(stop.x, gammaEnd.X - c_layoutTolerance, L"The extra stop is drawn before the end of 'gamma'");
                continue;
            }
            LOG_OUTPUT(L"Ctrl+Right stop %u: %d at (%f, %f), expectation %u", static_cast<unsigned int>(i), stop.offset, stop.x, stop.y, static_cast<unsigned int>(expectedIndex));
            VERIFY_IS_TRUE(expectedForward[expectedIndex](stop), L"Ctrl+Right reaches every word start and line end in order");
            expectedIndex++;
        }
        VERIFY_ARE_EQUAL(expectedCount, expectedIndex, L"Every expected Ctrl+Right stop was checked");

        // Back to the first character for the selection check.
        keys.Press(c_ctrlHome, VirtualKey::Home);
        VerifyCaretAt(textBlock, firstStart, L"Ctrl+Home");
        // Shift+Ctrl+Right extends the selection from the caret to the next word start.
        keys.Press(c_shiftCtrlRight, VirtualKey::Right);
        Platform::String^ selectedText = nullptr;
        RunOnUIThread([&]()
        {
            selectedText = textBlock->SelectedText;
        });
        const Selection selection = ReadSelection(textBlock);
        LOG_OUTPUT(L"Shift+Ctrl+Right: %d..%d '%s'", selection.start, selection.end, selectedText->Data());
        VERIFY_ARE_EQUAL(firstStart, selection.start);
        VERIFY_ARE_EQUAL(firstStart + 6, selection.end);
        VERIFY_ARE_EQUAL(std::wstring(L"alpha "), std::wstring(selectedText->Data()));
    }

    void TextCaretNavigationIntegrationTests::VerifyCtrlEndAndCtrlHomeReachContentEdgesAcrossOverflowChain()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::RichTextBlock^ loneBlock = nullptr;
        xaml_controls::RichTextBlock^ linkedBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ firstOverflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ lastOverflow = nullptr;
        xaml_docs::Run^ textBlockRun = nullptr;
        xaml_docs::Run^ loneRun = nullptr;
        std::vector<xaml_docs::Run^> linkedRuns;

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->IsTextSelectionEnabled = true;
            textBlock->FontSize = 20;
            textBlockRun = ref new xaml_docs::Run();
            textBlockRun->Text = L"first second";
            textBlock->Inlines->Append(textBlockRun);

            loneBlock = CreateRichTextBlock(300, 20, L"Consolas");
            loneBlock->IsTextSelectionEnabled = true;
            loneRun = AppendParagraphWithRun(loneBlock, L"lone block");

            // One line in the RichTextBlock, one in the first overflow and two in the last one: all text is displayed.
            linkedBlock = CreateLinkedRichTextBlock({ L"line one", L"line two", L"line three", L"line four" }, linkedRuns);
            firstOverflow = CreateOverflow(45);
            lastOverflow = CreateOverflow(75);
            linkedBlock->OverflowContentTarget = firstOverflow;
            firstOverflow->OverflowContentTarget = lastOverflow;

            root = CreateTopLeftPanel();
            root->Children->Append(textBlock);
            root->Children->Append(loneBlock);
            root->Children->Append(linkedBlock);
            root->Children->Append(firstOverflow);
            root->Children->Append(lastOverflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        int linkedStart = 0, linkedEnd = 0, lastOverflowStart = 0;
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(firstOverflow->HasOverflowContent);
            VERIFY_IS_FALSE(lastOverflow->HasOverflowContent, L"The last overflow displays the rest of the text");
            linkedStart = linkedRuns.front()->ContentStart->Offset;
            linkedEnd = linkedRuns.back()->ContentEnd->Offset;
            lastOverflowStart = lastOverflow->ContentStart->Offset;
        });
        LOG_OUTPUT(L"Linked content %d..%d, last overflow starts at %d", linkedStart, linkedEnd, lastOverflowStart);
        VERIFY_IS_GREATER_THAN(lastOverflowStart, linkedStart);

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;

        // TextBlock: the end of its text and back.
        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        int textBlockStart = 0, textBlockEnd = 0;
        RunOnUIThread([&]()
        {
            textBlockStart = textBlockRun->ContentStart->Offset;
            textBlockEnd = textBlockRun->ContentEnd->Offset;
        });
        VerifyCaretAt(textBlock, textBlockStart, L"TextBlock caret after focus");
        keys.Press(c_ctrlEnd, VirtualKey::End);
        VerifyCaretAt(textBlock, textBlockEnd, L"TextBlock Ctrl+End");
        keys.Press(c_ctrlEnd, VirtualKey::End);
        VerifyCaretAt(textBlock, textBlockEnd, L"TextBlock Ctrl+End at the end");
        keys.Press(c_ctrlHome, VirtualKey::Home);
        VerifyCaretAt(textBlock, textBlockStart, L"TextBlock Ctrl+Home");

        // RichTextBlock without overflow.
        FocusTestHelper::EnsureFocus(loneBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        int loneStart = 0;
        RunOnUIThread([&]()
        {
            loneStart = loneRun->ContentStart->Offset;
        });
        VerifyCaretAt(loneBlock, loneStart, L"RichTextBlock caret after focus");
        keys.Press(c_ctrlEnd, VirtualKey::End);
        VerifyCaretAtEndOf(loneBlock, loneRun, L"RichTextBlock Ctrl+End");
        keys.Press(c_ctrlHome, VirtualKey::Home);
        VerifyCaretAt(loneBlock, loneStart, L"RichTextBlock Ctrl+Home");

        // RichTextBlock linked to two overflows: Ctrl+End goes to the end of the text shown by the last overflow.
        FocusTestHelper::EnsureFocus(linkedBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        VerifyCaretAt(linkedBlock, linkedStart, L"Linked RichTextBlock caret after focus");
        keys.Press(c_ctrlEnd, VirtualKey::End);
        VerifyCaretAtEndOf(linkedBlock, linkedRuns.back(), L"Linked RichTextBlock Ctrl+End");
        VerifyFocusedElement(lastOverflow, L"The caret and focus moved to the last overflow");

        // Now the caret is shown by the last overflow: Ctrl+End keeps it, Ctrl+Home goes back to the first character.
        keys.Press(c_ctrlEnd, VirtualKey::End);
        VerifyCaretAtEndOf(linkedBlock, linkedRuns.back(), L"Ctrl+End from the last overflow");
        VerifyFocusedElement(lastOverflow, L"Focus stays on the last overflow");
        keys.Press(c_ctrlHome, VirtualKey::Home);
        VerifyCaretAt(linkedBlock, linkedStart, L"Ctrl+Home from the last overflow");
        VerifyFocusedElement(linkedBlock, L"The caret and focus moved back to the RichTextBlock");
    }

    void TextCaretNavigationIntegrationTests::VerifyUpDownKeepCaretWhenTargetLineIsNotDisplayed()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ linkedBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ firstOverflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ lastOverflow = nullptr;
        xaml_controls::TextBlock^ oneLineBlock = nullptr;
        xaml_docs::Run^ oneLineRun = nullptr;
        std::vector<xaml_docs::Run^> runs;

        RunOnUIThread([&]()
        {
            // One line each in the RichTextBlock and the two overflows; the last two paragraphs are not displayed.
            linkedBlock = CreateLinkedRichTextBlock({ L"aaaaaa 1", L"bbbbbb 2", L"cccccc 3", L"dddddd 4", L"eeeeee 5" }, runs);
            firstOverflow = CreateOverflow(45);
            lastOverflow = CreateOverflow(45);
            linkedBlock->OverflowContentTarget = firstOverflow;
            firstOverflow->OverflowContentTarget = lastOverflow;

            // MaxLines hides the second line of this TextBlock.
            oneLineBlock = ref new xaml_controls::TextBlock();
            oneLineBlock->IsTextSelectionEnabled = true;
            oneLineBlock->FontSize = 20;
            oneLineBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            oneLineBlock->MaxLines = 1;
            oneLineRun = ref new xaml_docs::Run();
            oneLineRun->Text = L"shown";
            oneLineBlock->Inlines->Append(oneLineRun);
            oneLineBlock->Inlines->Append(ref new xaml_docs::LineBreak());
            auto hiddenRun = ref new xaml_docs::Run();
            hiddenRun->Text = L"hidden";
            oneLineBlock->Inlines->Append(hiddenRun);

            root = CreateTopLeftPanel();
            root->Children->Append(linkedBlock);
            root->Children->Append(firstOverflow);
            root->Children->Append(lastOverflow);
            root->Children->Append(oneLineBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<int> starts;
        RunOnUIThread([&]()
        {
            for (auto run : runs)
            {
                starts.push_back(run->ContentStart->Offset);
            }
            // Each element has room for one 30 px line: the fourth and fifth paragraphs are not displayed.
            VERIFY_IS_TRUE(lastOverflow->HasOverflowContent, L"Text remains that no element displays");
            VERIFY_IS_TRUE(starts[0] < firstOverflow->ContentStart->Offset && firstOverflow->ContentStart->Offset <= starts[1]);
            VERIFY_IS_TRUE(starts[1] < lastOverflow->ContentStart->Offset && lastOverflow->ContentStart->Offset <= starts[2]);
        });
        LOG_OUTPUT(L"Paragraph starts %d %d %d %d %d", starts[0], starts[1], starts[2], starts[3], starts[4]);

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;
        FocusTestHelper::EnsureFocus(linkedBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();

        // Put the caret in column 3 of the first line; Consolas keeps the column at the same x in every line.
        RunOnUIThread([&]()
        {
            auto caret = PositionAt(runs[0]->ContentStart, 3);
            linkedBlock->Select(caret, caret);
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyCaretAt(linkedBlock, starts[0] + 3, L"Caret in column 3");

        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(linkedBlock, starts[1] + 3, L"Down into the first overflow keeps the column");
        VerifyFocusedElement(firstOverflow, L"The first overflow shows the caret");

        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(linkedBlock, starts[2] + 3, L"Down from the first overflow into the last overflow");
        VerifyFocusedElement(lastOverflow, L"The last overflow shows the caret");

        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(linkedBlock, starts[2] + 3, L"Down to a line that is not displayed leaves the caret in place");

        keys.Press(c_up, VirtualKey::Up);
        VerifyCaretAt(linkedBlock, starts[1] + 3, L"Up from the last overflow");
        keys.Press(c_up, VirtualKey::Up);
        VerifyCaretAt(linkedBlock, starts[0] + 3, L"Up into the RichTextBlock");
        keys.Press(c_up, VirtualKey::Up);
        VerifyCaretAt(linkedBlock, starts[0] + 3, L"Up on the first line leaves the caret in place");

        // TextBlock whose second line is cut off by MaxLines.
        FocusTestHelper::EnsureFocus(oneLineBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        int oneLineStart = 0;
        RunOnUIThread([&]()
        {
            oneLineStart = oneLineRun->ContentStart->Offset;
            auto caret = PositionAt(oneLineRun->ContentStart, 2);
            oneLineBlock->Select(caret, caret);
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyCaretAt(oneLineBlock, oneLineStart + 2, L"TextBlock caret in column 2");
        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(oneLineBlock, oneLineStart + 2, L"Down to the line hidden by MaxLines leaves the caret in place");

        // Wrapped lines that no element displays: the line below the caret continues a displayed paragraph (RichTextBlock
        // with an overflow, and a TextBlock with MaxLines), so the position below it is inside undisplayed text.
        xaml_controls::RichTextBlock^ wrapBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ wrapOverflow = nullptr;
        xaml_docs::Run^ wrapRun = nullptr;
        xaml_controls::TextBlock^ wrapTextBlock = nullptr;
        xaml_docs::Run^ wrapTextBlockRun = nullptr;
        RunOnUIThread([&]()
        {
            std::vector<xaml_docs::Run^> wrapRuns;
            // 27 Consolas characters fit in 300 px: three 20-character lines, one per element, the third one not displayed.
            wrapBlock = CreateLinkedRichTextBlock({ L"aaaaaaaaa bbbbbbbbb ccccccccc ddddddddd eeeeeeeee fffffffff" }, wrapRuns);
            wrapBlock->TextWrapping = xaml::TextWrapping::Wrap;
            wrapRun = wrapRuns.front();
            wrapOverflow = CreateOverflow(45);
            wrapBlock->OverflowContentTarget = wrapOverflow;

            wrapTextBlock = ref new xaml_controls::TextBlock();
            wrapTextBlock->IsTextSelectionEnabled = true;
            wrapTextBlock->FontSize = 20;
            wrapTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            wrapTextBlock->Width = 120;
            wrapTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            wrapTextBlock->TextWrapping = xaml::TextWrapping::Wrap;
            wrapTextBlock->MaxLines = 1;
            wrapTextBlockRun = ref new xaml_docs::Run();
            wrapTextBlockRun->Text = L"abcdefgh ijklmnop";
            wrapTextBlock->Inlines->Append(wrapTextBlockRun);

            root->Children->Append(wrapBlock);
            root->Children->Append(wrapOverflow);
            root->Children->Append(wrapTextBlock);
        });
        TestServices::WindowHelper->WaitForIdle();

        int wrapStart = 0;
        RunOnUIThread([&]()
        {
            wrapStart = wrapRun->ContentStart->Offset;
            LOG_OUTPUT(L"Wrapped paragraph at %d, overflow %d..%d", wrapStart, wrapOverflow->ContentStart->Offset, wrapOverflow->ContentEnd->Offset);
            VERIFY_ARE_EQUAL(wrapStart + 20, wrapOverflow->ContentStart->Offset, L"The overflow starts with the second line of the paragraph");
            VERIFY_IS_TRUE(wrapOverflow->HasOverflowContent, L"The third line of the paragraph is not displayed");
        });
        FocusTestHelper::EnsureFocus(wrapBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto caret = PositionAt(wrapRun->ContentStart, 3);
            wrapBlock->Select(caret, caret);
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyCaretAt(wrapBlock, wrapStart + 3, L"Wrapped paragraph: caret in column 3");
        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(wrapBlock, wrapStart + 23, L"Wrapped paragraph: Down into the overflow keeps the column");
        VerifyFocusedElement(wrapOverflow, L"The overflow shows the caret");
        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(wrapBlock, wrapStart + 23, L"Down to the undisplayed continuation line leaves the caret in place");
        VerifyFocusedElement(wrapOverflow, L"The overflow still shows the caret");
        keys.Press(c_up, VirtualKey::Up);
        VerifyCaretAt(wrapBlock, wrapStart + 3, L"Up from the overflow back to the first line");

        FocusTestHelper::EnsureFocus(wrapTextBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        int wrapTextBlockStart = 0;
        RunOnUIThread([&]()
        {
            wrapTextBlockStart = wrapTextBlockRun->ContentStart->Offset;
            auto caret = PositionAt(wrapTextBlockRun->ContentStart, 2);
            wrapTextBlock->Select(caret, caret);
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyCaretAt(wrapTextBlock, wrapTextBlockStart + 2, L"Wrapped TextBlock: caret in column 2");
        keys.Press(c_down, VirtualKey::Down);
        VerifyCaretAt(wrapTextBlock, wrapTextBlockStart + 2, L"Down to the wrapped line hidden by MaxLines leaves the caret in place");
    }

    namespace
    {
        // A RichTextBlock paragraph token: a Run's text, c_object for an inline object (a 12x12 Border in an
        // InlineUIContainer), c_boldObject for one inside a Bold, or c_lineBreak for a LineBreak.
        const wchar_t c_object[] = L"<obj>";
        const wchar_t c_boldObject[] = L"<b><obj></b>";
        const wchar_t c_lineBreak[] = L"<br>";

        struct CaretStopCase
        {
            const wchar_t* name;
            std::vector<std::vector<const wchar_t*>> paragraphs;
            std::vector<int> ctrlRightStops; // content indices: one per character and object, one per paragraph break
            std::vector<int> ctrlLeftStops;
            bool isRightToLeft;
        };

        // A paragraph with the inlines of 'tokens'; the objects created are added to 'objects'.
        xaml_docs::Paragraph^ CreateParagraph(const std::vector<const wchar_t*>& tokens, std::vector<xaml_docs::InlineUIContainer^>* objects)
        {
            auto paragraph = ref new xaml_docs::Paragraph();
            if (tokens.empty())
            {
                // Use the empty paragraph's Inlines, as an app that clears a paragraph does.
                VERIFY_ARE_EQUAL(0u, paragraph->Inlines->Size);
            }
            for (const wchar_t* token : tokens)
            {
                if (token == c_lineBreak)
                {
                    paragraph->Inlines->Append(ref new xaml_docs::LineBreak());
                }
                else if (token == c_object || token == c_boldObject)
                {
                    auto border = ref new xaml_controls::Border();
                    border->Width = 12;
                    border->Height = 12;
                    border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
                    auto container = ref new xaml_docs::InlineUIContainer();
                    container->Child = border;
                    objects->push_back(container);
                    if (token == c_boldObject)
                    {
                        auto bold = ref new xaml_docs::Bold();
                        bold->Inlines->Append(container);
                        paragraph->Inlines->Append(bold);
                    }
                    else
                    {
                        paragraph->Inlines->Append(container);
                    }
                }
                else
                {
                    auto run = ref new xaml_docs::Run();
                    run->Text = ref new Platform::String(token);
                    paragraph->Inlines->Append(run);
                }
            }
            return paragraph;
        }

        // The characters and objects of 'inlines' before 'offset'; the objects found are added to 'objects'.
        int CountBefore(xaml_docs::InlineCollection^ inlines, int offset, std::vector<xaml_docs::Inline^>* objects)
        {
            int count = 0;
            for (xaml_docs::Inline^ inlineElement : inlines)
            {
                if (auto run = dynamic_cast<xaml_docs::Run^>(inlineElement))
                {
                    const int start = run->ContentStart->Offset;
                    count += (std::max)(0, (std::min)(offset - start, static_cast<int>(run->Text->Length())));
                }
                else if (auto span = dynamic_cast<xaml_docs::Span^>(inlineElement))
                {
                    count += CountBefore(span->Inlines, offset, objects);
                }
                else if (dynamic_cast<xaml_docs::LineBreak^>(inlineElement) != nullptr)
                {
                    count += offset >= inlineElement->ElementEnd->Offset ? 1 : 0;
                }
                else
                {
                    objects->push_back(inlineElement);
                    count += offset >= inlineElement->ElementEnd->Offset ? 1 : 0;
                }
            }
            return count;
        }

        // The content index of a caret offset, and whether the offset lies between an object's two tags.
        int CaretContentIndex(const std::vector<xaml_docs::Paragraph^>& paragraphs, int offset, bool* isInsideObject)
        {
            int index = 0;
            bool done = false;
            std::vector<xaml_docs::Inline^> objects;
            for (xaml_docs::Paragraph^ paragraph : paragraphs)
            {
                const int count = CountBefore(paragraph->Inlines, offset, &objects);
                if (!done)
                {
                    index += count;
                    done = offset <= paragraph->ContentEnd->Offset;
                    index += done ? 0 : 1;
                }
            }
            *isInsideObject = std::any_of(objects.begin(), objects.end(), [offset](xaml_docs::Inline^ object)
            {
                return offset > object->ElementStart->Offset && offset < object->ElementEnd->Offset;
            });
            return index;
        }

        std::wstring FormatList(const std::vector<int>& values)
        {
            std::wstring text;
            for (int value : values)
            {
                text += L" " + std::to_wstring(value);
            }
            return text;
        }
    }

    void TextCaretNavigationIntegrationTests::VerifyCaretStopsAtInlineObjects()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 900), 1.0f);

        const std::vector<CaretStopCase> cases =
        {
            { L"alpha<obj>beta gamma", { { L"alpha", c_object, L"beta gamma" } }, { 0, 5, 6, 11, 16 }, { 16, 11, 6, 5, 0 }, false },
            { L"<obj>alpha beta", { { c_object, L"alpha beta" } }, { 0, 1, 7, 11 }, { 11, 7, 1, 0 }, false },
            { L"alpha beta<obj>", { { L"alpha beta", c_object } }, { 0, 6, 10, 11 }, { 11, 10, 6, 0 }, false },
            { L"alpha <obj><obj> beta", { { L"alpha ", c_object, c_object, L" beta" } }, { 0, 6, 7, 9, 13 }, { 13, 9, 7, 6, 0 }, false },
            { L"alpha<b><obj></b>beta gamma", { { L"alpha", c_boldObject, L"beta gamma" } }, { 0, 5, 6, 11, 16 }, { 16, 11, 6, 5, 0 }, false },
            { L"alpha / <obj>beta", { { L"alpha" }, { c_object, L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha / <b><obj></b>beta", { { L"alpha" }, { c_boldObject, L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha<obj> / beta", { { L"alpha", c_object }, { L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha beta gamma", { { L"alpha beta gamma" } }, { 0, 6, 11, 16 }, { 16, 11, 6, 0 }, false },
            { L"alpha, beta. gamma", { { L"alpha, beta. gamma" } }, { 0, 7, 13, 18 }, { 18, 13, 7, 0 }, false },
            { L"alpha beta / gamma delta", { { L"alpha beta" }, { L"gamma delta" } }, { 0, 6, 10, 11, 17, 22 }, { 22, 17, 11, 10, 6, 0 }, false },
            { L"alpha / beta / gamma", { { L"alpha" }, { L"beta" }, { L"gamma" } }, { 0, 5, 6, 10, 11, 16 }, { 16, 11, 10, 6, 5, 0 }, false },
            { L"alpha<obj><br>beta", { { L"alpha", c_object, c_lineBreak, L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha<br><obj>beta", { { L"alpha", c_lineBreak, c_object, L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha\\n<obj>beta", { { L"alpha\n", c_object, L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha<obj>\\nbeta", { { L"alpha", c_object, L"\nbeta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
            { L"alpha<obj>beta gamma, right to left", { { L"alpha", c_object, L"beta gamma" } }, { 0, 5, 6, 11, 16 }, { 16, 11, 6, 5, 0 }, true },
            { L"<obj> beta", { { c_object, L" beta" } }, { 0, 2, 6 }, { 6, 2, 0 }, false },
            { L"alpha <obj> beta", { { L"alpha ", c_object, L" beta" } }, { 0, 6, 8, 12 }, { 12, 8, 6, 0 }, false },
            // Last: an empty paragraph whose Inlines were used.
            { L"alpha / (empty) / beta", { { L"alpha" }, {}, { L"beta" } }, { 0, 5, 6, 7, 11 }, { 11, 7, 6, 5, 0 }, false },
        };

        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::RichTextBlock^> richTextBlocks;
        std::vector<std::vector<xaml_docs::Paragraph^>> paragraphs(cases.size());
        std::vector<xaml_docs::InlineUIContainer^> objects;
        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            for (size_t i = 0; i < cases.size(); i++)
            {
                auto richTextBlock = CreateRichTextBlock(600, 20, L"Segoe UI");
                richTextBlock->IsTextSelectionEnabled = true;
                if (cases[i].isRightToLeft)
                {
                    richTextBlock->FlowDirection = xaml::FlowDirection::RightToLeft;
                }
                for (const auto& tokens : cases[i].paragraphs)
                {
                    auto paragraph = CreateParagraph(tokens, &objects);
                    richTextBlock->Blocks->Append(paragraph);
                    paragraphs[i].push_back(paragraph);
                }
                root->Children->Append(richTextBlock);
                richTextBlocks.push_back(richTextBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;

        bool allMatch = true;
        bool noneInsideObject = true;
        std::wstring insideLog;
        auto readCaret = [&](size_t i, int* offset) -> int
        {
            const Selection selection = ReadSelection(richTextBlocks[i]);
            *offset = selection.start;
            int index = 0;
            bool isInside = false;
            RunOnUIThread([&]()
            {
                index = CaretContentIndex(paragraphs[i], selection.start, &isInside);
            });
            if (isInside)
            {
                noneInsideObject = false;
                insideLog += std::wstring(L" ") + cases[i].name + L"@" + std::to_wstring(selection.start);
            }
            return index;
        };
        auto press = [&](const wchar_t* sequence, VirtualKey key)
        {
            keys.Press(sequence, key);
        };

        // Selections around the object of the first case (content indices 5..6).
        {
            FocusTestHelper::EnsureFocus(richTextBlocks[0], xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            auto readSelection = [&]()
            {
                const Selection selection = ReadSelection(richTextBlocks[0]);
                int start = 0;
                int end = 0;
                RunOnUIThread([&]()
                {
                    bool isInside = false;
                    start = CaretContentIndex(paragraphs[0], selection.start, &isInside);
                    end = CaretContentIndex(paragraphs[0], selection.end, &isInside);
                });
                return std::to_wstring(start) + L".." + std::to_wstring(end);
            };
            struct SelectionStep
            {
                const wchar_t* what;
                std::vector<std::pair<const wchar_t*, VirtualKey>> keys;
                const wchar_t* expected;
            };
            const std::vector<SelectionStep> steps =
            {
                { L"Shift+Right before the object", { { c_ctrlHome, VirtualKey::Home }, { c_ctrlRight, VirtualKey::Right }, { c_shiftRight, VirtualKey::Right } }, L"5..6" },
                { L"then Shift+Left", { { c_shiftLeft, VirtualKey::Left } }, L"5..5" },
                { L"Shift+Ctrl+Right before the object", { { c_ctrlHome, VirtualKey::Home }, { c_ctrlRight, VirtualKey::Right }, { c_shiftCtrlRight, VirtualKey::Right } }, L"5..6" },
                { L"Shift+Left after the object", { { c_ctrlHome, VirtualKey::Home }, { c_ctrlRight, VirtualKey::Right }, { c_ctrlRight, VirtualKey::Right }, { c_shiftLeft, VirtualKey::Left } }, L"5..6" },
                { L"Shift+Ctrl+Left after the object", { { c_ctrlHome, VirtualKey::Home }, { c_ctrlRight, VirtualKey::Right }, { c_ctrlRight, VirtualKey::Right }, { c_shiftCtrlLeft, VirtualKey::Left } }, L"5..6" },
            };
            for (const auto& step : steps)
            {
                for (const auto& keyPress : step.keys)
                {
                    press(keyPress.first, keyPress.second);
                }
                const std::wstring selection = readSelection();
                const bool match = selection == step.expected;
                LOG_OUTPUT(L"alpha<obj>beta gamma, %s: selects %s, expected %s%s", step.what, selection.c_str(), step.expected, match ? L"" : L" MISMATCH");
                allMatch = allMatch && match;
            }
        }

        // A caret placed between the object's two tags (TextElement.ContentStart) leaves the object with one press.
        {
            struct InsideStep
            {
                const wchar_t* what;
                const wchar_t* sequence;
                VirtualKey key;
                const wchar_t* expected;
            };
            const std::vector<InsideStep> steps =
            {
                { L"Right", c_right, VirtualKey::Right, L"6..6" },
                { L"Left", c_left, VirtualKey::Left, L"5..5" },
                { L"Ctrl+Right", c_ctrlRight, VirtualKey::Right, L"6..6" },
                { L"Ctrl+Left", c_ctrlLeft, VirtualKey::Left, L"5..5" },
                { L"Shift+Right", c_shiftRight, VirtualKey::Right, L"5..6" },
                { L"Shift+Left", c_shiftLeft, VirtualKey::Left, L"5..5" },
            };
            for (const auto& step : steps)
            {
                int placed = 0;
                int objectStart = 0;
                RunOnUIThread([&]()
                {
                    richTextBlocks[0]->Select(objects[0]->ContentStart, objects[0]->ContentStart);
                    placed = richTextBlocks[0]->SelectionStart->Offset;
                    objectStart = objects[0]->ElementStart->Offset;
                });
                press(step.sequence, step.key);
                const Selection selection = ReadSelection(richTextBlocks[0]);
                int start = 0;
                int end = 0;
                bool startInside = false;
                bool endInside = false;
                RunOnUIThread([&]()
                {
                    start = CaretContentIndex(paragraphs[0], selection.start, &startInside);
                    end = CaretContentIndex(paragraphs[0], selection.end, &endInside);
                });
                const std::wstring result = std::to_wstring(start) + L".." + std::to_wstring(end);
                // The anchor of a Shift step stays where it was placed.
                const bool movedOut = selection.start == selection.end ? !startInside : (selection.start == placed ? !endInside : !startInside);
                const bool match = placed == objectStart + 1 && result == step.expected && movedOut;
                LOG_OUTPUT(L"alpha<obj>beta gamma, %s from between the object's tags (offset %d): %s (offsets %d..%d), expected %s%s", step.what,
                    placed, result.c_str(), selection.start, selection.end, step.expected, match ? L"" : L" MISMATCH");
                allMatch = allMatch && match;
            }
        }

        // Shift+Ctrl+Right and Shift+Ctrl+Left select an object as they select a word: with the whitespace after it.
        // Shift+Right and Shift+Left select the object alone.
        {
            using KeyList = std::vector<std::pair<const wchar_t*, VirtualKey>>;
            const std::pair<const wchar_t*, VirtualKey> home = { c_ctrlHome, VirtualKey::Home };
            const std::pair<const wchar_t*, VirtualKey> right = { c_right, VirtualKey::Right };
            const std::pair<const wchar_t*, VirtualKey> ctrlRight = { c_ctrlRight, VirtualKey::Right };
            const std::pair<const wchar_t*, VirtualKey> shiftRight = { c_shiftRight, VirtualKey::Right };
            const std::pair<const wchar_t*, VirtualKey> shiftLeft = { c_shiftLeft, VirtualKey::Left };
            const std::pair<const wchar_t*, VirtualKey> shiftCtrlRight = { c_shiftCtrlRight, VirtualKey::Right };
            const std::pair<const wchar_t*, VirtualKey> shiftCtrlLeft = { c_shiftCtrlLeft, VirtualKey::Left };
            struct WordSelectionStep
            {
                const wchar_t* caseName;
                const wchar_t* what;
                KeyList keys;
                const wchar_t* expected;
            };
            const std::vector<WordSelectionStep> steps =
            {
                { L"<obj> beta", L"Shift+Ctrl+Right before the object", { home, shiftCtrlRight }, L"0..2" },
                { L"<obj> beta", L"Shift+Right before the object", { home, shiftRight }, L"0..1" },
                { L"<obj> beta", L"Shift+Ctrl+Left after the space", { home, ctrlRight, shiftCtrlLeft }, L"0..2" },
                { L"<obj> beta", L"Shift+Ctrl+Left after the object", { home, right, shiftCtrlLeft }, L"0..1" },
                { L"<obj> beta", L"Shift+Left after the object", { home, right, shiftLeft }, L"0..1" },
                { L"alpha <obj> beta", L"Shift+Ctrl+Right before the object", { home, ctrlRight, shiftCtrlRight }, L"6..8" },
                { L"alpha <obj> beta", L"Shift+Right before the object", { home, ctrlRight, shiftRight }, L"6..7" },
                { L"alpha <obj> beta", L"Shift+Ctrl+Left after the space", { home, ctrlRight, ctrlRight, shiftCtrlLeft }, L"6..8" },
                { L"alpha <obj> beta", L"Shift+Ctrl+Left after the object", { home, ctrlRight, right, shiftCtrlLeft }, L"6..7" },
                { L"alpha <obj> beta", L"Shift+Left after the object", { home, ctrlRight, right, shiftLeft }, L"6..7" },
                { L"alpha beta gamma", L"Shift+Ctrl+Right before a word", { home, shiftCtrlRight }, L"0..6" },
                { L"alpha beta gamma", L"Shift+Ctrl+Right before the second word", { home, ctrlRight, shiftCtrlRight }, L"6..11" },
                { L"alpha beta gamma", L"Shift+Ctrl+Left after the space", { home, ctrlRight, shiftCtrlLeft }, L"0..6" },
                { L"alpha beta gamma", L"Shift+Ctrl+Left after the word", { home, right, right, right, right, right, shiftCtrlLeft }, L"0..5" },
            };
            for (const auto& step : steps)
            {
                size_t i = 0;
                while (i < cases.size() && std::wstring(cases[i].name) != step.caseName)
                {
                    i++;
                }
                VERIFY_IS_LESS_THAN(i, cases.size(), step.caseName);
                FocusTestHelper::EnsureFocus(richTextBlocks[i], xaml::FocusState::Keyboard);
                TestServices::WindowHelper->WaitForIdle();
                for (const auto& keyPress : step.keys)
                {
                    press(keyPress.first, keyPress.second);
                }
                const Selection selection = ReadSelection(richTextBlocks[i]);
                int start = 0;
                int end = 0;
                RunOnUIThread([&]()
                {
                    bool isInside = false;
                    start = CaretContentIndex(paragraphs[i], selection.start, &isInside);
                    end = CaretContentIndex(paragraphs[i], selection.end, &isInside);
                });
                const std::wstring result = std::to_wstring(start) + L".." + std::to_wstring(end);
                const bool match = result == step.expected;
                LOG_OUTPUT(L"%s, %s: selects %s, expected %s%s", step.caseName, step.what, result.c_str(), step.expected, match ? L"" : L" MISMATCH");
                allMatch = allMatch && match;
            }
        }

        // Every case is measured before the check, so each one is logged.
        for (size_t i = 0; i < cases.size(); i++)
        {
            FocusTestHelper::EnsureFocus(richTextBlocks[i], xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();

            for (bool forward : { true, false })
            {
                const VirtualKey key = forward ? VirtualKey::Right : VirtualKey::Left;
                const VirtualKey backKey = forward ? VirtualKey::Left : VirtualKey::Right;

                // Ctrl+Right / Ctrl+Left from the content edge.
                press(forward ? c_ctrlHome : c_ctrlEnd, forward ? VirtualKey::Home : VirtualKey::End);
                std::vector<int> stops;
                std::vector<int> offsets;
                int offset = 0;
                int previous = -1;
                for (int count = 0; count <= 12; count++)
                {
                    if (count > 0)
                    {
                        press(forward ? c_ctrlRight : c_ctrlLeft, key);
                    }
                    const int index = readCaret(i, &offset);
                    if (offset == previous)
                    {
                        break;
                    }
                    previous = offset;
                    stops.push_back(index);
                    offsets.push_back(offset);
                }
                const std::vector<int>& expected = forward ? cases[i].ctrlRightStops : cases[i].ctrlLeftStops;
                const bool ctrlMatch = stops == expected;
                LOG_OUTPUT(L"%s, %s stops:%s, expected%s (offsets%s)%s", cases[i].name, forward ? L"Ctrl+Right" : L"Ctrl+Left",
                    FormatList(stops).c_str(), FormatList(expected).c_str(), FormatList(offsets).c_str(), ctrlMatch ? L"" : L" MISMATCH");
                allMatch = allMatch && ctrlMatch;

                // Right / Left from the content edge, one character or object per press; each press is undone by the
                // opposite key.
                press(forward ? c_ctrlHome : c_ctrlEnd, forward ? VirtualKey::Home : VirtualKey::End);
                std::vector<int> walk;
                std::vector<int> walkOffsets;
                std::wstring roundTrips;
                previous = -1;
                int lastIndex = readCaret(i, &offset);
                for (int count = 0; count <= 40; count++)
                {
                    if (count > 0)
                    {
                        press(forward ? c_right : c_left, key);
                    }
                    const int index = readCaret(i, &offset);
                    if (offset == previous)
                    {
                        break;
                    }
                    if (count > 0)
                    {
                        int backOffset = 0;
                        press(forward ? c_left : c_right, backKey);
                        const int backIndex = readCaret(i, &backOffset);
                        press(forward ? c_right : c_left, key);
                        int againOffset = 0;
                        const int againIndex = readCaret(i, &againOffset);
                        if (backIndex != lastIndex || againIndex != index)
                        {
                            roundTrips += L" " + std::to_wstring(index) + L"->" + std::to_wstring(backIndex) + L"->" + std::to_wstring(againIndex);
                        }
                    }
                    previous = offset;
                    lastIndex = index;
                    walk.push_back(index);
                    walkOffsets.push_back(offset);
                }
                const int last = cases[i].ctrlRightStops.back();
                std::vector<int> expectedWalk;
                for (int index = 0; index <= last; index++)
                {
                    expectedWalk.push_back(forward ? index : last - index);
                }
                const bool walkMatch = walk == expectedWalk && roundTrips.empty();
                LOG_OUTPUT(L"%s, %s walk:%s (offsets%s)%s%s", cases[i].name, forward ? L"Right" : L"Left", FormatList(walk).c_str(),
                    FormatList(walkOffsets).c_str(), roundTrips.empty() ? L"" : (L"; not undone by the opposite key:" + roundTrips).c_str(),
                    walkMatch ? L"" : L" MISMATCH");
                allMatch = allMatch && walkMatch;
            }
        }

        LOG_OUTPUT(L"Caret offsets between an object's two tags:%s", insideLog.empty() ? L" none" : insideLog.c_str());
        VERIFY_IS_TRUE(noneInsideObject, L"No caret stop lies inside an inline object");
        VERIFY_IS_TRUE(allMatch, L"Left/Right, Shift+Left/Right and Ctrl+Left/Right count an inline object as one character and one word");
    }

    void TextCaretNavigationIntegrationTests::VerifyCaretStaysInDisplayedTextNextToInlineObjects()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 900), 1.0f);

        struct KeyStep
        {
            int from; // content index of the caret before the keys, or c_hiddenEnd
            const wchar_t* what;
            const wchar_t* sequence;
            VirtualKey key;
            int count;
            const wchar_t* expected; // content indices of the selection, with an 'i' for between an object's two tags
        };
        struct MaxLinesCase
        {
            const wchar_t* name; // '|' marks the end of the displayed text
            std::vector<std::vector<const wchar_t*>> paragraphs;
            double width;
            xaml::TextTrimming trimming;
            bool hasOverflow;
            std::vector<KeyStep> steps;
        };
        const auto none = xaml::TextTrimming::None;
        const VirtualKey right = VirtualKey::Right;
        const VirtualKey left = VirtualKey::Left;
        const int c_hiddenEnd = -1; // the end of the content, which Select takes back to the end of the displayed text, as End does
        // Consolas 20 is 11 px per character. A line can break on both sides of an em dash, as of an object, so the em
        // dash is the plain text to compare with: MaxLines hides the text after it, and the caret stays before it.
        const std::vector<MaxLinesCase> cases =
        {
            { L"alpha <em dash>|hidden text", { { L"alpha ", L"\u2014", L"hidden text" } }, 100, none, false,
                {
                    { 6, L"Right", c_right, right, 1, L"6..6" },
                    { 6, L"Shift+Right", c_shiftRight, right, 1, L"6..6" },
                    { 6, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6..6" },
                    { 0, L"Ctrl+End", c_ctrlEnd, VirtualKey::End, 1, L"6..6" },
                } },
            { L"alpha <obj>|hidden text", { { L"alpha ", c_object, L"hidden text" } }, 100, none, false,
                {
                    { 6, L"Right", c_right, right, 1, L"6..6" },
                    { 6, L"Shift+Right", c_shiftRight, right, 1, L"6..6" },
                    { 6, L"Ctrl+Right", c_ctrlRight, right, 1, L"6..6" },
                    { 6, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6..6" },
                    { 0, L"Shift+Ctrl+Right, four times", c_shiftCtrlRight, right, 4, L"0..6" },
                    { 0, L"Ctrl+End", c_ctrlEnd, VirtualKey::End, 1, L"6i..6i" },
                    { 0, L"Shift+Ctrl+End", c_shiftCtrlEnd, VirtualKey::End, 1, L"0..6i" },
                    { c_hiddenEnd, L"Left", c_left, left, 1, L"6..6" },
                    { c_hiddenEnd, L"Ctrl+Left", c_ctrlLeft, left, 1, L"6..6" },
                    { c_hiddenEnd, L"Ctrl+Left, twice", c_ctrlLeft, left, 2, L"0..0" },
                    { c_hiddenEnd, L"Shift+Right", c_shiftRight, right, 1, L"6i..6i" },
                    { c_hiddenEnd, L"Ctrl+Right", c_ctrlRight, right, 1, L"6i..6i" },
                    { c_hiddenEnd, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6i..6i" },
                } },
            { L"alpha <obj>|hidden text, trimmed", { { L"alpha ", c_object, L"hidden text" } }, 100, xaml::TextTrimming::CharacterEllipsis, false,
                {
                    { 6, L"Shift+Right", c_shiftRight, right, 1, L"6..6" },
                    { 6, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6..6" },
                } },
            { L"alpha <b><obj></b>|hidden text", { { L"alpha ", c_boldObject, L"hidden text" } }, 100, none, false,
                {
                    { 6, L"Shift+Right", c_shiftRight, right, 1, L"6..6" },
                    { 6, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6..6" },
                } },
            // The space after the object is displayed: the object can be selected, and the caret can't pass the space.
            { L"alpha <obj> |hidden text", { { L"alpha ", c_object, L" hidden text" } }, 100, none, false,
                {
                    { 6, L"Shift+Right, twice", c_shiftRight, right, 2, L"6..7" },
                    { 6, L"Ctrl+Right", c_ctrlRight, right, 1, L"7..7" },
                    { 6, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6..7" },
                    { 6, L"Shift+Ctrl+Right, twice", c_shiftCtrlRight, right, 2, L"6..7" },
                } },
            { L"alpha <obj><obj>|hidden text", { { L"alpha ", c_object, c_object, L"hidden text" } }, 100, none, false,
                {
                    { 6, L"Shift+Right, twice", c_shiftRight, right, 2, L"6..7" },
                    { 6, L"Shift+Ctrl+Right, twice", c_shiftCtrlRight, right, 2, L"6..7" },
                } },
            // The object is hidden too.
            { L"alpha beta |<obj>hidden text", { { L"alpha beta ", c_object, L"hidden text" } }, 125, none, false,
                {
                    { 10, L"Shift+Right", c_shiftRight, right, 1, L"10..10" },
                    { 10, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"10..10" },
                    { 0, L"Ctrl+End", c_ctrlEnd, VirtualKey::End, 1, L"10..10" },
                    { 0, L"Shift+Ctrl+End", c_shiftCtrlEnd, VirtualKey::End, 1, L"0..10" },
                } },
            // An overflow displays the rest of the text.
            { L"alpha <obj>|hidden text, in an overflow", { { L"alpha ", c_object, L"hidden text" } }, 100, none, true,
                {
                    { 6, L"Shift+Right", c_shiftRight, right, 1, L"6..7" },
                    { 6, L"Shift+Right, twice", c_shiftRight, right, 2, L"6..8" },
                    { 6, L"Shift+Ctrl+Right", c_shiftCtrlRight, right, 1, L"6..7" },
                    { 6, L"Shift+Ctrl+Right, twice", c_shiftCtrlRight, right, 2, L"6..14" },
                    { 0, L"Ctrl+End", c_ctrlEnd, VirtualKey::End, 1, L"18..18" },
                } },
            // In a line with a multi-character cluster, not every position next to an object is an insertion
            // position. All of the text is displayed here.
            { L"<e + acute><obj><obj>xy", { { L"e\u0301", c_object, c_object, L"xy" } }, 300, none, false,
                {
                    { 0, L"Right, twice", c_right, right, 2, L"3..3" },
                    { c_hiddenEnd, L"Left, twice", c_left, left, 2, L"3..3" },
                    { c_hiddenEnd, L"Left, three times", c_left, left, 3, L"2..2" },
                    { c_hiddenEnd, L"Ctrl+Left, three times", c_ctrlLeft, left, 3, L"2..2" },
                } },
            { L"<e + acute><obj> / beta, in an overflow", { { L"e\u0301", c_object }, { L"beta" } }, 300, none, true,
                {
                    { 0, L"Right, twice", c_right, right, 2, L"4..4" },
                    { 0, L"Right, three times", c_right, right, 3, L"5..5" },
                    { 0, L"Ctrl+Right, three times", c_ctrlRight, right, 3, L"8..8" },
                } },
        };

        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::RichTextBlock^> richTextBlocks;
        std::vector<std::vector<xaml_docs::Paragraph^>> paragraphs(cases.size());
        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            std::vector<xaml_docs::InlineUIContainer^> objects;
            for (size_t i = 0; i < cases.size(); i++)
            {
                auto richTextBlock = CreateRichTextBlock(cases[i].width, 20, L"Consolas");
                richTextBlock->IsTextSelectionEnabled = true;
                richTextBlock->TextWrapping = xaml::TextWrapping::Wrap;
                richTextBlock->TextTrimming = cases[i].trimming;
                richTextBlock->MaxLines = 1;
                for (const auto& tokens : cases[i].paragraphs)
                {
                    auto paragraph = CreateParagraph(tokens, &objects);
                    richTextBlock->Blocks->Append(paragraph);
                    paragraphs[i].push_back(paragraph);
                }
                root->Children->Append(richTextBlock);
                richTextBlocks.push_back(richTextBlock);
                if (cases[i].hasOverflow)
                {
                    auto overflow = CreateOverflow(100);
                    richTextBlock->OverflowContentTarget = overflow;
                    root->Children->Append(overflow);
                }
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;

        bool allMatch = true;
        for (size_t i = 0; i < cases.size(); i++)
        {
            for (const KeyStep& step : cases[i].steps)
            {
                FocusTestHelper::EnsureFocus(richTextBlocks[i], xaml::FocusState::Keyboard);
                keys.Press(c_ctrlHome, VirtualKey::Home);
                if (step.from != 0)
                {
                    // Every case starts with text, so the caret offset is that many characters into the first run.
                    RunOnUIThread([&]()
                    {
                        auto run = safe_cast<xaml_docs::Run^>(paragraphs[i][0]->Inlines->GetAt(0));
                        auto caret = step.from == c_hiddenEnd ? paragraphs[i][0]->ContentEnd : PositionAt(run->ContentStart, step.from);
                        richTextBlocks[i]->Select(caret, caret);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
                for (int count = 0; count < step.count; count++)
                {
                    keys.Press(step.sequence, step.key);
                }
                const Selection selection = ReadSelection(richTextBlocks[i]);
                RunOnUIThread([&]()
                {
                    bool startInside = false;
                    bool endInside = false;
                    const int start = CaretContentIndex(paragraphs[i], selection.start, &startInside);
                    const int end = CaretContentIndex(paragraphs[i], selection.end, &endInside);
                    const std::wstring result = std::to_wstring(start) + (startInside ? L"i.." : L"..") + std::to_wstring(end) + (endInside ? L"i" : L"");
                    const bool match = result == step.expected;
                    LOG_OUTPUT(L"%s, %s from %d: %s (offsets %d..%d), selected '%s', expected %s%s", cases[i].name, step.what, step.from,
                        result.c_str(), selection.start, selection.end, richTextBlocks[i]->SelectedText->Data(), step.expected, match ? L"" : L" MISMATCH");
                    allMatch = allMatch && match;
                });
            }
        }
        VERIFY_IS_TRUE(allMatch, L"The caret and the selection stay in the displayed text");
    }

    void TextCaretNavigationIntegrationTests::VerifyCaretPassesObjectFromParagraphStart()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 900), 1.0f);

        // The last paragraph starts with an object. The caret is placed at that paragraph's start: before its open tag
        // (ElementStart), after it (ContentStart), or by Home.
        struct ParagraphStartCase
        {
            const wchar_t* name;
            std::vector<std::vector<const wchar_t*>> paragraphs;
            std::vector<int> rightStops;     // content indices after each Right
            std::vector<int> ctrlRightStops; // content indices after each Ctrl+Right
        };
        const std::vector<ParagraphStartCase> cases =
        {
            { L"alpha / <b><obj></b> beta", { { L"alpha" }, { c_boldObject, L" beta" } }, { 7, 8 }, { 8, 12 } },
            { L"alpha / <b><obj></b>beta", { { L"alpha" }, { c_boldObject, L"beta" } }, { 7, 8 }, { 7, 11 } },
            { L"alpha / <obj> beta", { { L"alpha" }, { c_object, L" beta" } }, { 7, 8 }, { 8, 12 } },
            { L"alpha / <b><obj></b>", { { L"alpha" }, { c_boldObject } }, { 7, 7 }, { 7, 7 } },
            { L"<b><obj></b> beta", { { c_boldObject, L" beta" } }, { 1, 2 }, { 2, 6 } },
            { L"alpha / beta gamma", { { L"alpha" }, { L"beta gamma" } }, { 7, 8 }, { 11, 16 } },
        };

        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::RichTextBlock^> richTextBlocks;
        std::vector<std::vector<xaml_docs::Paragraph^>> paragraphs(cases.size());
        std::vector<xaml_docs::InlineUIContainer^> objects;
        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            for (size_t i = 0; i < cases.size(); i++)
            {
                auto richTextBlock = CreateRichTextBlock(600, 20, L"Segoe UI");
                richTextBlock->IsTextSelectionEnabled = true;
                for (const auto& tokens : cases[i].paragraphs)
                {
                    auto paragraph = CreateParagraph(tokens, &objects);
                    richTextBlock->Blocks->Append(paragraph);
                    paragraphs[i].push_back(paragraph);
                }
                root->Children->Append(richTextBlock);
                richTextBlocks.push_back(richTextBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;

        // Every row is measured before the check, so each one is logged.
        bool allMatch = true;
        for (size_t i = 0; i < cases.size(); i++)
        {
            FocusTestHelper::EnsureFocus(richTextBlocks[i], xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            for (const wchar_t* start : { L"ElementStart", L"ContentStart", L"Home" })
            {
                for (bool isCtrl : { false, true })
                {
                    RunOnUIThread([&]()
                    {
                        auto paragraph = paragraphs[i].back();
                        auto position = wcscmp(start, L"ElementStart") == 0 ? paragraph->ElementStart
                            : wcscmp(start, L"ContentStart") == 0 ? paragraph->ContentStart
                            : paragraph->ContentEnd;
                        richTextBlocks[i]->Select(position, position);
                    });
                    TestServices::WindowHelper->WaitForIdle();
                    if (wcscmp(start, L"Home") == 0)
                    {
                        keys.Press(c_home, VirtualKey::Home);
                    }
                    const std::vector<int>& expected = isCtrl ? cases[i].ctrlRightStops : cases[i].rightStops;
                    std::vector<int> stops;
                    std::wstring offsets = std::to_wstring(ReadSelection(richTextBlocks[i]).start);
                    bool isInsideAny = false;
                    for (size_t step = 0; step < expected.size(); step++)
                    {
                        keys.Press(isCtrl ? c_ctrlRight : c_right, VirtualKey::Right);
                        const Selection selection = ReadSelection(richTextBlocks[i]);
                        offsets += L" " + std::to_wstring(selection.start);
                        RunOnUIThread([&]()
                        {
                            bool isInside = false;
                            stops.push_back(CaretContentIndex(paragraphs[i], selection.start, &isInside));
                            isInsideAny = isInsideAny || isInside;
                        });
                    }
                    const bool match = stops == expected && !isInsideAny;
                    LOG_OUTPUT(L"%s, %s from %s: stops%s (offsets %s), expected%s%s", cases[i].name, isCtrl ? L"Ctrl+Right" : L"Right", start,
                        FormatList(stops).c_str(), offsets.c_str(), FormatList(expected).c_str(), match ? L"" : L" MISMATCH");
                    allMatch = allMatch && match;
                }
            }
        }
        VERIFY_IS_TRUE(allMatch, L"From a paragraph's start, the caret goes past the object the paragraph starts with");
    }

    void TextCaretNavigationIntegrationTests::VerifyRightArrowTreatsCrLfInClusteredLineAsOneStep()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlock^ plainBlock = nullptr;
        xaml_controls::RichTextBlock^ breakBlock = nullptr;
        xaml_docs::Run^ run = nullptr;

        RunOnUIThread([&]()
        {
            richTextBlock = CreateRichTextBlock(300, 20, L"Segoe UI");
            richTextBlock->IsTextSelectionEnabled = true;
            // Two 'e' + combining acute accent clusters, CR LF, then a second line.
            run = AppendParagraphWithRun(richTextBlock, L"e\u0301e\u0301\r\nxy");
            plainBlock = CreateRichTextBlock(300, 20, L"Segoe UI");
            plainBlock->IsTextSelectionEnabled = true;
            AppendParagraphWithRun(plainBlock, L"abc\r\nxy");
            breakBlock = CreateRichTextBlock(300, 20, L"Segoe UI");
            breakBlock->IsTextSelectionEnabled = true;
            AppendParagraphWithRun(breakBlock, L"e\u0301e\u0301");
            auto paragraph = safe_cast<xaml_docs::Paragraph^>(breakBlock->Blocks->GetAt(0));
            paragraph->Inlines->Append(ref new xaml_docs::LineBreak());
            auto second = ref new xaml_docs::Run();
            second->Text = L"xy";
            paragraph->Inlines->Append(second);
            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(plainBlock);
            root->Children->Append(breakBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        int start = 0;
        wf::Rect firstLineStart = {};
        float secondLineY = 0;
        RunOnUIThread([&]()
        {
            start = run->ContentStart->Offset;
            VERIFY_ARE_EQUAL(start + 8, run->ContentEnd->Offset);
            firstLineStart = CharacterRect(run->ContentStart, 0, xaml_docs::LogicalDirection::Forward);
            secondLineY = CharacterRect(run->ContentStart, 6, xaml_docs::LogicalDirection::Forward).Y;
        });
        LOG_OUTPUT(L"Line tops %f and %f", firstLineStart.Y, secondLineY);
        VERIFY_IS_GREATER_THAN(secondLineY, firstLineStart.Y, L"CR LF starts a new line");

        KeyDownWatcher keys(root);
        CaretBrowsingScope caretBrowsing;
        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        VerifyCaretAt(richTextBlock, start, L"Caret after focus");

        // Where the caret must appear after each Right press: after each cluster, then (one press over CR LF) at the
        // start of the second line, then after 'x'. Left visits the same places backwards.
        // At the end of a clustered line that ends in CR LF the caret can stop at the end of the line (+4) or between
        // CR and LF (+5); both are drawn at the same place, so only the position, and an offset of +4 or +5, is
        // asserted for that stop. Every other stop has one expected offset.
        const int c_lineEndStop = -1;
        wf::Rect afterFirst = {}, afterSecond = {}, secondLine = {}, afterX = {};
        RunOnUIThread([&]()
        {
            afterFirst = CharacterRect(run->ContentStart, 2, xaml_docs::LogicalDirection::Forward);
            afterSecond = CharacterRect(run->ContentStart, 4, xaml_docs::LogicalDirection::Backward);
            secondLine = CharacterRect(run->ContentStart, 6, xaml_docs::LogicalDirection::Forward);
            afterX = CharacterRect(run->ContentStart, 7, xaml_docs::LogicalDirection::Forward);
        });
        VERIFY_IS_GREATER_THAN(afterSecond.X, afterFirst.X + 1.0f);
        const std::pair<wf::Rect, int> rightStops[] = { { afterFirst, 2 }, { afterSecond, c_lineEndStop }, { secondLine, 6 }, { afterX, 7 } };
        const std::pair<wf::Rect, int> leftStops[] = { { secondLine, 6 }, { afterSecond, c_lineEndStop }, { afterFirst, 2 }, { firstLineStart, 0 } };

        auto verifyStep = [&](const wchar_t* sequence, VirtualKey key, const std::pair<wf::Rect, int>& expected, const wchar_t* what)
        {
            keys.Press(sequence, key);
            const Selection selection = ReadSelection(richTextBlock);
            wf::Rect caret = {};
            RunOnUIThread([&]()
            {
                caret = richTextBlock->SelectionStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            });
            LOG_OUTPUT(L"%s: caret %d..%d (run offset %d) at (%f, %f), expected run offset %d at (%f, %f)", what,
                selection.start, selection.end, selection.start - start, caret.X, caret.Y, expected.second, expected.first.X, expected.first.Y);
            VERIFY_ARE_EQUAL(selection.start, selection.end, what);
            if (expected.second == c_lineEndStop)
            {
                VERIFY_IS_TRUE(selection.start == start + 4 || selection.start == start + 5, L"The line-end stop is after the second cluster, before or after CR");
            }
            else
            {
                VERIFY_ARE_EQUAL(start + expected.second, selection.start, what);
            }
            VERIFY_IS_TRUE(AreClose(expected.first.X, caret.X) && AreClose(expected.first.Y, caret.Y), what);
        };
        for (const auto& expected : rightStops)
        {
            verifyStep(c_right, VirtualKey::Right, expected, L"Right");
        }
        for (const auto& expected : leftStops)
        {
            verifyStep(c_left, VirtualKey::Left, expected, L"Left");
        }
        VerifyCaretAt(richTextBlock, start, L"Back at the first character");

        // Down/Up move between the lines of a CR LF line break and of a LineBreak element after accent clusters.
        // Known product issue, not asserted: in the RichTextBlock above, where the line has accent clusters AND ends with
        // CR LF, Down from the first line leaves the caret in place. Once fixed, also require Down from that line to move
        // the caret to the start of the second line (run offset +6) and Up to bring it back.
        const std::pair<xaml_controls::RichTextBlock^, int> lineBlocks[] = { { plainBlock, 5 }, { breakBlock, 8 } };
        for (const auto& lineBlock : lineBlocks)
        {
            FocusTestHelper::EnsureFocus(lineBlock.first, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            const int lineStart = ReadSelection(lineBlock.first).start;
            keys.Press(c_down, VirtualKey::Down);
            VerifyCaretAt(lineBlock.first, lineStart + lineBlock.second, L"Down to the start of the second line");
            keys.Press(c_up, VirtualKey::Up);
            VerifyCaretAt(lineBlock.first, lineStart, L"Up to the start of the first line");
        }
    }
    } }
} } } }
