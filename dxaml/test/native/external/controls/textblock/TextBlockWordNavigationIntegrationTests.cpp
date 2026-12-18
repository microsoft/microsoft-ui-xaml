// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBlockWordNavigationIntegrationTests.h"

#include <XamlTailored.h>
#include <CommonTestSetupHelper.h>
#include <TestCleanupWrapper.h>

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

} } } } } }
