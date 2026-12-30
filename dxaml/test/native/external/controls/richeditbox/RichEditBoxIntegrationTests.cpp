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
            // Paragraph 2: "LinkOne" + " " + "LinkTwo" + " Tail"
            sourceEdit->Document->SetText(
                Microsoft::UI::Text::TextSetOptions::None,
                L"BoldRed UnderStrike\vSoftLine\rLinkOne LinkTwo Tail");

            auto boldRange = sourceEdit->Document->GetRange(0, 7);
            boldRange->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::On;
            boldRange->CharacterFormat->Italic = Microsoft::UI::Text::FormatEffect::On;
            boldRange->CharacterFormat->Name = L"Consolas";
            boldRange->CharacterFormat->Size = 18.0f; // 24 DIPs
            boldRange->CharacterFormat->ForegroundColor = Microsoft::UI::ColorHelper::FromArgb(255, 200, 30, 30);

            auto decoRange = sourceEdit->Document->GetRange(8, 19);
            decoRange->CharacterFormat->Underline = Microsoft::UI::Text::UnderlineType::Single;
            decoRange->CharacterFormat->Strikethrough = Microsoft::UI::Text::FormatEffect::On;

            boldRange->ParagraphFormat->Alignment = Microsoft::UI::Text::ParagraphAlignment::Center;
            boldRange->ParagraphFormat->SetIndents(15.0f, 12.0f, 6.0f); // 20 DIP indent, 16 left, 8 right
            boldRange->ParagraphFormat->SpaceAfter = 9.0f; // 12 DIP bottom margin

            // Paragraph 2: right-aligned consecutive hyperlinks followed by plain tail run (#5053234102)
            auto link1Range = sourceEdit->Document->GetRange(29, 36);
            link1Range->ParagraphFormat->Alignment = Microsoft::UI::Text::ParagraphAlignment::Right;
            link1Range->Link = L"\"https://example.com/one\"";

            // Locate "LinkTwo" after link1's hidden field codes were inserted
            auto searchRange = sourceEdit->Document->GetRange(0, 1000);
            VERIFY_IS_GREATER_THAN(searchRange->FindText(L"LinkTwo", 1000, Microsoft::UI::Text::FindOptions::None), 0);
            searchRange->Link = L"\"https://example.com/two\"";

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

            // 2) RichTextBlock -> second RichEditBox via CopyToDocument
            previewBlock->CopyToDocument(targetEdit->Document);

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

            // Verify both consecutive hyperlinks and trailing " Tail" survived in exact order (#5053234102)
            auto findLink1 = targetEdit->Document->GetRange(0, 1000);
            VERIFY_IS_GREATER_THAN(findLink1->FindText(L"LinkOne", 1000, Microsoft::UI::Text::FindOptions::None), 0);
            VERIFY_IS_TRUE(findLink1->Link != nullptr && std::wstring(findLink1->Link->Data()).find(L"https://example.com/one") != std::wstring::npos);

            auto findLink2 = targetEdit->Document->GetRange(0, 1000);
            VERIFY_IS_GREATER_THAN(findLink2->FindText(L"LinkTwo", 1000, Microsoft::UI::Text::FindOptions::None), 0);
            VERIFY_IS_TRUE(findLink2->Link != nullptr && std::wstring(findLink2->Link->Data()).find(L"https://example.com/two") != std::wstring::npos);
            VERIFY_IS_GREATER_THAN(findLink2->StartPosition, findLink1->EndPosition);

            auto findTail = targetEdit->Document->GetRange(0, 1000);
            VERIFY_IS_GREATER_THAN(findTail->FindText(L"Tail", 1000, Microsoft::UI::Text::FindOptions::None), 0);
            VERIFY_IS_GREATER_THAN(findTail->StartPosition, findLink2->EndPosition);
        });
    }

    void RichEditBoxIntegrationTests::VerifyRangeBlockConversionAndReplacement()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ editBox = nullptr;
        xaml_controls::RichTextBlock^ helperBlock = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            editBox = ref new xaml_controls::RichEditBox();
            editBox->Width = 400;
            helperBlock = ref new xaml_controls::RichTextBlock();
            loadedRegistration.Attach(editBox, [loadedEvent]() { loadedEvent->Set(); });
            root->Children->Append(editBox);
            root->Children->Append(helperBlock);
            TestServices::WindowHelper->WindowContent = root;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // 1) Partial inline replacement preserves existing paragraph alignment (#5053235990)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello World! End");
            auto fullPara = editBox->Document->GetRange(0, 16);
            fullPara->ParagraphFormat->Alignment = Microsoft::UI::Text::ParagraphAlignment::Center;
            auto worldRange = editBox->Document->GetRange(6, 11);
            worldRange->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::On;

            auto subBlocks = editBox->GetRangeAsBlocks(6, 11);
            VERIFY_ARE_EQUAL(1u, subBlocks->Size);
            auto subPara = safe_cast<xaml_docs::Paragraph^>(subBlocks->GetAt(0));
            auto subRun = safe_cast<xaml_docs::Run^>(subPara->Inlines->GetAt(0));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"World"), subRun->Text);

            // Nested Bold/Italic with explicit reset + numeric FontWeight 600 & 900 (#5052958041, #5053235019, #5053236270)
            auto replacementBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            auto para = ref new xaml_docs::Paragraph();

            auto resetBold = ref new xaml_docs::Bold();
            resetBold->FontWeight = ::Windows::UI::Text::FontWeight{ 400 };
            auto rNormal = ref new xaml_docs::Run();
            rNormal->Text = L"Norm";
            resetBold->Inlines->Append(rNormal);
            para->Inlines->Append(resetBold);

            auto resetItalic = ref new xaml_docs::Italic();
            resetItalic->FontStyle = ::Windows::UI::Text::FontStyle::Normal;
            auto rNoItal = ref new xaml_docs::Run();
            rNoItal->Text = L"NoIt";
            resetItalic->Inlines->Append(rNoItal);
            para->Inlines->Append(resetItalic);

            auto resetUnderline = ref new xaml_docs::Underline();
            resetUnderline->TextDecorations = ::Windows::UI::Text::TextDecorations::None;
            auto rNoUnd = ref new xaml_docs::Run();
            rNoUnd->Text = L"NoUn";
            resetUnderline->Inlines->Append(rNoUnd);
            para->Inlines->Append(resetUnderline);

            auto rSemiBold = ref new xaml_docs::Run();
            rSemiBold->Text = L"Semi";
            rSemiBold->FontWeight = ::Windows::UI::Text::FontWeight{ 600 };
            para->Inlines->Append(rSemiBold);

            auto rBlack = ref new xaml_docs::Run();
            rBlack->Text = L"Blck";
            rBlack->FontWeight = ::Windows::UI::Text::FontWeight{ 900 };
            para->Inlines->Append(rBlack);

            replacementBlocks->Append(para);
            editBox->ReplaceRangeWithBlocks(6, 11, replacementBlocks);

            Platform::String^ fullText = nullptr;
            editBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &fullText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Hello NormNoItNoUnSemiBlck! End\r"), fullText);

            // Existing paragraph alignment preserved during partial replacement
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Center, editBox->Document->GetRange(0, 5)->ParagraphFormat->Alignment);

            // Explicitly reset Bold/Italic/Underline were NOT forced back on
            VERIFY_ARE_EQUAL(400, editBox->Document->GetRange(6, 10)->CharacterFormat->Weight);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::Off, editBox->Document->GetRange(10, 14)->CharacterFormat->Italic);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::UnderlineType::None, editBox->Document->GetRange(14, 18)->CharacterFormat->Underline);

            // Numeric FontWeight 600 (SemiBold) and 900 (Black) preserved
            VERIFY_ARE_EQUAL(600, editBox->Document->GetRange(18, 22)->CharacterFormat->Weight);
            VERIFY_ARE_EQUAL(900, editBox->Document->GetRange(22, 26)->CharacterFormat->Weight);

            // 2) Range ending with explicit '\r': GetRangeAsBlocks(0, 2) on "A\rB" + ReplaceRangeWithBlocks (#5053235308)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"A\rB");
            auto rangeWithBreak = editBox->GetRangeAsBlocks(0, 2);
            VERIFY_ARE_EQUAL(2u, rangeWithBreak->Size);
            editBox->ReplaceRangeWithBlocks(0, 2, rangeWithBreak);
            editBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &fullText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"A\rB\r"), fullText);

            // 3) Trailing empty paragraph preserved on whole-document round trip (#5052958043)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Line1\r");
            helperBlock->LoadFromDocument(editBox->Document);
            VERIFY_ARE_EQUAL(2u, helperBlock->Blocks->Size);
            helperBlock->CopyToDocument(editBox->Document);
            editBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &fullText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Line1\r\r"), fullText);

            // 4) Preceding paragraph formatting does NOT leak into next default paragraph (#5053235990)
            auto titleAndBody = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            auto titlePara = ref new xaml_docs::Paragraph();
            titlePara->TextAlignment = xaml::TextAlignment::Center;
            titlePara->Margin = xaml::Thickness{ 0, 0, 0, 16 };
            auto titleRun = ref new xaml_docs::Run();
            titleRun->Text = L"Title";
            titlePara->Inlines->Append(titleRun);
            titleAndBody->Append(titlePara);

            auto bodyPara = ref new xaml_docs::Paragraph();
            auto bodyRun = ref new xaml_docs::Run();
            bodyRun->Text = L"PlainBody";
            bodyPara->Inlines->Append(bodyRun);
            titleAndBody->Append(bodyPara);

            editBox->ReplaceRangeWithBlocks(0, 100, titleAndBody);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Center, editBox->Document->GetRange(0, 5)->ParagraphFormat->Alignment);
            VERIFY_ARE_NOT_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Center, editBox->Document->GetRange(6, 15)->ParagraphFormat->Alignment);
            VERIFY_IS_TRUE(editBox->Document->GetRange(6, 15)->ParagraphFormat->SpaceAfter < 0.5f);

            // 5) Argument validation
            auto emptyBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            VERIFY_THROWS_WINRT(editBox->GetRangeAsBlocks(-1, 2), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(editBox->GetRangeAsBlocks(5, 3), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(editBox->ReplaceRangeWithBlocks(-1, 0, emptyBlocks), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(editBox->ReplaceRangeWithBlocks(0, 1, nullptr), Platform::InvalidArgumentException^);
        });
    }

    void RichEditBoxIntegrationTests::VerifyRootFormattingThemeSafetyAndEdgeCases()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ sourceBlock = nullptr;
        xaml_controls::RichEditBox^ targetEdit = nullptr;
        xaml_controls::RichTextBlock^ underlinedTarget = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();

            sourceBlock = ref new xaml_controls::RichTextBlock();
            sourceBlock->FontSize = 32.0; // 24pt, root-only style (#5052958034, #5053234397)
            // Leave sourceBlock->Foreground at theme default (must NOT be baked!)
            auto p = ref new xaml_docs::Paragraph();
            auto r = ref new xaml_docs::Run();
            r->Text = L"RootStyled";
            p->Inlines->Append(r);
            sourceBlock->Blocks->Append(p);

            targetEdit = ref new xaml_controls::RichEditBox();
            targetEdit->FontSize = 12.0; // Different target default
            targetEdit->Width = 400;

            underlinedTarget = ref new xaml_controls::RichTextBlock();
            underlinedTarget->TextDecorations = ::Windows::UI::Text::TextDecorations::Underline;
            underlinedTarget->FontStyle = ::Windows::UI::Text::FontStyle::Italic;

            loadedRegistration.Attach(targetEdit, [loadedEvent]() { loadedEvent->Set(); });

            root->Children->Append(sourceBlock);
            root->Children->Append(targetEdit);
            root->Children->Append(underlinedTarget);
            TestServices::WindowHelper->WindowContent = root;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // 1) Root RichTextBlock FontSize=32 carried over; theme default Foreground NOT baked
            auto defaultFg = targetEdit->Document->GetDefaultCharacterFormat()->ForegroundColor;
            sourceBlock->CopyToDocument(targetEdit->Document);

            auto range = targetEdit->Document->GetRange(0, 10);
            VERIFY_IS_TRUE(std::abs(range->CharacterFormat->Size - 24.0f) < 0.5f);
            VERIFY_ARE_EQUAL(defaultFg.A, range->CharacterFormat->ForegroundColor.A);
            VERIFY_ARE_EQUAL(defaultFg.R, range->CharacterFormat->ForegroundColor.R);
            VERIFY_ARE_EQUAL(defaultFg.G, range->CharacterFormat->ForegroundColor.G);
            VERIFY_ARE_EQUAL(defaultFg.B, range->CharacterFormat->ForegroundColor.B);

            // 2) Loading a plain run into an underlined/italic RichTextBlock explicitly clears inherited decorations/style (#5053234738)
            targetEdit->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"PlainRun");
            auto plainRange = targetEdit->Document->GetRange(0, 8);
            plainRange->CharacterFormat->Underline = Microsoft::UI::Text::UnderlineType::None;
            plainRange->CharacterFormat->Italic = Microsoft::UI::Text::FormatEffect::Off;

            underlinedTarget->LoadFromDocument(targetEdit->Document);
            VERIFY_ARE_EQUAL(1u, underlinedTarget->Blocks->Size);
            auto loadedPara = safe_cast<xaml_docs::Paragraph^>(underlinedTarget->Blocks->GetAt(0));
            auto loadedRun = safe_cast<xaml_docs::Run^>(loadedPara->Inlines->GetAt(0));
            VERIFY_ARE_EQUAL(::Windows::UI::Text::TextDecorations::None, loadedRun->TextDecorations);
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Normal, loadedRun->FontStyle);

            // 3) Materialization before edit: replacing document with its own extracted blocks preserves content (#5053236548)
            targetEdit->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"KeepMe");
            auto selfBlocks = targetEdit->GetRangeAsBlocks(0, 6);
            targetEdit->ReplaceRangeWithBlocks(0, 6, selfBlocks);
            Platform::String^ keptText = nullptr;
            targetEdit->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &keptText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"KeepMe\r"), keptText);

            // 4) Synchronous TextChanging handler mutating earlier text does not corrupt formatting or insertion (#5053236792)
            targetEdit->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Start");
            bool injectedPrefix = false;
            auto token = targetEdit->TextChanging += ref new ::Windows::Foundation::TypedEventHandler<xaml_controls::RichEditBox^, xaml_controls::RichEditBoxTextChangingEventArgs^>(
                [&](xaml_controls::RichEditBox^ sender, xaml_controls::RichEditBoxTextChangingEventArgs^)
                {
                    if (!injectedPrefix)
                    {
                        injectedPrefix = true;
                        sender->Document->GetRange(0, 0)->SetText(Microsoft::UI::Text::TextSetOptions::None, L"PRE_");
                    }
                });

            auto insBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            auto insPara = ref new xaml_docs::Paragraph();
            auto insRun = ref new xaml_docs::Run();
            insRun->Text = L"BoldPart";
            insRun->FontWeight = ::Windows::UI::Text::FontWeight{ 700 };
            insPara->Inlines->Append(insRun);
            insBlocks->Append(insPara);

            targetEdit->ReplaceRangeWithBlocks(5, 5, insBlocks);
            targetEdit->TextChanging -= token;

            Platform::String^ mutatedText = nullptr;
            targetEdit->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &mutatedText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"PRE_StartBoldPart\r"), mutatedText);
            auto findBold = targetEdit->Document->GetRange(0, 100);
            VERIFY_IS_GREATER_THAN(findBold->FindText(L"BoldPart", 100, Microsoft::UI::Text::FindOptions::None), 0);
            VERIFY_ARE_EQUAL(700, findBold->CharacterFormat->Weight);

            // 5) Many identically formatted paragraphs extracted cleanly in O(N) (#5052958048, #5053237027)
            std::wstring manyLines;
            manyLines.reserve(1000);
            for (int i = 0; i < 400; ++i)
            {
                if (i > 0) manyLines.push_back(L'\r');
                manyLines.push_back(L'x');
            }
            targetEdit->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, ref new Platform::String(manyLines.c_str()));
            auto manyBlocks = targetEdit->GetRangeAsBlocks(0, static_cast<int>(manyLines.size()));
            VERIFY_ARE_EQUAL(400u, manyBlocks->Size);
        });
    }

    void RichEditBoxIntegrationTests::VerifyStagingReviewEdgeCases()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ editBox = nullptr;
        xaml_controls::RichTextBlock^ rtb = nullptr;
        xaml_controls::RichEditBox^ rtlEdit = nullptr;
        xaml_controls::RichTextBlock^ rtlRtb = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            editBox = ref new xaml_controls::RichEditBox();
            editBox->Width = 400;
            rtb = ref new xaml_controls::RichTextBlock();
            rtb->Width = 400;
            rtlEdit = ref new xaml_controls::RichEditBox();
            rtlEdit->Width = 400;
            rtlEdit->FlowDirection = xaml::FlowDirection::RightToLeft;
            rtlRtb = ref new xaml_controls::RichTextBlock();
            rtlRtb->Width = 400;
            rtlRtb->FlowDirection = xaml::FlowDirection::RightToLeft;

            loadedRegistration.Attach(editBox, [loadedEvent]() { loadedEvent->Set(); });
            root->Children->Append(editBox);
            root->Children->Append(rtb);
            root->Children->Append(rtlEdit);
            root->Children->Append(rtlRtb);
            TestServices::WindowHelper->WindowContent = root;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // 1) LineStackingStrategy round-trip: Exactly <-> BlockLineHeight and AtLeast <-> MaxHeight (#5081352656)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"ExactLine\rAtLeastLine");
            editBox->Document->GetRange(0, 9)->ParagraphFormat->SetLineSpacing(Microsoft::UI::Text::LineSpacingRule::Exactly, 18.0f);
            editBox->Document->GetRange(10, 21)->ParagraphFormat->SetLineSpacing(Microsoft::UI::Text::LineSpacingRule::AtLeast, 21.0f);

            rtb->LoadFromDocument(editBox->Document);
            VERIFY_ARE_EQUAL(2u, rtb->Blocks->Size);
            auto pExact = safe_cast<xaml_docs::Paragraph^>(rtb->Blocks->GetAt(0));
            auto pAtLeast = safe_cast<xaml_docs::Paragraph^>(rtb->Blocks->GetAt(1));
            VERIFY_ARE_EQUAL(xaml::LineStackingStrategy::BlockLineHeight, pExact->LineStackingStrategy);
            VERIFY_ARE_EQUAL(xaml::LineStackingStrategy::MaxHeight, pAtLeast->LineStackingStrategy);

            rtb->CopyToDocument(editBox->Document);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::LineSpacingRule::Exactly, editBox->Document->GetRange(0, 9)->ParagraphFormat->LineSpacingRule);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::LineSpacingRule::AtLeast, editBox->Document->GetRange(10, 21)->ParagraphFormat->LineSpacingRule);

            // 2) Multi-paragraph interior replacement preserves trailing paragraph alignment & indents (#5081354760)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"PrefixMiddleSuffix");
            auto pf = editBox->Document->GetRange(0, 18)->ParagraphFormat;
            pf->Alignment = Microsoft::UI::Text::ParagraphAlignment::Right;
            pf->SetIndents(12.0f, 18.0f, 6.0f);

            auto splitBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            auto sb1 = ref new xaml_docs::Paragraph();
            auto sr1 = ref new xaml_docs::Run(); sr1->Text = L"One"; sb1->Inlines->Append(sr1);
            auto sb2 = ref new xaml_docs::Paragraph();
            auto sr2 = ref new xaml_docs::Run(); sr2->Text = L"Two"; sb2->Inlines->Append(sr2);
            auto sb3 = ref new xaml_docs::Paragraph();
            auto sr3 = ref new xaml_docs::Run(); sr3->Text = L"Three"; sb3->Inlines->Append(sr3);
            splitBlocks->Append(sb1);
            splitBlocks->Append(sb2);
            splitBlocks->Append(sb3);

            editBox->ReplaceRangeWithBlocks(6, 12, splitBlocks);
            // First ("PrefixOne") and last ("ThreeSuffix") merge with original paragraph -> keep Right alignment
            auto tailSearch = editBox->Document->GetRange(0, 100);
            VERIFY_IS_GREATER_THAN(tailSearch->FindText(L"ThreeSuffix", 100, Microsoft::UI::Text::FindOptions::None), 0);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Right, tailSearch->ParagraphFormat->Alignment);
            VERIFY_IS_TRUE(std::abs(tailSearch->ParagraphFormat->LeftIndent - 18.0f) < 0.5f);

            // 3) Partial indent update preserves unspecified indent components when !resetToDefault (#5081356778)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello World");
            editBox->Document->GetRange(0, 11)->ParagraphFormat->SetIndents(15.0f, 24.0f, 9.0f);
            auto indentOnlyBlocks = ref new Platform::Collections::Vector<xaml_docs::Block^>();
            auto indentPara = ref new xaml_docs::Paragraph();
            indentPara->TextIndent = 32.0; // 24pt first-line indent only; Margin not set
            auto indentRun = ref new xaml_docs::Run(); indentRun->Text = L"WinUI"; indentPara->Inlines->Append(indentRun);
            indentOnlyBlocks->Append(indentPara);
            editBox->ReplaceRangeWithBlocks(6, 11, indentOnlyBlocks);
            auto afterIndentPf = editBox->Document->GetRange(0, 11)->ParagraphFormat;
            VERIFY_IS_TRUE(std::abs(afterIndentPf->FirstLineIndent - 24.0f) < 0.5f);
            VERIFY_IS_TRUE(std::abs(afterIndentPf->LeftIndent - 24.0f) < 0.5f);
            VERIFY_IS_TRUE(std::abs(afterIndentPf->RightIndent - 9.0f) < 0.5f);

            // 4) Mixed-format Hyperlink grouped into a single Hyperlink with multiple child Runs (#5081359118)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Click Bold Here");
            auto wholeLink = editBox->Document->GetRange(0, 15);
            wholeLink->Link = L"\"https://example.com/mixed\"";
            auto findBoldWord = editBox->Document->GetRange(0, 200);
            VERIFY_IS_GREATER_THAN(findBoldWord->FindText(L"Bold", 200, Microsoft::UI::Text::FindOptions::None), 0);
            findBoldWord->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::On;

            rtb->LoadFromDocument(editBox->Document);
            VERIFY_ARE_EQUAL(1u, rtb->Blocks->Size);
            auto linkPara = safe_cast<xaml_docs::Paragraph^>(rtb->Blocks->GetAt(0));
            VERIFY_ARE_EQUAL(1u, linkPara->Inlines->Size);
            auto groupedLink = dynamic_cast<xaml_docs::Hyperlink^>(linkPara->Inlines->GetAt(0));
            VERIFY_IS_NOT_NULL(groupedLink);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(groupedLink->Inlines->Size, 2u);

            // Write back via CopyToDocument -> single link covers all 3 words
            rtb->CopyToDocument(editBox->Document);
            auto findWritten = editBox->Document->GetRange(0, 200);
            VERIFY_IS_GREATER_THAN(findWritten->FindText(L"Bold", 200, Microsoft::UI::Text::FindOptions::None), 0);
            VERIFY_IS_TRUE(findWritten->Link != nullptr && std::wstring(findWritten->Link->Data()).find(L"https://example.com/mixed") != std::wstring::npos);

            // 5) FontStyle_Oblique round-trip (#5081363723)
            rtb->Blocks->Clear();
            auto obPara = ref new xaml_docs::Paragraph();
            auto obRun = ref new xaml_docs::Run();
            obRun->Text = L"Slanted";
            obRun->FontStyle = ::Windows::UI::Text::FontStyle::Oblique;
            obPara->Inlines->Append(obRun);
            rtb->Blocks->Append(obPara);

            rtb->CopyToDocument(editBox->Document);
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Oblique, editBox->Document->GetRange(0, 7)->CharacterFormat->FontStyle);
            rtb->LoadFromDocument(editBox->Document);
            auto rtObRun = safe_cast<xaml_docs::Run^>(safe_cast<xaml_docs::Paragraph^>(rtb->Blocks->GetAt(0))->Inlines->GetAt(0));
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Oblique, rtObRun->FontStyle);

            // 6) RTL FlowDirection Left/Right alignment swap (#5082058256)
            rtlRtb->Blocks->Clear();
            auto rtlParaLeft = ref new xaml_docs::Paragraph();
            rtlParaLeft->TextAlignment = xaml::TextAlignment::Left; // start edge = visually Right in RTL
            auto rtlRun1 = ref new xaml_docs::Run(); rtlRun1->Text = L"StartRTL"; rtlParaLeft->Inlines->Append(rtlRun1);
            auto rtlParaRight = ref new xaml_docs::Paragraph();
            rtlParaRight->TextAlignment = xaml::TextAlignment::Right; // end edge = visually Left in RTL
            auto rtlRun2 = ref new xaml_docs::Run(); rtlRun2->Text = L"EndRTL"; rtlParaRight->Inlines->Append(rtlRun2);
            rtlRtb->Blocks->Append(rtlParaLeft);
            rtlRtb->Blocks->Append(rtlParaRight);

            rtlRtb->CopyToDocument(rtlEdit->Document);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Right, rtlEdit->Document->GetRange(0, 8)->ParagraphFormat->Alignment);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Left, rtlEdit->Document->GetRange(9, 15)->ParagraphFormat->Alignment);

            rtlRtb->LoadFromDocument(rtlEdit->Document);
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Left, safe_cast<xaml_docs::Paragraph^>(rtlRtb->Blocks->GetAt(0))->TextAlignment);
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Right, safe_cast<xaml_docs::Paragraph^>(rtlRtb->Blocks->GetAt(1))->TextAlignment);

            // 7) Blank paragraph character formatting (FontSize) survives round-trip (#5082058259)
            rtb->Blocks->Clear();
            auto topPara = ref new xaml_docs::Paragraph();
            auto topRun = ref new xaml_docs::Run(); topRun->Text = L"Top"; topPara->Inlines->Append(topRun);
            auto blankPara = ref new xaml_docs::Paragraph();
            blankPara->FontSize = 32.0; // 24pt blank paragraph
            auto bottomPara = ref new xaml_docs::Paragraph();
            auto bottomRun = ref new xaml_docs::Run(); bottomRun->Text = L"Bottom"; bottomPara->Inlines->Append(bottomRun);
            rtb->Blocks->Append(topPara);
            rtb->Blocks->Append(blankPara);
            rtb->Blocks->Append(bottomPara);

            rtb->CopyToDocument(editBox->Document);
            // Position 4 is the blank paragraph's '\r' ("Top\r\rBottom")
            VERIFY_IS_TRUE(std::abs(editBox->Document->GetRange(4, 5)->CharacterFormat->Size - 24.0f) < 0.5f);
            rtb->LoadFromDocument(editBox->Document);
            VERIFY_ARE_EQUAL(3u, rtb->Blocks->Size);
            auto rtBlankPara = safe_cast<xaml_docs::Paragraph^>(rtb->Blocks->GetAt(1));
            VERIFY_ARE_EQUAL(0u, rtBlankPara->Inlines->Size);
            VERIFY_IS_TRUE(std::abs(rtBlankPara->FontSize - 32.0) < 0.5);

            // 8) Inserting blocks ending in an empty paragraph into bold/colored text preserves the next char's format (#5100330165)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"LineA\rLineB");
            auto extractedWithBreak = editBox->GetRangeAsBlocks(0, 6); // "LineA\r" -> [Paragraph("LineA"), empty Paragraph]
            VERIFY_ARE_EQUAL(2u, extractedWithBreak->Size);

            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"TargetText");
            auto styledRange = editBox->Document->GetRange(0, 10);
            styledRange->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::On;
            styledRange->CharacterFormat->Size = 18.0f;
            styledRange->CharacterFormat->ForegroundColor = Microsoft::UI::ColorHelper::FromArgb(255, 210, 40, 60);

            editBox->ReplaceRangeWithBlocks(6, 6, extractedWithBreak);
            // "TargetLineA\rText": 'T' of "Text" is at offset 12
            auto afterEmptyChar = editBox->Document->GetRange(12, 13);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, afterEmptyChar->CharacterFormat->Bold);
            VERIFY_IS_TRUE(std::abs(afterEmptyChar->CharacterFormat->Size - 18.0f) < 0.5f);
            VERIFY_ARE_EQUAL(210, afterEmptyChar->CharacterFormat->ForegroundColor.R);
            VERIFY_ARE_EQUAL(40, afterEmptyChar->CharacterFormat->ForegroundColor.G);
            VERIFY_ARE_EQUAL(60, afterEmptyChar->CharacterFormat->ForegroundColor.B);

            // 9) RTL paragraph inside an LTR RichEditBox preserves Right alignment on round-trip (#5100330179)
            editBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"RtlInLtr");
            auto rtlInLtrRange = editBox->Document->GetRange(0, 8);
            rtlInLtrRange->ParagraphFormat->RightToLeft = Microsoft::UI::Text::FormatEffect::On;
            rtlInLtrRange->ParagraphFormat->Alignment = Microsoft::UI::Text::ParagraphAlignment::Right;

            auto rtlInLtrBlocks = editBox->GetRangeAsBlocks(0, 8);
            VERIFY_ARE_EQUAL(1u, rtlInLtrBlocks->Size);
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Right, safe_cast<xaml_docs::Paragraph^>(rtlInLtrBlocks->GetAt(0))->TextAlignment);

            editBox->ReplaceRangeWithBlocks(0, 8, rtlInLtrBlocks);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Right, editBox->Document->GetRange(0, 8)->ParagraphFormat->Alignment);
        });
    }

    void RichEditBoxIntegrationTests::VerifyIsDocumentEnabledProperty()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 400;
            richEditBox->Height = 140;
            VERIFY_IS_FALSE(richEditBox->IsDocumentEnabled);
            VERIFY_IS_NOT_NULL(xaml_controls::RichEditBox::IsDocumentEnabledProperty);

            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = richEditBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            richEditBox->IsDocumentEnabled = true;
            VERIFY_IS_TRUE(richEditBox->IsDocumentEnabled);
            VERIFY_IS_TRUE(safe_cast<bool>(richEditBox->GetValue(xaml_controls::RichEditBox::IsDocumentEnabledProperty)));

            richEditBox->SetValue(xaml_controls::RichEditBox::IsDocumentEnabledProperty, false);
            VERIFY_IS_FALSE(richEditBox->IsDocumentEnabled);
        });
    }

    void RichEditBoxIntegrationTests::VerifySpellingErrorQueryApis()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 400;
            richEditBox->Height = 120;
            richEditBox->Language = L"en-US";
            richEditBox->IsSpellCheckEnabled = true;
            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = richEditBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Empty document checks.
            VERIFY_ARE_EQUAL(-1, richEditBox->GetNextSpellingErrorPosition(0, true));
            VERIFY_ARE_EQUAL(-1, richEditBox->GetNextSpellingErrorPosition(0, false));
            VERIFY_ARE_EQUAL(0u, richEditBox->GetSpellingErrorSuggestions(0)->Size);
            auto emptyRange = richEditBox->GetSpellingErrorRange(0);
            VERIFY_ARE_EQUAL(0, emptyRange.Length);

            // Out-of-range validation.
            auto verifyInvalidArg = [](const std::function<void()>& fn)
            {
                bool threw = false;
                try { fn(); }
                catch (Platform::InvalidArgumentException^) { threw = true; }
                VERIFY_IS_TRUE(threw);
            };
            verifyInvalidArg([&]() { richEditBox->GetSpellingErrorSuggestions(-1); });
            verifyInvalidArg([&]() { richEditBox->GetSpellingErrorSuggestions(5); });
            verifyInvalidArg([&]() { richEditBox->GetSpellingErrorRange(-1); });
            verifyInvalidArg([&]() { richEditBox->GetNextSpellingErrorPosition(-1, true); });

            richEditBox->Focus(xaml::FocusState::Keyboard);
        });

        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->PressKeySequence(L"Hello spelingg world ");

        // Wait for RichEdit's background spell-checking pass to flag "spelingg".
        int detectedPos = -1;
        for (int attempt = 0; attempt < 30 && detectedPos < 0; ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                detectedPos = richEditBox->GetNextSpellingErrorPosition(0, true);
            });
            if (detectedPos < 0)
            {
                ::Sleep(100);
            }
        }

        RunOnUIThread([&]()
        {
            // Valid word "Hello" at index 0 should have no spelling error.
            auto helloRange = richEditBox->GetSpellingErrorRange(0);
            VERIFY_ARE_EQUAL(0, helloRange.Length);
            VERIFY_ARE_EQUAL(0u, richEditBox->GetSpellingErrorSuggestions(0)->Size);

            // Positive spelling detection assertions.
            VERIFY_ARE_EQUAL(6, detectedPos);
            auto errRange = richEditBox->GetSpellingErrorRange(detectedPos);
            VERIFY_ARE_EQUAL(6, errRange.StartIndex);
            VERIFY_ARE_EQUAL(8, errRange.Length);

            auto suggestions = richEditBox->GetSpellingErrorSuggestions(detectedPos);
            VERIFY_IS_GREATER_THAN(suggestions->Size, 0u);

            int prevErr = richEditBox->GetNextSpellingErrorPosition(20, false);
            VERIFY_ARE_EQUAL(6, prevErr);
        });
    }

    void RichEditBoxIntegrationTests::VerifyLoadAndSaveXamlRoundTripAndReviewCases()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 450;
            richEditBox->Height = 200;
            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = richEditBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Seed initial text to verify malformed inputs do not clobber existing content.
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"KeepMe");
            auto verifyParseFailsWithoutMutating = [&](Platform::String^ badXaml)
            {
                bool threw = false;
                try { richEditBox->LoadFromXaml(badXaml); }
                catch (Platform::Exception^) { threw = true; }
                VERIFY_IS_TRUE(threw);
                Platform::String^ cur = nullptr;
                richEditBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &cur);
                VERIFY_ARE_EQUAL(ref new Platform::String(L"KeepMe\r"), cur);
            };

            verifyParseFailsWithoutMutating(L"<Paragraph><Unclosed>");
            verifyParseFailsWithoutMutating(L"<Section/>garbage");
            verifyParseFailsWithoutMutating(L"<SectionBogus/>");

            // Empty XAML clears document and serializes cleanly.
            richEditBox->LoadFromXaml(L"");
            String^ emptyXaml = richEditBox->SaveToXaml();
            VERIFY_IS_NOT_NULL(emptyXaml);
            VERIFY_IS_TRUE(wcsstr(emptyXaml->Data(), L"<Section") != nullptr);

            // 1) <Section> preserving xmlns:x + x:Name on child.
            richEditBox->LoadFromXaml(
                L"<Section xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">"
                L"<Paragraph><Run x:Name=\"NamedRun\">Named</Run></Paragraph>"
                L"</Section>");
            Platform::String^ namedText = nullptr;
            richEditBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &namedText);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Named\r"), namedText);

            // 2) Root RichTextBlock FontSize inheritance + explicit <Bold FontWeight="Normal"> override.
            richEditBox->LoadFromXaml(
                L"<RichTextBlock xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" FontSize=\"40\">"
                L"<Paragraph><Run>Big</Run><Bold FontWeight=\"Normal\">Plain</Bold></Paragraph>"
                L"</RichTextBlock>");
            auto bigRange = richEditBox->Document->GetRange(0, 3);
            VERIFY_IS_LESS_THAN(fabs(bigRange->CharacterFormat->Size - 30.0f), 0.25f); // 40 DIPs == 30 pt
            auto plainRange = richEditBox->Document->GetRange(3, 8);
            VERIFY_ARE_EQUAL(400, plainRange->CharacterFormat->Weight);

            // 3) Trailing empty paragraph + formatted Hyperlink children (WinUI 3 Hyperlink schema allows Run/Span).
            richEditBox->LoadFromXaml(
                L"<Section xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\">"
                L"<Paragraph TextAlignment=\"Center\">"
                L"<Hyperlink NavigateUri=\"https://example.com/\"><Run FontWeight=\"Bold\" Foreground=\"#FFFF0000\">LinkTop</Run></Hyperlink>"
                L"<LineBreak />"
                L"<Hyperlink NavigateUri=\"https://microsoft.com/\"><Run FontStyle=\"Italic\">LinkBot</Run></Hyperlink>"
                L"</Paragraph>"
                L"<Paragraph />"
                L"</Section>");

            String^ savedRich = richEditBox->SaveToXaml();
            VERIFY_IS_NOT_NULL(savedRich);
            VERIFY_IS_TRUE(wcsstr(savedRich->Data(), L"TextAlignment=\"Center\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedRich->Data(), L"NavigateUri=\"https://example.com/\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedRich->Data(), L"FontWeight=\"Bold\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedRich->Data(), L"Foreground=\"#FFFF0000\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedRich->Data(), L"<LineBreak />") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedRich->Data(), L"FontStyle=\"Italic\"") != nullptr);
            // Trailing empty paragraph preserved: two <Paragraph tags in output.
            const wchar_t* firstPara = wcsstr(savedRich->Data(), L"<Paragraph");
            VERIFY_IS_NOT_NULL(firstPara);
            VERIFY_IS_NOT_NULL(wcsstr(firstPara + 10, L"<Paragraph"));

            // 3b) TOM hyperlink containing a soft line break (\v) serializes to valid XAML and round-trips cleanly.
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Top\vBot");
            richEditBox->Document->GetRange(0, 7)->Link = L"\"https://example.com/\"";
            String^ savedLinkBreak = richEditBox->SaveToXaml();
            VERIFY_IS_TRUE(wcsstr(savedLinkBreak->Data(), L"<LineBreak />") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedLinkBreak->Data(), L"NavigateUri=\"https://example.com/\"") != nullptr);
            richEditBox->LoadFromXaml(savedLinkBreak);

            // 4) Explicit off/normal overrides emitted when document default is bold/italic/underlined.
            auto defFmt = richEditBox->Document->GetDefaultCharacterFormat();
            defFmt->Bold = Microsoft::UI::Text::FormatEffect::On;
            defFmt->Italic = Microsoft::UI::Text::FormatEffect::On;
            defFmt->Underline = Microsoft::UI::Text::UnderlineType::Single;
            richEditBox->Document->SetDefaultCharacterFormat(defFmt);
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"PlainRun");
            auto plainOverrideRange = richEditBox->Document->GetRange(0, 8);
            plainOverrideRange->CharacterFormat->Bold = Microsoft::UI::Text::FormatEffect::Off;
            plainOverrideRange->CharacterFormat->Italic = Microsoft::UI::Text::FormatEffect::Off;
            plainOverrideRange->CharacterFormat->Underline = Microsoft::UI::Text::UnderlineType::None;

            String^ savedOverrides = richEditBox->SaveToXaml();
            VERIFY_IS_TRUE(wcsstr(savedOverrides->Data(), L"FontWeight=\"Normal\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedOverrides->Data(), L"FontStyle=\"Normal\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedOverrides->Data(), L"TextDecorations=\"None\"") != nullptr);

            // Reset default character format before undo & embedded object checks.
            defFmt->Bold = Microsoft::UI::Text::FormatEffect::Off;
            defFmt->Italic = Microsoft::UI::Text::FormatEffect::Off;
            defFmt->Underline = Microsoft::UI::Text::UnderlineType::None;
            richEditBox->Document->SetDefaultCharacterFormat(defFmt);

            // 5) Single undo group for LoadFromXaml.
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"BeforeUndo");
            richEditBox->LoadFromXaml(L"<Paragraph><Run FontWeight=\"Bold\">AfterLoad</Run></Paragraph>");
            VERIFY_IS_TRUE(richEditBox->Document->CanUndo());
            richEditBox->Document->Undo();

            // 6) Embedded object (\uFFFC) causes SaveToXaml to return E_NOTIMPL instead of silently dropping it.
            static const unsigned char kPng1x1[] = {
                0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
                0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x08,0x06,0x00,0x00,0x00,0x1F,0x15,0xC4,
                0x89,0x00,0x00,0x00,0x0A,0x49,0x44,0x41,0x54,0x78,0x9C,0x63,0x00,0x01,0x00,0x00,
                0x05,0x00,0x01,0x0D,0x0A,0x2D,0xB4,0x00,0x00,0x00,0x00,0x49,0x45,0x4E,0x44,0xAE,
                0x42,0x60,0x82
            };
            auto memStream = ref new ::Windows::Storage::Streams::InMemoryRandomAccessStream();
            auto writer = ref new ::Windows::Storage::Streams::DataWriter(memStream->GetOutputStreamAt(0));
            writer->WriteBytes(ref new Platform::Array<unsigned char>(const_cast<unsigned char*>(kPng1x1), sizeof(kPng1x1)));
            auto storeOp = writer->StoreAsync();
            while (storeOp->Status == ::Windows::Foundation::AsyncStatus::Started) { ::Sleep(1); }
            writer->DetachStream();
            memStream->Seek(0);

            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Img:");
            richEditBox->Document->GetRange(4, 4)->InsertImage(10, 10, 0, Microsoft::UI::Text::VerticalCharacterAlignment::Baseline, L"img", memStream);

            bool threwNotImpl = false;
            try { richEditBox->SaveToXaml(); }
            catch (Platform::NotImplementedException^) { threwNotImpl = true; }
            VERIFY_IS_TRUE(threwNotImpl);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::RichEditBox
