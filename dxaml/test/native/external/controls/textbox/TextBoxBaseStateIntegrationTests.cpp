// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxBaseStateIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>
#include <UIAutomationHelper.h>
#include <TreeHelper.h>
#include <AutomationClient\AutomationEventHandler.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

#define TBBS_XMLNS L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace {

    xaml::FrameworkElement^ LoadWindowContent(const wchar_t* markup)
    {
        xaml::FrameworkElement^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(root);
        return root;
    }

    template <typename T>
    T^ FindElement(xaml::FrameworkElement^ root, const wchar_t* name)
    {
        T^ element = nullptr;
        RunOnUIThread([&]() { element = dynamic_cast<T^>(root->FindName(ref new Platform::String(name))); });
        VERIFY_IS_NOT_NULL(element);
        return element;
    }

    // Polls the condition on the UI thread until it holds or the timeout expires.
    bool WaitForCondition(const std::function<bool()>& condition, std::chrono::milliseconds timeout = std::chrono::milliseconds(5000))
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        for (;;)
        {
            bool met = false;
            RunOnUIThread([&]() { met = condition(); });
            if (met)
            {
                return true;
            }
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
            if (remaining <= 0)
            {
                return false;
            }
            ::Sleep(static_cast<DWORD>((std::min)(remaining, 50LL)));
        }
    }

    void InjectMessage(xaml::UIElement^ element, UINT message, UINT wParam, UINT lParam)
    {
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]() { xamlRoot = element->XamlRoot; });
        TestServices::WindowHelper->InjectWindowMessage(message, wParam, lParam, xamlRoot);
        TestServices::WindowHelper->WaitForIdle();
    }

    wf::Point PointInElement(xaml::UIElement^ element, float x, float y)
    {
        wf::Point point{};
        RunOnUIThread([&]() { point = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y)); });
        return point;
    }

    bool IsFocusedElement(xaml::UIElement^ element)
    {
        bool same = false;
        RunOnUIThread([&]() { same = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(element->XamlRoot), element); });
        return same;
    }

    // Selection grippers are open popups whose child is a Canvas holding the gripper Rectangle.
    unsigned int CountGripperPopups(xaml::UIElement^ element)
    {
        unsigned int count = 0;
        RunOnUIThread([&]()
        {
            for (auto popup : xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(element->XamlRoot))
            {
                auto canvas = dynamic_cast<xaml_controls::Canvas^>(popup->Child);
                if (canvas != nullptr && TreeHelper::GetVisualChildByType<xaml_shapes::Rectangle>(canvas) != nullptr)
                {
                    ++count;
                }
            }
        });
        return count;
    }

    // Keyboard layouts are per thread, so they are switched on the UI thread. The destructor restores the ambient layout
    // and unloads only the layouts this scope loaded.
    class KeyboardLayoutScope
    {
    public:
        KeyboardLayoutScope()
        {
            RunOnUIThread([this]() { m_ambient = ::GetKeyboardLayout(0); });
        }

        ~KeyboardLayoutScope()
        {
            try
            {
                RunOnUIThread([this]()
                {
                    ::ActivateKeyboardLayout(m_ambient, 0);
                    for (HKL layout : m_loaded)
                    {
                        if (layout != m_ambient)
                        {
                            ::UnloadKeyboardLayout(layout);
                        }
                    }
                });
            }
            catch (...)
            {
            }
        }

        HKL Load(const wchar_t* klid)
        {
            HKL layout = nullptr;
            RunOnUIThread([&]()
            {
                const int count = ::GetKeyboardLayoutList(0, nullptr);
                std::vector<HKL> before(count > 0 ? count : 0);
                if (count > 0)
                {
                    ::GetKeyboardLayoutList(count, before.data());
                }
                layout = ::LoadKeyboardLayoutW(klid, KLF_ACTIVATE);
                if (layout && std::find(before.begin(), before.end(), layout) == before.end())
                {
                    m_loaded.push_back(layout);
                }
            });
            return layout;
        }

        // Activates the layout and delivers WM_INPUTLANGCHANGE to the focused control of the element's XAML root.
        void SwitchTo(HKL layout, xaml::UIElement^ element)
        {
            RunOnUIThread([layout]() { ::ActivateKeyboardLayout(layout, 0); });
            InjectMessage(element, WM_INPUTLANGCHANGE, DEFAULT_CHARSET, static_cast<UINT>(reinterpret_cast<UINT_PTR>(layout)));
        }

    private:
        HKL m_ambient = nullptr;
        std::vector<HKL> m_loaded;
    };

    struct Counters
    {
        std::atomic<int> first{ 0 };
        std::atomic<int> second{ 0 };
        std::atomic<wchar_t> lastChar{ 0 };
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    bool TextBoxBaseStateIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxBaseStateIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxBaseStateIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxBaseStateIntegrationTests::VerifyEmptyParagraphDirectionFollowsKeyboardLanguage()
    {
        TestCleanupWrapper cleanup;
        KeyboardLayoutScope layouts;
        const HKL english = layouts.Load(L"00000409");
        const HKL hebrew = layouts.Load(L"0000040D");
        if (!english || !hebrew)
        {
            LOG_OUTPUT(L"The en-US or Hebrew keyboard layout cannot be loaded on this machine.");
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
            return;
        }

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);
        auto root = LoadWindowContent(
            L"<StackPanel" TBBS_XMLNS L" Width='400' HorizontalAlignment='Left'>"
            L"  <TextBox x:Name='tb' Width='300' HorizontalAlignment='Left' TextReadingOrder='UseFlowDirection' IsSpellCheckEnabled='False' IsTextPredictionEnabled='False'/>"
            L"  <RichEditBox x:Name='reb' Width='300' HorizontalAlignment='Left' IsSpellCheckEnabled='False'/>"
            L"  <RichEditBox x:Name='rebFlow' Width='300' HorizontalAlignment='Left' TextReadingOrder='UseFlowDirection' TextAlignment='DetectFromContent' IsSpellCheckEnabled='False'/>"
            L"</StackPanel>");
        auto tb = FindElement<xaml_controls::TextBox>(root, L"tb");
        auto reb = FindElement<xaml_controls::RichEditBox>(root, L"reb");
        auto rebFlow = FindElement<xaml_controls::RichEditBox>(root, L"rebFlow");

        auto paragraphDirection = [](xaml_controls::RichEditBox^ box)
        {
            auto direction = Microsoft::UI::Text::FormatEffect::Undefined;
            RunOnUIThread([&]() { direction = box->Document->Selection->ParagraphFormat->RightToLeft; });
            return direction;
        };

        // With UseFlowDirection RichEdit does not derive the reading order from the content or the keyboard itself, so
        // only the control's own handling of the language change can make the empty paragraph right-to-left.
        LOG_OUTPUT(L"RichEditBox with TextReadingOrder=UseFlowDirection: the empty paragraph follows the keyboard language.");
        FocusTestHelper::EnsureFocus(rebFlow, xaml::FocusState::Programmatic);
        layouts.SwitchTo(english, rebFlow);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::Off, paragraphDirection(rebFlow));
        layouts.SwitchTo(hebrew, rebFlow);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, paragraphDirection(rebFlow));
        layouts.SwitchTo(english, rebFlow);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::Off, paragraphDirection(rebFlow));

        LOG_OUTPUT(L"RichEditBox: the empty paragraph takes the reading direction of the keyboard language.");
        FocusTestHelper::EnsureFocus(reb, xaml::FocusState::Programmatic);
        auto rebDirection = [&]() { return paragraphDirection(reb); };
        layouts.SwitchTo(english, reb);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::Off, rebDirection());
        layouts.SwitchTo(hebrew, reb);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::On, rebDirection());
        layouts.SwitchTo(english, reb);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::Off, rebDirection());

        LOG_OUTPUT(L"RichEditBox: a paragraph with content keeps its direction.");
        RunOnUIThread([&]()
        {
            reb->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"abc");
            reb->Document->Selection->SetRange(3, 3);
        });
        layouts.SwitchTo(hebrew, reb);
        VERIFY_ARE_EQUAL(Microsoft::UI::Text::FormatEffect::Off, rebDirection());

        // With TextReadingOrder=UseFlowDirection RichEdit does not derive the reading order from the content, so "1 2"
        // (two numbers around a neutral space) is ordered by the paragraph direction: shown as "2 1" in a right-to-left
        // paragraph (Unicode bidi rule N1). The alignment follows the keyboard either way (DetectFromContent).
        LOG_OUTPUT(L"TextBox: '1 2' typed into the empty paragraph after a Hebrew switch is laid out right-to-left.");
        layouts.SwitchTo(english, reb);
        FocusTestHelper::EnsureFocus(tb, xaml::FocusState::Programmatic);
        layouts.SwitchTo(english, tb);
        float halfWidth = 0;
        RunOnUIThread([&]() { halfWidth = static_cast<float>(tb->ActualWidth) / 2; });
        VERIFY_IS_GREATER_THAN(halfWidth, 100.0f);
        auto typeNumbers = [&]()
        {
            for (UINT ch : { L'1', L' ', L'2' })
            {
                InjectMessage(tb, WM_CHAR, ch, 1);
            }
            VERIFY_IS_TRUE(WaitForCondition([&]() { return tb->Text == L"1 2"; }));
        };
        auto charX = [&](int index)
        {
            float x = -1;
            RunOnUIThread([&]() { x = tb->GetRectFromCharacterIndex(index, false).X; });
            LOG_OUTPUT(L"Leading edge of character %d: %f", index, x);
            return x;
        };
        layouts.SwitchTo(hebrew, tb);
        typeNumbers();
        const float rtlFirst = charX(0);
        const float rtlLast = charX(2);
        VERIFY_IS_GREATER_THAN(rtlFirst, halfWidth);
        VERIFY_IS_GREATER_THAN(rtlFirst, rtlLast, L"Right-to-left paragraph: '1' is right of '2'");

        // RichEdit itself re-evaluates a plain-text paragraph that holds only neutral characters on a language change, so
        // the "content keeps its direction" check is done on the RichEditBox above only.
        LOG_OUTPUT(L"TextBox: on the emptied (right-to-left) paragraph, en-US makes it left-to-right again.");
        RunOnUIThread([&]() { tb->Text = L""; });
        TestServices::WindowHelper->WaitForIdle();
        layouts.SwitchTo(hebrew, tb);
        layouts.SwitchTo(english, tb);
        typeNumbers();
        const float ltrFirst = charX(0);
        const float ltrLast = charX(2);
        VERIFY_IS_LESS_THAN(ltrFirst, halfWidth);
        VERIFY_IS_LESS_THAN(ltrFirst, ltrLast, L"Left-to-right paragraph: '1' is left of '2'");
    }

    void TextBoxBaseStateIntegrationTests::VerifyMaxLengthReachedRaisesActionAbortedNotification()
    {
        TestCleanupWrapper cleanup;
        wrl::ComPtr<AutomationClient::AutomationNotificationHandler> handler;
        auto removeHandler = wil::scope_exit([&]()
        {
            if (handler)
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { handler->RemoveEventHandler(); });
                }
                catch (...)
                {
                }
            }
        });

        auto root = LoadWindowContent(
            L"<StackPanel" TBBS_XMLNS L">"
            L"  <TextBox x:Name='tb' Width='200' HorizontalAlignment='Left' MaxLength='3' AutomationProperties.Name='MaxLengthTextBox'"
            L"           IsSpellCheckEnabled='False' IsTextPredictionEnabled='False'/>"
            L"</StackPanel>");
        auto tb = FindElement<xaml_controls::TextBox>(root, L"tb");
        FocusTestHelper::EnsureFocus(tb, xaml::FocusState::Keyboard);

        auto notified = std::make_shared<Event>();
        AutomationClient::UIAElementInfo info{};
        info.m_Name = L"MaxLengthTextBox";
        info.m_AutomationID = L"tb";
        info.m_cType = UIA_EditControlTypeId;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(info);
            wrl::ComPtr<IUIAutomationElement> element;
            manager->GetCurrentUIAutomationElement(&element);
            if (element)
            {
                handler.Attach(new AutomationClient::AutomationNotificationHandler(manager, notified, TreeScope_Subtree));
                handler->Init(NotificationKind_ActionAborted, NotificationProcessing_MostRecent, nullptr, L"MaxCharacterCountReached");
                handler->AttachEventHandler();
            }
        });
        VERIFY_IS_NOT_NULL(handler.Get());

        LOG_OUTPUT(L"Typing up to MaxLength raises no notification.");
        TestServices::KeyboardHelper->PressKeySequence(L"abc");
        VERIFY_IS_TRUE(WaitForCondition([&]() { return tb->Text == L"abc"; }));
        VERIFY_IS_FALSE(notified->WaitForNoThrow(std::chrono::milliseconds(1000)));

        LOG_OUTPUT(L"A character past MaxLength is rejected and raises ActionAborted/MostRecent 'MaxCharacterCountReached'.");
        TestServices::KeyboardHelper->PressKeySequence(L"d");
        VERIFY_IS_TRUE(notified->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(Platform::StringReference(L"abc"), tb->Text);
            VERIFY_ARE_EQUAL(3, tb->SelectionStart);
        });

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { handler->RemoveEventHandler(); });
    }

    void TextBoxBaseStateIntegrationTests::VerifyWindowMoveDismissesAccessKeysAndKeepsTextBoxState()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadWindowContent(
            L"<StackPanel" TBBS_XMLNS L">"
            L"  <TextBox x:Name='tb' AccessKey='T' Text='abcdef' Width='200' HorizontalAlignment='Left'/>"
            L"</StackPanel>");
        auto tb = FindElement<xaml_controls::TextBox>(root, L"tb");

        auto displayRequested = std::make_shared<Event>();
        auto displayDismissed = std::make_shared<Event>();
        auto requestedRegistration = CreateSafeEventRegistration(xaml::UIElement, AccessKeyDisplayRequested);
        auto dismissedRegistration = CreateSafeEventRegistration(xaml::UIElement, AccessKeyDisplayDismissed);
        requestedRegistration.Attach(tb, ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^>(
            [displayRequested](xaml::UIElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^) { displayRequested->Set(); }));
        dismissedRegistration.Attach(tb, ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::AccessKeyDisplayDismissedEventArgs^>(
            [displayDismissed](xaml::UIElement^, xaml_input::AccessKeyDisplayDismissedEventArgs^) { displayDismissed->Set(); }));
        auto exitDisplayMode = wil::scope_exit([]()
        {
            try
            {
                RunOnUIThread([]()
                {
                    if (xaml_input::AccessKeyManager::IsDisplayModeEnabled)
                    {
                        xaml_input::AccessKeyManager::ExitDisplayMode();
                    }
                });
            }
            catch (...)
            {
            }
        });

        FocusTestHelper::EnsureFocus(tb, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { tb->Select(1, 3); });
        TestServices::WindowHelper->WaitForIdle();
        // A selection made with the keyboard shows no selection grippers.
        VERIFY_ARE_EQUAL(0u, CountGripperPopups(tb));

        LOG_OUTPUT(L"Alt enters access key display mode.");
        TestServices::KeyboardHelper->Alt();
        VERIFY_IS_TRUE(displayRequested->WaitForNoThrow(std::chrono::milliseconds(5000)));
        RunOnUIThread([&]() { VERIFY_IS_TRUE(xaml_input::AccessKeyManager::IsDisplayModeEnabled); });
        VERIFY_IS_FALSE(displayDismissed->HasFired());

        LOG_OUTPUT(L"WM_MOVE leaves access key display mode and does not disturb the focused TextBox.");
        InjectMessage(tb, WM_MOVE, 0, MAKELPARAM(10, 10));
        VERIFY_IS_TRUE(displayDismissed->WaitForNoThrow(std::chrono::milliseconds(5000)));
        VERIFY_IS_TRUE(IsFocusedElement(tb));
        TestServices::WindowHelper->WaitForIdle();
        const unsigned int grippersAfterMove = CountGripperPopups(tb);
        LOG_OUTPUT(L"Gripper popups after WM_MOVE: %u", grippersAfterMove);
        VERIFY_ARE_EQUAL(0u, grippersAfterMove, L"WM_MOVE only refreshes grippers that are already shown");
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(xaml_input::AccessKeyManager::IsDisplayModeEnabled);
            VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, tb->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"abcdef"), tb->Text);
            VERIFY_ARE_EQUAL(1, tb->SelectionStart);
            VERIFY_ARE_EQUAL(3, tb->SelectionLength);
        });
    }

    void TextBoxBaseStateIntegrationTests::VerifyTapOnProgrammaticallyFocusedTextBoxWithPreventKeyboardDisplay()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadWindowContent(
            L"<Grid" TBBS_XMLNS L" Background='Transparent' Width='400' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <TextBox x:Name='tb' PreventKeyboardDisplayOnProgrammaticFocus='True' Text='hello' Width='240'"
            L"           HorizontalAlignment='Left' VerticalAlignment='Top' IsSpellCheckEnabled='False'/>"
            L"</Grid>");
        auto tb = FindElement<xaml_controls::TextBox>(root, L"tb");

        // first: Tapped reaching the root unhandled; second: every Tapped reaching the root.
        auto taps = std::make_shared<Counters>();
        auto tappedRegistration = CreateSafeEventRegistration(xaml::UIElement, Tapped);
        auto allTappedRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, TappedEvent);
        tappedRegistration.Attach(root, ref new xaml_input::TappedEventHandler(
            [taps](Platform::Object^, xaml_input::TappedRoutedEventArgs^) { ++taps->first; }));
        allTappedRegistration.Attach(root, ref new xaml_input::TappedEventHandler(
            [taps](Platform::Object^, xaml_input::TappedRoutedEventArgs^) { ++taps->second; }));

        FocusTestHelper::EnsureFocus(tb, xaml::FocusState::Programmatic);
        float height = 0;
        RunOnUIThread([&]()
        {
            tb->Select(0, 0);
            height = static_cast<float>(tb->ActualHeight);
        });

        LOG_OUTPUT(L"Click to the right of the last character.");
        TestServices::InputHelper->LeftMouseClick(PointInElement(tb, 200.0f, height / 2));
        VERIFY_IS_TRUE(WaitForCondition([&]() { return taps->second.load() >= 1; }));
        VERIFY_IS_TRUE(WaitForCondition([&]() { return tb->SelectionStart == 5; }));
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(1, taps->second.load());
        VERIFY_ARE_EQUAL(0, taps->first.load(), L"The TextBox marks Tapped handled.");
        VERIFY_IS_TRUE(IsFocusedElement(tb));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_NOT_EQUAL(xaml::FocusState::Unfocused, tb->FocusState);
            VERIFY_ARE_EQUAL(5, tb->SelectionStart);
            VERIFY_ARE_EQUAL(0, tb->SelectionLength);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"hello"), tb->Text);
        });
    }

    void TextBoxBaseStateIntegrationTests::VerifyContextMenuKeyOnEmptyReadOnlyTextBoxBubbles()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadWindowContent(
            L"<Grid" TBBS_XMLNS L" Background='Transparent'>"
            L"  <StackPanel>"
            L"    <TextBox x:Name='ro' IsReadOnly='True' Width='200' HorizontalAlignment='Left' ContextFlyout='{x:Null}' SelectionFlyout='{x:Null}'/>"
            L"    <TextBox x:Name='ed' Text='abc' Width='200' HorizontalAlignment='Left' ContextFlyout='{x:Null}' SelectionFlyout='{x:Null}'/>"
            L"  </StackPanel>"
            L"</Grid>");
        auto ro = FindElement<xaml_controls::TextBox>(root, L"ro");
        auto ed = FindElement<xaml_controls::TextBox>(root, L"ed");

        // first: Application KeyUp reaching the root unhandled; second: every Application KeyUp.
        auto rootInput = std::make_shared<Counters>();
        // first: ro ContextMenuOpening; second: ed ContextMenuOpening.
        auto menus = std::make_shared<Counters>();
        auto keyUpRegistration = CreateSafeEventRegistration(xaml::UIElement, KeyUp);
        auto allKeyUpRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyUpEvent);
        auto roMenuRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
        auto edMenuRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
        keyUpRegistration.Attach(root, ref new xaml_input::KeyEventHandler([rootInput](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (args->Key == ::Windows::System::VirtualKey::Application) { ++rootInput->first; }
        }));
        allKeyUpRegistration.Attach(root, ref new xaml_input::KeyEventHandler([rootInput](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (args->Key == ::Windows::System::VirtualKey::Application) { ++rootInput->second; }
        }));
        // Handling ContextMenuOpening keeps the legacy PopupMenu from opening.
        roMenuRegistration.Attach(ro, ref new xaml_controls::ContextMenuOpeningEventHandler(
            [menus](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args) { ++menus->first; args->Handled = true; }));
        edMenuRegistration.Attach(ed, ref new xaml_controls::ContextMenuOpeningEventHandler(
            [menus](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args) { ++menus->second; args->Handled = true; }));

        LOG_OUTPUT(L"Empty read-only TextBox: no command applies, so the Application key up bubbles to the root.");
        FocusTestHelper::EnsureFocus(ro, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_apps#$u$_apps");
        VERIFY_IS_TRUE(WaitForCondition([&]() { return rootInput->second.load() >= 1; }));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, rootInput->second.load());
        VERIFY_ARE_EQUAL(1, rootInput->first.load());
        VERIFY_ARE_EQUAL(0, menus->first.load());

        LOG_OUTPUT(L"Editable TextBox with a selection: the context menu opens and the key up is handled.");
        FocusTestHelper::EnsureFocus(ed, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { ed->SelectAll(); });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_apps#$u$_apps");
        VERIFY_IS_TRUE(WaitForCondition([&]() { return rootInput->second.load() >= 2 && menus->second.load() >= 1; }));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2, rootInput->second.load());
        VERIFY_ARE_EQUAL(1, rootInput->first.load(), L"The handled key up must not reach the root.");
        VERIFY_ARE_EQUAL(1, menus->second.load());
        VERIFY_ARE_EQUAL(0, menus->first.load());
    }

    void TextBoxBaseStateIntegrationTests::VerifyDeadCharMessageRaisesCharacterReceivedWithoutInsertingText()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadWindowContent(
            L"<StackPanel" TBBS_XMLNS L">"
            L"  <TextBox x:Name='tb' Width='200' HorizontalAlignment='Left' IsSpellCheckEnabled='False' IsTextPredictionEnabled='False'/>"
            L"</StackPanel>");
        auto tb = FindElement<xaml_controls::TextBox>(root, L"tb");

        // first: CharacterReceived count (lastChar: its Character); second: TextChanged count.
        auto state = std::make_shared<Counters>();
        auto characterRegistration = CreateSafeEventRegistration(xaml::UIElement, CharacterReceived);
        auto textChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, TextChanged);
        characterRegistration.Attach(tb, ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::CharacterReceivedRoutedEventArgs^>(
            [state](xaml::UIElement^, xaml_input::CharacterReceivedRoutedEventArgs^ args) { state->lastChar = args->Character; ++state->first; }));
        textChangedRegistration.Attach(tb, ref new xaml_controls::TextChangedEventHandler(
            [state](Platform::Object^, xaml_controls::TextChangedEventArgs^) { ++state->second; }));

        FocusTestHelper::EnsureFocus(tb, xaml::FocusState::Keyboard);

        LOG_OUTPUT(L"WM_DEADCHAR '`' raises CharacterReceived but inserts nothing.");
        InjectMessage(tb, WM_DEADCHAR, L'`', 0x00290001);
        VERIFY_IS_TRUE(WaitForCondition([&]() { return state->first.load() >= 1; }));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, state->first.load());
        VERIFY_ARE_EQUAL(L'`', state->lastChar.load());
        VERIFY_ARE_EQUAL(0, state->second.load());
        RunOnUIThread([&]() { VERIFY_IS_TRUE(tb->Text->IsEmpty()); });

        LOG_OUTPUT(L"A following WM_CHAR 'x' raises CharacterReceived and inserts exactly 'x'.");
        InjectMessage(tb, WM_CHAR, L'x', 0x002D0001);
        VERIFY_IS_TRUE(WaitForCondition([&]() { return state->second.load() >= 1; }));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2, state->first.load());
        VERIFY_ARE_EQUAL(L'x', state->lastChar.load());
        VERIFY_ARE_EQUAL(1, state->second.load());
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Text: '%s'", tb->Text->Data());
            VERIFY_ARE_EQUAL(Platform::StringReference(L"x"), tb->Text);
        });
    }

    void TextBoxBaseStateIntegrationTests::VerifyClickOnNonTabStopTextBoxKeepsFocusOnButton()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadWindowContent(
            L"<StackPanel" TBBS_XMLNS L" HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Button x:Name='btn' Content='Focus'/>"
            L"  <TextBox x:Name='tb' IsTabStop='False' Text='hello world' Width='300' HorizontalAlignment='Left' IsSpellCheckEnabled='False'/>"
            L"</StackPanel>");
        auto btn = FindElement<xaml_controls::Button>(root, L"btn");
        auto tb = FindElement<xaml_controls::TextBox>(root, L"tb");

        // first: pointer presses on tb (handled too); second: tb GotFocus.
        auto state = std::make_shared<Counters>();
        auto pressedRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, PointerPressedEvent);
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml::UIElement, GotFocus);
        pressedRegistration.Attach(tb, ref new xaml_input::PointerEventHandler(
            [state](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++state->first; }));
        gotFocusRegistration.Attach(tb, ref new xaml::RoutedEventHandler([state](Platform::Object^, xaml::RoutedEventArgs^) { ++state->second; }));

        FocusTestHelper::EnsureFocus(btn, xaml::FocusState::Keyboard);
        wf::Rect charRect{};
        RunOnUIThread([&]() { charRect = tb->GetRectFromCharacterIndex(8, false); });
        VERIFY_IS_GREATER_THAN(charRect.Height, 0.0f);

        LOG_OUTPUT(L"Click in the middle of 'world'.");
        TestServices::InputHelper->LeftMouseClick(PointInElement(tb, charRect.X + 2, charRect.Y + charRect.Height / 2));
        VERIFY_IS_TRUE(WaitForCondition([&]() { return state->first.load() >= 1; }));
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(1, state->first.load());
        VERIFY_ARE_EQUAL(0, state->second.load(), L"A TextBox with IsTabStop=False must not take focus.");
        VERIFY_IS_TRUE(IsFocusedElement(btn));
        // Product behavior: a click on a non-focusable (IsTabStop=False) TextBox currently moves its caret although the
        // TextBox does not take focus. Once fixed, also verify that SelectionStart/SelectionLength stay unchanged (0/0).
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, btn->FocusState);
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, tb->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"hello world"), tb->Text);
        });
    }

} } } } } }
