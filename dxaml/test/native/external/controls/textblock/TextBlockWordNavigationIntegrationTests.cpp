// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBlockWordNavigationIntegrationTests.h"

#include <XamlTailored.h>
#include <CommonTestSetupHelper.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBlock {

    namespace
    {
        // A word as character offsets from the start of the text plus its text-pattern text.
        struct Word
        {
            int start;
            std::wstring text;

            bool operator==(const Word& other) const
            {
                return start == other.start && text == other.text;
            }
        };

        struct WordCase
        {
            const wchar_t* text;
            const wchar_t* language;
            std::vector<Word> expected;
        };

        std::wstring Describe(const std::vector<Word>& words)
        {
            std::wstring description;
            for (const auto& word : words)
            {
                std::wstring text = word.text;
                for (auto& c : text)
                {
                    if (c == L'\n' || c == L'\r')
                    {
                        c = L'|';
                    }
                }
                description += L" " + std::to_wstring(word.start) + L":'" + text + L"'";
            }
            return description;
        }

        // Range text with a CR LF line break written as LF, the way it was set on the TextBlock.
        std::wstring RangeText(xaml_automation::Provider::ITextRangeProvider^ range)
        {
            std::wstring text(range->GetText(-1)->Data());
            for (size_t found = text.find(L"\r\n"); found != std::wstring::npos; found = text.find(L"\r\n", found))
            {
                text.erase(found, 1);
            }
            return text;
        }

        // Start offset of 'range' through the selection of the (selectable) TextBlock. UI thread.
        int RangeStart(xaml_controls::TextBlock^ textBlock, xaml_automation::Provider::ITextRangeProvider^ range)
        {
            range->Select();
            return textBlock->SelectionStart->Offset;
        }

        // Walks the text pattern of 'textBlock' word by word from the start to the end and from the end to the
        // start. Start offsets are relative to the start of the text. UI thread.
        void WalkWords(xaml_controls::TextBlock^ textBlock, std::vector<Word>& forward, std::vector<Word>& backward)
        {
            const int maxSteps = 20;
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBlock);
            auto provider = safe_cast<xaml_automation::Provider::ITextProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Text));

            auto range = provider->DocumentRange->Clone();
            range->MoveEndpointByRange(xaml_automation::Text::TextPatternRangeEndpoint::End, range, xaml_automation::Text::TextPatternRangeEndpoint::Start);
            range->ExpandToEnclosingUnit(xaml_automation::Text::TextUnit::Word);
            const int textStart = RangeStart(textBlock, range);
            for (int step = 0; step < maxSteps; step++)
            {
                forward.push_back(Word{ RangeStart(textBlock, range) - textStart, RangeText(range) });
                if (range->Move(xaml_automation::Text::TextUnit::Word, 1) == 0)
                {
                    break;
                }
            }

            auto fromEnd = provider->DocumentRange->Clone();
            fromEnd->MoveEndpointByRange(xaml_automation::Text::TextPatternRangeEndpoint::Start, fromEnd, xaml_automation::Text::TextPatternRangeEndpoint::End);
            for (int step = 0; step < maxSteps; step++)
            {
                if (fromEnd->Move(xaml_automation::Text::TextUnit::Word, -1) == 0)
                {
                    break;
                }
                backward.push_back(Word{ RangeStart(textBlock, fromEnd) - textStart, RangeText(fromEnd) });
            }
        }

        // Start/length pairs of the selectable word segments Windows produces for 'text' in 'language'.
        std::vector<std::pair<unsigned int, unsigned int>> Segments(const wchar_t* text, const wchar_t* language)
        {
            std::vector<std::pair<unsigned int, unsigned int>> segments;
            auto segmenter = ref new ::Windows::Data::Text::SelectableWordsSegmenter(ref new Platform::String(language));
            auto tokens = segmenter->GetTokens(ref new Platform::String(text));
            for (unsigned int i = 0; i < tokens->Size; i++)
            {
                const auto segment = tokens->GetAt(i)->SourceTextSegment;
                segments.emplace_back(segment.StartPosition, segment.Length);
            }
            return segments;
        }

        // The words of a text that consists of 'texts', one right after the other.
        std::vector<Word> ConsecutiveWords(const std::vector<const wchar_t*>& texts)
        {
            std::vector<Word> words;
            int start = 0;
            for (const wchar_t* text : texts)
            {
                words.push_back(Word{ start, text });
                start += static_cast<int>(words.back().text.length());
            }
            return words;
        }

        // The word that 'range' holds. Its start is the number of characters in front of it in the document range, which,
        // unlike RangeStart, needs no text selection. UI thread.
        Word ReadWord(xaml_automation::Provider::ITextProvider^ provider, xaml_automation::Provider::ITextRangeProvider^ range)
        {
            auto before = provider->DocumentRange->Clone();
            before->MoveEndpointByRange(xaml_automation::Text::TextPatternRangeEndpoint::End, range, xaml_automation::Text::TextPatternRangeEndpoint::Start);
            return Word{ static_cast<int>(RangeText(before).length()), RangeText(range) };
        }

        // Moves through the words of 'element' to the end and back again, then asks for the word at every character.
        // Returns the first of the three that differs from 'expected', or an empty string. UI thread.
        std::wstring FindWrongWords(xaml::FrameworkElement^ element, const std::vector<Word>& expected)
        {
            namespace AT = xaml_automation::Text;
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(element);
            auto provider = safe_cast<xaml_automation::Provider::ITextProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Text));

            // A walk that gets stuck ends a few words after it should have.
            const size_t maxWords = expected.size() + 3;

            auto range = provider->DocumentRange->Clone();
            range->MoveEndpointByRange(AT::TextPatternRangeEndpoint::End, range, AT::TextPatternRangeEndpoint::Start);
            range->ExpandToEnclosingUnit(AT::TextUnit::Word);
            std::vector<Word> forward = { ReadWord(provider, range) };
            while (forward.size() < maxWords && range->Move(AT::TextUnit::Word, 1) != 0)
            {
                forward.push_back(ReadWord(provider, range));
            }
            if (!(forward == expected))
            {
                return L"forward" + Describe(forward);
            }

            std::vector<Word> backward = { ReadWord(provider, range) };
            while (backward.size() < maxWords && range->Move(AT::TextUnit::Word, -1) != 0)
            {
                backward.push_back(ReadWord(provider, range));
            }
            if (!(backward == std::vector<Word>(expected.rbegin(), expected.rend())))
            {
                return L"backward" + Describe(backward);
            }

            for (const Word& word : expected)
            {
                const int end = word.start + static_cast<int>(word.text.length());
                for (int character = word.start; character < end; character++)
                {
                    auto atCharacter = provider->DocumentRange->Clone();
                    atCharacter->MoveEndpointByUnit(AT::TextPatternRangeEndpoint::Start, AT::TextUnit::Character, character);
                    atCharacter->ExpandToEnclosingUnit(AT::TextUnit::Word);
                    const Word once = ReadWord(provider, atCharacter);
                    atCharacter->ExpandToEnclosingUnit(AT::TextUnit::Word);
                    const Word twice = ReadWord(provider, atCharacter);
                    if (!(once == word) || !(twice == word))
                    {
                        return L"at character " + std::to_wstring(character) + Describe({ once, twice });
                    }
                }
            }
            return std::wstring();
        }

        // Logs the words of 'element' and adds what is wrong with them to 'wrong'.
        void CheckWords(xaml::FrameworkElement^ element, const std::vector<const wchar_t*>& texts, std::wstring& wrong)
        {
            const std::vector<Word> expected = ConsecutiveWords(texts);
            std::wstring found;
            RunOnUIThread([&]() { found = FindWrongWords(element, expected); });
            LOG_OUTPUT(L"Expected%s, found %s", Describe(expected).c_str(), found.empty() ? L"them" : found.c_str());
            if (!found.empty())
            {
                wrong += L"Expected" + Describe(expected) + L", found " + found + L". ";
            }
        }

        // A text with signs, as the words that a screen reader moves through. Ctrl+Right and Ctrl+Left in caret browsing stop
        // where these words start, and at the end of the last one.
        struct SignCase
        {
            std::vector<const wchar_t*> words;
            const wchar_t* language;
            bool isInRuns; // each word in a Run of its own, instead of all of them in Text
        };

        std::vector<SignCase> SignCases()
        {
            return {
                { { L"Rows ", L"& ", L"cells" }, L"en-US", false },
                { { L"None ", L"/ ", L"Single" }, L"en-US", false },
                { { L"Column ", L"\u2014 ", L"resize" }, L"en-US", false },
                { { L"C# ", L"& ", L"C++" }, L"en-US", false },
                { { L"a ", L"- ", L"b" }, L"en-US", false },
                { { L"1 ", L"+ ", L"2" }, L"en-US", false },
                { { L"a ", L"&& ", L"b" }, L"en-US", false },
                { { L"a ", L"/ ", L"/ ", L"b" }, L"en-US", false },
                { { L"& ", L"cells" }, L"en-US", false },
                { { L"Rows ", L"&" }, L"en-US", false },
                { { L"& ", L"/" }, L"en-US", false },
                { { L"Rows  ", L"&  ", L"cells" }, L"en-US", false },
                { { L"Rows", L"\n", L"- ", L"cells" }, L"en-US", false },
                { { L"Rows ", L"\n ", L"& ", L"cells" }, L"en-US", false },
                { { L"\u05E9\u05DC\u05D5\u05DD ", L"& ", L"\u05E2\u05D5\u05DC\u05DD" }, L"he-IL", false },
                // Signs next to a letter still belong to its word.
                { { L"Save, ", L"(all) ", L"files." }, L"en-US", false },
                // Leading spaces, also in front of a one-letter word.
                { { L" ", L"a ", L"cat" }, L"en-US", false },
                { { L"  ", L"- ", L"item" }, L"en-US", false },
            };
        }

        xaml_docs::Run^ CreateRun(const wchar_t* text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = ref new Platform::String(text);
            return run;
        }

        // UI thread.
        xaml_controls::TextBlock^ CreateTextBlock(const SignCase& signCase)
        {
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->Language = ref new Platform::String(signCase.language);
            if (std::wstring(signCase.language) == L"he-IL")
            {
                textBlock->FlowDirection = xaml::FlowDirection::RightToLeft;
            }
            std::wstring text;
            for (const wchar_t* word : signCase.words)
            {
                text += word;
                if (signCase.isInRuns)
                {
                    textBlock->Inlines->Append(CreateRun(word));
                }
            }
            if (!signCase.isInRuns)
            {
                textBlock->Text = ref new Platform::String(text.c_str());
            }
            return textBlock;
        }

        // A RichTextBlock with the paragraphs "Rows & cells", "None / Single" and "- item". One line of 30 px fits into its
        // 45 px, so 'overflow' shows the paragraphs after the first one. UI thread.
        xaml_controls::RichTextBlock^ CreateRichTextBlock(xaml_controls::RichTextBlockOverflow^ overflow)
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->Language = L"en-US";
            richTextBlock->Width = 300;
            richTextBlock->Height = 45;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            for (const wchar_t* text : { L"Rows & cells", L"None / Single", L"- item" })
            {
                auto paragraph = ref new xaml_docs::Paragraph();
                paragraph->Inlines->Append(CreateRun(text));
                richTextBlock->Blocks->Append(paragraph);
            }
            overflow->Width = 300;
            overflow->Height = 100;
            richTextBlock->OverflowContentTarget = overflow;
            return richTextBlock;
        }

        // A RichTextBlock with "Save", an inline object and 'textAfterObject'. UI thread.
        xaml_controls::RichTextBlock^ CreateRichTextBlockWithObject(const wchar_t* textAfterObject)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = 12;
            border->Height = 12;
            auto container = ref new xaml_docs::InlineUIContainer();
            container->Child = border;
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(CreateRun(L"Save"));
            paragraph->Inlines->Append(container);
            paragraph->Inlines->Append(CreateRun(textAfterObject));
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->Language = L"en-US";
            richTextBlock->Blocks->Append(paragraph);
            return richTextBlock;
        }

        // A RichTextBlock with a paragraph for each of 'texts'. UI thread.
        xaml_controls::RichTextBlock^ CreateRichTextBlockWithParagraphs(const std::vector<const wchar_t*>& texts)
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->Language = L"en-US";
            for (const wchar_t* text : texts)
            {
                auto paragraph = ref new xaml_docs::Paragraph();
                paragraph->Inlines->Append(CreateRun(text));
                richTextBlock->Blocks->Append(paragraph);
            }
            return richTextBlock;
        }

        void AppendBold(xaml_docs::InlineCollection^ inlines, const wchar_t* text)
        {
            auto bold = ref new xaml_docs::Bold();
            bold->Inlines->Append(CreateRun(text));
            inlines->Append(bold);
        }

        // The Runs of 'inlines' in their order, also those in a Bold. UI thread.
        void AppendRuns(xaml_docs::InlineCollection^ inlines, std::vector<xaml_docs::Run^>& runs)
        {
            for (unsigned int i = 0; i < inlines->Size; i++)
            {
                auto item = inlines->GetAt(i);
                if (auto run = dynamic_cast<xaml_docs::Run^>(item))
                {
                    runs.push_back(run);
                }
                else if (auto span = dynamic_cast<xaml_docs::Span^>(item))
                {
                    AppendRuns(span->Inlines, runs);
                }
            }
        }

        std::vector<xaml_docs::Run^> Runs(xaml_controls::TextBlock^ textBlock)
        {
            std::vector<xaml_docs::Run^> runs;
            AppendRuns(textBlock->Inlines, runs);
            return runs;
        }

        std::vector<xaml_docs::Run^> Runs(xaml_controls::RichTextBlock^ richTextBlock)
        {
            std::vector<xaml_docs::Run^> runs;
            for (unsigned int i = 0; i < richTextBlock->Blocks->Size; i++)
            {
                AppendRuns(safe_cast<xaml_docs::Paragraph^>(richTextBlock->Blocks->GetAt(i))->Inlines, runs);
            }
            return runs;
        }

        // Presses 'key' with Ctrl, and with Shift if asked to, in the element that has the focus. XAML gets the key as a window
        // message and reads Ctrl and Shift from the key state of its thread, so this needs no real input.
        void PressWithCtrl(xaml::UIElement^ element, unsigned int key, bool withShift = false)
        {
            RunOnUIThread([&]()
            {
                BYTE before[256] = {};
                VERIFY_IS_TRUE(!!::GetKeyboardState(before));
                auto restore = wil::scope_exit([&]() { ::SetKeyboardState(before); });
                BYTE pressed[256] = {};
                pressed[VK_CONTROL] = 0x80;
                pressed[VK_SHIFT] = withShift ? 0x80 : 0;
                VERIFY_IS_TRUE(!!::SetKeyboardState(pressed));
                TestServices::WindowHelper->InjectWindowMessage(WM_KEYDOWN, key, 0x00000001, element->XamlRoot);
                TestServices::WindowHelper->InjectWindowMessage(WM_KEYUP, key, 0xC0000001, element->XamlRoot);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Presses Ctrl and 'key' until the caret doesn't move any more or has been at 'count' places. Returns the offsets of the
        // places, from where it was at first.
        template <typename T>
        std::vector<int> CtrlArrowPlaces(T^ element, unsigned int key, size_t count)
        {
            auto readPlace = [&]()
            {
                int place = 0;
                RunOnUIThread([&]() { place = element->SelectionStart->Offset; });
                return place;
            };
            std::vector<int> places = { readPlace() };
            while (places.size() < count)
            {
                PressWithCtrl(element, key);
                const int place = readPlace();
                if (place == places.back())
                {
                    break;
                }
                places.push_back(place);
            }
            return places;
        }

        std::wstring Describe(const std::vector<int>& places)
        {
            std::wstring description;
            for (int place : places)
            {
                description += L" " + std::to_wstring(place);
            }
            return description;
        }

        // Moves the caret, which is at the start of 'texts', to their end with Ctrl+Right and back again with Ctrl+Left. Logs
        // where it stopped and adds what is wrong with that to 'wrong'. 'toCharacters' turns offsets into the number of
        // characters in front of them.
        template <typename T, typename ToCharacters>
        void CheckCtrlArrows(T^ element, const std::vector<const wchar_t*>& texts, std::wstring& wrong, ToCharacters toCharacters)
        {
            const std::vector<Word> words = ConsecutiveWords(texts);
            std::vector<int> expected;
            for (const Word& word : words)
            {
                expected.push_back(word.start);
            }
            expected.push_back(words.back().start + static_cast<int>(words.back().text.length()));

            std::vector<int> right = CtrlArrowPlaces(element, VK_RIGHT, expected.size());
            std::vector<int> left = CtrlArrowPlaces(element, VK_LEFT, expected.size());
            toCharacters(right);
            toCharacters(left);
            const std::wstring found = L"Expected" + Describe(words) + L", Ctrl+Right stops at" + Describe(right) + L", Ctrl+Left at" + Describe(left);
            LOG_OUTPUT(L"%s", found.c_str());
            if (right != expected || left != std::vector<int>(expected.rbegin(), expected.rend()))
            {
                wrong += found + L". ";
            }
        }

        // Presses Ctrl+Right from the start of the text of 'element' until the caret stays where it is. Each press has to get
        // further. On the way it has to stop at all of 'stops', each a Run and an offset in it, and the last of them, the end
        // of the text, is where it has to stay. Adds what is wrong to 'wrong'.
        template <typename T>
        void CheckCtrlRight(T^ element, const wchar_t* name, const std::vector<std::pair<int, int>>& stops, std::wstring& wrong)
        {
            std::vector<int> expected;
            FocusTestHelper::EnsureFocus(element, xaml::FocusState::Keyboard);
            RunOnUIThread([&]()
            {
                const auto runs = Runs(element);
                for (const auto& stop : stops)
                {
                    expected.push_back(runs[stop.first]->ContentStart->Offset + stop.second);
                }
                element->Select(runs.front()->ContentStart, runs.front()->ContentStart);
            });
            TestServices::WindowHelper->WaitForIdle();

            // More places than any of the texts has.
            const std::vector<int> places = CtrlArrowPlaces(element, VK_RIGHT, 10);
            const std::wstring found = std::wstring(name) + L": expected Ctrl+Right at" + Describe(expected)
                + L" and to stay at the last one, found" + Describe(places);
            LOG_OUTPUT(L"%s", found.c_str());
            if (std::adjacent_find(places.begin(), places.end(), std::greater_equal<int>()) != places.end()
                || !std::includes(places.begin(), places.end(), expected.begin(), expected.end())
                || places.back() != expected.back())
            {
                wrong += found + L". ";
            }
        }

        // CheckCtrlArrows for a text whose offsets count its characters only.
        template <typename T>
        void CheckCtrlArrows(T^ element, const std::vector<const wchar_t*>& texts, std::wstring& wrong)
        {
            int start = 0;
            RunOnUIThread([&]() { start = element->SelectionStart->Offset; });
            CheckCtrlArrows(element, texts, wrong, [start](std::vector<int>& places)
            {
                for (int& place : places)
                {
                    place -= start;
                }
            });
        }
    }

    bool TextBlockWordNavigationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBlockWordNavigationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBlockWordNavigationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a language check that treats a non-space-delimited language as spaced (the comma would join 'ab') or
    // a spaced one as non-spaced (a 'ko' prefix match would also catch Konkani, 'kok'), and backward navigation that
    // stops inside the line break or the space before '?y' instead of at the word starts the forward walk visits.
    void TextBlockWordNavigationIntegrationTests::VerifyUiaWordNavigationForNonSpacedLanguageAndPunctuation()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        const std::vector<Word> separateComma = { { 0, L"ab" }, { 2, L", " }, { 4, L"cd" } };
        const std::vector<Word> joinedComma = { { 0, L"ab, " }, { 4, L"cd" } };
        const std::vector<WordCase> cases = {
            { L"ab, cd", L"ja-JP", separateComma },
            { L"ab, cd", L"zh-CN", separateComma },
            { L"ab, cd", L"th-TH", separateComma },
            { L"ab, cd", L"ko", separateComma },
            { L"ab, cd", L"en-US", joinedComma },
            { L"ab, cd", L"kok", joinedComma },
            { L"x!\n ?y", L"en-US", { { 0, L"x!" }, { 2, L"\n " }, { 4, L"?y" } } },
        };

        // The word boundaries come from the Windows word segmenter; the expectations above assume its documented
        // output for these strings. A machine whose language data segments them differently cannot run this test.
        const std::vector<std::pair<unsigned int, unsigned int>> commaSegments = { { 0, 2 }, { 2, 2 }, { 4, 2 } };
        const std::vector<std::pair<unsigned int, unsigned int>> lineBreakSegments = { { 0, 1 }, { 1, 3 }, { 4, 1 }, { 5, 1 } };
        bool segmentsAsExpected = true;
        for (const auto& wordCase : cases)
        {
            const auto segments = Segments(wordCase.text, wordCase.language);
            const auto& expectedSegments = (std::wstring(wordCase.text) == L"ab, cd") ? commaSegments : lineBreakSegments;
            if (segments != expectedSegments)
            {
                LOG_OUTPUT(L"Word segments for language %s differ from the expected ones (%u segments).", wordCase.language, static_cast<unsigned int>(segments.size()));
                segmentsAsExpected = false;
            }
        }
        if (!segmentsAsExpected)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"The word segmenter output on this machine differs from the expected one.");
            return;
        }

        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::TextBlock^> textBlocks;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBlocks.clear();
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            for (const auto& wordCase : cases)
            {
                auto textBlock = ref new xaml_controls::TextBlock();
                textBlock->FontSize = 20;
                textBlock->IsTextSelectionEnabled = true;
                textBlock->Language = ref new Platform::String(wordCase.language);
                textBlock->Text = ref new Platform::String(wordCase.text);
                root->Children->Append(textBlock);
                textBlocks.push_back(textBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        for (size_t i = 0; i < cases.size(); i++)
        {
            std::vector<Word> forward;
            std::vector<Word> backward;
            RunOnUIThread([&]() { WalkWords(textBlocks[i], forward, backward); });
            const std::vector<Word>& expected = cases[i].expected;
            const std::vector<Word> expectedBackward(expected.rbegin(), expected.rend());
            LOG_OUTPUT(L"Language %s: forward%s, backward%s, expected%s", cases[i].language,
                Describe(forward).c_str(), Describe(backward).c_str(), Describe(expected).c_str());
            VERIFY_IS_TRUE(expected == forward, cases[i].language);
            VERIFY_IS_TRUE(expectedBackward == backward, cases[i].language);
        }
    }

    // Catches a sign with spaces around it that is a word going forward, but not going back. A client that moves by words
    // then never gets past it: each move ends at the word in front of the sign again.
    void TextBlockWordNavigationIntegrationTests::VerifyUiaWordNavigationPassesSignsThatStandAlone()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        std::vector<SignCase> cases = SignCases();
        // A sign can also start a Run.
        cases.push_back({ { L"Total ", L": ", L"12" }, L"en-US", true });

        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::TextBlock^> textBlocks;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBlocks.clear();
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            for (const auto& signCase : cases)
            {
                auto textBlock = CreateTextBlock(signCase);
                root->Children->Append(textBlock);
                textBlocks.push_back(textBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // All texts are read before the check, so that the log has each of them.
        std::wstring wrong;
        for (size_t i = 0; i < cases.size(); i++)
        {
            CheckWords(textBlocks[i], cases[i].words, wrong);
        }
        VERIFY_IS_TRUE(wrong.empty(), wrong.c_str());
    }

    // RichTextBlock and RichTextBlockOverflow use the same word steps, each of them for the part of the text that it shows.
    void TextBlockWordNavigationIntegrationTests::VerifyUiaWordNavigationPassesSignsInRichTextBlockAndOverflow()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlock^ withObject = nullptr;
        xaml_controls::RichTextBlock^ withObjectAndLetter = nullptr;
        xaml_controls::RichTextBlock^ letterParagraph = nullptr;
        xaml_controls::RichTextBlock^ wordParagraph = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    richTextBlock = nullptr;
                    overflow = nullptr;
                    withObject = nullptr;
                    withObjectAndLetter = nullptr;
                    letterParagraph = nullptr;
                    wordParagraph = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            richTextBlock = CreateRichTextBlock(overflow);

            withObject = CreateRichTextBlockWithObject(L" & close");
            withObjectAndLetter = CreateRichTextBlockWithObject(L"a cat");
            letterParagraph = CreateRichTextBlockWithParagraphs({ L"Rows", L"a cat" });
            wordParagraph = CreateRichTextBlockWithParagraphs({ L"Rows", L"cells" });

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            root->Children->Append(withObject);
            root->Children->Append(withObjectAndLetter);
            root->Children->Append(letterParagraph);
            root->Children->Append(wordParagraph);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasOverflowContent = false;
        RunOnUIThread([&]() { hasOverflowContent = richTextBlock->HasOverflowContent; });
        VERIFY_IS_TRUE(hasOverflowContent, L"The overflow shows the paragraphs after the first one");

        std::wstring wrong;
        CheckWords(richTextBlock, { L"Rows ", L"& ", L"cells" }, wrong);
        CheckWords(overflow, { L"None ", L"/ ", L"Single", L"\n", L"- ", L"item" }, wrong);
        // The object has no text. The space after it is a word, because the object ends the word in front of it.
        CheckWords(withObject, { L"Save", L" ", L"& ", L"close" }, wrong);
        CheckWords(withObjectAndLetter, { L"Save", L"a ", L"cat" }, wrong);
        CheckWords(letterParagraph, { L"Rows", L"\n", L"a ", L"cat" }, wrong);
        CheckWords(wordParagraph, { L"Rows", L"\n", L"cells" }, wrong);
        VERIFY_IS_TRUE(wrong.empty(), wrong.c_str());
    }

    // The start and the end of an element, a Run or a Bold, is not a space: a sign behind a word belongs to that word also
    // across it, and both ways of moving get past it. A sign in front of a word stays a word of its own there.
    void TextBlockWordNavigationIntegrationTests::VerifyWordNavigationAcrossElementEdges()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        struct ElementCase
        {
            std::vector<const wchar_t*> runs;
            int boldRun; // the Run that is in a Bold, -1 for none
            std::vector<const wchar_t*> words;
        };
        const std::vector<ElementCase> cases = {
            { { L"Total", L": ", L"12" }, -1, { L"Total: ", L"12" } },
            { { L"Note", L": x" }, 0, { L"Note: ", L"x" } },
            { { L"Read the ", L"terms", L"." }, 1, { L"Read ", L"the ", L"terms." } },
            { { L"one ", L"two" }, 1, { L"one ", L"two" } },
            { { L"Rows ", L"& ", L"cells" }, -1, { L"Rows ", L"& ", L"cells" } },
            { { L"See ", L"(", L"all" }, 2, { L"See ", L"(", L"all" } },
        };

        std::vector<xaml_controls::TextBlock^> textBlocks;
        std::vector<std::vector<xaml_docs::Run^>> runs(cases.size());
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    textBlocks.clear();
                    runs.clear();
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            for (size_t i = 0; i < cases.size(); i++)
            {
                auto textBlock = ref new xaml_controls::TextBlock();
                textBlock->Language = L"en-US";
                textBlock->IsTextSelectionEnabled = true;
                for (const wchar_t* text : cases[i].runs)
                {
                    auto run = CreateRun(text);
                    if (static_cast<int>(runs[i].size()) == cases[i].boldRun)
                    {
                        auto bold = ref new xaml_docs::Bold();
                        bold->Inlines->Append(run);
                        textBlock->Inlines->Append(bold);
                    }
                    else
                    {
                        textBlock->Inlines->Append(run);
                    }
                    runs[i].push_back(run);
                }
                root->Children->Append(textBlock);
                textBlocks.push_back(textBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        auto turnOffCaretBrowsing = wil::scope_exit([]()
        {
            try
            {
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
            }
            catch (...)
            {
            }
        });

        std::wstring wrong;
        for (size_t i = 0; i < cases.size(); i++)
        {
            CheckWords(textBlocks[i], cases[i].words, wrong);

            // The edges of the elements take offsets too, so Ctrl+Right and Ctrl+Left are checked by the number of
            // characters in front of the caret.
            FocusTestHelper::EnsureFocus(textBlocks[i], xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { textBlocks[i]->Select(runs[i].front()->ContentStart, runs[i].front()->ContentStart); });
            TestServices::WindowHelper->WaitForIdle();
            CheckCtrlArrows(textBlocks[i], cases[i].words, wrong, [&](std::vector<int>& places)
            {
                RunOnUIThread([&]()
                {
                    for (int& place : places)
                    {
                        int characters = 0;
                        for (auto run : runs[i])
                        {
                            const int inRun = place - run->ContentStart->Offset;
                            characters += (std::max)(0, (std::min)(inRun, static_cast<int>(run->Text->Length())));
                        }
                        place = characters;
                    }
                });
            });
        }
        VERIFY_IS_TRUE(wrong.empty(), wrong.c_str());
    }

    // Ctrl+Right and Ctrl+Left in caret browsing take the same word steps. Catches a sign that one of them stops at and the
    // other one passes.
    void TextBlockWordNavigationIntegrationTests::VerifyCtrlArrowsStopAtSignsThatStandAlone()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 600), 1.0f);

        const std::vector<SignCase> cases = SignCases();
        std::vector<xaml_controls::TextBlock^> textBlocks;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    textBlocks.clear();
                    richTextBlock = nullptr;
                    overflow = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            for (const auto& signCase : cases)
            {
                auto textBlock = CreateTextBlock(signCase);
                textBlock->IsTextSelectionEnabled = true;
                root->Children->Append(textBlock);
                textBlocks.push_back(textBlock);
            }
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            richTextBlock = CreateRichTextBlock(overflow);
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Caret browsing is a setting of the whole process.
        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        auto turnOffCaretBrowsing = wil::scope_exit([]()
        {
            try
            {
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
            }
            catch (...)
            {
            }
        });

        // All texts are read before the check, so that the log has each of them. The focus puts the caret at the first character.
        std::wstring wrong;
        for (size_t i = 0; i < cases.size(); i++)
        {
            FocusTestHelper::EnsureFocus(textBlocks[i], xaml::FocusState::Keyboard);
            CheckCtrlArrows(textBlocks[i], cases[i].words, wrong);
        }

        // With Shift, Ctrl+Left selects up to the same places.
        FocusTestHelper::EnsureFocus(textBlocks[0], xaml::FocusState::Keyboard);
        PressWithCtrl(textBlocks[0], VK_END);
        PressWithCtrl(textBlocks[0], VK_LEFT, true /* withShift */);
        PressWithCtrl(textBlocks[0], VK_LEFT, true /* withShift */);
        std::wstring selected;
        RunOnUIThread([&]() { selected = textBlocks[0]->SelectedText->Data(); });
        LOG_OUTPUT(L"Pressed twice at the end of 'Rows & cells', Ctrl+Shift+Left selects '%s'", selected.c_str());
        if (selected != L"& cells")
        {
            wrong += L"Ctrl+Shift+Left selects '" + selected + L"' instead of '& cells'. ";
        }

        // The first paragraph is in the RichTextBlock, the second one in the overflow.
        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        CheckCtrlArrows(richTextBlock, { L"Rows ", L"& ", L"cells" }, wrong);
        RunOnUIThread([&]()
        {
            auto secondStart = safe_cast<xaml_docs::Paragraph^>(richTextBlock->Blocks->GetAt(1))->Inlines->GetAt(0)->ContentStart;
            VERIFY_IS_TRUE(overflow->ContentStart->Offset <= secondStart->Offset, L"The overflow shows the second paragraph");
            richTextBlock->Select(secondStart, secondStart);
        });
        TestServices::WindowHelper->WaitForIdle();
        CheckCtrlArrows(richTextBlock, { L"None ", L"/ ", L"Single" }, wrong);

        VERIFY_IS_TRUE(wrong.empty(), wrong.c_str());
    }

    // In front of an inline object, and at the start of a paragraph, the caret was put back where Ctrl+Left began, so it
    // never got to the text before it.
    void TextBlockWordNavigationIntegrationTests::VerifyCtrlLeftGetsPastInlineObjectAndParagraphStart()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        // The first places where Ctrl+Left stops in the last Run, from its end. After these it has to get to the start of
        // the text. How it stops on the way there isn't checked.
        struct CtrlLeftCase
        {
            const wchar_t* name;
            std::vector<int> places;
        };
        const std::vector<CtrlLeftCase> cases = {
            { L"'Save', an object, ' & close'", { 8, 3, 1 } },
            { L"'Save', an object, 'a cat'", { 5, 2, 0 } },
            { L"'Save', an object, ' close'", { 6, 1 } },
            { L"the paragraphs 'Rows' and 'cells'", { 5, 0 } },
        };

        std::vector<xaml_controls::RichTextBlock^> richTextBlocks;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { richTextBlocks.clear(); });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            for (const wchar_t* text : { L" & close", L"a cat", L" close" })
            {
                richTextBlocks.push_back(CreateRichTextBlockWithObject(text));
            }
            richTextBlocks.push_back(CreateRichTextBlockWithParagraphs({ L"Rows", L"cells" }));

            auto root = ref new xaml_controls::StackPanel();
            for (auto richTextBlock : richTextBlocks)
            {
                root->Children->Append(richTextBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        auto turnOffCaretBrowsing = wil::scope_exit([]()
        {
            try
            {
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
            }
            catch (...)
            {
            }
        });

        std::wstring wrong;
        for (size_t i = 0; i < cases.size(); i++)
        {
            FocusTestHelper::EnsureFocus(richTextBlocks[i], xaml::FocusState::Keyboard);
            std::vector<int> expected;
            int textStart = 0;
            RunOnUIThread([&]()
            {
                auto blocks = richTextBlocks[i]->Blocks;
                auto lastInlines = safe_cast<xaml_docs::Paragraph^>(blocks->GetAt(blocks->Size - 1))->Inlines;
                auto lastRun = lastInlines->GetAt(lastInlines->Size - 1);
                for (int place : cases[i].places)
                {
                    expected.push_back(lastRun->ContentStart->Offset + place);
                }
                textStart = safe_cast<xaml_docs::Paragraph^>(blocks->GetAt(0))->Inlines->GetAt(0)->ContentStart->Offset;
                richTextBlocks[i]->Select(lastRun->ContentEnd, lastRun->ContentEnd);
            });
            TestServices::WindowHelper->WaitForIdle();

            // Room for a few stops between the expected ones and the start of the text.
            const std::vector<int> left = CtrlArrowPlaces(richTextBlocks[i], VK_LEFT, expected.size() + 4);
            const std::wstring found = std::wstring(cases[i].name) + L": expected Ctrl+Left at" + Describe(expected)
                + L" and in the end at " + std::to_wstring(textStart) + L", found" + Describe(left);
            LOG_OUTPUT(L"%s", found.c_str());
            if (left.size() <= expected.size() || std::vector<int>(left.begin(), left.begin() + expected.size()) != expected
                || left.back() != textStart)
            {
                wrong += found + L". ";
            }
        }
        VERIFY_IS_TRUE(wrong.empty(), wrong.c_str());
    }

    // Going forward, the caret was put back where Ctrl+Right began when the last word was in a Bold, so it never got to the
    // end of the text. At the end it has to stay, also behind the end of the Bold.
    void TextBlockWordNavigationIntegrationTests::VerifyCtrlRightGetsToEndOfText()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::TextBlock^ textBlock = nullptr;
        std::vector<xaml_controls::RichTextBlock^> richTextBlocks;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    textBlock = nullptr;
                    richTextBlocks.clear();
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->Language = L"en-US";
            textBlock->IsTextSelectionEnabled = true;
            textBlock->Inlines->Append(CreateRun(L"one "));
            AppendBold(textBlock->Inlines, L"two");

            for (const wchar_t* text : { L" & close", L"a cat", L"a " })
            {
                richTextBlocks.push_back(CreateRichTextBlockWithObject(text));
            }
            AppendBold(safe_cast<xaml_docs::Paragraph^>(richTextBlocks[2]->Blocks->GetAt(0))->Inlines, L"cat");
            richTextBlocks.push_back(CreateRichTextBlockWithParagraphs({ L"Rows", L"cells" }));
            richTextBlocks.push_back(CreateRichTextBlockWithParagraphs({ L"Rows", L"read " }));
            AppendBold(safe_cast<xaml_docs::Paragraph^>(richTextBlocks[4]->Blocks->GetAt(1))->Inlines, L"all");

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(textBlock);
            for (auto richTextBlock : richTextBlocks)
            {
                root->Children->Append(richTextBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        auto turnOffCaretBrowsing = wil::scope_exit([]()
        {
            try
            {
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
            }
            catch (...)
            {
            }
        });

        std::wstring wrong;
        CheckCtrlRight(textBlock, L"'one ', a Bold 'two'", { { 0, 4 }, { 1, 3 } }, wrong);
        CheckCtrlRight(richTextBlocks[0], L"'Save', an object, ' & close'", { { 0, 4 }, { 1, 1 }, { 1, 3 }, { 1, 8 } }, wrong);
        CheckCtrlRight(richTextBlocks[1], L"'Save', an object, 'a cat'", { { 0, 4 }, { 1, 2 }, { 1, 5 } }, wrong);
        CheckCtrlRight(richTextBlocks[2], L"'Save', an object, 'a ', a Bold 'cat'", { { 0, 4 }, { 1, 2 }, { 2, 3 } }, wrong);
        CheckCtrlRight(richTextBlocks[3], L"the paragraphs 'Rows' and 'cells'", { { 0, 4 }, { 1, 0 }, { 1, 5 } }, wrong);
        CheckCtrlRight(richTextBlocks[4], L"the paragraphs 'Rows' and 'read ', a Bold 'all'", { { 0, 4 }, { 1, 0 }, { 1, 5 }, { 2, 3 } }, wrong);
        VERIFY_IS_TRUE(wrong.empty(), wrong.c_str());
    }

} } } } } }
