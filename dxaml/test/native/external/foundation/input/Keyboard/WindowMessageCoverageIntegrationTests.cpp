// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowMessageCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <KeyboardInjectionOverride.h>
#include <HostingCoverageTestHelpers.h>
#include <wrl.h>

#include <memory>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace
{
    enum class KeyRoute
    {
        PreviewKeyDown,
        KeyDown,
        PreviewKeyUp,
        KeyUp,
    };

    const wchar_t* KeyRouteName(KeyRoute route)
    {
        switch (route)
        {
            case KeyRoute::PreviewKeyDown: return L"PreviewKeyDown";
            case KeyRoute::KeyDown: return L"KeyDown";
            case KeyRoute::PreviewKeyUp: return L"PreviewKeyUp";
            case KeyRoute::KeyUp: return L"KeyUp";
        }
        return L"?";
    }

    struct KeyRouteRecord
    {
        KeyRoute route;
        ::Windows::System::VirtualKey key;
        IUnknown* originalSource;
    };

    // Written and read only on the UI thread. Handlers capture it by shared_ptr so a late call can't outlive it.
    struct KeyRouteLog
    {
        std::vector<KeyRouteRecord> records;
        std::shared_ptr<Event> f15KeyUp = std::make_shared<Event>();
    };

    xaml_input::KeyEventHandler^ CreateKeyRouteRecorder(const std::shared_ptr<KeyRouteLog>& log, KeyRoute route)
    {
        return ref new xaml_input::KeyEventHandler([log, route](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            log->records.push_back({ route, args->Key, IdentityOf(args->OriginalSource) });
            if (route == KeyRoute::KeyUp && args->Key == ::Windows::System::VirtualKey::F15)
            {
                log->f15KeyUp->Set();
            }
        });
    }

    // Call on the UI thread. Every routed key event seen since the last check must belong to one F15 press on the TextBox.
    void VerifyOnlyOneF15PressWasRouted(KeyRouteLog& log, IUnknown* textBoxIdentity, const wchar_t* phase)
    {
        size_t copyPasteKeyEvents = 0;
        for (const auto& record : log.records)
        {
            LOG_OUTPUT(L"%s: %s Key=%d OriginalSourceIsTextBox=%d", phase, KeyRouteName(record.route),
                static_cast<int>(record.key), record.originalSource == textBoxIdentity);
            if (record.key == ::Windows::System::VirtualKey::F16 || record.key == ::Windows::System::VirtualKey::F17)
            {
                ++copyPasteKeyEvents;
            }
        }

        VERIFY_ARE_EQUAL(static_cast<size_t>(0), copyPasteKeyEvents, L"F16 and F17 must not raise routed key events");

        const KeyRoute expectedRoutes[] = { KeyRoute::PreviewKeyDown, KeyRoute::KeyDown, KeyRoute::PreviewKeyUp, KeyRoute::KeyUp };
        VERIFY_ARE_EQUAL(static_cast<size_t>(ARRAYSIZE(expectedRoutes)), log.records.size(), phase);
        for (size_t i = 0; i < log.records.size() && i < ARRAYSIZE(expectedRoutes); ++i)
        {
            VERIFY_ARE_EQUAL(static_cast<int>(expectedRoutes[i]), static_cast<int>(log.records[i].route), phase);
            VERIFY_ARE_EQUAL(::Windows::System::VirtualKey::F15, log.records[i].key, phase);
            VERIFY_IS_TRUE(log.records[i].originalSource == textBoxIdentity, L"The key events originate at the focused TextBox");
        }

        log.records.clear();
    }

    // A Panel that does not implement IHwndComponentHost, unlike WebView2, so it does not ask to keep Tab for a hosted HWND.
    ref class WindowMessageCoverageFocusablePanel sealed : public Microsoft::UI::Xaml::Controls::Panel
    {
    public:
        WindowMessageCoverageFocusablePanel() {}
    };

    // Written on the UI thread by GotFocus/LostFocus handlers; read on the UI thread.
    struct FocusChangeLog
    {
        int panelGotFocus = 0;
        int panelLostFocus = 0;
        int nextGotFocus = 0;
        std::shared_ptr<Event> panelGotFocusEvent = std::make_shared<Event>();
        std::shared_ptr<Event> nextGotFocusEvent = std::make_shared<Event>();
    };
    // Written and read only on the UI thread. The handler captures it by shared_ptr so a late call can't outlive it.
    struct CharacterLog
    {
        struct Record
        {
            wchar_t character;
            bool isMenuKeyDown;
            bool isExtendedKey;
        };
        std::vector<Record> records;
        std::shared_ptr<Event> received = std::make_shared<Event>();
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Keyboard {

        bool WindowMessageCoverageIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool WindowMessageCoverageIntegrationTests::TestSetup()
        {
            test_infra::TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool WindowMessageCoverageIntegrationTests::TestCleanup()
        {
            test_infra::TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void WindowMessageCoverageIntegrationTests::FunctionKeysF16F17AreConsumedBeforeKeyEvents()
        {
            TestCleanupWrapper cleanup;

            xaml_controls::StackPanel^ root = nullptr;
            xaml_controls::TextBox^ textBox = nullptr;
            auto releaseElements = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        textBox = nullptr;
                        root = nullptr;
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the test elements on the UI thread failed.");
                }
            });

            auto log = std::make_shared<KeyRouteLog>();
            // Handled-events listeners on the root see every key event routed to the TextBox, even ones it handles.
            auto previewKeyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, PreviewKeyDownEvent);
            auto keyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);
            auto previewKeyUpRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, PreviewKeyUpEvent);
            auto keyUpRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyUpEvent);

            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::StackPanel();
                textBox = ref new xaml_controls::TextBox();
                textBox->Width = 200;
                textBox->Text = L"abc";
                root->Children->Append(textBox);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool ready = false;
            RunOnUIThread([&]() { ready = root != nullptr && textBox != nullptr; });
            VERIFY_IS_TRUE(ready);

            previewKeyDownRegistration.Attach(root, CreateKeyRouteRecorder(log, KeyRoute::PreviewKeyDown));
            keyDownRegistration.Attach(root, CreateKeyRouteRecorder(log, KeyRoute::KeyDown));
            previewKeyUpRegistration.Attach(root, CreateKeyRouteRecorder(log, KeyRoute::PreviewKeyUp));
            keyUpRegistration.Attach(root, CreateKeyRouteRecorder(log, KeyRoute::KeyUp));

            RestoreHostForegroundNoThrow();
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();

            IUnknown* textBoxIdentity = nullptr;
            RunOnUIThread([&]()
            {
                textBoxIdentity = IdentityOf(textBox);
                log->records.clear();
            });
            VERIFY_IS_NOT_NULL(textBoxIdentity);

            LOG_OUTPUT(L"Control: F15 is routed as ordinary key events.");
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_f15#$u$_f15");
            log->f15KeyUp->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyOnlyOneF15PressWasRouted(*log, textBoxIdentity, L"F15 control"); });

            LOG_OUTPUT(L"Press F16 (copy) and F17 (paste).");
            {
                // XAML never acknowledges these keys to the keyboard helper, so don't wait for it.
                KeyboardInjectionIgnoreEventWaitOverride noKeyEventWait;
                // Declared after the override so it still injects without waiting. If the sequence stops part way,
                // release both keys so no key stays pressed for later tests.
                auto releaseKeys = wil::scope_exit([]()
                {
                    try
                    {
                        TestServices::KeyboardHelper->PressKeySequence(L"$u$_f16#$u$_f17");
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Releasing F16 and F17 failed.");
                    }
                });
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_f16#$u$_f16#$d$_f17#$u$_f17");
                releaseKeys.release();
            }
            TestServices::WindowHelper->WaitForIdle();

            // Keyboard input is processed in order, so once this F15 is routed, F16 and F17 have been processed too.
            LOG_OUTPUT(L"Barrier: F15 after F16/F17 is still routed.");
            log->f15KeyUp->Reset();
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_f15#$u$_f15");
            log->f15KeyUp->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            // The copy/paste effect is not asserted. ProcessCopyAndPaste looks up the focused element in the CoreWindow
            // content root, which is empty for desktop/island content, so F16/F17 copy and paste nothing here; once it
            // uses the content root that received the key, add an assertion that F17 pastes into the focused TextBox.
            RunOnUIThread([&]()
            {
                VerifyOnlyOneF15PressWasRouted(*log, textBoxIdentity, L"F16/F17 then F15");

                const auto focused = xaml_input::FocusManager::GetFocusedElement(textBox->XamlRoot);
                LOG_OUTPUT(L"Focused element is the TextBox: %d, TextBox FocusState=%d",
                    IdentityOf(focused) == textBoxIdentity, static_cast<int>(textBox->FocusState));
                VERIFY_IS_TRUE(IdentityOf(focused) == textBoxIdentity, L"The TextBox keeps focus");
                VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, textBox->FocusState);
            });
        }

        void WindowMessageCoverageIntegrationTests::TabMovesFocusOutOfFocusableCustomPanel()
        {
            TestCleanupWrapper cleanup;

            xaml_controls::StackPanel^ root = nullptr;
            WindowMessageCoverageFocusablePanel^ panel = nullptr;
            xaml_controls::Button^ next = nullptr;
            auto releaseElements = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        next = nullptr;
                        panel = nullptr;
                        root = nullptr;
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the test elements on the UI thread failed.");
                }
            });

            auto log = std::make_shared<FocusChangeLog>();
            auto panelGotFocusRegistration = CreateSafeEventRegistration(xaml::UIElement, GotFocus);
            auto panelLostFocusRegistration = CreateSafeEventRegistration(xaml::UIElement, LostFocus);
            auto nextGotFocusRegistration = CreateSafeEventRegistration(xaml::UIElement, GotFocus);

            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::StackPanel();
                panel = ref new WindowMessageCoverageFocusablePanel();
                panel->Width = 50;
                panel->Height = 50;
                panel->IsTabStop = true;
                next = ref new xaml_controls::Button();
                next->Content = L"Next";
                root->Children->Append(panel);
                root->Children->Append(next);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool ready = false;
            RunOnUIThread([&]() { ready = root != nullptr && panel != nullptr && next != nullptr; });
            VERIFY_IS_TRUE(ready);

            panelGotFocusRegistration.Attach(panel, ref new xaml::RoutedEventHandler([log](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++log->panelGotFocus;
                log->panelGotFocusEvent->Set();
            }));
            panelLostFocusRegistration.Attach(panel, ref new xaml::RoutedEventHandler([log](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++log->panelLostFocus;
            }));
            nextGotFocusRegistration.Attach(next, ref new xaml::RoutedEventHandler([log](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++log->nextGotFocus;
                log->nextGotFocusEvent->Set();
            }));

            RestoreHostForegroundNoThrow();
            FocusTestHelper::EnsureFocus(static_cast<xaml::UIElement^>(panel), xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();

            const auto verifyFocus = [&](const wchar_t* phase, bool panelFocused)
            {
                RunOnUIThread([&]()
                {
                    const auto focused = IdentityOf(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot));
                    LOG_OUTPUT(L"%s: focused is panel=%d next=%d; panel FocusState=%d next FocusState=%d; GotFocus panel=%d next=%d; panel LostFocus=%d",
                        phase, focused == IdentityOf(panel), focused == IdentityOf(next),
                        static_cast<int>(panel->FocusState), static_cast<int>(next->FocusState),
                        log->panelGotFocus, log->nextGotFocus, log->panelLostFocus);

                    VERIFY_IS_TRUE(focused == (panelFocused ? IdentityOf(panel) : IdentityOf(next)), phase);
                    VERIFY_ARE_EQUAL(panelFocused ? xaml::FocusState::Keyboard : xaml::FocusState::Unfocused, panel->FocusState, phase);
                    VERIFY_ARE_EQUAL(panelFocused ? xaml::FocusState::Unfocused : xaml::FocusState::Keyboard, next->FocusState, phase);
                });
            };

            verifyFocus(L"Before Tab", true /* panelFocused */);
            RunOnUIThread([&]()
            {
                log->panelGotFocus = 0;
                log->panelLostFocus = 0;
                log->nextGotFocus = 0;
                log->panelGotFocusEvent->Reset();
                log->nextGotFocusEvent->Reset();
            });

            LOG_OUTPUT(L"Tab from the focused panel moves focus to the next element.");
            TestServices::KeyboardHelper->Tab();
            log->nextGotFocusEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            verifyFocus(L"After Tab", false /* panelFocused */);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, log->nextGotFocus);
                VERIFY_ARE_EQUAL(1, log->panelLostFocus);
                VERIFY_ARE_EQUAL(0, log->panelGotFocus);
            });

            LOG_OUTPUT(L"Shift+Tab moves focus back to the panel.");
            TestServices::KeyboardHelper->ShiftTab();
            log->panelGotFocusEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            verifyFocus(L"After Shift+Tab", true /* panelFocused */);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, log->nextGotFocus);
                VERIFY_ARE_EQUAL(1, log->panelLostFocus);
                VERIFY_ARE_EQUAL(1, log->panelGotFocus);
            });
        }

        void WindowMessageCoverageIntegrationTests::CharacterReceivedReportsExtendedKeyStatus()
        {
            TestCleanupWrapper cleanup;

            xaml_controls::StackPanel^ root = nullptr;
            xaml_controls::TextBox^ textBox = nullptr;
            auto releaseElements = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        textBox = nullptr;
                        root = nullptr;
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the test elements on the UI thread failed.");
                }
            });

            auto log = std::make_shared<CharacterLog>();
            auto characterRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, CharacterReceivedEvent);

            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::StackPanel();
                textBox = ref new xaml_controls::TextBox();
                textBox->Width = 200;
                root->Children->Append(textBox);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool ready = false;
            RunOnUIThread([&]() { ready = root != nullptr && textBox != nullptr; });
            VERIFY_IS_TRUE(ready);
            if (!ready)
            {
                return;
            }

            characterRegistration.Attach(root, ref new ::Windows::Foundation::TypedEventHandler<xaml::UIElement^, xaml_input::CharacterReceivedRoutedEventArgs^>(
                [log](xaml::UIElement^, xaml_input::CharacterReceivedRoutedEventArgs^ args)
            {
                log->records.push_back({ args->Character, !!args->KeyStatus.IsMenuKeyDown, !!args->KeyStatus.IsExtendedKey });
                log->received->Set();
            }));

            RestoreHostForegroundNoThrow();
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { log->records.clear(); });
            log->received->Reset();

            // Control: an ordinary letter key is not an extended key.
            LOG_OUTPUT(L"A raises CharacterReceived without IsExtendedKey.");
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_a#$u$_a");
            log->received->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                for (const auto& record : log->records)
                {
                    LOG_OUTPUT(L"A: CharacterReceived 0x%04X IsMenuKeyDown=%d IsExtendedKey=%d",
                        static_cast<unsigned int>(record.character), record.isMenuKeyDown, record.isExtendedKey);
                }
                VERIFY_ARE_EQUAL(static_cast<size_t>(1), log->records.size());
                if (!log->records.empty())
                {
                    VERIFY_ARE_EQUAL(static_cast<unsigned int>(L'a'), static_cast<unsigned int>(log->records[0].character));
                    VERIFY_IS_FALSE(log->records[0].isMenuKeyDown);
                    VERIFY_IS_FALSE(log->records[0].isExtendedKey);
                }
                log->records.clear();
            });
            log->received->Reset();
            // The numeric keypad's divide key is an extended key; its character is typed as usual.
            LOG_OUTPUT(L"Numpad divide raises CharacterReceived with IsExtendedKey.");
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_/#$u$_/");
            log->received->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                for (const auto& record : log->records)
                {
                    LOG_OUTPUT(L"Numpad divide: CharacterReceived 0x%04X IsMenuKeyDown=%d IsExtendedKey=%d",
                        static_cast<unsigned int>(record.character), record.isMenuKeyDown, record.isExtendedKey);
                }
                VERIFY_ARE_EQUAL(static_cast<size_t>(1), log->records.size());
                if (!log->records.empty())
                {
                    VERIFY_ARE_EQUAL(static_cast<unsigned int>(L'/'), static_cast<unsigned int>(log->records[0].character));
                    VERIFY_IS_FALSE(log->records[0].isMenuKeyDown);
                    VERIFY_IS_TRUE(log->records[0].isExtendedKey);
                }
                VERIFY_ARE_EQUAL(0, wcscmp(L"a/", textBox->Text->Data()), L"Both characters are typed into the TextBox");
            });
        }

    } } }
} } } }
