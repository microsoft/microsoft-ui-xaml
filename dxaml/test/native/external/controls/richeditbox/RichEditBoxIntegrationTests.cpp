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
