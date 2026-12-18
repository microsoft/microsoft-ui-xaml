// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichTextBlockOverflowApiIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#include <cmath>
#include <string>

#undef GetClassName // Conflicts with the automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    namespace
    {
        xaml_docs::Run^ AppendParagraph(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = text;
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(run);
            richTextBlock->Blocks->Append(paragraph);
            return run;
        }

        xaml_docs::TextPointer^ PositionAt(xaml_docs::TextPointer^ start, int offset)
        {
            auto position = start->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward);
            VERIFY_IS_NOT_NULL(position);
            return position;
        }

        // A RichTextBlock that shows one 30 px line of Consolas text; its other paragraphs flow into 'overflow'.
        xaml_controls::RichTextBlock^ CreateOneLineRichTextBlock(xaml_controls::RichTextBlockOverflow^ overflow)
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            richTextBlock->Width = 300;
            richTextBlock->Height = 45;
            richTextBlock->FontSize = 20;
            richTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            overflow->Width = 300;
            richTextBlock->OverflowContentTarget = overflow;
            return richTextBlock;
        }

        xaml_controls::StackPanel^ CreateTopLeftPanel()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            return panel;
        }
    }

    bool RichTextBlockOverflowApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichTextBlockOverflowApiIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichTextBlockOverflowApiIntegrationTests::VerifyOverflowGetPositionFromPointMapsToOverflowCharacters()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ unlinked = nullptr;
        xaml_docs::Run^ firstRun = nullptr;
        xaml_docs::Run^ secondRun = nullptr;
        xaml_docs::Run^ thirdRun = nullptr;

        RunOnUIThread([&]()
        {
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            richTextBlock = CreateOneLineRichTextBlock(overflow);
            firstRun = AppendParagraph(richTextBlock, L"abcdef");
            secondRun = AppendParagraph(richTextBlock, L"ghijkl");
            thirdRun = AppendParagraph(richTextBlock, L"mnop");
            unlinked = ref new xaml_controls::RichTextBlockOverflow();
            unlinked->Width = 300;
            unlinked->Height = 30;

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            root->Children->Append(unlinked);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(richTextBlock->HasOverflowContent);
            const int overflowStart = overflow->ContentStart->Offset;
            LOG_OUTPUT(L"First run ends at %d, overflow starts at %d, second run starts at %d",
                firstRun->ContentEnd->Offset, overflowStart, secondRun->ContentStart->Offset);
            VERIFY_IS_GREATER_THAN(overflowStart, firstRun->ContentEnd->Offset, L"The first paragraph stays in the RichTextBlock");
            VERIFY_IS_TRUE(overflowStart <= secondRun->ContentStart->Offset, L"The second paragraph is in the overflow");

            auto offsetAtPoint = [&](float x, float y)
            {
                auto position = overflow->GetPositionFromPoint(wf::Point(x, y));
                VERIFY_IS_NOT_NULL(position);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(overflow, position->VisualParent), L"The position belongs to the overflow");
                return position->Offset;
            };

            auto secondStart = secondRun->ContentStart;
            for (int i = 0; i < 6; i++)
            {
                const wf::Rect leading = PositionAt(secondStart, i)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
                const wf::Rect trailing = PositionAt(secondStart, i + 1)->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
                const float width = trailing.X - leading.X;
                const float y = leading.Y + leading.Height / 2;
                LOG_OUTPUT(L"Character %d: %f..%f, line %f+%f", i, leading.X, trailing.X, leading.Y, leading.Height);
                VERIFY_IS_TRUE(std::abs(width - 11.0f) <= 0.5f, L"Consolas 20 px characters are 11 px wide");
                VERIFY_IS_TRUE(leading.Y < 30.0f, L"The second paragraph is the first line of the overflow");

                const int leadingOffset = PositionAt(secondStart, i)->Offset;
                VERIFY_ARE_EQUAL(leadingOffset, offsetAtPoint(leading.X + width * 0.25f, y));
                VERIFY_ARE_EQUAL(leadingOffset + 1, offsetAtPoint(leading.X + width * 0.75f, y));
            }

            const wf::Rect first = PositionAt(secondStart, 0)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            const wf::Rect third = PositionAt(secondStart, 2)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            // Left of the line and above the first line map to the closest position on the first line.
            VERIFY_ARE_EQUAL(secondStart->Offset, offsetAtPoint(0, first.Y + first.Height / 2));
            VERIFY_ARE_EQUAL(secondStart->Offset + 2, offsetAtPoint(third.X + 2, -10));
            // Right of the end of the line maps to the end of that line, not to the next paragraph.
            VERIFY_ARE_EQUAL(secondRun->ContentEnd->Offset, offsetAtPoint(first.X + 200, first.Y + first.Height / 2));

            // Below the last line maps to the closest position on the last line (the third paragraph).
            auto thirdStart = thirdRun->ContentStart;
            const wf::Rect n = PositionAt(thirdStart, 1)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            VERIFY_IS_GREATER_THAN(n.Y, first.Y, L"The third paragraph is on the second line of the overflow");
            VERIFY_ARE_EQUAL(thirdStart->Offset + 1, offsetAtPoint(n.X + 2, n.Y + n.Height + 50));

            // An overflow that is not the target of any RichTextBlock has no text to hit.
            VERIFY_IS_NULL(unlinked->ContentSource);
            VERIFY_IS_NULL(unlinked->GetPositionFromPoint(wf::Point(5, 5)));
        });
    }

    void RichTextBlockOverflowApiIntegrationTests::VerifyOverflowAutomationPeerReportsOnlyTextPattern()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ unlinked = nullptr;

        RunOnUIThread([&]()
        {
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            auto richTextBlock = CreateOneLineRichTextBlock(overflow);
            AppendParagraph(richTextBlock, L"shown by the RichTextBlock");
            AppendParagraph(richTextBlock, L"shown by the overflow");
            unlinked = ref new xaml_controls::RichTextBlockOverflow();
            unlinked->Width = 300;
            unlinked->Height = 30;

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            root->Children->Append(unlinked);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(overflow);
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Text, peer->GetAutomationControlType());
            VERIFY_ARE_EQUAL(std::wstring(L"RichTextBlockOverflow"), std::wstring(peer->GetClassName()->Data()));

            auto textPattern = peer->GetPattern(xaml_automation_peers::PatternInterface::Text);
            VERIFY_IS_NOT_NULL(textPattern, L"An overflow with a source provides the Text pattern");
            auto textProvider = dynamic_cast<xaml_automation::Provider::ITextProvider^>(textPattern);
            VERIFY_IS_NOT_NULL(textProvider);
            auto documentRange = textProvider->DocumentRange;
            VERIFY_IS_NOT_NULL(documentRange);
            // The overflow's document range covers only the text the overflow shows, not the RichTextBlock's part.
            auto verifyOverflowText = [](xaml_automation::Provider::ITextRangeProvider^ range, const wchar_t* what)
            {
                Platform::String^ text = range->GetText(-1);
                VERIFY_IS_NOT_NULL(text, what);
                const std::wstring value(text->Data());
                LOG_OUTPUT(L"%s: '%s'", what, value.c_str());
                VERIFY_IS_TRUE(value.find(L"shown by the overflow") != std::wstring::npos, what);
                VERIFY_IS_TRUE(value.find(L"shown by the RichTextBlock") == std::wstring::npos, what);
            };
            verifyOverflowText(documentRange, L"Document range of the overflow's Text pattern");

            // Asking for the pattern again still provides the overflow's text.
            auto textPatternAgain = dynamic_cast<xaml_automation::Provider::ITextProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Text));
            VERIFY_IS_NOT_NULL(textPatternAgain);
            auto documentRangeAgain = textPatternAgain->DocumentRange;
            VERIFY_IS_NOT_NULL(documentRangeAgain);
            verifyOverflowText(documentRangeAgain, L"Document range of the Text pattern asked for again");

            const xaml_automation_peers::PatternInterface otherPatterns[] = {
                xaml_automation_peers::PatternInterface::Invoke,
                xaml_automation_peers::PatternInterface::Value,
                xaml_automation_peers::PatternInterface::Scroll,
                xaml_automation_peers::PatternInterface::Selection,
                xaml_automation_peers::PatternInterface::RangeValue,
                xaml_automation_peers::PatternInterface::TextChild,
            };
            for (auto pattern : otherPatterns)
            {
                LOG_OUTPUT(L"Pattern %d", static_cast<int>(pattern));
                VERIFY_IS_NULL(peer->GetPattern(pattern));
            }

            auto unlinkedPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(unlinked);
            VERIFY_IS_NOT_NULL(unlinkedPeer);
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Text, unlinkedPeer->GetAutomationControlType());
            VERIFY_IS_NULL(unlinkedPeer->GetPattern(xaml_automation_peers::PatternInterface::Text), L"An overflow without a source has no text");
        });
    }

} } } } } }
