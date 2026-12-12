// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextPointerEdgeCoverageTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    namespace
    {
        const int c_noOffset = -1;

        int OffsetOrNone(xaml_docs::TextPointer^ pointer)
        {
            return pointer ? pointer->Offset : c_noOffset;
        }

        xaml_docs::Run^ AppendParagraph(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = text;
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(run);
            richTextBlock->Blocks->Append(paragraph);
            return run;
        }

        xaml_controls::RichTextBlock^ CreateFixedLineRichTextBlock(double width)
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            richTextBlock->Width = width;
            richTextBlock->FontSize = 20;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            return richTextBlock;
        }

        xaml_controls::RichTextBlockOverflow^ CreateOverflow(double width, double height)
        {
            auto overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            overflow->Width = width;
            overflow->Height = height;
            return overflow;
        }

        xaml_automation::Provider::ITextProvider^ GetTextProvider(xaml::UIElement^ element)
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(element);
            return peer ? dynamic_cast<xaml_automation::Provider::ITextProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Text)) : nullptr;
        }

        void ClearWindowContentNoThrow()
        {
            try
            {
                RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: clearing the window content failed.");
            }
        }
    }

    bool TextPointerEdgeCoverageTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextPointerEdgeCoverageTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextPointerEdgeCoverageTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextPointerEdgeCoverageTests::VerifyRichTextBlockOverflowPositionFromPointAndEmptyTextPattern()
    {
        TestCleanupWrapper cleanup;

        struct Scene
        {
            xaml_controls::StackPanel^ root;
            xaml_controls::RichTextBlock^ neverMeasured;
            xaml_docs::Run^ neverMeasuredRun;
            xaml_controls::RichTextBlock^ linked;
            xaml_docs::Run^ firstRun;
            xaml_docs::Run^ secondRun;
            xaml_controls::RichTextBlockOverflow^ filledOverflow;
            xaml_controls::RichTextBlock^ fitting;
            xaml_controls::RichTextBlockOverflow^ emptyOverflow;
            xaml_controls::RichTextBlockOverflow^ unlinkedOverflow;
        };
        auto scene = std::make_shared<Scene>();
        auto releaseScene = wil::scope_exit([&scene]()
        {
            ClearWindowContentNoThrow();
            try { RunOnUIThread([&scene]() { scene.reset(); }); } catch (...) {}
        });

        bool neverMeasuredPositionIsNull = false;
        bool unlinkedPositionIsNull = false;
        bool unlinkedHasTextPattern = true;
        RunOnUIThread([&]()
        {
            scene->neverMeasured = CreateFixedLineRichTextBlock(160);
            scene->neverMeasuredRun = AppendParagraph(scene->neverMeasured, L"charlie");
            neverMeasuredPositionIsNull = scene->neverMeasured->GetPositionFromPoint(wf::Point(0, 0)) == nullptr;

            scene->unlinkedOverflow = CreateOverflow(160, 50);
            unlinkedPositionIsNull = scene->unlinkedOverflow->GetPositionFromPoint(wf::Point(1, 1)) == nullptr;
            unlinkedHasTextPattern = GetTextProvider(scene->unlinkedOverflow) != nullptr;

            // One 30px line fits into 45px, so the second paragraph flows into 'filledOverflow'.
            scene->linked = CreateFixedLineRichTextBlock(160);
            scene->linked->Height = 45;
            scene->firstRun = AppendParagraph(scene->linked, L"alpha");
            scene->secondRun = AppendParagraph(scene->linked, L"bravo");
            scene->filledOverflow = CreateOverflow(160, 100);
            scene->linked->OverflowContentTarget = scene->filledOverflow;

            // Everything fits into 'fitting', so its overflow stays empty.
            scene->fitting = CreateFixedLineRichTextBlock(300);
            AppendParagraph(scene->fitting, L"delta");
            scene->emptyOverflow = CreateOverflow(300, 50);
            scene->fitting->OverflowContentTarget = scene->emptyOverflow;

            scene->root = ref new xaml_controls::StackPanel();
            scene->root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scene->root->VerticalAlignment = xaml::VerticalAlignment::Top;
            scene->root->Children->Append(scene->linked);
            scene->root->Children->Append(scene->filledOverflow);
            scene->root->Children->Append(scene->fitting);
            scene->root->Children->Append(scene->emptyOverflow);
            scene->root->Children->Append(scene->neverMeasured);
            TestServices::WindowHelper->WindowContent = scene->root;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool linkedHasOverflow = false;
        bool fittingHasOverflow = true;
        int firstRunEnd = c_noOffset;
        int secondRunStart = c_noOffset;
        int secondRunEnd = c_noOffset;
        int filledStart = c_noOffset;
        int lineStartAtPoint = c_noOffset;
        int lineEndAtPoint = c_noOffset;
        bool emptyStartIsNull = false;
        bool emptyPositionIsNull = false;
        int laidOutRunStart = c_noOffset;
        int laidOutAtPoint = c_noOffset;
        bool filledHasTextPattern = false;
        bool filledHasDocumentRange = false;
        std::wstring filledText;
        bool emptyHasTextPattern = false;
        bool emptyDocumentRangeIsNull = false;
        RunOnUIThread([&]()
        {
            linkedHasOverflow = scene->linked->HasOverflowContent;
            fittingHasOverflow = scene->fitting->HasOverflowContent;
            firstRunEnd = OffsetOrNone(scene->firstRun->ContentEnd);
            secondRunStart = OffsetOrNone(scene->secondRun->ContentStart);
            secondRunEnd = OffsetOrNone(scene->secondRun->ContentEnd);
            filledStart = OffsetOrNone(scene->filledOverflow->ContentStart);
            lineStartAtPoint = OffsetOrNone(scene->filledOverflow->GetPositionFromPoint(wf::Point(1, 1)));
            lineEndAtPoint = OffsetOrNone(scene->filledOverflow->GetPositionFromPoint(wf::Point(150, 10)));

            emptyStartIsNull = scene->emptyOverflow->ContentStart == nullptr;
            emptyPositionIsNull = scene->emptyOverflow->GetPositionFromPoint(wf::Point(1, 1)) == nullptr;

            laidOutRunStart = OffsetOrNone(scene->neverMeasuredRun->ContentStart);
            laidOutAtPoint = OffsetOrNone(scene->neverMeasured->GetPositionFromPoint(wf::Point(0, 0)));

            auto filledProvider = GetTextProvider(scene->filledOverflow);
            filledHasTextPattern = filledProvider != nullptr;
            if (filledProvider)
            {
                auto range = filledProvider->DocumentRange;
                filledHasDocumentRange = range != nullptr;
                if (range)
                {
                    filledText = range->GetText(-1)->Data();
                }
            }

            auto emptyProvider = GetTextProvider(scene->emptyOverflow);
            emptyHasTextPattern = emptyProvider != nullptr;
            emptyDocumentRangeIsNull = emptyProvider && emptyProvider->DocumentRange == nullptr;
        });

        LOG_OUTPUT(L"first run end %d, second run %d..%d, overflow start %d, line start/end at point %d/%d, text '%s'",
            firstRunEnd, secondRunStart, secondRunEnd, filledStart, lineStartAtPoint, lineEndAtPoint, filledText.c_str());

        VERIFY_IS_TRUE(neverMeasuredPositionIsNull);
        VERIFY_IS_TRUE(unlinkedPositionIsNull);
        VERIFY_IS_FALSE(unlinkedHasTextPattern);

        VERIFY_IS_TRUE(linkedHasOverflow);
        VERIFY_IS_FALSE(fittingHasOverflow);
        VERIFY_IS_TRUE(firstRunEnd >= 0 && secondRunStart > firstRunEnd && secondRunEnd - secondRunStart == 5);
        VERIFY_IS_TRUE(filledStart > firstRunEnd && filledStart <= secondRunStart);

        // The overflow maps points to its own (second) line of the shared container, not to the master's first line.
        VERIFY_ARE_EQUAL(secondRunStart, lineStartAtPoint);
        VERIFY_ARE_EQUAL(secondRunEnd, lineEndAtPoint);

        VERIFY_IS_TRUE(emptyStartIsNull);
        VERIFY_IS_TRUE(emptyPositionIsNull);

        // Once laid out, the same RichTextBlock maps (0,0) to its first character.
        VERIFY_IS_TRUE(laidOutRunStart >= 0);
        VERIFY_ARE_EQUAL(laidOutRunStart, laidOutAtPoint);

        VERIFY_IS_TRUE(filledHasTextPattern);
        VERIFY_IS_TRUE(filledHasDocumentRange);
        VERIFY_IS_TRUE(filledText.find(L"bravo") != std::wstring::npos);
        VERIFY_IS_TRUE(filledText.find(L"alpha") == std::wstring::npos);
        VERIFY_IS_TRUE(emptyHasTextPattern);
        VERIFY_IS_TRUE(emptyDocumentRangeIsNull);
    }

    void TextPointerEdgeCoverageTests::VerifyTextBlockSelectionEdgesFollowSelectionEnabled()
    {
        TestCleanupWrapper cleanup;

        struct Scene
        {
            xaml_controls::TextBlock^ selectable;
            xaml_docs::Run^ helloRun;
            xaml_controls::TextBlock^ plain;
        };
        auto scene = std::make_shared<Scene>();
        auto releaseScene = wil::scope_exit([&scene]()
        {
            ClearWindowContentNoThrow();
            try { RunOnUIThread([&scene]() { scene.reset(); }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            scene->helloRun = ref new xaml_docs::Run();
            scene->helloRun->Text = L"Hello world";
            scene->selectable = ref new xaml_controls::TextBlock();
            scene->selectable->FontSize = 20;
            scene->selectable->IsTextSelectionEnabled = true;
            scene->selectable->Inlines->Append(scene->helloRun);

            scene->plain = ref new xaml_controls::TextBlock();
            scene->plain->Text = L"plain text";

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(scene->selectable);
            root->Children->Append(scene->plain);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        int contentStart = c_noOffset;
        int requestedStart = c_noOffset;
        int requestedEnd = c_noOffset;
        int selectionStart = c_noOffset;
        int selectionEnd = c_noOffset;
        bool edgesOwnedByTextBlock = false;
        std::wstring selectedText;
        bool plainSelectionNull = false;
        RunOnUIThread([&]()
        {
            auto runStart = scene->helloRun->ContentStart;
            contentStart = OffsetOrNone(runStart);
            auto start = runStart->GetPositionAtOffset(2, xaml_docs::LogicalDirection::Forward);
            auto end = runStart->GetPositionAtOffset(7, xaml_docs::LogicalDirection::Forward);
            requestedStart = OffsetOrNone(start);
            requestedEnd = OffsetOrNone(end);
            scene->selectable->Select(start, end);

            auto selectionStartPointer = scene->selectable->SelectionStart;
            auto selectionEndPointer = scene->selectable->SelectionEnd;
            selectionStart = OffsetOrNone(selectionStartPointer);
            selectionEnd = OffsetOrNone(selectionEndPointer);
            edgesOwnedByTextBlock = selectionStartPointer && selectionEndPointer
                && ControlHelper::AreSameObject(selectionStartPointer->VisualParent, scene->selectable)
                && ControlHelper::AreSameObject(selectionEndPointer->VisualParent, scene->selectable);
            selectedText = scene->selectable->SelectedText->Data();

            plainSelectionNull = scene->plain->SelectionStart == nullptr && scene->plain->SelectionEnd == nullptr;
        });

        RunOnUIThread([&]() { scene->selectable->IsTextSelectionEnabled = false; });
        TestServices::WindowHelper->WaitForIdle();

        bool disabledSelectionNull = false;
        RunOnUIThread([&]()
        {
            disabledSelectionNull = scene->selectable->SelectionStart == nullptr && scene->selectable->SelectionEnd == nullptr;
        });

        LOG_OUTPUT(L"Run content start %d, requested %d..%d, selection %d..%d '%s'",
            contentStart, requestedStart, requestedEnd, selectionStart, selectionEnd, selectedText.c_str());

        VERIFY_IS_TRUE(contentStart >= 0);
        VERIFY_ARE_EQUAL(contentStart + 2, requestedStart);
        VERIFY_ARE_EQUAL(contentStart + 7, requestedEnd);
        VERIFY_ARE_EQUAL(requestedStart, selectionStart);
        VERIFY_ARE_EQUAL(requestedEnd, selectionEnd);
        VERIFY_IS_TRUE(edgesOwnedByTextBlock);
        VERIFY_ARE_EQUAL(std::wstring(L"llo w"), selectedText);
        VERIFY_IS_TRUE(plainSelectionNull);
        VERIFY_IS_TRUE(disabledSelectionNull);
    }

} } } } } }