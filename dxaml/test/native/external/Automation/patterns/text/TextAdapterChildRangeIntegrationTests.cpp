// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TextAdapterChildRangeIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

namespace
{
    namespace docs = ::Microsoft::UI::Xaml::Documents;

    docs::Run^ MakeRun(const wchar_t* text)
    {
        auto run = ref new docs::Run();
        run->Text = ref new Platform::String(text);
        return run;
    }

    // Must be called on the UIA client thread.
    wrl::ComPtr<IUIAutomationTextPattern> GetTextPattern(IUIAutomation* automation, IUIAutomationElement* host, const wchar_t* automationId)
    {
        auto element = FindByAutomationId(automation, host, automationId);
        VERIFY_IS_NOT_NULL(element.Get());
        auto pattern = GetUiaPattern<IUIAutomationTextPattern>(element.Get(), UIA_TextPatternId);
        VERIFY_IS_NOT_NULL(pattern.Get());
        return pattern;
    }

    wrl::ComPtr<IUIAutomationTextRange> GetDocumentRange(IUIAutomationTextPattern* pattern)
    {
        wrl::ComPtr<IUIAutomationTextRange> document;
        VERIFY_SUCCEEDED(pattern->get_DocumentRange(&document));
        VERIFY_IS_NOT_NULL(document.Get());
        return document;
    }

    // A range from the start of 'outer' to the given endpoint of 'inner'.
    wrl::ComPtr<IUIAutomationTextRange> RangeBefore(IUIAutomationTextRange* outer, IUIAutomationTextRange* inner)
    {
        auto range = CloneRange(outer);
        VERIFY_SUCCEEDED(range->MoveEndpointByRange(TextPatternRangeEndpoint_End, inner, TextPatternRangeEndpoint_Start));
        return range;
    }

    // A range from the end of 'inner' to the end of 'outer'.
    wrl::ComPtr<IUIAutomationTextRange> RangeAfter(IUIAutomationTextRange* outer, IUIAutomationTextRange* inner)
    {
        auto range = CloneRange(outer);
        VERIFY_SUCCEEDED(range->MoveEndpointByRange(TextPatternRangeEndpoint_Start, inner, TextPatternRangeEndpoint_End));
        return range;
    }

    wrl::ComPtr<IUIAutomationTextRange> CollapsedAtStart(IUIAutomationTextRange* range)
    {
        auto collapsed = CloneRange(range);
        VERIFY_SUCCEEDED(collapsed->MoveEndpointByRange(TextPatternRangeEndpoint_End, collapsed.Get(), TextPatternRangeEndpoint_Start));
        return collapsed;
    }

