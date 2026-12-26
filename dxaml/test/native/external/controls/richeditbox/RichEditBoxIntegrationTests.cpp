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

    void RichEditBoxIntegrationTests::VerifyDocumentBlocksRoundTripPreservesFormatting()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ sourceEdit = nullptr;
        xaml_controls::RichTextBlock^ previewBlock = nullptr;
        xaml_controls::RichEditBox^ targetEdit = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            sourceEdit = ref new xaml_controls::RichEditBox();
            sourceEdit->Width = 400;
            previewBlock = ref new xaml_controls::RichTextBlock();
            previewBlock->Width = 400;
            targetEdit = ref new xaml_controls::RichEditBox();
            targetEdit->Width = 400;

            loadedRegistration.Attach(sourceEdit, [loadedEvent]() { loadedEvent->Set(); });

            root->Children->Append(sourceEdit);
            root->Children->Append(previewBlock);
            root->Children->Append(targetEdit);
            TestServices::WindowHelper->WindowContent = root;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Paragraph 1: "BoldRed" + " " + "UnderStrike" + "\v" + "SoftLine"
            // Paragraph 2: "Link"
            sourceEdit->Document->SetText(
                Microsoft::UI::Text::TextSetOptions::None,
                L"BoldRed UnderStrike\vSoftLine\rLink");

            // Verify DocumentLength excludes RichEdit's trailing implicit EOP.
            VERIFY_ARE_EQUAL(33, sourceEdit->DocumentLength);

            // Format "BoldRed" (0..7)
            auto boldRange = sourceEdit->Document->GetRange(0, 7);
            boldRange->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::On;
            boldRange->CharacterFormat->Italic = Microsoft::UI::Text::FormatEffect::On;
            boldRange->CharacterFormat->Name = L"Consolas";
            boldRange->CharacterFormat->Size = 18.0f; // 18pt == 24 DIPs
            boldRange->CharacterFormat->ForegroundColor = Microsoft::UI::ColorHelper::FromArgb(255, 200, 30, 30);

            // Format "UnderStrike" (8..19)
            auto decoRange = sourceEdit->Document->GetRange(8, 19);
            decoRange->CharacterFormat->Underline = Microsoft::UI::Text::UnderlineType::Single;
            decoRange->CharacterFormat->Strikethrough = Microsoft::UI::Text::FormatEffect::On;

            // Paragraph 1 alignment and indent
            boldRange->ParagraphFormat->Alignment = Microsoft::UI::Text::ParagraphAlignment::Center;
            boldRange->ParagraphFormat->SetIndents(15.0f, 12.0f, 6.0f); // 20 DIP indent, 16 left, 8 right
            boldRange->ParagraphFormat->SpaceAfter = 9.0f; // 12 DIP bottom margin

            // Paragraph 2: right-aligned hyperlink
            auto linkRange = sourceEdit->Document->GetRange(29, 33);
            linkRange->ParagraphFormat->Alignment = Microsoft::UI::Text::ParagraphAlignment::Right;
            linkRange->Link = L"\"https://example.com/\"";

            // 1) RichEditBox -> RichTextBlock via LoadFromDocument
            previewBlock->LoadFromDocument(sourceEdit->Document);

            VERIFY_ARE_EQUAL(2u, previewBlock->Blocks->Size);

            auto para1 = safe_cast<xaml_docs::Paragraph^>(previewBlock->Blocks->GetAt(0));
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Center, para1->TextAlignment);
            VERIFY_IS_TRUE(std::abs(para1->TextIndent - 20.0) < 0.5);
            VERIFY_IS_TRUE(std::abs(para1->Margin.Left - 16.0) < 0.5);
            VERIFY_IS_TRUE(std::abs(para1->Margin.Right - 8.0) < 0.5);
            VERIFY_IS_TRUE(std::abs(para1->Margin.Bottom - 12.0) < 0.5);

            bool foundBoldRed = false;
            bool foundUnderStrike = false;
            bool foundLineBreak = false;
            for (unsigned int i = 0; i < para1->Inlines->Size; ++i)
            {
                auto inlineItem = para1->Inlines->GetAt(i);
                if (auto run = dynamic_cast<xaml_docs::Run^>(inlineItem))
                {
                    if (run->Text == L"BoldRed")
                    {
                        foundBoldRed = true;
                        VERIFY_IS_GREATER_THAN_OR_EQUAL(run->FontWeight.Weight, 700);
                        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Italic, run->FontStyle);
                        VERIFY_ARE_EQUAL(ref new Platform::String(L"Consolas"), run->FontFamily->Source);
                        VERIFY_IS_TRUE(std::abs(run->FontSize - 24.0) < 0.5);
                        auto brush = safe_cast<xaml_media::SolidColorBrush^>(run->Foreground);
                        VERIFY_ARE_EQUAL(200, brush->Color.R);
                        VERIFY_ARE_EQUAL(30, brush->Color.G);
                        VERIFY_ARE_EQUAL(30, brush->Color.B);
                    }
                    else if (run->Text == L"UnderStrike")
                    {
                        foundUnderStrike = true;
                        VERIFY_IS_TRUE((run->TextDecorations & ::Windows::UI::Text::TextDecorations::Underline) != ::Windows::UI::Text::TextDecorations::None);
                        VERIFY_IS_TRUE((run->TextDecorations & ::Windows::UI::Text::TextDecorations::Strikethrough) != ::Windows::UI::Text::TextDecorations::None);
                    }
                }
                else if (dynamic_cast<xaml_docs::LineBreak^>(inlineItem) != nullptr)
                {
                    foundLineBreak = true;
                }
            }
            VERIFY_IS_TRUE(foundBoldRed);
            VERIFY_IS_TRUE(foundUnderStrike);
            VERIFY_IS_TRUE(foundLineBreak);

            auto para2 = safe_cast<xaml_docs::Paragraph^>(previewBlock->Blocks->GetAt(1));
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Right, para2->TextAlignment);
            VERIFY_IS_GREATER_THAN(para2->Inlines->Size, 0u);
            auto hyperlink = dynamic_cast<xaml_docs::Hyperlink^>(para2->Inlines->GetAt(0));
            VERIFY_IS_NOT_NULL(hyperlink);
            VERIFY_IS_NOT_NULL(hyperlink->NavigateUri);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"https://example.com/"), hyperlink->NavigateUri->AbsoluteUri);

            // 2) RichTextBlock -> second RichEditBox via CopyToDocument
            const int sourceLengthWithLink = sourceEdit->DocumentLength;
            previewBlock->CopyToDocument(targetEdit->Document);

            VERIFY_ARE_EQUAL(sourceLengthWithLink, targetEdit->DocumentLength);

            Platform::String^ sourceVisibleText = nullptr;
            Platform::String^ targetVisibleText = nullptr;
            sourceEdit->Document->GetText(Microsoft::UI::Text::TextGetOptions::NoHidden, &sourceVisibleText);
            targetEdit->Document->GetText(Microsoft::UI::Text::TextGetOptions::NoHidden, &targetVisibleText);
            VERIFY_ARE_EQUAL(sourceVisibleText, targetVisibleText);

            auto rtBold = targetEdit->Document->GetRange(0, 7);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, rtBold->CharacterFormat->Bold);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, rtBold->CharacterFormat->Italic);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Consolas"), rtBold->CharacterFormat->Name);
            VERIFY_IS_TRUE(std::abs(rtBold->CharacterFormat->Size - 18.0f) < 0.5f);
            VERIFY_ARE_EQUAL(200, rtBold->CharacterFormat->ForegroundColor.R);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Center, rtBold->ParagraphFormat->Alignment);

            auto rtDeco = targetEdit->Document->GetRange(8, 19);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::UnderlineType::Single, rtDeco->CharacterFormat->Underline);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, rtDeco->CharacterFormat->Strikethrough);

            auto rtLink = targetEdit->Document->GetRange(targetEdit->DocumentLength - 4, targetEdit->DocumentLength);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Right, rtLink->ParagraphFormat->Alignment);
            VERIFY_IS_TRUE(rtLink->Link != nullptr && std::wstring(rtLink->Link->Data()).find(L"https://example.com/") != std::wstring::npos);
        });
    }

    void RichEditBoxIntegrationTests::VerifyRangeBlockConversionAndReplacement()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ editBox = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            editBox = ref new xaml_controls::RichEditBox();
            editBox->Width = 400;
            loadedRegistration.Attach(editBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = editBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello World! End");
            auto worldRange = editBox->Document->GetRange(6, 11);
            worldRange->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::On;
            worldRange->CharacterFormat->ForegroundColor = Microsoft::UI::ColorHelper::FromArgb(255, 20, 90, 210);

            // Extract sub-range "World"
            auto subBlocks = editBox->GetRangeAsBlocks(6, 11);
            VERIFY_ARE_EQUAL(1u, subBlocks->Size);
            auto subPara = safe_cast<xaml_docs::Paragraph^>(subBlocks->GetAt(0));
            VERIFY_ARE_EQUAL(1u, subPara->Inlines->Size);
            auto subRun = safe_cast<xaml_docs::Run^>(subPara->Inlines->GetAt(0));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"World"), subRun->Text);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(subRun->FontWeight.Weight, 700);

            // Build nested <Paragraph><Bold><Italic><Run Foreground="Green">WinUI</Run></Italic></Bold></Paragraph>
            auto replacementBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            auto para = ref new xaml_docs::Paragraph();
            auto bold = ref new xaml_docs::Bold();
            auto italic = ref new xaml_docs::Italic();
            auto run = ref new xaml_docs::Run();
            run->Text = L"WinUI";
            run->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(255, 16, 140, 48));
            italic->Inlines->Append(run);
            bold->Inlines->Append(italic);
            para->Inlines->Append(bold);
            replacementBlocks->Append(para);

            editBox->ReplaceRangeWithBlocks(6, 11, replacementBlocks);

            Platform::String^ fullText = nullptr;
            editBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &fullText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Hello WinUI! End\r"), fullText);

            auto replacedRange = editBox->Document->GetRange(6, 11);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, replacedRange->CharacterFormat->Bold);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, replacedRange->CharacterFormat->Italic);
            VERIFY_ARE_EQUAL(16, replacedRange->CharacterFormat->ForegroundColor.R);
            VERIFY_ARE_EQUAL(140, replacedRange->CharacterFormat->ForegroundColor.G);
            VERIFY_ARE_EQUAL(48, replacedRange->CharacterFormat->ForegroundColor.B);

            // SetBlocks with empty vector clears document
            auto emptyBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            editBox->SetBlocks(emptyBlocks);
            VERIFY_ARE_EQUAL(0, editBox->DocumentLength);
            VERIFY_ARE_EQUAL(0u, editBox->GetBlocks()->Size);

            // Argument validation
            VERIFY_THROWS_WINRT(editBox->GetRangeAsBlocks(-1, 2), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(editBox->GetRangeAsBlocks(5, 3), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(editBox->ReplaceRangeWithBlocks(-1, 0, emptyBlocks), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(editBox->SetBlocks(nullptr), Platform::InvalidArgumentException^);
        });
    }

    void RichEditBoxIntegrationTests::VerifyCaretPositionAndGetPositionFromPoint()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ editBox = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            editBox = ref new xaml_controls::RichEditBox();
            editBox->Width = 400;
            editBox->Height = 120;
            loadedRegistration.Attach(editBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = editBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello WinUI 3");
            VERIFY_ARE_EQUAL(13, editBox->DocumentLength);

            editBox->CaretPosition = 5;
            VERIFY_ARE_EQUAL(5, editBox->CaretPosition);
            VERIFY_ARE_EQUAL(5, editBox->Document->Selection->StartPosition);
            VERIFY_ARE_EQUAL(5, editBox->Document->Selection->EndPosition);

            // Clamping beyond DocumentLength
            editBox->CaretPosition = 999;
            VERIFY_ARE_EQUAL(13, editBox->CaretPosition);

            // Negative caret position throws E_INVALIDARG
            VERIFY_THROWS_WINRT(editBox->CaretPosition = -1, Platform::InvalidArgumentException^);

            int startPos = editBox->GetPositionFromPoint(::Windows::Foundation::Point(0.0f, 0.0f));
            int endPos = editBox->GetPositionFromPoint(::Windows::Foundation::Point(380.0f, 100.0f));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(startPos, 0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(startPos, editBox->DocumentLength);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(endPos, startPos);
            VERIFY_IS_LESS_THAN_OR_EQUAL(endPos, editBox->DocumentLength);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::RichEditBox
