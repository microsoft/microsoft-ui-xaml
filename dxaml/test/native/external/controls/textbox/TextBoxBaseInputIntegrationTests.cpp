// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxBaseInputIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>

#include <atomic>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace std::chrono_literals;

namespace {

    std::wstring ToStd(Platform::String^ value)
    {
        return value ? std::wstring(value->Data()) : std::wstring();
    }

    xaml_controls::TextBox^ CreateTextBox(Platform::String^ text)
    {
        auto textBox = ref new xaml_controls::TextBox();
        textBox->Text = text;
        textBox->Width = 300;
        textBox->FontSize = 20;
        textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        textBox->Margin = xaml::ThicknessHelper::FromLengths(40, 10, 40, 10);
        return textBox;
    }

    // Makes root the window content and waits until lastChild is loaded.
    void ShowContent(xaml::UIElement^ root, xaml::FrameworkElement^ lastChild)
    {
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            loadedRegistration.Attach(lastChild, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = root;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    // Window point dx pixels right of the leading (or trailing) edge of a character, vertically centered on its line.
    wf::Point GetCharacterPoint(xaml_controls::TextBox^ textBox, int index, bool trailingEdge, float dx)
    {
        wf::Point point{};
        RunOnUIThread([&]()
        {
            const wf::Rect rect = textBox->GetRectFromCharacterIndex(index, trailingEdge);
            point = textBox->TransformToVisual(nullptr)->TransformPoint(wf::Point(rect.X + dx, rect.Y + rect.Height / 2));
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

    struct TextBoxState
    {
        std::wstring text;
        int selectionStart = -1;
        int selectionLength = -1;
    };

    TextBoxState ReadState(xaml_controls::TextBox^ textBox)
    {
        TextBoxState state;
        RunOnUIThread([&]()
        {
            state.text = ToStd(textBox->Text);
            state.selectionStart = textBox->SelectionStart;
            state.selectionLength = textBox->SelectionLength;
        });
        LOG_OUTPUT(L"Text='%s' SelectionStart=%d SelectionLength=%d", state.text.c_str(), state.selectionStart, state.selectionLength);
        return state;
    }

    // Holds an injected key (PressKeySequence key name) until Release() or destruction.
    class HeldKey
    {
    public:
        explicit HeldKey(const wchar_t* key) : m_key(key)
        {
            m_held = true;
            try
            {
                TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String((L"$d$_" + m_key).c_str()));
            }
            catch (...)
            {
                try { Release(); } catch (...) {}
                throw;
            }
        }

        ~HeldKey()
        {
            try { Release(); } catch (...) {}
        }

        void Release()
        {
            if (m_held)
            {
                m_held = false;
                TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String((L"$u$_" + m_key).c_str()));
            }
        }

        HeldKey(const HeldKey&) = delete;
        HeldKey& operator=(const HeldKey&) = delete;

    private:
        std::wstring m_key;
        bool m_held = false;
    };

    void PressShiftF10()
    {
        HeldKey shift(L"shift");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_f10#$u$_f10");
        shift.Release();
    }

    unsigned int GetOpenPopupCount(xaml::UIElement^ element)
    {
        unsigned int count = 0;
        RunOnUIThread([&]() { count = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(element->XamlRoot)->Size; });
        return count;
    }

    xaml_controls::ControlTemplate^ LoadTextBoxTemplate(const wchar_t* contentElement)
    {
        std::wstring markup =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TextBox'>";
        markup += contentElement;
        markup += L"</ControlTemplate>";
        return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    bool TextBoxBaseInputIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxBaseInputIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxBaseInputIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxBaseInputIntegrationTests::VerifyMiddleClickFocusesWithoutEditingText()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            button = ref new xaml_controls::Button();
            button->Content = L"Other";
            textBox = CreateTextBox(L"hello world");
            root->Children->Append(button);
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);

        auto gotFocusEvent = std::make_shared<Event>();
        auto textChangedEvent = std::make_shared<Event>();
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, GotFocus);
        auto textChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, TextChanged);
        RunOnUIThread([&]()
        {
            gotFocusRegistration.Attach(textBox, [gotFocusEvent]() { gotFocusEvent->Set(); });
            textChangedRegistration.Attach(textBox, [textChangedEvent]() { textChangedEvent->Set(); });
        });

        const wf::Point middlePoint = GetCharacterPoint(textBox, 3, false, 1.0f);
        const wf::Point endPoint = GetCharacterPoint(textBox, 10, true, 20.0f);
        const TextBoxState beforeMiddle = ReadState(textBox);

        LOG_OUTPUT(L"Press and release the middle mouse button inside 'hello'.");
        bool middleReleased = false;
        auto releaseMiddle = wil::scope_exit([&]()
        {
            if (!middleReleased)
            {
                try { TestServices::InputHelper->MouseButtonUp(middlePoint, MouseButton::Middle); } catch (...) {}
            }
        });
        TestServices::InputHelper->MouseButtonDown(middlePoint, MouseButton::Middle);
        const bool focusedOnPress = gotFocusEvent->WaitForNoThrow(5000ms);
        TestServices::InputHelper->MouseButtonUp(middlePoint, MouseButton::Middle);
        middleReleased = true;
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(focusedOnPress);

        xaml::FocusState focusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]() { focusState = textBox->FocusState; });
        const TextBoxState afterMiddle = ReadState(textBox);
        VERIFY_ARE_EQUAL(static_cast<int>(xaml::FocusState::Pointer), static_cast<int>(focusState));
        VERIFY_ARE_EQUAL(std::wstring(L"hello world"), afterMiddle.text);
        VERIFY_ARE_EQUAL(0, afterMiddle.selectionLength);
        // The middle button is not a selection button: the click inside "hello" does not move the caret.
        VERIFY_ARE_EQUAL(beforeMiddle.selectionStart, afterMiddle.selectionStart);
        VERIFY_IS_FALSE(textChangedEvent->HasFired());

        // Product behavior: a middle click currently makes RichEdit swallow the next keystroke and the next click (its
        // middle-button auto-scroll mode), so the first left click below does not move the caret. Once fixed, drop the
        // second click and also assert that the first click places the caret at the end.
        LOG_OUTPUT(L"Left clicking after the text end places the caret there and typing appends.");
        TestServices::InputHelper->LeftMouseClick(endPoint);
        if (!WaitForUIState([&]() { return textBox->SelectionStart == 11; }))
        {
            LOG_OUTPUT(L"The first click did not move the caret; clicking once more.");
            TestServices::InputHelper->LeftMouseClick(endPoint);
        }
        VERIFY_IS_TRUE(WaitForUIState([&]() { return textBox->SelectionStart == 11 && textBox->SelectionLength == 0; }));
        TestServices::KeyboardHelper->PressKeySequence(L"x");
        VERIFY_IS_TRUE(WaitForUIState([&]() { return ToStd(textBox->Text) == L"hello worldx"; }));
        VERIFY_IS_TRUE(textChangedEvent->WaitForNoThrow(5000ms));
        TestServices::WindowHelper->WaitForIdle();
        const TextBoxState afterTyping = ReadState(textBox);
        VERIFY_ARE_EQUAL(12, afterTyping.selectionStart);
        VERIFY_ARE_EQUAL(0, afterTyping.selectionLength);
        VERIFY_ARE_EQUAL(1, textChangedEvent->TimesFired());
    }

    void TextBoxBaseInputIntegrationTests::VerifyShiftClickExtendsSelectionFromCaret()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"hello world again");
            textBox->Width = 400;
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        // A click past the end of the text resolves to the text end regardless of glyph metrics.
        const wf::Point pastEndPoint = GetCharacterPoint(textBox, 16, true, 20.0f);
        RunOnUIThread([&]() { textBox->Select(2, 0); });
        VERIFY_IS_TRUE(WaitForUIState([&]() { return textBox->SelectionStart == 2 && textBox->SelectionLength == 0; }));

        LOG_OUTPUT(L"Shift+click past the text end extends the selection from the caret at index 2 to the end.");
        {
            HeldKey shift(L"shift");
            TestServices::InputHelper->LeftMouseClick(pastEndPoint);
            // Keep Shift down until the click has been processed.
            WaitForUIState([&]() { return textBox->SelectionLength != 0 || textBox->SelectionStart != 2; });
            TestServices::WindowHelper->WaitForIdle();
        }
        const TextBoxState afterShiftClick = ReadState(textBox);
        VERIFY_ARE_EQUAL(2, afterShiftClick.selectionStart);
        VERIFY_ARE_EQUAL(15, afterShiftClick.selectionLength);
        VERIFY_ARE_EQUAL(std::wstring(L"hello world again"), afterShiftClick.text);
    }

    void TextBoxBaseInputIntegrationTests::VerifyEnterIsBlockedInWrappingSingleLineTextBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ wrappingTextBox = nullptr;
        xaml_controls::TextBox^ acceptsReturnTextBox = nullptr;
        auto enterAtRootEvent = std::make_shared<Event>();
        auto keyDownRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, KeyDown);
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            wrappingTextBox = CreateTextBox(L"ab");
            wrappingTextBox->TextWrapping = xaml::TextWrapping::Wrap;
            wrappingTextBox->AcceptsReturn = false;
            acceptsReturnTextBox = CreateTextBox(L"ab");
            acceptsReturnTextBox->AcceptsReturn = true;
            root->Children->Append(wrappingTextBox);
            root->Children->Append(acceptsReturnTextBox);
            keyDownRegistration.Attach(root, ref new xaml_input::KeyEventHandler(
                [enterAtRootEvent](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                {
                    if (args->Key == wsy::VirtualKey::Enter)
                    {
                        enterAtRootEvent->Set();
                    }
                }));
        });
        ShowContent(root, acceptsReturnTextBox);

        auto pressEnterAndTypeC = [&](xaml_controls::TextBox^ textBox, const wchar_t* expectedText, bool expectEnterUnhandled)
        {
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { textBox->Select(2, 0); });
            enterAtRootEvent->Reset();
            TestServices::KeyboardHelper->Enter();
            TestServices::KeyboardHelper->PressKeySequence(L"c");
            const bool typed = WaitForUIState([&]()
            {
                const std::wstring text = ToStd(textBox->Text);
                return !text.empty() && text.back() == L'c';
            });
            TestServices::WindowHelper->WaitForIdle();
            const TextBoxState state = ReadState(textBox);
            VERIFY_IS_TRUE(typed);
            VERIFY_ARE_EQUAL(std::wstring(expectedText), state.text);
            VERIFY_ARE_EQUAL(static_cast<int>(wcslen(expectedText)), state.selectionStart);
            VERIFY_ARE_EQUAL(expectEnterUnhandled, enterAtRootEvent->HasFired());
        };

        LOG_OUTPUT(L"Wrapping TextBox without AcceptsReturn: Enter inserts no line break and bubbles to the parent unhandled.");
        pressEnterAndTypeC(wrappingTextBox, L"abc", true);
        LOG_OUTPUT(L"AcceptsReturn TextBox: Enter inserts a line break and is handled.");
        pressEnterAndTypeC(acceptsReturnTextBox, L"ab\rc", false);
    }

    void TextBoxBaseInputIntegrationTests::VerifyClearingAndRestoringContextFlyoutSwitchesMenuMode()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"hello");
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);

        // ContextMenuOpening is left unhandled throughout, so whichever menu the TextBox is in charge of can open.
        auto openingCount = std::make_shared<std::atomic<int>>(0);
        auto openingPoint = std::make_shared<wf::Point>();
        auto openingRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
        xaml_primitives::FlyoutBase^ defaultFlyout = nullptr;
        RunOnUIThread([&]()
        {
            defaultFlyout = textBox->ContextFlyout;
            openingRegistration.Attach(textBox, ref new xaml_controls::ContextMenuOpeningEventHandler(
                [openingCount, openingPoint](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
                {
                    *openingPoint = wf::Point(static_cast<float>(args->CursorLeft), static_cast<float>(args->CursorTop));
                    ++*openingCount;
                }));
        });
        VERIFY_IS_NOT_NULL(defaultFlyout);
        auto hideDefaultFlyout = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { defaultFlyout->Hide(); }); } catch (...) {}
        });

        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Select(5, 0); });
        VERIFY_IS_TRUE(WaitForUIState([&]() { return textBox->SelectionStart == 5; }));
        const wf::Rect bounds = ControlHelper::GetBounds(textBox);
        auto waitForOpenings = [openingCount](int expected)
        {
            const auto deadline = std::chrono::steady_clock::now() + 5s;
            while (openingCount->load() < expected && std::chrono::steady_clock::now() < deadline)
            {
                Sleep(20);
            }
            return openingCount->load() == expected;
        };
        auto verifyOpeningInside = [openingPoint, bounds]()
        {
            LOG_OUTPUT(L"ContextMenuOpening at (%.1f, %.1f); TextBox (%.1f, %.1f, %.1f, %.1f)",
                openingPoint->X, openingPoint->Y, bounds.X, bounds.Y, bounds.Width, bounds.Height);
            VERIFY_IS_TRUE(openingPoint->X >= bounds.X && openingPoint->X <= bounds.X + bounds.Width);
            VERIFY_IS_TRUE(openingPoint->Y >= bounds.Y && openingPoint->Y <= bounds.Y + bounds.Height);
        };

        LOG_OUTPUT(L"Positive control: with the default ContextFlyout, Shift+F10 raises ContextMenuOpening and opens a XAML flyout.");
        PressShiftF10();
        VERIFY_IS_TRUE(waitForOpenings(1));
        verifyOpeningInside();
        VERIFY_IS_TRUE(WaitForUIState([&]() { return xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(textBox->XamlRoot)->Size > 0; }),
            L"The default ContextFlyout opens");
        TestServices::KeyboardHelper->Escape();
        VERIFY_IS_TRUE(WaitForUIState([&]() { return xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(textBox->XamlRoot)->Size == 0; }));
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        xaml_primitives::FlyoutBase^ clearedFlyout = defaultFlyout;
        RunOnUIThread([&]()
        {
            textBox->ContextFlyout = nullptr;
            clearedFlyout = textBox->ContextFlyout;
        });
        VERIFY_IS_NULL(clearedFlyout);

        // With no ContextFlyout, Control::ShowContextFlyout has nothing to show; ContextMenuOpening can only come from
        // RichEdit's own context menu, which clearing the ContextFlyout re-enables.
        LOG_OUTPUT(L"Without a ContextFlyout, Shift+F10 raises ContextMenuOpening from RichEdit's menu and opens no XAML popup.");
        PressShiftF10();
        VERIFY_IS_TRUE(waitForOpenings(2), L"The re-enabled RichEdit context menu raises ContextMenuOpening");
        verifyOpeningInside();
        TestServices::WindowHelper->WaitForIdle();
        const auto quietUntil = std::chrono::steady_clock::now() + 1s;
        do
        {
            VERIFY_ARE_EQUAL(0u, GetOpenPopupCount(textBox), L"No XAML flyout opens");
            Sleep(100);
        } while (std::chrono::steady_clock::now() < quietUntil);
        // Dismisses the system PopupMenu in case the host can show one.
        TestServices::KeyboardHelper->Escape();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2, openingCount->load());

        // The pointer-invoked RichEdit menu is re-enabled as well: a right click inside the text raises it.
        LOG_OUTPUT(L"Without a ContextFlyout, a right click inside the text raises ContextMenuOpening from RichEdit's menu.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        const wf::Point rightClickPoint = GetCharacterPoint(textBox, 2, false, 1.0f);
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, rightClickPoint);
        VERIFY_IS_TRUE(waitForOpenings(3), L"A right click raises ContextMenuOpening from the re-enabled RichEdit menu");
        LOG_OUTPUT(L"Right click at (%.1f, %.1f)", rightClickPoint.X, rightClickPoint.Y);
        verifyOpeningInside();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0u, GetOpenPopupCount(textBox), L"No XAML flyout opens");
        TestServices::KeyboardHelper->Escape();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(3, openingCount->load());

        xaml_controls::MenuFlyout^ menuFlyout = nullptr;
        bool flyoutAssigned = false;
        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        RunOnUIThread([&]()
        {
            menuFlyout = ref new xaml_controls::MenuFlyout();
            auto item = ref new xaml_controls::MenuFlyoutItem();
            item->Text = L"Item";
            menuFlyout->Items->Append(item);
            openedRegistration.Attach(menuFlyout, [openedEvent]() { openedEvent->Set(); });
            closedRegistration.Attach(menuFlyout, [closedEvent]() { closedEvent->Set(); });
            textBox->ContextFlyout = menuFlyout;
            flyoutAssigned = ControlHelper::AreSameObject(textBox->ContextFlyout, menuFlyout);
        });
        VERIFY_IS_TRUE(flyoutAssigned);
        auto hideMenuFlyout = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { menuFlyout->Hide(); }); } catch (...) {}
        });

        LOG_OUTPUT(L"With a new MenuFlyout, Shift+F10 raises ContextMenuOpening once more and opens the MenuFlyout.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        PressShiftF10();
        VERIFY_IS_TRUE(openedEvent->WaitForNoThrow(5000ms));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_GREATER_THAN(GetOpenPopupCount(textBox), 0u);
        VERIFY_ARE_EQUAL(4, openingCount->load());

        TestServices::KeyboardHelper->Escape();
        VERIFY_IS_TRUE(closedEvent->WaitForNoThrow(5000ms));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0u, GetOpenPopupCount(textBox));
    }

    void TextBoxBaseInputIntegrationTests::VerifyShiftF10ContextFlyoutInRightToLeftTextBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ ltrTextBox = nullptr;
        xaml_controls::TextBox^ rtlTextBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            ltrTextBox = CreateTextBox(L"abcdefgh");
            rtlTextBox = CreateTextBox(L"abcdefgh");
            rtlTextBox->FlowDirection = xaml::FlowDirection::RightToLeft;
            root->Children->Append(ltrTextBox);
            root->Children->Append(rtlTextBox);
        });
        ShowContent(root, rtlTextBox);

        // Requests the context menu with Shift+F10 for a selection and returns the anchor reported by ContextMenuOpening,
        // which is raised before the default ContextFlyout opens (handling it keeps the flyout closed).
        auto requestContextMenu = [&](xaml_controls::TextBox^ textBox, int start, int length)
        {
            auto openingEvent = std::make_shared<Event>();
            auto openingPoint = std::make_shared<wf::Point>();
            auto openingRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
            RunOnUIThread([&]()
            {
                openingRegistration.Attach(textBox, ref new xaml_controls::ContextMenuOpeningEventHandler(
                    [openingEvent, openingPoint](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
                    {
                        args->Handled = true;
                        *openingPoint = wf::Point(static_cast<float>(args->CursorLeft), static_cast<float>(args->CursorTop));
                        openingEvent->Set();
                    }));
            });
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { textBox->Select(start, length); });
            VERIFY_IS_TRUE(WaitForUIState([&]() { return textBox->SelectionStart == start && textBox->SelectionLength == length; }));
            PressShiftF10();
            VERIFY_IS_TRUE(openingEvent->WaitForNoThrow(5000ms));
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, openingEvent->TimesFired());
            VERIFY_ARE_EQUAL(0u, GetOpenPopupCount(textBox), L"Guard: the handled event leaves no flyout open before the next request");
            LOG_OUTPUT(L"Selection (%d, %d): anchor (%.2f, %.2f)", start, length, openingPoint->X, openingPoint->Y);
            return *openingPoint;
        };

        // A = [2,5); B = [0,5) shares A's end; C = [2,7) shares A's start.
        LOG_OUTPUT(L"LTR: the anchor follows the selection end.");
        const wf::Point ltrA = requestContextMenu(ltrTextBox, 2, 3);
        const wf::Point ltrB = requestContextMenu(ltrTextBox, 0, 5);
        const wf::Point ltrC = requestContextMenu(ltrTextBox, 2, 5);
        LOG_OUTPUT(L"RTL: the anchor follows the selection start.");
        const wf::Point rtlA = requestContextMenu(rtlTextBox, 2, 3);
        const wf::Point rtlB = requestContextMenu(rtlTextBox, 0, 5);
        const wf::Point rtlC = requestContextMenu(rtlTextBox, 2, 5);

        VERIFY_ARE_EQUAL(ltrA.X, ltrB.X);
        VERIFY_IS_GREATER_THAN(std::abs(ltrA.X - ltrC.X), 5.0f);
        VERIFY_ARE_EQUAL(rtlA.X, rtlC.X);
        VERIFY_IS_GREATER_THAN(std::abs(rtlA.X - rtlB.X), 5.0f);
        VERIFY_IS_TRUE(ltrA.Y == ltrB.Y && ltrA.Y == ltrC.Y);
        VERIFY_IS_TRUE(rtlA.Y == rtlB.Y && rtlA.Y == rtlC.Y);
    }

    void TextBoxBaseInputIntegrationTests::VerifyClearedSelectionHighlightColorIsRecreatedOnRender()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBox^ referenceTextBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"hello");
            referenceTextBox = CreateTextBox(L"reference");
            root->Children->Append(textBox);
            root->Children->Append(referenceTextBox);
        });
        ShowContent(root, referenceTextBox);

        auto changedEvent = std::make_shared<Event>();
        long long callbackToken = 0;
        RunOnUIThread([&]()
        {
            textBox->SelectionHighlightColor = nullptr;
            callbackToken = textBox->RegisterPropertyChangedCallback(xaml_controls::TextBox::SelectionHighlightColorProperty,
                ref new xaml::DependencyPropertyChangedCallback([changedEvent](xaml::DependencyObject^, xaml::DependencyProperty^)
                {
                    changedEvent->Set();
                }));
        });
        auto unregister = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { textBox->UnregisterPropertyChangedCallback(xaml_controls::TextBox::SelectionHighlightColorProperty, callbackToken); }); } catch (...) {}
        });

        LOG_OUTPUT(L"Focus the TextBox and select its text without reading SelectionHighlightColor.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->SelectAll(); });
        const bool recreated = changedEvent->WaitForNoThrow(5000ms);
        TestServices::WindowHelper->WaitForIdle();
        const int callbacksBeforeRead = changedEvent->TimesFired();
        VERIFY_IS_TRUE(recreated);
        VERIFY_ARE_EQUAL(1, callbacksBeforeRead);

        bool hasBrush = false;
        bool referenceHasBrush = false;
        wu::Color color{};
        wu::Color referenceColor{};
        RunOnUIThread([&]()
        {
            referenceTextBox->SelectionHighlightColor = nullptr;
            auto brush = textBox->SelectionHighlightColor;
            auto referenceBrush = referenceTextBox->SelectionHighlightColor;
            hasBrush = brush != nullptr;
            referenceHasBrush = referenceBrush != nullptr;
            if (hasBrush) { color = brush->Color; }
            if (referenceHasBrush) { referenceColor = referenceBrush->Color; }
        });
        LOG_OUTPUT(L"Recreated #%02x%02x%02x%02x, default #%02x%02x%02x%02x", color.A, color.R, color.G, color.B,
            referenceColor.A, referenceColor.R, referenceColor.G, referenceColor.B);
        VERIFY_IS_TRUE(hasBrush);
        VERIFY_IS_TRUE(referenceHasBrush);
        VERIFY_IS_TRUE(color.A == referenceColor.A && color.R == referenceColor.R && color.G == referenceColor.G && color.B == referenceColor.B);
        VERIFY_ARE_EQUAL(1, changedEvent->TimesFired());
    }

    void TextBoxBaseInputIntegrationTests::VerifyRetemplatingMovesTextViewBetweenContentHosts()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"abc");
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);

        xaml_controls::ControlTemplate^ defaultTemplate = nullptr;
        xaml_controls::ScrollViewer^ scrollViewerHost = nullptr;
        Platform::Object^ view = nullptr;
        RunOnUIThread([&]()
        {
            defaultTemplate = textBox->Template;
            scrollViewerHost = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            if (scrollViewerHost)
            {
                view = scrollViewerHost->Content;
            }
        });
        VERIFY_IS_NOT_NULL(scrollViewerHost);
        VERIFY_IS_NOT_NULL(view);

        LOG_OUTPUT(L"Re-template with a Grid content host: the view leaves the held ScrollViewer and becomes the Grid's only child.");
        xaml_controls::Grid^ gridHost = nullptr;
        Platform::Object^ oldScrollViewerContent = nullptr;
        unsigned int gridChildCount = 0;
        bool gridHoldsView = false;
        RunOnUIThread([&]()
        {
            textBox->Template = LoadTextBoxTemplate(L"<Grid x:Name='ContentElement'/>");
            textBox->UpdateLayout();
            gridHost = dynamic_cast<xaml_controls::Grid^>(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            oldScrollViewerContent = scrollViewerHost->Content;
            if (gridHost)
            {
                gridChildCount = gridHost->Children->Size;
                gridHoldsView = gridChildCount == 1 && ControlHelper::AreSameObject(gridHost->Children->GetAt(0), view);
            }
        });
        VERIFY_IS_NOT_NULL(gridHost);
        VERIFY_IS_NULL(oldScrollViewerContent);
        VERIFY_ARE_EQUAL(1u, gridChildCount);
        VERIFY_IS_TRUE(gridHoldsView);

        LOG_OUTPUT(L"Restoring the default template removes the view from the Grid, attaches it to a new ScrollViewer and the TextBox accepts typing.");
        bool newHostHoldsView = false;
        bool newHostIsOld = true;
        RunOnUIThread([&]()
        {
            textBox->Template = defaultTemplate;
            textBox->UpdateLayout();
            gridChildCount = gridHost->Children->Size;
            auto newHost = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            if (newHost)
            {
                newHostIsOld = ControlHelper::AreSameObject(newHost, scrollViewerHost);
                newHostHoldsView = ControlHelper::AreSameObject(newHost->Content, view);
            }
        });
        VERIFY_ARE_EQUAL(0u, gridChildCount);
        VERIFY_IS_FALSE(newHostIsOld);
        VERIFY_IS_TRUE(newHostHoldsView);

        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Select(3, 0); });
        VERIFY_IS_TRUE(WaitForUIState([&]() { return textBox->SelectionStart == 3 && textBox->SelectionLength == 0; }));
        TestServices::KeyboardHelper->PressKeySequence(L"d");
        VERIFY_IS_TRUE(WaitForUIState([&]() { return ToStd(textBox->Text) == L"abcd"; }));
    }

    void TextBoxBaseInputIntegrationTests::VerifyXButtonClickDoesNotMoveCaretOrEditText()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto pressedCount = std::make_shared<std::atomic<int>>(0);
        auto releasedCount = std::make_shared<std::atomic<int>>(0);
        auto xButtonOnPress = std::make_shared<std::atomic<bool>>(false);
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"hello world");
            textBox->AddHandler(xaml::UIElement::PointerPressedEvent, ref new xaml_input::PointerEventHandler(
                [pressedCount, xButtonOnPress](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
                {
                    xButtonOnPress->store(args->GetCurrentPoint(safe_cast<xaml::UIElement^>(sender))->Properties->IsXButton1Pressed);
                    ++(*pressedCount);
                }), true);
            textBox->AddHandler(xaml::UIElement::PointerReleasedEvent, ref new xaml_input::PointerEventHandler(
                [releasedCount](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++(*releasedCount); }), true);
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Select(2, 0); });
        VERIFY_IS_TRUE(WaitForUIState([&]() { return textBox->SelectionStart == 2 && textBox->SelectionLength == 0; }));

        // The test input helper only injects the left, right and middle buttons, so the extended button is sent with
        // SendInput at the current cursor position, which is first moved inside "world".
        TestServices::InputHelper->MoveMouse(GetCharacterPoint(textBox, 8, false, 1.0f));
        TestServices::WindowHelper->WaitForIdle();

        auto sendXButton = [](DWORD flags)
        {
            INPUT input = {};
            input.type = INPUT_MOUSE;
            input.mi.dwFlags = flags;
            input.mi.mouseData = XBUTTON1;
            return ::SendInput(1, &input, sizeof(INPUT)) == 1;
        };
        bool xButtonDown = false;
        auto releaseXButton = wil::scope_exit([&]()
        {
            if (xButtonDown)
            {
                sendXButton(MOUSEEVENTF_XUP);
            }
        });
        auto waitForCount = [](const std::shared_ptr<std::atomic<int>>& counter, int expected)
        {
            const auto deadline = std::chrono::steady_clock::now() + 5s;
            while (counter->load() < expected && std::chrono::steady_clock::now() < deadline)
            {
                Sleep(20);
            }
            return counter->load() >= expected;
        };

        xButtonDown = true;
        VERIFY_IS_TRUE(sendXButton(MOUSEEVENTF_XDOWN));
        const bool pressed = waitForCount(pressedCount, 1);
        xButtonDown = false;
        VERIFY_IS_TRUE(sendXButton(MOUSEEVENTF_XUP));
        const bool released = waitForCount(releasedCount, 1);
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(pressed);
        VERIFY_IS_TRUE(xButtonOnPress->load());
        VERIFY_IS_TRUE(released);
        xaml::FocusState focusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]() { focusState = textBox->FocusState; });
        VERIFY_ARE_NOT_EQUAL(static_cast<int>(xaml::FocusState::Unfocused), static_cast<int>(focusState));
        const TextBoxState state = ReadState(textBox);
        VERIFY_ARE_EQUAL(std::wstring(L"hello world"), state.text);
        VERIFY_ARE_EQUAL(2, state.selectionStart);
        VERIFY_ARE_EQUAL(0, state.selectionLength);
    }

    void TextBoxBaseInputIntegrationTests::VerifyProgrammaticSelectAfterTextAppendScrollsCaretIntoView()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = CreateTextBox(L"line 0\rline 1");
            textBox->AcceptsReturn = true;
            textBox->TextWrapping = xaml::TextWrapping::Wrap;
            textBox->Height = 120;
            root->Children->Append(textBox);
        });
        ShowContent(root, textBox);
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        double offsetBefore = -1;
        RunOnUIThread([&]()
        {
            scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            offsetBefore = scrollViewer ? scrollViewer->VerticalOffset : -1;
        });
        VERIFY_IS_NOT_NULL(scrollViewer);
        VERIFY_ARE_EQUAL(0.0, offsetBefore);

        LOG_OUTPUT(L"Append 40 lines and move the caret to the end in the same UI tick.");
        int length = 0;
        RunOnUIThread([&]()
        {
            std::wstring text = L"line 0\rline 1";
            for (int i = 2; i < 42; i++)
            {
                text += L"\rline " + std::to_wstring(i);
            }
            textBox->Text = ref new Platform::String(text.c_str());
            length = static_cast<int>(text.size());
            textBox->Select(length, 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        double offset = 0, viewport = 0, extent = 0;
        int selectionStart = -1;
        VERIFY_IS_TRUE(WaitForUIState([&]()
        {
            offset = scrollViewer->VerticalOffset;
            viewport = scrollViewer->ViewportHeight;
            extent = scrollViewer->ExtentHeight;
            selectionStart = textBox->SelectionStart;
            return offset > 0 && offset + viewport >= extent - 1;
        }));
        LOG_OUTPUT(L"Offset %f, viewport %f, extent %f, caret %d of %d", offset, viewport, extent, selectionStart, length);
        VERIFY_ARE_EQUAL(length, selectionStart);
        VERIFY_IS_GREATER_THAN(extent, viewport * 2);
    }

} } } } } }
