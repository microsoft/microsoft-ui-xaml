// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextSelectionInputRoutingIntegrationTests.h"

#include <XamlTailored.h>
#include <CommonTestSetupHelper.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>
#include "TextIntegrationTestHelpers.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        using LogicalDirection = xaml_docs::LogicalDirection;
        using TextIntegrationTestHelpers::WaitForCount;
        using TextIntegrationTestHelpers::ContentOffset;
        using TextIntegrationTestHelpers::CreateTopLeftPanel;
        using TextIntegrationTestHelpers::MakeRun;
        using TextIntegrationTestHelpers::OpaqueColor;
        using TextIntegrationTestHelpers::ReadSelection;
        using TextIntegrationTestHelpers::Selection;
        using TextIntegrationTestHelpers::VerifySelection;

        // Event counts recorded by handlers that can run after a failed check: shared and captured by value.
        struct EventCounts
        {
            std::atomic<int> pointerReleased{ 0 };
            std::atomic<int> pointerMoved{ 0 };
            std::atomic<int> tapped{ 0 };
            std::atomic<int> doubleTapped{ 0 };
            std::atomic<int> rightTapped{ 0 };
            std::atomic<int> contextMenuOpening{ 0 };
            std::atomic<int> click{ 0 };
        };


        // Counts routed input events that reach 'element', including the ones already handled by its children or by
        // the element itself. Must be called on the UI thread.
        void CountInputEvents(xaml::UIElement^ element, std::shared_ptr<EventCounts> counts)
        {
            element->AddHandler(xaml::UIElement::PointerReleasedEvent, ref new xaml_input::PointerEventHandler(
                [counts](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { counts->pointerReleased++; }), true);
            element->AddHandler(xaml::UIElement::PointerMovedEvent, ref new xaml_input::PointerEventHandler(
                [counts](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { counts->pointerMoved++; }), true);
            element->AddHandler(xaml::UIElement::TappedEvent, ref new xaml_input::TappedEventHandler(
                [counts](Platform::Object^, xaml_input::TappedRoutedEventArgs^) { counts->tapped++; }), true);
            element->AddHandler(xaml::UIElement::DoubleTappedEvent, ref new xaml_input::DoubleTappedEventHandler(
                [counts](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^) { counts->doubleTapped++; }), true);
            element->AddHandler(xaml::UIElement::RightTappedEvent, ref new xaml_input::RightTappedEventHandler(
                [counts](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^) { counts->rightTapped++; }), true);
        }

        // Counts ContextMenuOpening and marks it handled, so no context flyout opens. UI thread.
        xaml_controls::ContextMenuOpeningEventHandler^ CountContextMenuOpening(std::shared_ptr<EventCounts> counts)
        {
            return ref new xaml_controls::ContextMenuOpeningEventHandler([counts](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
            {
                counts->contextMenuOpening++;
                args->Handled = true;
            });
        }

        // Window point inside the character at 'index' after 'start', at 'fraction' of its advance, vertically centered
        // on its line. 'owner' is the element whose coordinate space GetCharacterRect uses. UI thread.
        wf::Point CharacterPoint(xaml::UIElement^ owner, xaml_docs::TextPointer^ start, int index, float fraction)
        {
            const wf::Rect left = start->GetPositionAtOffset(index, LogicalDirection::Forward)->GetCharacterRect(LogicalDirection::Forward);
            const wf::Rect right = start->GetPositionAtOffset(index + 1, LogicalDirection::Forward)->GetCharacterRect(LogicalDirection::Backward);
            const wf::Point local(left.X + (right.X - left.X) * fraction, left.Y + left.Height / 2);
            return owner->TransformToVisual(nullptr)->TransformPoint(local);
        }


        // Two clicks at the same point within the system double-click time.
        void DoubleClick(wf::Point point)
        {
            TestServices::InputHelper->LeftMouseClick(point);
            TestServices::InputHelper->LeftMouseClick(point);
        }

        // Two clicks on the center of 'element' within the system double-click time.
        void DoubleClick(xaml::FrameworkElement^ element)
        {
            TestServices::InputHelper->LeftMouseClick(element);
            TestServices::InputHelper->LeftMouseClick(element);
        }

        // Lets the system double-click time pass, so the next click starts a new click sequence.
        void WaitDoubleClickTime()
        {
            ::Sleep(::GetDoubleClickTime() + 100);
        }

        // Presses the left button at 'from', moves through 'via' to 'to' and releases it there. The button is
        // released by a guard on failure paths too.
        void MouseDrag(wf::Point from, wf::Point via, wf::Point to, const std::atomic<int>& movedCounter, const std::atomic<int>& releasedCounter)
        {
            bool released = false;
            auto releaseButton = wil::scope_exit([&]()
            {
                if (!released)
                {
                    try { TestServices::InputHelper->MouseButtonUp(to, MouseButton::Left); } catch (...) {}
                }
            });
            const int releasedBefore = releasedCounter.load();
            TestServices::InputHelper->MouseButtonDown(from, MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle();
            const int movedBefore = movedCounter.load();
            TestServices::InputHelper->MoveMouse(via);
            TestServices::InputHelper->MoveMouse(to);
            WaitForCount(movedCounter, movedBefore + 2, L"PointerMoved events of the drag");
            TestServices::InputHelper->MouseButtonUp(to, MouseButton::Left);
            released = true;
            WaitForCount(releasedCounter, releasedBefore + 1, L"PointerReleased of the drag");
        }
    }

    bool TextSelectionInputRoutingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextSelectionInputRoutingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextSelectionInputRoutingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a selection manager that handles pointer, tap, double-tap or right-tap events whose source is a hosted
    // element instead of the text element itself (the caret moves, a word gets selected or the context menu opens).
    void TextSelectionInputRoutingIntegrationTests::VerifyEmbeddedElementInputDoesNotChangeRichTextBlockSelection()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 400), 1.0f);

        auto counts = std::make_shared<EventCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_docs::Run^ run = nullptr;
        xaml_shapes::Rectangle^ rectangle = nullptr;
        xaml_controls::Button^ button = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    richTextBlock = nullptr;
                    run = nullptr;
                    rectangle = nullptr;
                    button = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->FontSize = 20;
            richTextBlock->Width = 650;
            richTextBlock->IsTextSelectionEnabled = true;
            richTextBlock->ContextFlyout = nullptr;
            auto paragraph = ref new xaml_docs::Paragraph();
            run = MakeRun(L"alpha beta gamma ");
            paragraph->Inlines->Append(run);
            rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = 40;
            rectangle->Height = 20;
            rectangle->Fill = ref new xaml_media::SolidColorBrush(OpaqueColor(255, 0, 0));
            auto rectangleContainer = ref new xaml_docs::InlineUIContainer();
            rectangleContainer->Child = rectangle;
            paragraph->Inlines->Append(rectangleContainer);
            paragraph->Inlines->Append(MakeRun(L" "));
            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"B");
            auto buttonContainer = ref new xaml_docs::InlineUIContainer();
            buttonContainer->Child = button;
            paragraph->Inlines->Append(buttonContainer);
            paragraph->Inlines->Append(MakeRun(L" tail"));
            richTextBlock->Blocks->Append(paragraph);

            CountInputEvents(richTextBlock, counts);
            richTextBlock->ContextMenuOpening += CountContextMenuOpening(counts);
            button->Click += ref new xaml::RoutedEventHandler([counts](Platform::Object^, xaml::RoutedEventArgs^) { counts->click++; });

            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        const int runStart = ContentOffset(run);
        const int betaStart = runStart + 6;
        const int betaEnd = runStart + 10;
        auto selectBeta = [&]()
        {
            RunOnUIThread([&]()
            {
                richTextBlock->Select(run->ContentStart->GetPositionAtOffset(6, LogicalDirection::Forward), run->ContentStart->GetPositionAtOffset(10, LogicalDirection::Forward));
            });
            TestServices::WindowHelper->WaitForIdle();
        };

        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Programmatic);
        selectBeta();
        VerifySelection(richTextBlock, betaStart, betaEnd, L"beta", L"Programmatic selection");

        LOG_OUTPUT(L"Click on the hosted Rectangle.");
        TestServices::InputHelper->LeftMouseClick(rectangle);
        WaitForCount(counts->tapped, 1, L"Tapped from the Rectangle reached the RichTextBlock");
        VerifySelection(richTextBlock, betaStart, betaEnd, L"beta", L"After the click on the Rectangle");

        WaitDoubleClickTime();
        LOG_OUTPUT(L"Double-click on the hosted Rectangle.");
        DoubleClick(rectangle);
        WaitForCount(counts->doubleTapped, 1, L"DoubleTapped from the Rectangle reached the RichTextBlock");
        VerifySelection(richTextBlock, betaStart, betaEnd, L"beta", L"After the double-click on the Rectangle");

        WaitDoubleClickTime();
        LOG_OUTPUT(L"Right-click on the hosted Rectangle.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, rectangle);
        WaitForCount(counts->rightTapped, 1, L"RightTapped from the Rectangle reached the RichTextBlock");
        VerifySelection(richTextBlock, betaStart, betaEnd, L"beta", L"After the right-click on the Rectangle");
        VERIFY_ARE_EQUAL(0, counts->contextMenuOpening.load(), L"No context menu for a right-click on the Rectangle");

        LOG_OUTPUT(L"Click on the hosted Button.");
        const int releasedBeforeButton = counts->pointerReleased.load();
        TestServices::InputHelper->LeftMouseClick(button);
        WaitForCount(counts->click, 1, L"Button.Click");
        WaitForCount(counts->pointerReleased, releasedBeforeButton + 1, L"PointerReleased from the Button reached the RichTextBlock");
        VERIFY_ARE_EQUAL(1, counts->click.load(), L"The Button raised Click once");
        VerifySelection(richTextBlock, betaStart, betaEnd, L"beta", L"After the click on the Button");

        // Positive controls: the same gestures on the RichTextBlock's own text do change the selection and raise the
        // context menu event, so the unchanged state above is not just input that never arrived.
        WaitDoubleClickTime();
        wf::Point gammaPoint{};
        wf::Point betaPoint{};
        RunOnUIThread([&]()
        {
            gammaPoint = CharacterPoint(richTextBlock, run->ContentStart, 13, 0.5f);
            betaPoint = CharacterPoint(richTextBlock, run->ContentStart, 8, 0.5f);
        });
        LOG_OUTPUT(L"Double-click on 'gamma'.");
        DoubleClick(gammaPoint);
        WaitForCount(counts->doubleTapped, 2, L"DoubleTapped on the text");
        VerifySelection(richTextBlock, runStart + 11, runStart + 17, L"gamma ", L"Double-click on 'gamma'");

        WaitDoubleClickTime();
        selectBeta();
        LOG_OUTPUT(L"Right-click on 'beta'.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, betaPoint);
        WaitForCount(counts->rightTapped, 2, L"RightTapped on the text");
        VERIFY_ARE_EQUAL(1, counts->contextMenuOpening.load(), L"A right-click on the selected text raises ContextMenuOpening once");
        VerifySelection(richTextBlock, betaStart, betaEnd, L"beta", L"After the right-click on 'beta'");
    }

    // Catches a selection manager that keeps processing a press, double-tap or right-tap after the element refused
    // pointer focus (the drag selects text, the double-click selects a word, the context menu opens).
    void TextSelectionInputRoutingIntegrationTests::VerifyAllowFocusOnInteractionFalseIgnoresPointerSelection()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto refusingCounts = std::make_shared<EventCounts>();
        auto defaultCounts = std::make_shared<EventCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ neutral = nullptr;
        xaml_controls::TextBlock^ refusing = nullptr;
        xaml_controls::TextBlock^ control = nullptr;
        xaml_docs::Run^ refusingRun = nullptr;
        xaml_docs::Run^ controlRun = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    neutral = nullptr;
                    refusing = nullptr;
                    control = nullptr;
                    refusingRun = nullptr;
                    controlRun = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            neutral = ref new xaml_controls::Button();
            neutral->Content = ref new Platform::String(L"N");
            root->Children->Append(neutral);
            auto createTextBlock = [&](xaml_docs::Run^& run, std::shared_ptr<EventCounts> counts)
            {
                auto textBlock = ref new xaml_controls::TextBlock();
                textBlock->FontSize = 24;
                textBlock->Margin = xaml::Thickness({ 10, 10, 10, 10 });
                textBlock->IsTextSelectionEnabled = true;
                textBlock->ContextFlyout = nullptr;
                run = MakeRun(L"one two three");
                textBlock->Inlines->Append(run);
                CountInputEvents(textBlock, counts);
                textBlock->ContextMenuOpening += CountContextMenuOpening(counts);
                root->Children->Append(textBlock);
                return textBlock;
            };
            refusing = createTextBlock(refusingRun, refusingCounts);
            refusing->AllowFocusOnInteraction = false;
            control = createTextBlock(controlRun, defaultCounts);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto focusState = [](xaml_controls::TextBlock^ textBlock)
        {
            xaml::FocusState state = xaml::FocusState::Unfocused;
            RunOnUIThread([&]() { state = textBlock->FocusState; });
            return state;
        };
        auto isNeutralFocused = [&]()
        {
            bool focused = false;
            RunOnUIThread([&]()
            {
                focused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), neutral);
            });
            return focused;
        };

        // Runs the drag, double-click and right-click on 'textBlock'. Each gesture starts with the neutral Button
        // focused; drag and right-click start with "two" selected.
        auto runGestures = [&](xaml_controls::TextBlock^ textBlock, xaml_docs::Run^ run, std::shared_ptr<EventCounts> counts, bool refusesFocus)
        {
            const int runStart = ContentOffset(run);
            auto selectTwo = [&]()
            {
                RunOnUIThread([&]()
                {
                    textBlock->Select(run->ContentStart->GetPositionAtOffset(4, LogicalDirection::Forward), run->ContentStart->GetPositionAtOffset(7, LogicalDirection::Forward));
                });
                TestServices::WindowHelper->WaitForIdle();
            };
            wf::Point from{}, via{}, to{}, threePoint{}, twoPoint{};
            RunOnUIThread([&]()
            {
                from = CharacterPoint(textBlock, run->ContentStart, 0, 0.2f);
                via = CharacterPoint(textBlock, run->ContentStart, 6, 0.5f);
                to = CharacterPoint(textBlock, run->ContentStart, 12, 0.8f);
                threePoint = CharacterPoint(textBlock, run->ContentStart, 10, 0.5f);
                twoPoint = CharacterPoint(textBlock, run->ContentStart, 5, 0.5f);
            });

            FocusTestHelper::EnsureFocus(neutral, xaml::FocusState::Keyboard);
            selectTwo();
            LOG_OUTPUT(L"Drag over the whole text.");
            MouseDrag(from, via, to, counts->pointerMoved, counts->pointerReleased);
            if (refusesFocus)
            {
                VerifySelection(textBlock, runStart + 4, runStart + 7, L"two", L"The drag keeps the selection");
                VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, focusState(textBlock), L"The TextBlock refused focus");
                VERIFY_IS_TRUE(isNeutralFocused(), L"Focus stays on the Button");
            }
            else
            {
                VerifySelection(textBlock, runStart, runStart + 13, L"one two three", L"The drag selects the text");
                VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, focusState(textBlock), L"The drag focuses the TextBlock");
            }

            WaitDoubleClickTime();
            FocusTestHelper::EnsureFocus(neutral, xaml::FocusState::Keyboard);
            LOG_OUTPUT(L"Double-click on 'three'.");
            DoubleClick(threePoint);
            WaitForCount(counts->doubleTapped, 1, L"DoubleTapped reached the TextBlock");
            if (refusesFocus)
            {
                // The first click's tap still places the caret; the double-tap selects no word.
                const Selection selection = ReadSelection(textBlock);
                LOG_OUTPUT(L"After the double-click: %d..%d '%s'", selection.start, selection.end, selection.text.c_str());
                VERIFY_ARE_EQUAL(selection.start, selection.end, L"No word is selected");
                VERIFY_IS_TRUE(selection.text.empty());
                VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, focusState(textBlock));
            }
            else
            {
                VerifySelection(textBlock, runStart + 8, runStart + 13, L"three", L"The double-click selects 'three'");
            }

            WaitDoubleClickTime();
            FocusTestHelper::EnsureFocus(neutral, xaml::FocusState::Keyboard);
            selectTwo();
            LOG_OUTPUT(L"Right-click on 'two'.");
            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, twoPoint);
            WaitForCount(counts->rightTapped, 1, L"RightTapped reached the TextBlock");
            VerifySelection(textBlock, runStart + 4, runStart + 7, L"two", L"The right-click keeps the selection");
            VERIFY_ARE_EQUAL(refusesFocus ? 0 : 1, counts->contextMenuOpening.load(), L"ContextMenuOpening count");
            WaitDoubleClickTime();
        };

        runGestures(refusing, refusingRun, refusingCounts, true);
        runGestures(control, controlRun, defaultCounts, false);
    }

    // Catches a press handler that ignores the Shift modifier (the click moves the caret instead of extending) or
    // that moves the anchor (the second Shift+click would not extend from the first caret position).
    void TextSelectionInputRoutingIntegrationTests::VerifyShiftClickExtendsSelectionFromCaret()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        auto counts = std::make_shared<EventCounts>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Run^ run = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    textBlock = nullptr;
                    run = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->FontSize = 24;
            textBlock->IsTextSelectionEnabled = true;
            run = MakeRun(L"alpha beta gamma delta");
            textBlock->Inlines->Append(run);
            CountInputEvents(textBlock, counts);
            root = CreateTopLeftPanel();
            root->Children->Append(textBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        const int runStart = ContentOffset(run);
        wf::Point beforeBeta{}, afterGamma{}, beforeAlpha{};
        RunOnUIThread([&]()
        {
            // A quarter into a character hits the position before it, three quarters in the position after it.
            beforeBeta = CharacterPoint(textBlock, run->ContentStart, 6, 0.25f);
            afterGamma = CharacterPoint(textBlock, run->ContentStart, 15, 0.75f);
            beforeAlpha = CharacterPoint(textBlock, run->ContentStart, 0, 0.25f);
        });

        TestServices::InputHelper->LeftMouseClick(beforeBeta);
        WaitForCount(counts->tapped, 1, L"Tapped");
        VerifySelection(textBlock, runStart + 6, runStart + 6, L"", L"Click before 'beta'");

        WaitDoubleClickTime();
        {
            auto releaseShift = wil::scope_exit([]()
            {
                try { TestServices::KeyboardHelper->PressKeySequence(L"$u$_shift"); } catch (...) {}
            });
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift");
            TestServices::InputHelper->LeftMouseClick(afterGamma);
            WaitForCount(counts->tapped, 2, L"Tapped");
            VerifySelection(textBlock, runStart + 6, runStart + 16, L"beta gamma", L"Shift+click after 'gamma'");

            WaitDoubleClickTime();
            TestServices::InputHelper->LeftMouseClick(beforeAlpha);
            WaitForCount(counts->tapped, 3, L"Tapped");
            VerifySelection(textBlock, runStart, runStart + 6, L"alpha ", L"Shift+click before 'alpha' extends from the same anchor");
        }
        TestServices::WindowHelper->WaitForIdle();

        WaitDoubleClickTime();
        TestServices::InputHelper->LeftMouseClick(afterGamma);
        WaitForCount(counts->tapped, 4, L"Tapped");
        VerifySelection(textBlock, runStart + 16, runStart + 16, L"", L"A click without Shift collapses the selection");
    }

    // While the pointer is captured by a RichTextBlock and outside it, the selection end is hit-tested in the closest
    // chain element that has content. Catches a wrong distance (top/bottom, farther edge or corner), an inverted
    // "closer" comparison (the farther element would be hit-tested) and an empty overflow that ends the search without
    // a view.
    void TextSelectionInputRoutingIntegrationTests::VerifyMouseDragAcrossOverflowChainAndOutsideIt()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 500), 1.0f);

        auto counts = std::make_shared<EventCounts>();
        xaml_controls::Canvas^ root = nullptr;
        xaml_controls::RichTextBlock^ master = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlock^ fittingMaster = nullptr;
        xaml_controls::RichTextBlockOverflow^ emptyOverflow = nullptr;
        xaml_docs::Run^ firstRun = nullptr;
        xaml_docs::Run^ thirdRun = nullptr;
        xaml_docs::Run^ fittingRun = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    master = nullptr;
                    overflow = nullptr;
                    fittingMaster = nullptr;
                    emptyOverflow = nullptr;
                    firstRun = nullptr;
                    thirdRun = nullptr;
                    fittingRun = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            // Consolas with a fixed 30 px line height: each paragraph is one line and a 60 px RichTextBlock shows two
            // of the four paragraphs; the 90 px overflow 100 px below it shows the other two.
            auto createMaster = [](double width)
            {
                auto richTextBlock = ref new xaml_controls::RichTextBlock();
                richTextBlock->Width = width;
                richTextBlock->Height = 60;
                richTextBlock->FontSize = 20;
                richTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
                richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
                richTextBlock->LineHeight = 30;
                richTextBlock->IsTextSelectionEnabled = true;
                return richTextBlock;
            };
            auto appendParagraph = [](xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
            {
                auto paragraph = ref new xaml_docs::Paragraph();
                auto run = MakeRun(text);
                paragraph->Inlines->Append(run);
                richTextBlock->Blocks->Append(paragraph);
                return run;
            };
            auto place = [](xaml::UIElement^ element, double left, double top)
            {
                xaml_controls::Canvas::SetLeft(element, left);
                xaml_controls::Canvas::SetTop(element, top);
            };

            master = createMaster(300);
            firstRun = appendParagraph(master, L"aaaa bbbb");
            appendParagraph(master, L"cccc dddd");
            thirdRun = appendParagraph(master, L"eeee ffff");
            appendParagraph(master, L"gggg hhhh");
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 90;
            master->OverflowContentTarget = overflow;
            place(master, 100, 100);
            place(overflow, 100, 260);

            // A second chain whose text fits in the RichTextBlock, so its overflow stays empty.
            fittingMaster = createMaster(250);
            fittingRun = appendParagraph(fittingMaster, L"solo text");
            emptyOverflow = ref new xaml_controls::RichTextBlockOverflow();
            emptyOverflow->Width = 250;
            emptyOverflow->Height = 90;
            fittingMaster->OverflowContentTarget = emptyOverflow;
            place(fittingMaster, 450, 100);
            place(emptyOverflow, 450, 260);

            root = ref new xaml_controls::Canvas();
            root->Width = 800;
            root->Height = 500;
            root->Background = ref new xaml_media::SolidColorBrush(OpaqueColor(255, 255, 255));
            root->Children->Append(master);
            root->Children->Append(overflow);
            root->Children->Append(fittingMaster);
            root->Children->Append(emptyOverflow);
            CountInputEvents(root, counts);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool masterOverflows = false, overflowOverflows = true, fittingOverflows = true;
        RunOnUIThread([&]()
        {
            masterOverflows = master->HasOverflowContent;
            overflowOverflows = overflow->HasOverflowContent;
            fittingOverflows = fittingMaster->HasOverflowContent;
        });
        VERIFY_IS_TRUE(masterOverflows);
        VERIFY_IS_FALSE(overflowOverflows, L"The overflow shows the rest of the text");
        VERIFY_IS_FALSE(fittingOverflows, L"The second chain's overflow is empty");

        enum class Expected { Master, Overflow, FittingMaster };
        // Drags from inside 'bbbb' (or 'text' of the second chain) to 'target' and checks that the selection runs from
        // the press position to the position that the expected chain element reports for 'target'.
        auto dragTo = [&](wf::Point target, Expected expected, const wchar_t* what)
        {
            const bool secondChain = expected == Expected::FittingMaster;
            wf::Point from{};
            int anchor = -1;
            int masterCandidate = -1;
            int overflowCandidate = -1;
            RunOnUIThread([&]()
            {
                xaml_controls::RichTextBlock^ pressed = secondChain ? fittingMaster : master;
                xaml_docs::Run^ run = secondChain ? fittingRun : firstRun;
                // Start from a collapsed selection: a press inside the current selection would not start a new one.
                pressed->Select(pressed->ContentStart, pressed->ContentStart);
                from = CharacterPoint(pressed, run->ContentStart, 6, 0.25f);
                anchor = run->ContentStart->Offset + 6;
                masterCandidate = pressed->GetPositionFromPoint(pressed->TransformToVisual(nullptr)->Inverse->TransformPoint(target))->Offset;
                if (!secondChain)
                {
                    overflowCandidate = overflow->GetPositionFromPoint(overflow->TransformToVisual(nullptr)->Inverse->TransformPoint(target))->Offset;
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            if (!secondChain)
            {
                // The two chain elements map 'target' to different positions, so the selection end shows which one
                // was hit-tested.
                LOG_OUTPUT(L"%s: candidates RichTextBlock %d, overflow %d", what, masterCandidate, overflowCandidate);
                VERIFY_ARE_NOT_EQUAL(masterCandidate, overflowCandidate, what);
            }
            const int expectedEnd = expected == Expected::Overflow ? overflowCandidate : masterCandidate;
            WaitDoubleClickTime();
            LOG_OUTPUT(L"%s: drag from (%f, %f) to (%f, %f), expected %d..%d", what, from.X, from.Y, target.X, target.Y, anchor, expectedEnd);
            const wf::Point via((from.X + target.X) / 2, (from.Y + target.Y) / 2);
            MouseDrag(from, via, target, counts->pointerMoved, counts->pointerReleased);
            const Selection selection = secondChain ? ReadSelection(fittingMaster) : ReadSelection(master);
            LOG_OUTPUT(L"%s: selection %d..%d", what, selection.start, selection.end);
            VERIFY_ARE_EQUAL((std::min)(anchor, expectedEnd), selection.start, what);
            VERIFY_ARE_EQUAL((std::max)(anchor, expectedEnd), selection.end, what);
        };

        wf::Point overThirdLine{};
        int thirdRunStart = -1;
        RunOnUIThread([&]()
        {
            overThirdLine = CharacterPoint(overflow, thirdRun->ContentStart, 6, 0.25f);
            thirdRunStart = thirdRun->ContentStart->Offset;
        });

        // Over the overflow: hit-tested in the overflow, inside 'ffff'.
        dragTo(overThirdLine, Expected::Overflow, L"Over the overflow");
        VERIFY_IS_GREATER_THAN(ReadSelection(master).end, thirdRunStart, L"The selection ends in the overflow's text");

        // Above the RichTextBlock, inside its horizontal range: 50 px from the RichTextBlock, 210 px from the overflow.
        dragTo(wf::Point(250, 50), Expected::Master, L"Above the chain");
        // Below the overflow, inside its horizontal range: 70 px from the overflow, 260 px from the RichTextBlock.
        dragTo(wf::Point(250, 420), Expected::Overflow, L"Below the chain");
        // Between the chain elements, inside their horizontal range: 57 px below the RichTextBlock and 43 px above the
        // overflow, so the nearer edges pick the overflow (the farther edges, 117 px and 133 px, would pick the RichTextBlock).
        dragTo(wf::Point(250, 217), Expected::Overflow, L"Between the chain elements");
        // Above and left of the chain: the RichTextBlock's top-left corner is the closest corner.
        dragTo(wf::Point(40, 50), Expected::Master, L"Above and left of the chain");
        // Below and right of the chain: the overflow's bottom-right corner is the closest corner.
        dragTo(wf::Point(430, 420), Expected::Overflow, L"Below and right of the chain");
        // Over the empty overflow of the second chain: it has no view, so the RichTextBlock is hit-tested.
        dragTo(wf::Point(575, 305), Expected::FittingMaster, L"Over the empty overflow");
        VERIFY_ARE_EQUAL(std::wstring(L"ext"), ReadSelection(fittingMaster).text, L"The selection ends after 'solo text'");
    }

} } } } } }
