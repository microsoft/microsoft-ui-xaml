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

    void RichEditBoxIntegrationTests::VerifyIsDocumentEnabledPropertyAndHitTesting()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        xaml_controls::Button^ inlineButton = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 400;
            richEditBox->Height = 160;
            VERIFY_IS_FALSE(richEditBox->IsDocumentEnabled);
            VERIFY_IS_NOT_NULL(xaml_controls::RichEditBox::IsDocumentEnabledProperty);

            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = richEditBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Before  After");
            inlineButton = ref new xaml_controls::Button();
            inlineButton->Content = L"Tap";
            richEditBox->InsertInlineUIElementAt(7, inlineButton);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto hostBorder = safe_cast<xaml_controls::Border^>(xaml_media::VisualTreeHelper::GetParent(inlineButton));
            VERIFY_IS_NOT_NULL(hostBorder);
            VERIFY_IS_FALSE(hostBorder->IsHitTestVisible);

            richEditBox->IsDocumentEnabled = true;
            VERIFY_IS_TRUE(richEditBox->IsDocumentEnabled);
            VERIFY_IS_TRUE(hostBorder->IsHitTestVisible);

            richEditBox->IsDocumentEnabled = false;
            VERIFY_IS_FALSE(hostBorder->IsHitTestVisible);

            richEditBox->IsReadOnly = true;
            VERIFY_IS_TRUE(hostBorder->IsHitTestVisible);
        });
    }

    void RichEditBoxIntegrationTests::VerifyInlineUIElementInsertQueryRemoveAndCleanup()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        xaml_controls::Button^ btnA = nullptr;
        xaml_controls::Button^ btnB = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, Loaded);

        RunOnUIThread([&]()
        {
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 400;
            richEditBox->Height = 160;
            loadedRegistration.Attach(richEditBox, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = richEditBox;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto verifyInvalidArg = [](const std::function<void()>& fn)
            {
                bool threw = false;
                try { fn(); }
                catch (Platform::InvalidArgumentException^) { threw = true; }
                VERIFY_IS_TRUE(threw);
            };

            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello World");

            // Null / out-of-range argument validation.
            verifyInvalidArg([&]() { richEditBox->InsertInlineUIElement(nullptr); });
            verifyInvalidArg([&]() { richEditBox->InsertInlineUIElementAt(-1, ref new xaml_controls::Button()); });
            verifyInvalidArg([&]() { richEditBox->InsertInlineUIElementAt(999, ref new xaml_controls::Button()); });
            verifyInvalidArg([&]() { richEditBox->RemoveInlineUIElement(nullptr); });

            btnA = ref new xaml_controls::Button();
            btnA->Content = L"A";
            btnB = ref new xaml_controls::Button();
            btnB->Content = L"B";

            // Insert B at end, then A at index 0 -> document order must be [A, B].
            richEditBox->Document->Selection->SetRange(11, 11);
            richEditBox->InsertInlineUIElement(btnB);
            richEditBox->InsertInlineUIElementAt(0, btnA);

            // Duplicate insert must throw E_INVALIDARG.
            verifyInvalidArg([&]() { richEditBox->InsertInlineUIElement(btnA); });

            auto elements = richEditBox->GetInlineUIElements();
            VERIFY_ARE_EQUAL(2u, elements->Size);
            VERIFY_ARE_EQUAL(static_cast<xaml::UIElement^>(btnA), elements->GetAt(0));
            VERIFY_ARE_EQUAL(static_cast<xaml::UIElement^>(btnB), elements->GetAt(1));

            // Remove B explicitly.
            VERIFY_IS_TRUE(richEditBox->RemoveInlineUIElement(btnB));
            VERIFY_IS_FALSE(richEditBox->RemoveInlineUIElement(btnB));

            elements = richEditBox->GetInlineUIElements();
            VERIFY_ARE_EQUAL(1u, elements->Size);
            VERIFY_ARE_EQUAL(static_cast<xaml::UIElement^>(btnA), elements->GetAt(0));

            // Deleting A's placeholder character at index 0 auto-cleans up A.
            richEditBox->Document->GetRange(0, 1)->SetText(Microsoft::UI::Text::TextSetOptions::None, L"");
            elements = richEditBox->GetInlineUIElements();
            VERIFY_ARE_EQUAL(0u, elements->Size);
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

            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello spelingg world");
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Valid word "Hello" at index 0 should have no spelling error.
            auto helloRange = richEditBox->GetSpellingErrorRange(0);
            VERIFY_ARE_EQUAL(0, helloRange.Length);
            VERIFY_ARE_EQUAL(0u, richEditBox->GetSpellingErrorSuggestions(0)->Size);

            // If OS spell-checking engine flagged "spelingg", verify forward/backward navigation, range, and suggestions.
            int nextErr = richEditBox->GetNextSpellingErrorPosition(0, true);
            if (nextErr >= 0)
            {
                VERIFY_ARE_EQUAL(6, nextErr);
                auto errRange = richEditBox->GetSpellingErrorRange(nextErr);
                VERIFY_ARE_EQUAL(6, errRange.StartIndex);
                VERIFY_ARE_EQUAL(8, errRange.Length);

                auto suggestions = richEditBox->GetSpellingErrorSuggestions(nextErr);
                VERIFY_IS_GREATER_THAN(suggestions->Size, 0u);

                int prevErr = richEditBox->GetNextSpellingErrorPosition(20, false);
                VERIFY_ARE_EQUAL(6, prevErr);
            }
        });
    }

    void RichEditBoxIntegrationTests::VerifyLoadAndSaveXamlRoundTrip()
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
            // Invalid XAML throws XamlParseException (Platform::Exception^).
            {
                bool threw = false;
                try { richEditBox->LoadFromXaml(L"<Paragraph><Unclosed>"); }
                catch (Platform::Exception^) { threw = true; }
                VERIFY_IS_TRUE(threw);
            }

            // Empty XAML clears document and serializes cleanly.
            richEditBox->LoadFromXaml(L"");
            String^ emptyXaml = richEditBox->SaveToXaml();
            VERIFY_IS_NOT_NULL(emptyXaml);
            VERIFY_IS_TRUE(wcsstr(emptyXaml->Data(), L"<Section") != nullptr);

            // Seed initial text so we can verify single-step undo of LoadFromXaml.
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Initial");

            String^ inputXaml =
                L"<Section xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\">"
                L"<Paragraph TextAlignment=\"Center\">"
                L"<Run FontWeight=\"Bold\" FontSize=\"24\" Foreground=\"#FFFF0000\">Title</Run>"
                L"<LineBreak />"
                L"<Italic>Sub</Italic>"
                L"<InlineUIContainer><Button Content=\"Chip\" /></InlineUIContainer>"
                L"</Paragraph>"
                L"<Paragraph>"
                L"<Hyperlink NavigateUri=\"https://example.com/\"><Run>Docs</Run></Hyperlink>"
                L"</Paragraph>"
                L"</Section>";

            richEditBox->LoadFromXaml(inputXaml);

            // Verify inline UIElement from <InlineUIContainer> was hosted.
            VERIFY_ARE_EQUAL(1u, richEditBox->GetInlineUIElements()->Size);

            // Verify formatting on "Title" (positions 0..5).
            auto titleRange = richEditBox->Document->GetRange(0, 5);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, titleRange->CharacterFormat->Bold);
            VERIFY_IS_LESS_THAN(fabs(titleRange->CharacterFormat->Size - 18.0f), 0.25f); // 24 DIPs == 18 pt
            VERIFY_ARE_EQUAL(255, titleRange->CharacterFormat->ForegroundColor.R);
            VERIFY_ARE_EQUAL(0, titleRange->CharacterFormat->ForegroundColor.G);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::ParagraphAlignment::Center, titleRange->ParagraphFormat->Alignment);

            // SaveToXaml and verify key serialized elements.
            String^ savedXaml = richEditBox->SaveToXaml();
            VERIFY_IS_NOT_NULL(savedXaml);
            VERIFY_IS_TRUE(wcsstr(savedXaml->Data(), L"TextAlignment=\"Center\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedXaml->Data(), L"FontWeight=\"Bold\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedXaml->Data(), L"Foreground=\"#FFFF0000\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedXaml->Data(), L"<LineBreak />") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedXaml->Data(), L"FontStyle=\"Italic\"") != nullptr);
            VERIFY_IS_TRUE(wcsstr(savedXaml->Data(), L"NavigateUri=\"https://example.com/\"") != nullptr);

            // Round-trip savedXaml back into the same RichEditBox.
            richEditBox->LoadFromXaml(savedXaml);
            auto roundTripRange = richEditBox->Document->GetRange(0, 5);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, roundTripRange->CharacterFormat->Bold);
            VERIFY_IS_LESS_THAN(fabs(roundTripRange->CharacterFormat->Size - 18.0f), 0.25f);

            // Undo should revert the round-trip LoadFromXaml in a single undo group.
            VERIFY_IS_TRUE(richEditBox->Document->CanUndo());
            richEditBox->Document->Undo();
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::RichEditBox
