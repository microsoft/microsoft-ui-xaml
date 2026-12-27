// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichTextBlockOverflowPointerIntegrationTests.h"
#include "RichTextBlockOverflowTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace std::chrono_literals;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    namespace
    {
        using RichTextBlockOverflowTestHelpers::AppendParagraph;
        using RichTextBlockOverflowTestHelpers::CreateOneLineRichTextBlock;
        using RichTextBlockOverflowTestHelpers::CreateRun;
        using RichTextBlockOverflowTestHelpers::CreateTopLeftPanel;
        using RichTextBlockOverflowTestHelpers::LinkOverflow;

        // A one-line RichTextBlock with the paragraph 'first line'; the following paragraphs flow into 'overflow', which
        // has room for two lines.
        xaml_controls::RichTextBlock^ CreateLinkedRichTextBlock(xaml_controls::RichTextBlockOverflow^ overflow)
        {
            auto richTextBlock = CreateOneLineRichTextBlock();
            LinkOverflow(richTextBlock, overflow, 60);
            AppendParagraph(richTextBlock, L"first line");
            return richTextBlock;
        }

        // A 600 px wide top-left panel with a white background.
        xaml_controls::StackPanel^ CreateWhiteTopLeftPanel()
        {
            auto panel = CreateTopLeftPanel();
            panel->Width = 600;
            panel->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            return panel;
        }

        // Window point inside the character at 'offset' of a text element: 'fraction' of the way from its leading to its
        // trailing edge, vertically centered on its line.
        wf::Point CharacterPoint(xaml_docs::TextElement^ element, int offset, float fraction)
        {
            wf::Point point{};
            RunOnUIThread([&]()
            {
                auto leading = element->ContentStart->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward);
                auto trailing = element->ContentStart->GetPositionAtOffset(offset + 1, xaml_docs::LogicalDirection::Forward);
                const wf::Rect a = leading->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
                const wf::Rect b = trailing->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
                const wf::Point local(a.X + (b.X - a.X) * fraction, a.Y + a.Height / 2);
                point = leading->VisualParent->TransformToVisual(nullptr)->TransformPoint(local);
            });
            return point;
        }

        // Polls a UI-thread predicate for up to 5 seconds.
        template <typename TPredicate>
        bool WaitForUIState(TPredicate&& predicate)
        {
            const auto deadline = std::chrono::steady_clock::now() + 5s;
            for (;;)
            {
                bool satisfied = false;
                RunOnUIThread([&]() { satisfied = predicate(); });
                if (satisfied)
                {
                    return true;
                }
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
                if (remaining <= 0)
                {
                    return false;
                }
                Sleep(static_cast<DWORD>((std::min)(remaining, 50LL)));
            }
        }

        bool IsColor(xaml_docs::Hyperlink^ hyperlink, ::Windows::UI::Color expected)
        {
            auto brush = dynamic_cast<xaml_media::SolidColorBrush^>(hyperlink->Foreground);
            return brush != nullptr && brush->Color.A == expected.A && brush->Color.R == expected.R && brush->Color.G == expected.G && brush->Color.B == expected.B;
        }

        struct PointerCounts
        {
            std::atomic<int> released{ 0 };
            std::atomic<int> tapped{ 0 };
            std::atomic<int> doubleTapped{ 0 };
            std::atomic<int> contextRequested{ 0 };
            std::atomic<int> rightTapped{ 0 };
            std::atomic<int> clicks{ 0 };
            std::atomic<int> replacementClicks{ 0 };
        };
    }

    bool RichTextBlockOverflowPointerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichTextBlockOverflowPointerIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichTextBlockOverflowPointerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches an overflow that leaves the previously hovered hyperlink in its pointer-over colour when the mouse moves
    // on to plain text of the same overflow or when the content moves away under the still mouse and the button is
    // released over plain text, a plain-text click that is treated as a hyperlink click, and a hyperlink
    // under the mouse that never gets its pointer-over colour because no pointer move follows the content change, a middle
    // click treated as a hyperlink click, and a replacement hyperlink that cannot be clicked.
    void RichTextBlockOverflowPointerIntegrationTests::VerifyOverflowHyperlinkHoverResetsWhenPointerMovesToPlainText()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        auto parkMouse = wil::scope_exit([]()
        {
            try { TestServices::InputHelper->MoveMouse(wf::Point(0, 0)); } catch (...) {}
        });

        const ::Windows::UI::Color normal = Microsoft::UI::Colors::Blue;
        const ::Windows::UI::Color pointerOver = Microsoft::UI::Colors::Lime;

        auto counts = std::make_shared<PointerCounts>();
        xaml::ResourceDictionary^ dictionary = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_docs::Paragraph^ paragraph = nullptr;
        xaml_docs::Hyperlink^ hyperlink = nullptr;
        xaml_docs::Hyperlink^ replacement = nullptr;
        xaml_docs::Run^ beforeRun = nullptr;
        xaml_docs::Run^ afterRun = nullptr;
        xaml_input::PointerEventHandler^ releasedHandler = nullptr;
        auto clickRegistration = CreateSafeEventRegistration(xaml_docs::Hyperlink, Click);
        auto replacementClickRegistration = CreateSafeEventRegistration(xaml_docs::Hyperlink, Click);
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    // The merged dictionary is removed first and every registration is detached only if it was attached, so an
                    // early failure cannot skip the rest of this cleanup.
                    if (dictionary)
                    {
                        unsigned int index = 0;
                        if (xaml::Application::Current->Resources->MergedDictionaries->IndexOf(dictionary, &index))
                        {
                            xaml::Application::Current->Resources->MergedDictionaries->RemoveAt(index);
                        }
                    }
                    if (overflow && releasedHandler)
                    {
                        overflow->RemoveHandler(xaml::UIElement::PointerReleasedEvent, releasedHandler);
                    }
                    if (clickRegistration.IsAttached())
                    {
                        clickRegistration.Detach();
                    }
                    if (replacementClickRegistration.IsAttached())
                    {
                        replacementClickRegistration.Detach();
                    }
                    dictionary = nullptr;
                    overflow = nullptr;
                    paragraph = nullptr;
                    hyperlink = nullptr;
                    replacement = nullptr;
                    beforeRun = nullptr;
                    afterRun = nullptr;
                    releasedHandler = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            dictionary = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<SolidColorBrush x:Key='HyperlinkForeground' Color='#FF0000FF'/>"
                L"<SolidColorBrush x:Key='HyperlinkForegroundPointerOver' Color='#FF00FF00'/>"
                L"<SolidColorBrush x:Key='HyperlinkForegroundPressed' Color='#FFFF0000'/>"
                L"</ResourceDictionary>"));
            xaml::Application::Current->Resources->MergedDictionaries->Append(dictionary);

            overflow = ref new xaml_controls::RichTextBlockOverflow();
            auto richTextBlock = CreateLinkedRichTextBlock(overflow);
            richTextBlock->IsTextSelectionEnabled = false;
            hyperlink = ref new xaml_docs::Hyperlink();
            hyperlink->Inlines->Append(CreateRun(L"link"));
            afterRun = CreateRun(L" more plain");
            paragraph = ref new xaml_docs::Paragraph();
            beforeRun = CreateRun(L"plain text ");
            paragraph->Inlines->Append(beforeRun);
            paragraph->Inlines->Append(hyperlink);
            paragraph->Inlines->Append(afterRun);
            richTextBlock->Blocks->Append(paragraph);

            auto root = CreateWhiteTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            TestServices::WindowHelper->WindowContent = root;

            releasedHandler = ref new xaml_input::PointerEventHandler([counts](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { counts->released++; });
            overflow->AddHandler(xaml::UIElement::PointerReleasedEvent, releasedHandler, true);
            clickRegistration.Attach(hyperlink, [counts]() { counts->clicks++; });
        });
        TestServices::WindowHelper->WaitForIdle();

        bool linkInOverflow = false;
        bool initiallyNormal = false;
        RunOnUIThread([&]()
        {
            linkInOverflow = ControlHelper::AreSameObject(hyperlink->ContentStart->VisualParent, overflow);
            initiallyNormal = IsColor(hyperlink, normal);
        });
        VERIFY_IS_TRUE(linkInOverflow, L"The hyperlink is shown by the overflow");
        VERIFY_IS_TRUE(initiallyNormal);

        const wf::Point linkPoint = CharacterPoint(hyperlink, 1, 0.5f);
        const wf::Point plainPoint = CharacterPoint(afterRun, 6, 0.5f);

        LOG_OUTPUT(L"Hover the hyperlink, then move on to plain text of the same overflow.");
        TestServices::InputHelper->MoveMouse(linkPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return IsColor(hyperlink, pointerOver); }), L"The hovered hyperlink shows its pointer-over foreground");
        TestServices::InputHelper->MoveMouse(plainPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return IsColor(hyperlink, normal); }), L"The hyperlink is normal again once the mouse is over plain text");

        LOG_OUTPUT(L"Hover the hyperlink, move the content away under the still mouse, then left-click there.");
        TestServices::InputHelper->MoveMouse(linkPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return IsColor(hyperlink, pointerOver); }), L"The hovered hyperlink shows its pointer-over foreground again");
        // A left padding of the distance between 't' of 'text' and the hovered 'i' of 'link' puts plain text under the
        // mouse.
        const double shift = linkPoint.X - CharacterPoint(beforeRun, 6, 0.5f).X;
        VERIFY_IS_GREATER_THAN(shift, 20.0, L"The hyperlink is right of the plain text");
        RunOnUIThread([&]() { overflow->Padding = xaml::ThicknessHelper::FromLengths(shift, 0, 0, 0); });
        TestServices::WindowHelper->WaitForIdle();
        bool linkUnderMouse = true;
        bool stillPointerOver = false;
        RunOnUIThread([&]()
        {
            const wf::Rect start = hyperlink->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            const wf::Rect end = hyperlink->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            const wf::Point local = overflow->TransformToVisual(nullptr)->Inverse->TransformPoint(linkPoint);
            linkUnderMouse = local.X > start.X && local.X < end.X && local.Y > start.Y && local.Y < start.Y + start.Height;
            stillPointerOver = IsColor(hyperlink, pointerOver);
            LOG_OUTPUT(L"Shifted hyperlink %f..%f at %f; mouse at %f,%f; pointer-over %d", start.X, end.X, start.Y, local.X, local.Y, stillPointerOver ? 1 : 0);
        });
        VERIFY_IS_FALSE(linkUnderMouse, L"The hyperlink moved away from the mouse");
        // Whether a layout change alone re-evaluates the hovered hyperlink is not a public contract, so it is only a
        // precondition for telling the release-driven reset apart: when the hyperlink is already normal, log a warning and
        // rely on the checks after the release below.
        if (!stillPointerOver)
        {
            WEX::Logging::Log::Warning(L"Conditional sub-check skipped: the hyperlink already left its pointer-over foreground after the layout change, so the release-driven reset cannot be distinguished in this run (the checks after the release still run).");
        }
        int releasedBefore = counts->released.load();
        bool leftReleased = false;
        auto releaseLeft = wil::scope_exit([&]()
        {
            if (!leftReleased)
            {
                try { TestServices::InputHelper->MouseButtonUp(linkPoint, MouseButton::Left); } catch (...) {}
            }
        });
        TestServices::InputHelper->MouseButtonDown(linkPoint, MouseButton::Left);
        TestServices::InputHelper->MouseButtonUp(linkPoint, MouseButton::Left);
        leftReleased = true;
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->released.load() > releasedBefore; }), L"The overflow received the release over plain text");
        TestServices::WindowHelper->WaitForIdle();
        bool normalAfterRelease = false;
        RunOnUIThread([&]() { normalAfterRelease = IsColor(hyperlink, normal); });
        VERIFY_IS_TRUE(normalAfterRelease, L"The hyperlink the mouse no longer covers is normal after the release over plain text");
        VERIFY_ARE_EQUAL(0, counts->clicks.load(), L"A release over plain text is not a hyperlink click");
        RunOnUIThread([&]() { overflow->Padding = xaml::ThicknessHelper::FromLengths(0, 0, 0, 0); });
        TestServices::WindowHelper->WaitForIdle();
        Sleep(::GetDoubleClickTime() + 200);

        LOG_OUTPUT(L"Click the plain text, then the hyperlink.");
        releasedBefore = counts->released.load();
        TestServices::InputHelper->LeftMouseClick(plainPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->released.load() > releasedBefore; }), L"The overflow received the release over plain text");
        TestServices::WindowHelper->WaitForIdle();
        bool stillNormal = false;
        RunOnUIThread([&]() { stillNormal = IsColor(hyperlink, normal); });
        VERIFY_IS_TRUE(stillNormal);
        VERIFY_ARE_EQUAL(0, counts->clicks.load(), L"A click on plain text is not a hyperlink click");

        TestServices::InputHelper->LeftMouseClick(linkPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->clicks.load() > 0; }), L"A click on the hyperlink raises Click");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, counts->clicks.load());

        LOG_OUTPUT(L"Replace the hovered hyperlink with an equal one while the mouse stays still, then middle-click.");
        RunOnUIThread([&]()
        {
            replacement = ref new xaml_docs::Hyperlink();
            replacement->Inlines->Append(CreateRun(L"link"));
            replacementClickRegistration.Attach(replacement, [counts]() { counts->replacementClicks++; });
            paragraph->Inlines->RemoveAt(1);
            paragraph->Inlines->InsertAt(1, replacement);
        });
        TestServices::WindowHelper->WaitForIdle();
        bool replacementUnderMouse = false;
        bool replacementNormal = false;
        RunOnUIThread([&]()
        {
            const wf::Rect start = replacement->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            const wf::Rect end = replacement->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            const wf::Point local = overflow->TransformToVisual(nullptr)->Inverse->TransformPoint(linkPoint);
            replacementUnderMouse = local.X > start.X && local.X < end.X && local.Y > start.Y && local.Y < start.Y + start.Height;
            replacementNormal = IsColor(replacement, normal);
            LOG_OUTPUT(L"Replacement %f..%f at %f; mouse at %f,%f; replacement normal %d", start.X, end.X, start.Y, local.X, local.Y, replacementNormal ? 1 : 0);
        });
        VERIFY_IS_TRUE(replacementUnderMouse, L"The replacement hyperlink is under the mouse");
        // Whether a hyperlink swapped in under a still mouse shows its normal foreground before any pointer input is not a
        // public contract, so it is only a precondition for telling the release-driven update apart: when the platform has
        // already applied the pointer-over foreground, log a warning and rely on the checks after the release below.
        if (!replacementNormal)
        {
            WEX::Logging::Log::Warning(L"Conditional sub-check skipped: the replacement hyperlink already shows its pointer-over foreground before the middle-button release, so the release-driven pointer-over update cannot be distinguished in this run (the checks after the release still run).");
        }

        releasedBefore = counts->released.load();
        bool middleReleased = false;
        auto releaseMiddle = wil::scope_exit([&]()
        {
            if (!middleReleased)
            {
                try { TestServices::InputHelper->MouseButtonUp(linkPoint, MouseButton::Middle); } catch (...) {}
            }
        });
        TestServices::InputHelper->MouseButtonDown(linkPoint, MouseButton::Middle);
        TestServices::InputHelper->MouseButtonUp(linkPoint, MouseButton::Middle);
        middleReleased = true;
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->released.load() > releasedBefore; }), L"The overflow received the middle-button release");
        TestServices::WindowHelper->WaitForIdle();
        bool replacementPointerOver = false;
        RunOnUIThread([&]() { replacementPointerOver = IsColor(replacement, pointerOver); });
        VERIFY_IS_TRUE(replacementPointerOver, L"The hyperlink under the mouse shows its pointer-over foreground");
        VERIFY_ARE_EQUAL(0, counts->replacementClicks.load(), L"A middle-button click does not click the hyperlink");

        LOG_OUTPUT(L"After the double-click time, left-click the replacement hyperlink at the same position.");
        Sleep(::GetDoubleClickTime() + 200);
        TestServices::InputHelper->LeftMouseClick(linkPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->replacementClicks.load() > 0; }), L"A left click on the replacement hyperlink raises Click");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, counts->replacementClicks.load());
        VERIFY_ARE_EQUAL(1, counts->clicks.load(), L"The removed hyperlink is not clicked");
    }

    // Catches an overflow that does not forward double taps or taps to the RichTextBlock's selection (no word
    // selection, the selection not collapsing), a context flyout lookup on an overflow without a source that opens
    // something, a linked overflow that does not fall back to its RichTextBlock's context flyout, and a rect hit test of
    // the overflow that always (or never) hits.
    void RichTextBlockOverflowPointerIntegrationTests::VerifyOverflowMouseSelectionContextAndRectHitTesting()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        auto parkMouse = wil::scope_exit([]()
        {
            try { TestServices::InputHelper->MoveMouse(wf::Point(0, 0)); } catch (...) {}
        });

        auto counts = std::make_shared<PointerCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ standalone = nullptr;
        xaml_docs::Run^ words = nullptr;
        xaml_input::TappedEventHandler^ tappedHandler = nullptr;
        xaml_input::DoubleTappedEventHandler^ doubleTappedHandler = nullptr;
        xaml_input::RightTappedEventHandler^ rightTappedHandler = nullptr;
        auto contextRegistration = CreateSafeEventRegistration(xaml_controls::RichTextBlockOverflow, ContextRequested);
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (contextRegistration.IsAttached())
                    {
                        contextRegistration.Detach();
                    }
                    if (richTextBlock && richTextBlock->ContextFlyout)
                    {
                        richTextBlock->ContextFlyout->Hide();
                    }
                    if (overflow && tappedHandler)
                    {
                        overflow->RemoveHandler(xaml::UIElement::TappedEvent, tappedHandler);
                    }
                    if (overflow && doubleTappedHandler)
                    {
                        overflow->RemoveHandler(xaml::UIElement::DoubleTappedEvent, doubleTappedHandler);
                    }
                    if (overflow && rightTappedHandler)
                    {
                        overflow->RemoveHandler(xaml::UIElement::RightTappedEvent, rightTappedHandler);
                    }
                    root = nullptr;
                    richTextBlock = nullptr;
                    overflow = nullptr;
                    standalone = nullptr;
                    words = nullptr;
                    tappedHandler = nullptr;
                    doubleTappedHandler = nullptr;
                    rightTappedHandler = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            richTextBlock = CreateLinkedRichTextBlock(overflow);
            words = AppendParagraph(richTextBlock, L"alpha beta gamma");
            standalone = ref new xaml_controls::RichTextBlockOverflow();
            standalone->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            standalone->Width = 200;
            standalone->Height = 50;

            root = CreateWhiteTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            root->Children->Append(standalone);
            TestServices::WindowHelper->WindowContent = root;

            tappedHandler = ref new xaml_input::TappedEventHandler([counts](Platform::Object^, xaml_input::TappedRoutedEventArgs^) { counts->tapped++; });
            doubleTappedHandler = ref new xaml_input::DoubleTappedEventHandler([counts](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^) { counts->doubleTapped++; });
            overflow->AddHandler(xaml::UIElement::TappedEvent, tappedHandler, true);
            rightTappedHandler = ref new xaml_input::RightTappedEventHandler([counts](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^) { counts->rightTapped++; });
            overflow->AddHandler(xaml::UIElement::DoubleTappedEvent, doubleTappedHandler, true);
            overflow->AddHandler(xaml::UIElement::RightTappedEvent, rightTappedHandler, true);
            contextRegistration.Attach(standalone, [counts]() { counts->contextRequested++; });
        });
        TestServices::WindowHelper->WaitForIdle();

        int wordsStart = -1;
        bool wordsInOverflow = false;
        RunOnUIThread([&]()
        {
            wordsStart = words->ContentStart->Offset;
            wordsInOverflow = ControlHelper::AreSameObject(words->ContentStart->VisualParent, overflow);
        });
        VERIFY_IS_TRUE(wordsInOverflow, L"The overflow shows 'alpha beta gamma'");

        struct Selection
        {
            std::wstring text;
            int start = -1;
            int end = -1;
        };
        auto readSelection = [&]()
        {
            Selection selection;
            RunOnUIThread([&]()
            {
                selection.text = richTextBlock->SelectedText ? std::wstring(richTextBlock->SelectedText->Data()) : std::wstring();
                selection.start = richTextBlock->SelectionStart ? richTextBlock->SelectionStart->Offset : -1;
                selection.end = richTextBlock->SelectionEnd ? richTextBlock->SelectionEnd->Offset : -1;
            });
            LOG_OUTPUT(L"Selected '%s' %d..%d (words start at %d)", selection.text.c_str(), selection.start, selection.end, wordsStart);
            return selection;
        };

        LOG_OUTPUT(L"Double-click 'beta' in the overflow.");
        const wf::Point betaPoint = CharacterPoint(words, 7, 0.5f);
        TestServices::InputHelper->LeftMouseClick(betaPoint);
        TestServices::InputHelper->LeftMouseClick(betaPoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->doubleTapped.load() > 0; }), L"The overflow received the double tap");
        TestServices::WindowHelper->WaitForIdle();
        const Selection word = readSelection();
        VERIFY_ARE_EQUAL(std::wstring(L"beta "), word.text);
        VERIFY_ARE_EQUAL(wordsStart + 6, word.start);
        VERIFY_ARE_EQUAL(wordsStart + 11, word.end);

        LOG_OUTPUT(L"Click near the leading edge of the 'm' of 'gamma' after the double-click time.");
        Sleep(::GetDoubleClickTime() + 200);
        const int tappedBefore = counts->tapped.load();
        TestServices::InputHelper->LeftMouseClick(CharacterPoint(words, 13, 0.25f));
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->tapped.load() > tappedBefore; }), L"The overflow received the tap");
        TestServices::WindowHelper->WaitForIdle();
        const Selection caret = readSelection();
        VERIFY_ARE_EQUAL(std::wstring(), caret.text);
        VERIFY_ARE_EQUAL(wordsStart + 13, caret.start);
        VERIFY_ARE_EQUAL(wordsStart + 13, caret.end);

        LOG_OUTPUT(L"Right-click the overflow that has no source.");
        wf::Point standalonePoint{};
        RunOnUIThread([&]() { standalonePoint = standalone->TransformToVisual(nullptr)->TransformPoint(wf::Point(100, 25)); });
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, standalonePoint);
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->contextRequested.load() > 0; }), L"The overflow without a source raised ContextRequested");
        TestServices::WindowHelper->WaitForIdle();
        unsigned int openPopups = 1;
        RunOnUIThread([&]() { openPopups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot)->Size; });
        VERIFY_ARE_EQUAL(0u, openPopups, L"No context flyout opened");

        LOG_OUTPUT(L"Right-click the linked overflow: after the same wait its RichTextBlock's context flyout is open.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, CharacterPoint(words, 2, 0.5f));
        VERIFY_IS_TRUE(WaitForUIState([&]() { return counts->rightTapped.load() > 0; }), L"The linked overflow received the right tap");
        TestServices::WindowHelper->WaitForIdle();
        bool flyoutOpen = false;
        RunOnUIThread([&]()
        {
            openPopups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot)->Size;
            flyoutOpen = richTextBlock->ContextFlyout != nullptr && richTextBlock->ContextFlyout->IsOpen;
        });
        LOG_OUTPUT(L"Open popups %u, RichTextBlock context flyout open %d", openPopups, flyoutOpen ? 1 : 0);
        VERIFY_IS_TRUE(flyoutOpen, L"The RichTextBlock's context flyout opened for its overflow");
        VERIFY_IS_GREATER_THAN(openPopups, 0u);
        RunOnUIThread([&]() { richTextBlock->ContextFlyout->Hide(); });
        VERIFY_IS_TRUE(WaitForUIState([&]() { return xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot)->Size == 0; }), L"The context flyout closed");

        LOG_OUTPUT(L"Rect hit testing inside and right of the overflow's 300 px wide layout slot.");
        bool foundInside = false;
        bool foundRight = true;
        RunOnUIThread([&]()
        {
            const wf::Point origin = overflow->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0));
            auto containsOverflow = [&](wf::Rect rect)
            {
                for (auto element : xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(rect, root))
                {
                    if (ControlHelper::AreSameObject(element, overflow))
                    {
                        return true;
                    }
                }
                return false;
            };
            foundInside = containsOverflow(wf::Rect(origin.X + 20, origin.Y + 10, 20, 10));
            foundRight = containsOverflow(wf::Rect(origin.X + 320, origin.Y + 10, 20, 10));
        });
        VERIFY_IS_TRUE(foundInside);
        VERIFY_IS_FALSE(foundRight);
    }

} } } } } }