    // RichTextBlock whose lines are exactly 20 px high and whose height holds one line, so that every paragraph after the
    // first one flows into the RichTextBlockOverflow. With chainSecondOverflow, the first overflow also holds one line and
    // the remaining paragraphs flow into a second overflow ("OverflowSecond").
    xaml_controls::StackPanel^ CreateOverflowScene(std::initializer_list<const wchar_t*> paragraphs, bool chainSecondOverflow = false)
    {
        auto root = ref new xaml_controls::StackPanel();
        auto master = ref new xaml_controls::RichTextBlock();
        master->Width = 300;
        master->Height = 30;
        master->FontSize = 16;
        master->LineHeight = 20;
        master->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
        master->IsTextSelectionEnabled = true;
        xaml_automation::AutomationProperties::SetAutomationId(master, L"OverflowMaster");
        for (auto text : paragraphs)
        {
            auto paragraph = ref new docs::Paragraph();
            paragraph->Inlines->Append(MakeRun(text));
            master->Blocks->Append(paragraph);
        }

        auto overflow = ref new xaml_controls::RichTextBlockOverflow();
        overflow->Width = 300;
        overflow->Height = 200;
        xaml_automation::AutomationProperties::SetAutomationId(overflow, L"OverflowTarget");
        master->OverflowContentTarget = overflow;

        root->Children->Append(master);
        root->Children->Append(overflow);
        if (chainSecondOverflow)
        {
            overflow->Height = 30;
            auto secondOverflow = ref new xaml_controls::RichTextBlockOverflow();
            secondOverflow->Width = 300;
            secondOverflow->Height = 200;
            xaml_automation::AutomationProperties::SetAutomationId(secondOverflow, L"OverflowSecond");
            overflow->OverflowContentTarget = secondOverflow;
            root->Children->Append(secondOverflow);
        }
        return root;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Text {

    bool TextAdapterChildRangeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextAdapterChildRangeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextAdapterChildRangeIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextAdapterChildRangeIntegrationTests::VerifyRangeFromChildForHyperlink()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();

            auto textBlock = ref new xaml_controls::TextBlock();
            xaml_automation::AutomationProperties::SetAutomationId(textBlock, L"LinkTextBlock");
            textBlock->Inlines->Append(MakeRun(L"Go to "));
            auto middleLink = ref new docs::Hyperlink();
            xaml_automation::AutomationProperties::SetAutomationId(middleLink, L"MiddleLink");
            middleLink->Inlines->Append(MakeRun(L"example"));
            textBlock->Inlines->Append(middleLink);
            textBlock->Inlines->Append(MakeRun(L" now"));
            panel->Children->Append(textBlock);

            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            xaml_automation::AutomationProperties::SetAutomationId(richTextBlock, L"LinkRichTextBlock");
            auto paragraph = ref new docs::Paragraph();
            auto startLink = ref new docs::Hyperlink();
            xaml_automation::AutomationProperties::SetAutomationId(startLink, L"StartLink");
            startLink->Inlines->Append(MakeRun(L"Start"));
            paragraph->Inlines->Append(startLink);
            paragraph->Inlines->Append(MakeRun(L" of paragraph"));
            richTextBlock->Blocks->Append(paragraph);
            panel->Children->Append(richTextBlock);

            auto outsider = ref new xaml_controls::Button();
            outsider->Content = L"Outsider";
            xaml_automation::AutomationProperties::SetAutomationId(outsider, L"Outsider");
            panel->Children->Append(outsider);

            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            LOG_OUTPUT(L"TextBlock: the range of a Hyperlink in the middle of the text is exactly the link text.");
            auto textPattern = GetTextPattern(automation.Get(), host.Get(), L"LinkTextBlock");
            auto middleLink = FindByAutomationId(automation.Get(), host.Get(), L"MiddleLink");
            VERIFY_IS_NOT_NULL(middleLink.Get());
            if (textPattern && middleLink)
            {
                auto document = GetDocumentRange(textPattern.Get());
                wrl::ComPtr<IUIAutomationTextRange> linkRange;
                VERIFY_SUCCEEDED(textPattern->RangeFromChild(middleLink.Get(), &linkRange));
                VERIFY_IS_NOT_NULL(linkRange.Get());
                if (linkRange)
                {
                    VerifyTextEquals(L"example", GetRangeText(linkRange.Get()));
                    VerifyTextEquals(L"Go to ", GetRangeText(RangeBefore(document.Get(), linkRange.Get()).Get()));
                    VerifyTextEquals(L" now", GetRangeText(RangeAfter(document.Get(), linkRange.Get()).Get()));
                }
            }

            LOG_OUTPUT(L"RichTextBlock: the range of a Hyperlink at the start of a paragraph is exactly the link text.");
            auto richPattern = GetTextPattern(automation.Get(), host.Get(), L"LinkRichTextBlock");
            auto startLink = FindByAutomationId(automation.Get(), host.Get(), L"StartLink");
            VERIFY_IS_NOT_NULL(startLink.Get());
            if (richPattern && startLink)
            {
                auto document = GetDocumentRange(richPattern.Get());
                wrl::ComPtr<IUIAutomationTextRange> linkRange;
                VERIFY_SUCCEEDED(richPattern->RangeFromChild(startLink.Get(), &linkRange));
                VERIFY_IS_NOT_NULL(linkRange.Get());
                if (linkRange)
                {
                    VerifyTextEquals(L"Start", GetRangeText(linkRange.Get()));
                    VERIFY_IS_FALSE(ContainsText(GetRangeText(RangeBefore(document.Get(), linkRange.Get()).Get()), L"Start"));
                    VERIFY_IS_TRUE(ContainsText(GetRangeText(RangeAfter(document.Get(), linkRange.Get()).Get()), L" of paragraph"));
                    VERIFY_IS_LESS_THAN(CompareRangeEndpoints(linkRange.Get(), TextPatternRangeEndpoint_End, document.Get(), TextPatternRangeEndpoint_End), 0);
                }
            }

            LOG_OUTPUT(L"An element that is not a child of the text element has no range in it.");
            auto outsider = FindByAutomationId(automation.Get(), host.Get(), L"Outsider");
            VERIFY_IS_NOT_NULL(outsider.Get());
            if (textPattern && outsider)
            {
                wrl::ComPtr<IUIAutomationTextRange> outsiderRange;
                const HRESULT result = textPattern->RangeFromChild(outsider.Get(), &outsiderRange);
                LOG_OUTPUT(L"RangeFromChild(outsider) returned 0x%08x.", static_cast<unsigned int>(result));
                VERIFY_IS_TRUE(FAILED(result) || outsiderRange == nullptr);
            }
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifyRangeFromChildForInlineUIContainerContent()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            xaml_automation::AutomationProperties::SetAutomationId(richTextBlock, L"InlineContainerText");
            auto paragraph = ref new docs::Paragraph();
            paragraph->Inlines->Append(MakeRun(L"Before "));
            auto container = ref new docs::InlineUIContainer();
            auto button = ref new xaml_controls::Button();
            button->Content = L"Inline";
            xaml_automation::AutomationProperties::SetAutomationId(button, L"InlineButton");
            container->Child = button;
            paragraph->Inlines->Append(container);
            paragraph->Inlines->Append(MakeRun(L" after"));
            richTextBlock->Blocks->Append(paragraph);
            TestServices::WindowHelper->WindowContent = richTextBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto textPattern = GetTextPattern(automation.Get(), host.Get(), L"InlineContainerText");
            auto button = FindByAutomationId(automation.Get(), host.Get(), L"InlineButton");
            VERIFY_IS_NOT_NULL(button.Get());
            if (!textPattern || !button)
            {
                return;
            }

            auto document = GetDocumentRange(textPattern.Get());
            wrl::ComPtr<IUIAutomationTextRange> childRange;
            VERIFY_SUCCEEDED(textPattern->RangeFromChild(button.Get(), &childRange));
            VERIFY_IS_NOT_NULL(childRange.Get());
            if (!childRange)
            {
                return;
            }

            LOG_OUTPUT(L"The range is degenerate and sits between the text before and after the container.");
            VERIFY_ARE_EQUAL(0, CompareRangeEndpoints(childRange.Get(), TextPatternRangeEndpoint_Start, childRange.Get(), TextPatternRangeEndpoint_End));
            const auto before = GetRangeText(RangeBefore(document.Get(), childRange.Get()).Get());
            const auto after = GetRangeText(RangeAfter(document.Get(), childRange.Get()).Get());
            LOG_OUTPUT(L"Text before: \"%s\", text after: \"%s\".", before.c_str(), after.c_str());
            // The range starts exactly where the container starts: right after "Before ".
            VerifyTextEquals(L"Before ", before);
            VERIFY_IS_TRUE(ContainsText(after, L"after"));
            VERIFY_IS_FALSE(ContainsText(after, L"Before"));

            LOG_OUTPUT(L"Extending the range by one character covers the container, whose only child is the Button.");
            auto expanded = CloneRange(childRange.Get());
            int moved = 0;
            VERIFY_SUCCEEDED(expanded->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Character, 1, &moved));
            VERIFY_ARE_EQUAL(1, moved);
            wrl::ComPtr<IUIAutomationElementArray> children;
            VERIFY_SUCCEEDED(expanded->GetChildren(&children));
            int childCount = 0;
            if (children)
            {
                VERIFY_SUCCEEDED(children->get_Length(&childCount));
            }
            LOG_OUTPUT(L"Expanded range text \"%s\", %d child(ren).", GetRangeText(expanded.Get()).c_str(), childCount);
            VERIFY_ARE_EQUAL(1, childCount);
            if (childCount == 1)
            {
                wrl::ComPtr<IUIAutomationElement> child;
                VERIFY_SUCCEEDED(children->GetElement(0, &child));
                VERIFY_IS_TRUE(AreSameElement(automation.Get(), child.Get(), button.Get()));
            }
            VERIFY_IS_GREATER_THAN(CompareRangeEndpoints(childRange.Get(), TextPatternRangeEndpoint_Start, document.Get(), TextPatternRangeEndpoint_Start), 0);
            VERIFY_IS_LESS_THAN(CompareRangeEndpoints(childRange.Get(), TextPatternRangeEndpoint_End, document.Get(), TextPatternRangeEndpoint_End), 0);
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifyVisibleRangesForEmptyLineAndBidiText()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();

            auto lines = ref new xaml_controls::TextBlock();
            lines->Width = 300;
            xaml_automation::AutomationProperties::SetAutomationId(lines, L"LinesText");
            lines->Inlines->Append(MakeRun(L"First line"));
            lines->Inlines->Append(ref new docs::LineBreak());
            lines->Inlines->Append(ref new docs::LineBreak());
            lines->Inlines->Append(MakeRun(L"Third line"));
            panel->Children->Append(lines);

            auto rightToLeft = ref new xaml_controls::TextBlock();
            rightToLeft->Width = 300;
            rightToLeft->FlowDirection = xaml::FlowDirection::RightToLeft;
            rightToLeft->Text = L"\x05E9\x05DC\x05D5\x05DD \x05E2\x05D5\x05DC\x05DD";
            xaml_automation::AutomationProperties::SetAutomationId(rightToLeft, L"RightToLeftText");
            panel->Children->Append(rightToLeft);

            // Right-to-left words in a left-to-right TextBlock: the left edge of the line is the logical end of the text.
            auto hebrewInLeftToRight = ref new xaml_controls::TextBlock();
            hebrewInLeftToRight->Width = 300;
            hebrewInLeftToRight->FlowDirection = xaml::FlowDirection::LeftToRight;
            hebrewInLeftToRight->Text = L"\x05E9\x05DC\x05D5\x05DD \x05E2\x05D5\x05DC\x05DD";
            xaml_automation::AutomationProperties::SetAutomationId(hebrewInLeftToRight, L"HebrewInLeftToRightText");
            panel->Children->Append(hebrewInLeftToRight);

            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            LOG_OUTPUT(L"Text with an empty middle line: one visible range per line, in order; the empty line's range holds no text.");
            auto linesPattern = GetTextPattern(automation.Get(), host.Get(), L"LinesText");
            if (linesPattern)
            {
                wrl::ComPtr<IUIAutomationTextRangeArray> visible;
                VERIFY_SUCCEEDED(linesPattern->GetVisibleRanges(&visible));
                const auto ranges = GetRanges(visible.Get());
                LOG_OUTPUT(L"%u visible range(s).", static_cast<unsigned int>(ranges.size()));
                std::vector<std::wstring> texts;
                for (size_t i = 0; i < ranges.size(); ++i)
                {
                    texts.push_back(GetRangeText(ranges[i].Get()));
                    LOG_OUTPUT(L"Range %u: \"%s\" (start vs end %d).", static_cast<unsigned int>(i), texts.back().c_str(),
                        CompareRangeEndpoints(ranges[i].Get(), TextPatternRangeEndpoint_Start, ranges[i].Get(), TextPatternRangeEndpoint_End));
                }
                VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(ranges.size()));
                if (ranges.size() == 3)
                {
                    VERIFY_IS_TRUE(ContainsText(texts[0], L"First line"));
                    VERIFY_IS_FALSE(ContainsText(texts[0], L"Third"));
                    VERIFY_IS_TRUE(ContainsText(texts[2], L"Third line"));
                    VERIFY_IS_FALSE(ContainsText(texts[2], L"First"));
                    // The empty line is represented by a range that holds no characters of either line.
                    VERIFY_IS_TRUE(texts[1].find_first_not_of(L" \t\r\n") == std::wstring::npos);
                    // The ranges follow the lines in document order.
                    VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(ranges[0].Get(), TextPatternRangeEndpoint_End, ranges[1].Get(), TextPatternRangeEndpoint_Start), 0);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(ranges[1].Get(), TextPatternRangeEndpoint_End, ranges[2].Get(), TextPatternRangeEndpoint_Start), 0);
                    for (const auto& range : ranges)
                    {
                        VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, range.Get(), TextPatternRangeEndpoint_End), 0);
                    }
                }
            }

            for (const auto automationId : { L"RightToLeftText", L"HebrewInLeftToRightText" })
            {
                LOG_OUTPUT(L"%s: one visible range that starts before it ends and holds both words.", automationId);
                auto rtlPattern = GetTextPattern(automation.Get(), host.Get(), automationId);
                if (rtlPattern)
                {
                    wrl::ComPtr<IUIAutomationTextRangeArray> visible;
                    VERIFY_SUCCEEDED(rtlPattern->GetVisibleRanges(&visible));
                    const auto ranges = GetRanges(visible.Get());
                    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(ranges.size()));
                    for (const auto& range : ranges)
                    {
                        VERIFY_IS_LESS_THAN(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, range.Get(), TextPatternRangeEndpoint_End), 0);
                        const auto text = GetRangeText(range.Get());
                        VERIFY_IS_TRUE(ContainsText(text, L"\x05E9\x05DC\x05D5\x05DD"));
                        VERIFY_IS_TRUE(ContainsText(text, L"\x05E2\x05D5\x05DC\x05DD"));
                    }
                }
            }
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifySelectionOutsideOwnerPartIsClampedToOwnerRange()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::RichTextBlock^ master = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { master = nullptr; });
        });

        RunOnUIThread([&]()
        {
            auto scene = CreateOverflowScene({ L"Alpha", L"Bravo text", L"Charlie text" }, true /* chainSecondOverflow */);
            master = dynamic_cast<xaml_controls::RichTextBlock^>(scene->Children->GetAt(0));
            TestServices::WindowHelper->WindowContent = scene;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasOverflow = false;
        RunOnUIThread([&]()
        {
            auto firstOverflow = master != nullptr ? master->OverflowContentTarget : nullptr;
            hasOverflow = master != nullptr && master->HasOverflowContent && firstOverflow != nullptr && firstOverflow->HasOverflowContent;
        });
        VERIFY_IS_TRUE(hasOverflow);
        if (!hasOverflow)
        {
            return;
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto masterPattern = GetTextPattern(automation.Get(), host.Get(), L"OverflowMaster");
            auto overflowPattern = GetTextPattern(automation.Get(), host.Get(), L"OverflowTarget");
            if (!masterPattern || !overflowPattern)
            {
                return;
            }
            auto masterDocument = GetDocumentRange(masterPattern.Get());
            auto overflowDocument = GetDocumentRange(overflowPattern.Get());

            LOG_OUTPUT(L"Select \"Bravo\", which lies in the overflow part of the RichTextBlock.");
            auto bravo = CollapsedAtStart(overflowDocument.Get());
            int moved = 0;
            VERIFY_SUCCEEDED(bravo->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Character, 5, &moved));
            VerifyTextEquals(L"Bravo", GetRangeText(bravo.Get()));
            VERIFY_SUCCEEDED(bravo->Select());

            LOG_OUTPUT(L"The overflow reports the selected text.");
            wrl::ComPtr<IUIAutomationTextRangeArray> overflowSelection;
            VERIFY_SUCCEEDED(overflowPattern->GetSelection(&overflowSelection));
            const auto overflowRanges = GetRanges(overflowSelection.Get());
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(overflowRanges.size()));
            if (!overflowRanges.empty())
            {
                VerifyTextEquals(L"Bravo", GetRangeText(overflowRanges[0].Get()));
            }

            LOG_OUTPUT(L"The RichTextBlock reports the selection only within its own part: no range holds the overflow text and every range lies inside its document range.");
            wrl::ComPtr<IUIAutomationTextRangeArray> masterSelection;
            VERIFY_SUCCEEDED(masterPattern->GetSelection(&masterSelection));
            const auto masterRanges = GetRanges(masterSelection.Get());
            LOG_OUTPUT(L"%u selection range(s) in the RichTextBlock.", static_cast<unsigned int>(masterRanges.size()));
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(masterRanges.size()));
            for (const auto& range : masterRanges)
            {
                const auto text = GetRangeText(range.Get());
                LOG_OUTPUT(L"Selection range: \"%s\".", text.c_str());
                VERIFY_IS_FALSE(ContainsText(text, L"Bravo"));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, masterDocument.Get(), TextPatternRangeEndpoint_Start), 0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_End, masterDocument.Get(), TextPatternRangeEndpoint_End), 0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, range.Get(), TextPatternRangeEndpoint_End), 0);
            }
            // The RichTextBlock's own text is unchanged by the selection.
            VERIFY_IS_TRUE(ContainsText(GetRangeText(masterDocument.Get()), L"Alpha"));

            LOG_OUTPUT(L"Select \"Charlie\", which lies in the second overflow: the first overflow reports no text of it and only ranges inside its own document range.");
            auto secondPattern = GetTextPattern(automation.Get(), host.Get(), L"OverflowSecond");
            if (!secondPattern)
            {
                return;
            }
            auto secondDocument = GetDocumentRange(secondPattern.Get());
            auto charlie = CollapsedAtStart(secondDocument.Get());
            VERIFY_SUCCEEDED(charlie->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Character, 7, &moved));
            VerifyTextEquals(L"Charlie", GetRangeText(charlie.Get()));
            VERIFY_SUCCEEDED(charlie->Select());

            wrl::ComPtr<IUIAutomationTextRangeArray> firstSelection;
            VERIFY_SUCCEEDED(overflowPattern->GetSelection(&firstSelection));
            const auto firstRanges = GetRanges(firstSelection.Get());
            LOG_OUTPUT(L"%u selection range(s) in the first overflow.", static_cast<unsigned int>(firstRanges.size()));
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(firstRanges.size()));
            for (const auto& range : firstRanges)
            {
                const auto text = GetRangeText(range.Get());
                LOG_OUTPUT(L"Selection range: \"%s\".", text.c_str());
                VERIFY_IS_FALSE(ContainsText(text, L"Charlie"));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, overflowDocument.Get(), TextPatternRangeEndpoint_Start), 0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_End, overflowDocument.Get(), TextPatternRangeEndpoint_End), 0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, range.Get(), TextPatternRangeEndpoint_End), 0);
            }
            VERIFY_IS_TRUE(ContainsText(GetRangeText(overflowDocument.Get()), L"Bravo"));

            LOG_OUTPUT(L"Select \"ravo\", which starts after the first position of the overflow part: the RichTextBlock still reports only ranges inside its own document range.");
            auto ravo = CollapsedAtStart(overflowDocument.Get());
            VERIFY_SUCCEEDED(ravo->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Character, 5, &moved));
            VERIFY_SUCCEEDED(ravo->MoveEndpointByUnit(TextPatternRangeEndpoint_Start, TextUnit_Character, 1, &moved));
            VerifyTextEquals(L"ravo", GetRangeText(ravo.Get()));
            VERIFY_SUCCEEDED(ravo->Select());

            wrl::ComPtr<IUIAutomationTextRangeArray> innerSelection;
            VERIFY_SUCCEEDED(masterPattern->GetSelection(&innerSelection));
            const auto innerRanges = GetRanges(innerSelection.Get());
            LOG_OUTPUT(L"%u selection range(s) in the RichTextBlock.", static_cast<unsigned int>(innerRanges.size()));
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(innerRanges.size()));
            for (const auto& range : innerRanges)
            {
                const auto text = GetRangeText(range.Get());
                LOG_OUTPUT(L"Selection range: \"%s\".", text.c_str());
                VERIFY_IS_FALSE(ContainsText(text, L"ravo"));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, masterDocument.Get(), TextPatternRangeEndpoint_Start), 0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_End, masterDocument.Get(), TextPatternRangeEndpoint_End), 0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, range.Get(), TextPatternRangeEndpoint_End), 0);
            }
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifyRangeFromChildForHyperlinkTruncatedByMaxLines()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->Width = 200;
            textBlock->FontSize = 16;
            textBlock->TextWrapping = xaml::TextWrapping::Wrap;
            textBlock->MaxLines = 1;
            xaml_automation::AutomationProperties::SetAutomationId(textBlock, L"TruncatedLinks");
            auto visibleLink = ref new docs::Hyperlink();
            xaml_automation::AutomationProperties::SetAutomationId(visibleLink, L"VisibleLink");
            visibleLink->Inlines->Append(MakeRun(L"Shown"));
            textBlock->Inlines->Append(visibleLink);
            textBlock->Inlines->Append(ref new docs::LineBreak());
            textBlock->Inlines->Append(MakeRun(L"Second line "));
            auto hiddenLink = ref new docs::Hyperlink();
            xaml_automation::AutomationProperties::SetAutomationId(hiddenLink, L"HiddenLink");
            hiddenLink->Inlines->Append(MakeRun(L"Hidden"));
            textBlock->Inlines->Append(hiddenLink);
            TestServices::WindowHelper->WindowContent = textBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto textPattern = GetTextPattern(automation.Get(), host.Get(), L"TruncatedLinks");
            auto visibleLink = FindByAutomationId(automation.Get(), host.Get(), L"VisibleLink");
            auto hiddenLink = FindByAutomationId(automation.Get(), host.Get(), L"HiddenLink");
            VERIFY_IS_NOT_NULL(visibleLink.Get());
            VERIFY_IS_NOT_NULL(hiddenLink.Get());
            if (!textPattern || !visibleLink || !hiddenLink)
            {
                return;
            }

            LOG_OUTPUT(L"Control: the link on the laid-out line has a range with its text.");
            wrl::ComPtr<IUIAutomationTextRange> visibleRange;
            VERIFY_SUCCEEDED(textPattern->RangeFromChild(visibleLink.Get(), &visibleRange));
            VERIFY_IS_NOT_NULL(visibleRange.Get());
            if (visibleRange)
            {
                VerifyTextEquals(L"Shown", GetRangeText(visibleRange.Get()));
            }

            LOG_OUTPUT(L"The link that MaxLines keeps out of the laid-out text has no range.");
            wrl::ComPtr<IUIAutomationTextRange> hiddenRange;
            const HRESULT hiddenResult = textPattern->RangeFromChild(hiddenLink.Get(), &hiddenRange);
            LOG_OUTPUT(L"RangeFromChild(HiddenLink) returned 0x%08x, range %s.", static_cast<unsigned int>(hiddenResult), hiddenRange ? L"present" : L"null");
            VERIFY_IS_TRUE(FAILED(hiddenResult) || hiddenRange == nullptr);
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifyCollapsedSelectionIsReportedAsDegenerateRange()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->Inlines->Append(MakeRun(L"Caret here"));
            textBlock->IsTextSelectionEnabled = true;
            xaml_automation::AutomationProperties::SetAutomationId(textBlock, L"CaretTextBlock");
            panel->Children->Append(textBlock);

            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->IsTextSelectionEnabled = true;
            xaml_automation::AutomationProperties::SetAutomationId(richTextBlock, L"CaretRichTextBlock");
            auto paragraph = ref new docs::Paragraph();
            paragraph->Inlines->Append(MakeRun(L"Rich caret here"));
            richTextBlock->Blocks->Append(paragraph);
            panel->Children->Append(richTextBlock);

            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = safe_cast<xaml_controls::StackPanel^>(TestServices::WindowHelper->WindowContent);
            // Each caret is placed a number of characters into its Run's text.
            auto textBlock = safe_cast<xaml_controls::TextBlock^>(panel->Children->GetAt(0));
            auto run = safe_cast<docs::Run^>(textBlock->Inlines->GetAt(0));
            auto caret = run->ContentStart->GetPositionAtOffset(3, docs::LogicalDirection::Forward);
            textBlock->Select(caret, caret);

            auto richTextBlock = safe_cast<xaml_controls::RichTextBlock^>(panel->Children->GetAt(1));
            auto paragraph = safe_cast<docs::Paragraph^>(richTextBlock->Blocks->GetAt(0));
            auto richRun = safe_cast<docs::Run^>(paragraph->Inlines->GetAt(0));
            auto richCaret = richRun->ContentStart->GetPositionAtOffset(5, docs::LogicalDirection::Forward);
            richTextBlock->Select(richCaret, richCaret);
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            // The carets sit 3 characters into "Caret here" and 5 characters into "Rich caret here".
            struct Case
            {
                const wchar_t* automationId;
                const wchar_t* before;
                const wchar_t* after;
            };
            for (const Case& item : { Case{ L"CaretTextBlock", L"Car", L"et here" }, Case{ L"CaretRichTextBlock", L"Rich ", L"caret here" } })
            {
                LOG_OUTPUT(L"%s: the collapsed selection is one degenerate range after \"%s\".", item.automationId, item.before);
                auto pattern = GetTextPattern(automation.Get(), host.Get(), item.automationId);
                if (!pattern)
                {
                    continue;
                }
                wrl::ComPtr<IUIAutomationTextRangeArray> selection;
                VERIFY_SUCCEEDED(pattern->GetSelection(&selection));
                auto ranges = GetRanges(selection.Get());
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(ranges.size()));
                if (ranges.size() != 1)
                {
                    continue;
                }
                auto range = ranges[0];
                VERIFY_ARE_EQUAL(0, CompareRangeEndpoints(range.Get(), TextPatternRangeEndpoint_Start, range.Get(), TextPatternRangeEndpoint_End));
                VERIFY_IS_TRUE(GetRangeText(range.Get()).empty());
                // The text before the range is the text before the caret, and the rest of the text follows it (the
                // RichTextBlock text ends with the paragraph's line end).
                auto document = GetDocumentRange(pattern.Get());
                const std::wstring whole = GetRangeText(document.Get());
                const std::wstring before = GetRangeText(RangeBefore(document.Get(), range.Get()).Get());
                const std::wstring after = GetRangeText(RangeAfter(document.Get(), range.Get()).Get());
                LOG_OUTPUT(L"Before the caret \"%s\", after it \"%s\".", before.c_str(), after.c_str());
                VerifyTextEquals(item.before, before);
                VERIFY_IS_TRUE(after.compare(0, wcslen(item.after), item.after) == 0);
                VERIFY_IS_TRUE(before + after == whole);
            }
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifyParagraphMovesOnRichTextBlockOverflowRange()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::RichTextBlock^ master = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { master = nullptr; });
        });

        RunOnUIThread([&]()
        {
            auto scene = CreateOverflowScene({ L"Alpha", L"Bravo", L"Charlie" });
            master = dynamic_cast<xaml_controls::RichTextBlock^>(scene->Children->GetAt(0));
            TestServices::WindowHelper->WindowContent = scene;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasOverflow = false;
        RunOnUIThread([&]()
        {
            hasOverflow = master != nullptr && master->HasOverflowContent;
        });
        VERIFY_IS_TRUE(hasOverflow);
        if (!hasOverflow)
        {
            return;
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto overflowPattern = GetTextPattern(automation.Get(), host.Get(), L"OverflowTarget");
            if (!overflowPattern)
            {
                return;
            }
            auto document = GetDocumentRange(overflowPattern.Get());
            const auto documentText = GetRangeText(document.Get());
            LOG_OUTPUT(L"Overflow text: \"%s\".", documentText.c_str());
            VERIFY_IS_FALSE(ContainsText(documentText, L"Alpha"));
            VERIFY_IS_TRUE(ContainsText(documentText, L"Bravo"));
            VERIFY_IS_TRUE(ContainsText(documentText, L"Charlie"));

            LOG_OUTPUT(L"Moving the end of a range at the start of the overflow by one paragraph covers exactly the first overflowing paragraph.");
            auto paragraph = CollapsedAtStart(document.Get());
            int moved = 0;
            VERIFY_SUCCEEDED(paragraph->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Paragraph, 1, &moved));
            const auto paragraphText = GetRangeText(paragraph.Get());
            LOG_OUTPUT(L"Moved %d paragraph(s): \"%s\".", moved, paragraphText.c_str());
            VERIFY_ARE_EQUAL(1, moved);
            VERIFY_IS_TRUE(ContainsText(paragraphText, L"Bravo"));
            VERIFY_IS_FALSE(ContainsText(paragraphText, L"Charlie"));

            LOG_OUTPUT(L"Moving the start forward by one paragraph lands at the start of the next paragraph.");
            auto rest = CloneRange(document.Get());
            VERIFY_SUCCEEDED(rest->MoveEndpointByUnit(TextPatternRangeEndpoint_Start, TextUnit_Paragraph, 1, &moved));
            const auto restText = GetRangeText(rest.Get());
            LOG_OUTPUT(L"Moved %d paragraph(s): \"%s\".", moved, restText.c_str());
            VERIFY_ARE_EQUAL(1, moved);
            VERIFY_IS_FALSE(ContainsText(restText, L"Bravo"));
            VERIFY_IS_TRUE(ContainsText(restText, L"Charlie"));
        });
    }

    void TextAdapterChildRangeIntegrationTests::VerifyRangeFromChildForHyperlinkOnRichTextBlockOverflow()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::RichTextBlock^ master = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { master = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            const auto makeLink = [](const wchar_t* automationId, const wchar_t* text)
            {
                auto link = ref new docs::Hyperlink();
                xaml_automation::AutomationProperties::SetAutomationId(link, ref new Platform::String(automationId));
                link->Inlines->Append(MakeRun(text));
                return link;
            };
            auto scene = CreateOverflowScene({ L"Alpha " });
            master = dynamic_cast<xaml_controls::RichTextBlock^>(scene->Children->GetAt(0));
            safe_cast<docs::Paragraph^>(master->Blocks->GetAt(0))->Inlines->Append(makeLink(L"MasterLink", L"first"));
            auto paragraph = ref new docs::Paragraph();
            paragraph->Inlines->Append(MakeRun(L"Bravo "));
            paragraph->Inlines->Append(makeLink(L"OverflowLink", L"Charlie"));
            paragraph->Inlines->Append(MakeRun(L" end"));
            master->Blocks->Append(paragraph);
            TestServices::WindowHelper->WindowContent = scene;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasOverflow = false;
        RunOnUIThread([&]()
        {
            hasOverflow = master != nullptr && master->HasOverflowContent;
        });
        VERIFY_IS_TRUE(hasOverflow);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto overflowPattern = GetTextPattern(automation.Get(), host.Get(), L"OverflowTarget");
            auto overflowLink = FindByAutomationId(automation.Get(), host.Get(), L"OverflowLink");
            VERIFY_IS_NOT_NULL(overflowLink.Get());
            auto document = GetDocumentRange(overflowPattern.Get());
            const auto documentText = GetRangeText(document.Get());
            LOG_OUTPUT(L"Overflow text: \"%s\".", documentText.c_str());
            VERIFY_IS_FALSE(ContainsText(documentText, L"Alpha"));
            VERIFY_IS_TRUE(ContainsText(documentText, L"Bravo Charlie end"));

            LOG_OUTPUT(L"The range of the Hyperlink in the overflow part is exactly the link text, between the text around it.");
            wrl::ComPtr<IUIAutomationTextRange> linkRange;
            VERIFY_SUCCEEDED(overflowPattern->RangeFromChild(overflowLink.Get(), &linkRange));
            VERIFY_IS_NOT_NULL(linkRange.Get());
            VerifyTextEquals(L"Charlie", GetRangeText(linkRange.Get()));
            VerifyTextEquals(L"Bravo ", GetRangeText(RangeBefore(document.Get(), linkRange.Get()).Get()));
            const auto after = GetRangeText(RangeAfter(document.Get(), linkRange.Get()).Get());
            VERIFY_IS_TRUE(after.compare(0, 4, L" end") == 0);
        });
    }

} } } } } }
