// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextSelectionWordBreakIntegrationTests.h"

#include <XamlTailored.h>
#include <CommonTestSetupHelper.h>
#include <TestCleanupWrapper.h>
#include "TextIntegrationTestHelpers.h"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        using LogicalDirection = xaml_docs::LogicalDirection;
        using TextIntegrationTestHelpers::MakeRun;
        using TextIntegrationTestHelpers::WaitForCount;

        // Window point 'fraction' into the character at 'index' of 'run', vertically centered on its line. UI thread.
        wf::Point CharacterPoint(xaml::UIElement^ owner, xaml_docs::Run^ run, int index, float fraction)
        {
            const wf::Rect left = run->ContentStart->GetPositionAtOffset(index, LogicalDirection::Forward)->GetCharacterRect(LogicalDirection::Forward);
            const wf::Rect right = run->ContentStart->GetPositionAtOffset(index + 1, LogicalDirection::Forward)->GetCharacterRect(LogicalDirection::Backward);
            const wf::Point local(left.X + (right.X - left.X) * fraction, left.Y + left.Height / 2);
            return owner->TransformToVisual(nullptr)->TransformPoint(local);
        }

        struct WordCase
        {
            const wchar_t* text;
            int clicked;
            int expectedStart;
            int expectedEnd;
            const wchar_t* expectedText;
        };
    }

    bool TextSelectionWordBreakIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextSelectionWordBreakIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextSelectionWordBreakIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a punctuation run that is not extended forward or backward over its other characters, a backward
    // search that does not step back onto the first punctuation character (the space before it would be selected,
    // or the first character dropped when the run starts the text), punctuation selected with the trailing space,
    // a last-word search that runs past the end of a nested Run or of a paragraph, and a word search that starts after
    // a Run's last character, where a click on that character's latter half lands.
    void TextSelectionWordBreakIntegrationTests::VerifyDoubleClickSelectsPunctuationRunsAndLastWord()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        // Character indexes within the single Run of each TextBlock.
        const std::vector<WordCase> cases = {
            { L"abc !!! def", 4, 4, 7, L"!!!" },
            { L"abc !!! def", 5, 4, 7, L"!!!" },
            { L"abc !!! def", 6, 4, 7, L"!!!" },
            { L"abc !!! def", 1, 0, 4, L"abc " },
            { L"!!! abc", 0, 0, 3, L"!!!" },
            { L"!!! abc", 2, 0, 3, L"!!!" },
            { L"abc ! def", 4, 4, 5, L"!" },
            { L"abc def!!!", 5, 4, 7, L"def" },
            { L"abc def!!!", 7, 7, 10, L"!!!" },
            { L"abc def!!!", 9, 7, 10, L"!!!" },
            { L"x !? y", 2, 2, 4, L"!?" },
        };

        auto doubleTapped = std::make_shared<std::atomic<int>>(0);
        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::TextBlock^> textBlocks;
        std::vector<xaml_docs::Run^> runs;
        xaml_controls::TextBlock^ nestedBlock = nullptr;
        xaml_docs::Run^ nestedRun = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_docs::Run^ paragraphRun = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBlocks.clear();
                    runs.clear();
                    nestedBlock = nullptr;
                    nestedRun = nullptr;
                    richTextBlock = nullptr;
                    paragraphRun = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            std::wstring previousText;
            for (const auto& wordCase : cases)
            {
                if (previousText == wordCase.text)
                {
                    // Cases with the same text share one TextBlock.
                    textBlocks.push_back(textBlocks.back());
                    runs.push_back(runs.back());
                    continue;
                }
                previousText = wordCase.text;
                auto textBlock = ref new xaml_controls::TextBlock();
                textBlock->FontSize = 24;
                textBlock->IsTextSelectionEnabled = true;
                auto run = MakeRun(ref new Platform::String(wordCase.text));
                textBlock->Inlines->Append(run);
                root->Children->Append(textBlock);
                textBlocks.push_back(textBlock);
                runs.push_back(run);
            }

            nestedBlock = ref new xaml_controls::TextBlock();
            nestedBlock->FontSize = 24;
            nestedBlock->IsTextSelectionEnabled = true;
            nestedBlock->Inlines->Append(MakeRun(L"the "));
            auto bold = ref new xaml_docs::Bold();
            auto italic = ref new xaml_docs::Italic();
            nestedRun = MakeRun(L"end");
            italic->Inlines->Append(nestedRun);
            bold->Inlines->Append(italic);
            nestedBlock->Inlines->Append(bold);
            root->Children->Append(nestedBlock);

            richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->FontSize = 24;
            auto firstParagraph = ref new xaml_docs::Paragraph();
            paragraphRun = MakeRun(L"first last");
            firstParagraph->Inlines->Append(paragraphRun);
            richTextBlock->Blocks->Append(firstParagraph);
            auto secondParagraph = ref new xaml_docs::Paragraph();
            secondParagraph->Inlines->Append(MakeRun(L"next paragraph"));
            richTextBlock->Blocks->Append(secondParagraph);
            root->Children->Append(richTextBlock);

            root->AddHandler(xaml::UIElement::DoubleTappedEvent, ref new xaml_input::DoubleTappedEventHandler(
                [doubleTapped](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^) { (*doubleTapped)++; }), true);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Double-clicks 'fraction' into the character at 'index' of 'run' and checks the selected range and text.
        auto doubleClickAndVerify = [&](auto element, xaml_docs::Run^ run, int index, float fraction, int expectedStart, int expectedEnd, const wchar_t* expectedText, const std::wstring& what)
        {
            wf::Point point{};
            int runStart = -1;
            RunOnUIThread([&]()
            {
                point = CharacterPoint(element, run, index, fraction);
                runStart = run->ContentStart->Offset;
            });
            // Let the double-click time pass, so the first click starts a new click sequence.
            ::Sleep(::GetDoubleClickTime() + 100);
            const int before = doubleTapped->load();
            TestServices::InputHelper->LeftMouseClick(point);
            TestServices::InputHelper->LeftMouseClick(point);
            WaitForCount(*doubleTapped, before + 1, L"DoubleTapped");

            int start = -1, end = -1;
            std::wstring selected;
            RunOnUIThread([&]()
            {
                start = element->SelectionStart->Offset;
                end = element->SelectionEnd->Offset;
                selected = element->SelectedText == nullptr ? std::wstring() : std::wstring(element->SelectedText->Data());
            });
            LOG_OUTPUT(L"%s: selection %d..%d '%s', expected %d..%d '%s'", what.c_str(), start, end, selected.c_str(),
                runStart + expectedStart, runStart + expectedEnd, expectedText);
            VERIFY_ARE_EQUAL(runStart + expectedStart, start, what.c_str());
            VERIFY_ARE_EQUAL(runStart + expectedEnd, end, what.c_str());
            VERIFY_ARE_EQUAL(std::wstring(expectedText), selected, what.c_str());
        };

        for (size_t i = 0; i < cases.size(); i++)
        {
            const WordCase& wordCase = cases[i];
            const std::wstring what = std::wstring(L"'") + wordCase.text + L"' at index " + std::to_wstring(wordCase.clicked);
            doubleClickAndVerify(textBlocks[i], runs[i], wordCase.clicked, 1.0f / 3, wordCase.expectedStart, wordCase.expectedEnd, wordCase.expectedText, what);
        }

        doubleClickAndVerify(nestedBlock, nestedRun, 1, 1.0f / 3, 0, 3, L"end", L"Last word in Bold(Italic(Run))");
        doubleClickAndVerify(richTextBlock, paragraphRun, 7, 1.0f / 3, 6, 10, L"last", L"Last word of the first paragraph");

        // Two thirds into the last character of a Run, the hit position is after that character. The word is selected
        // all the same.
        const std::vector<WordCase> lastCharacterCases = {
            { L"abc !!! def", 10, 8, 11, L"def" },
            { L"!!! abc", 6, 4, 7, L"abc" },
            { L"abc ! def", 8, 6, 9, L"def" },
            { L"abc def!!!", 9, 7, 10, L"!!!" },
            { L"x !? y", 5, 5, 6, L"y" },
        };
        for (const WordCase& wordCase : lastCharacterCases)
        {
            size_t i = 0;
            while (std::wstring(cases[i].text) != wordCase.text)
            {
                i++;
            }
            const std::wstring what = std::wstring(L"'") + wordCase.text + L"' two thirds into index " + std::to_wstring(wordCase.clicked);
            doubleClickAndVerify(textBlocks[i], runs[i], wordCase.clicked, 2.0f / 3, wordCase.expectedStart, wordCase.expectedEnd, wordCase.expectedText, what);
        }
        doubleClickAndVerify(nestedBlock, nestedRun, 2, 2.0f / 3, 0, 3, L"end", L"Last word in Bold(Italic(Run)), two thirds into its last character");
        doubleClickAndVerify(richTextBlock, paragraphRun, 9, 2.0f / 3, 6, 10, L"last", L"Last word of the first paragraph, two thirds into its last character");
    }

} } } } } }
