// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PageNodeLayoutIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#include <array>
#include <cmath>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    // Every line is exactly this tall (LineHeight + BlockLineHeight), so the content that fits a given height is known.
    constexpr double c_lineHeight = 30.0;
    constexpr double c_tolerance = 0.5;

    xaml_controls::RichTextBlock^ CreateFixedLineRichTextBlock(double width)
    {
        auto richTextBlock = ref new xaml_controls::RichTextBlock();
        richTextBlock->Width = width;
        richTextBlock->FontSize = 16;
        richTextBlock->LineHeight = c_lineHeight;
        richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
        richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        richTextBlock->VerticalAlignment = xaml::VerticalAlignment::Top;
        return richTextBlock;
    }

    xaml_controls::StackPanel^ CreateTopLeftPanel()
    {
        auto panel = ref new xaml_controls::StackPanel();
        panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        panel->VerticalAlignment = xaml::VerticalAlignment::Top;
        return panel;
    }

    xaml_docs::Run^ MakeRun(Platform::String^ text)
    {
        auto run = ref new xaml_docs::Run();
        run->Text = text;
        return run;
    }

    xaml_docs::InlineUIContainer^ MakeSquareContainer(double size, xaml_controls::Border^* square)
    {
        *square = ref new xaml_controls::Border();
        (*square)->Width = size;
        (*square)->Height = size;
        (*square)->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        auto container = ref new xaml_docs::InlineUIContainer();
        container->Child = *square;
        return container;
    }

    struct EmbeddedState
    {
        bool hosted;
        double x;
        double y;
    };

    // An embedded element is shown by a RichTextBlock only while the RichTextBlock is its visual parent.
    EmbeddedState ReadEmbeddedState(xaml::FrameworkElement^ element, xaml_controls::RichTextBlock^ host)
    {
        EmbeddedState state{ false, 0.0, 0.0 };
        state.hosted = ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(element), host);
        if (state.hosted)
        {
            const wf::Point origin = element->TransformToVisual(host)->TransformPoint(wf::Point(0, 0));
            state.x = origin.X;
            state.y = origin.Y;
        }
        return state;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    bool PageNodeLayoutIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PageNodeLayoutIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PageNodeLayoutIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PageNodeLayoutIntegrationTests::VerifyOverflowBreakMovesAcrossExistingParagraphs()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 600), 1.0f);

        constexpr int paragraphCount = 5;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        std::array<xaml_docs::Paragraph^, paragraphCount> paragraphs{};

        RunOnUIThread([&]()
        {
            richTextBlock = CreateFixedLineRichTextBlock(200);
            for (int i = 0; i < paragraphCount; ++i)
            {
                paragraphs[i] = ref new xaml_docs::Paragraph();
                paragraphs[i]->Inlines->Append(MakeRun(ref new Platform::String((L"P" + std::to_wstring(i)).c_str())));
                richTextBlock->Blocks->Append(paragraphs[i]);
            }

            // The overflow is auto-sized, so its height reports how many one-line paragraphs it shows.
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 200;
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            overflow->VerticalAlignment = xaml::VerticalAlignment::Top;
            richTextBlock->OverflowContentTarget = overflow;

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // A line that does not fit entirely moves to the overflow, so a height of h shows floor(h / 30) paragraphs.
        // The break moves forward across paragraphs the overflow already shows, then back before its first paragraph,
        // and the last height fits two lines exactly.
        struct Step { int height; int firstOverflowParagraph; };
        const Step steps[] = { { 45, 1 }, { 105, 3 }, { 60, 2 } };

        for (const auto& step : steps)
        {
            LOG_OUTPUT(L"RichTextBlock.Height = %d: paragraphs 0-%d stay, the overflow starts at paragraph %d.", step.height, step.firstOverflowParagraph - 1, step.firstOverflowParagraph);
            RunOnUIThread([&]()
            {
                richTextBlock->Height = step.height;
            });
            TestServices::WindowHelper->WaitForIdle();

            double overflowHeight = 0;
            bool hasOverflowContent = false;
            bool overflowHasOverflowContent = true;
            int contentEnd = 0;
            int overflowStart = 0;
            int overflowEnd = 0;
            std::array<int, paragraphCount> paragraphStart{};
            std::array<int, paragraphCount> paragraphEnd{};
            RunOnUIThread([&]()
            {
                overflowHeight = overflow->ActualHeight;
                hasOverflowContent = richTextBlock->HasOverflowContent;
                overflowHasOverflowContent = overflow->HasOverflowContent;
                contentEnd = richTextBlock->ContentEnd->Offset;
                overflowStart = overflow->ContentStart->Offset;
                overflowEnd = overflow->ContentEnd->Offset;
                for (int i = 0; i < paragraphCount; ++i)
                {
                    paragraphStart[i] = paragraphs[i]->ContentStart->Offset;
                    paragraphEnd[i] = paragraphs[i]->ContentEnd->Offset;
                }
            });

            const int k = step.firstOverflowParagraph;
            LOG_OUTPUT(L"Overflow height %f, ContentEnd %d, overflow ContentStart %d, overflow ContentEnd %d, P%d end %d, P%d start %d, P4 end %d",
                overflowHeight, contentEnd, overflowStart, overflowEnd, k - 1, paragraphEnd[k - 1], k, paragraphStart[k], paragraphEnd[paragraphCount - 1]);

            VERIFY_IS_TRUE(hasOverflowContent);

            // The RichTextBlock ends after paragraph k-1 and before the text of paragraph k.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(contentEnd, paragraphEnd[k - 1]);
            VERIFY_IS_LESS_THAN(contentEnd, paragraphStart[k]);

            // The overflow continues exactly where the RichTextBlock stops and shows everything that is left.
            VERIFY_ARE_EQUAL(contentEnd, overflowStart);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(overflowEnd, paragraphEnd[paragraphCount - 1]);
            VERIFY_IS_FALSE(overflowHasOverflowContent);
            VERIFY_IS_LESS_THAN(std::abs(overflowHeight - (paragraphCount - k) * c_lineHeight), c_tolerance);
        }
    }

    void PageNodeLayoutIntegrationTests::VerifyEmbeddedElementsFollowParagraphsAcrossRelayout()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 600), 1.0f);

        constexpr int lineCount = 3;
        constexpr double squareSize = 20;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        std::array<xaml_controls::Border^, lineCount> squares{};
        xaml_controls::Border^ leadSquare = nullptr;

        RunOnUIThread([&]()
        {
            richTextBlock = CreateFixedLineRichTextBlock(300);

            // Line 0 and line 1 belong to the first paragraph, line 2 is the second paragraph; each ends with a square.
            // Line 1 also starts with a square, which begins exactly where a page that holds only line 0 ends.
            auto first = ref new xaml_docs::Paragraph();
            first->Inlines->Append(MakeRun(L"A "));
            first->Inlines->Append(MakeSquareContainer(squareSize, &squares[0]));
            first->Inlines->Append(ref new xaml_docs::LineBreak());
            first->Inlines->Append(MakeSquareContainer(squareSize, &leadSquare));
            first->Inlines->Append(MakeRun(L"B "));
            first->Inlines->Append(MakeSquareContainer(squareSize, &squares[1]));
            richTextBlock->Blocks->Append(first);

            auto second = ref new xaml_docs::Paragraph();
            second->Inlines->Append(MakeRun(L"C "));
            second->Inlines->Append(MakeSquareContainer(squareSize, &squares[2]));
            richTextBlock->Blocks->Append(second);

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });

        // One visible line: the second line of the first paragraph and the second paragraph don't fit, so their squares
        // are not shown. Then all lines fit, a narrower width re-formats every paragraph, and the height shrinks again.
        struct Step { int height; int width; int visibleLines; };
        const Step steps[] = { { 45, 300, 1 }, { 200, 300, 3 }, { 200, 250, 3 }, { 45, 250, 1 } };

        for (const auto& step : steps)
        {
            LOG_OUTPUT(L"RichTextBlock %d x %d: the squares of the first %d line(s) are shown.", step.width, step.height, step.visibleLines);
            RunOnUIThread([&]()
            {
                richTextBlock->Width = step.width;
                richTextBlock->Height = step.height;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool hasOverflowContent = false;
            std::array<EmbeddedState, lineCount> states{};
            EmbeddedState leadState{};
            RunOnUIThread([&]()
            {
                hasOverflowContent = richTextBlock->HasOverflowContent;
                for (int i = 0; i < lineCount; ++i)
                {
                    states[i] = ReadEmbeddedState(squares[i], richTextBlock);
                }
                leadState = ReadEmbeddedState(leadSquare, richTextBlock);
            });

            VERIFY_ARE_EQUAL(step.visibleLines < lineCount, hasOverflowContent);
            // The square that starts line 1 is shown only while line 1 fits, at the start of that line.
            LOG_OUTPUT(L"Leading square of line 1: hosted %d at (%f, %f).", leadState.hosted, leadState.x, leadState.y);
            VERIFY_ARE_EQUAL(step.visibleLines >= 2, leadState.hosted);
            if (leadState.hosted)
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(leadState.x), c_tolerance);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(leadState.y, c_lineHeight - c_tolerance);
                VERIFY_IS_LESS_THAN_OR_EQUAL(leadState.y + squareSize, 2 * c_lineHeight + c_tolerance);
            }
            for (int i = 0; i < lineCount; ++i)
            {
                LOG_OUTPUT(L"Square %d: hosted %d at (%f, %f).", i, states[i].hosted, states[i].x, states[i].y);
                VERIFY_ARE_EQUAL(i < step.visibleLines, states[i].hosted);
                if (states[i].hosted)
                {
                    // The square sits on its own line after the leading text, inside the RichTextBlock.
                    VERIFY_IS_GREATER_THAN(states[i].x, 0.0);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(states[i].x + squareSize, static_cast<double>(step.width));
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(states[i].y, i * c_lineHeight - c_tolerance);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(states[i].y + squareSize, (i + 1) * c_lineHeight + c_tolerance);
                }
            }
        }
    }

} } } } } }
