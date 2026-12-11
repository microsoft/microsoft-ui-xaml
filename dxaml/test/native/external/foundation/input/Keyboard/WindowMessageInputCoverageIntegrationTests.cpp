// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowMessageInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Keyboard {

    namespace
    {

        // lParam for the injected WM_CONTEXTMENU. The test hook takes a 32-bit UINT, so this is zero-extended to
        // 0x00000000FFFFFFFF on x64 and is not the LPARAM -1 a keyboard-raised WM_CONTEXTMENU carries; XAML does not
        // read the lParam of WM_CONTEXTMENU (it raises RightTapped on the focused element), so the value is immaterial.
        const UINT c_injectedContextMenuLParam = 0xFFFFFFFF;

        bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == second;
            }
            wrl::ComPtr<IUnknown> firstIdentity;
            wrl::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        struct RightTappedObservation
        {
            int count = 0;
            bool sourceIsButton = false;
            bool isMouse = false;
            bool handled = false;
            wf::Point position{};
        };

    }

    bool WindowMessageInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WindowMessageInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WindowMessageInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WindowMessageInputCoverageIntegrationTests::WindowMoveMessageExitsAccessKeyDisplayMode()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            auto button = ref new xaml_controls::Button();
            button->Content = L"Move";
            button->AccessKey = L"M";
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 200;
            textBox->Text = L"window moved";
            root->Children->Append(button);
            root->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        auto displayModeChangedCount = std::make_shared<int>(0);
        wf::EventRegistrationToken displayModeToken{};
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            textBox->Select(2, 4);
            displayModeToken = xaml_input::AccessKeyManager::IsDisplayModeEnabledChanged +=
                ref new wf::TypedEventHandler<Platform::Object^, Platform::Object^>(
                    [displayModeChangedCount](Platform::Object^, Platform::Object^)
                    {
                        ++*displayModeChangedCount;
                    });
        });
        auto removeHandler = wil::scope_exit([displayModeToken]()
        {
            try
            {
                RunOnUIThread([displayModeToken]()
                {
                    xaml_input::AccessKeyManager::IsDisplayModeEnabledChanged -= displayModeToken;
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

        RunOnUIThread([&]()
        {
            xaml_input::AccessKeyManager::EnterDisplayMode(xamlRoot);
        });
        TestServices::WindowHelper->WaitForIdle();

        int countBeforeMove = 0;
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(xaml_input::AccessKeyManager::IsDisplayModeEnabled);
            countBeforeMove = *displayModeChangedCount;
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(countBeforeMove, 1);

        LOG_OUTPUT(L"Inject WM_MOVE.");
        TestServices::WindowHelper->InjectWindowMessage(WM_MOVE, 0, 0, xamlRoot);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"IsDisplayModeEnabled=%d, changed count %d -> %d", xaml_input::AccessKeyManager::IsDisplayModeEnabled,
                countBeforeMove, *displayModeChangedCount);
            VERIFY_IS_FALSE(xaml_input::AccessKeyManager::IsDisplayModeEnabled);
            VERIFY_ARE_EQUAL(countBeforeMove + 1, *displayModeChangedCount);

            // Moving the window does not change the focused text box.
            VERIFY_ARE_NOT_EQUAL(xaml::FocusState::Unfocused, textBox->FocusState);
            VERIFY_IS_TRUE(IsSameObject(textBox, xaml_input::FocusManager::GetFocusedElement(xamlRoot)));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"window moved"), textBox->Text);
            VERIFY_ARE_EQUAL(2, textBox->SelectionStart);
            VERIFY_ARE_EQUAL(4, textBox->SelectionLength);
        });

        LOG_OUTPUT(L"A second WM_MOVE outside display mode changes nothing.");
        TestServices::WindowHelper->InjectWindowMessage(WM_MOVE, 0, 0, xamlRoot);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(xaml_input::AccessKeyManager::IsDisplayModeEnabled);
            VERIFY_ARE_EQUAL(countBeforeMove + 1, *displayModeChangedCount);
            VERIFY_ARE_EQUAL(2, textBox->SelectionStart);
            VERIFY_ARE_EQUAL(4, textBox->SelectionLength);
        });
    }

    void WindowMessageInputCoverageIntegrationTests::ContextMenuMessageRaisesRightTappedOnFocusedElement()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::Button^ other = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            other = ref new xaml_controls::Button();
            other->Content = L"Other";
            button = ref new xaml_controls::Button();
            button->Content = L"Focused";
            button->Width = 160;
            button->Height = 60;
            root->Children->Append(other);
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);

        // Observe RightTapped on the root, including handled events, so that the routed event is seen however the
        // button reacts to it.
        auto observation = std::make_shared<RightTappedObservation>();
        auto handler = ref new xaml_input::RightTappedEventHandler(
            [observation, button](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^ args)
            {
                ++observation->count;
                observation->sourceIsButton = IsSameObject(args->OriginalSource, button);
                observation->isMouse = (args->PointerDeviceType == ::Microsoft::UI::Input::PointerDeviceType::Mouse);
                observation->position = args->GetPosition(button);
                observation->handled = args->Handled;
            });
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            root->AddHandler(xaml::UIElement::RightTappedEvent, handler, true);
        });
        auto removeHandler = wil::scope_exit([root, handler]()
        {
            try
            {
                RunOnUIThread([root, handler]()
                {
                    root->RemoveHandler(xaml::UIElement::RightTappedEvent, handler);
                });
            }
            catch (...)
            {
            }
        });

        LOG_OUTPUT(L"Inject a WM_CONTEXTMENU while the app does not handle RightTapped.");
        const bool firstHandled = TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_CONTEXTMENU, 0, c_injectedContextMenuLParam, xamlRoot);
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"WM_CONTEXTMENU handled=%d; RightTapped Handled at the root=%d", firstHandled, observation->handled);
        // No app element handles the RightTapped event. After routing, the content root's own RightTapped listener
        // marks an unhandled mouse or pen right tap as handled (it toggles the app bars), and XAML reports the
        // message as handled.
        VERIFY_IS_FALSE(observation->handled);
        VERIFY_IS_TRUE(firstHandled);

        double width = 0.0;
        double height = 0.0;
        RunOnUIThread([&]()
        {
            width = button->ActualWidth;
            height = button->ActualHeight;
            VERIFY_IS_TRUE(IsSameObject(button, xaml_input::FocusManager::GetFocusedElement(xamlRoot)));
        });

        LOG_OUTPUT(L"RightTapped count=%d sourceIsButton=%d isMouse=%d position=(%f, %f), button %f x %f",
            observation->count, observation->sourceIsButton, observation->isMouse,
            observation->position.X, observation->position.Y, width, height);

        // One RightTapped, from the focused element, reported at the element's center as a mouse right tap.
        VERIFY_ARE_EQUAL(1, observation->count);
        VERIFY_IS_TRUE(observation->sourceIsButton);
        VERIFY_IS_TRUE(observation->isMouse);
        VERIFY_IS_LESS_THAN(std::abs(observation->position.X - width / 2), 1.0);
        VERIFY_IS_LESS_THAN(std::abs(observation->position.Y - height / 2), 1.0);

        LOG_OUTPUT(L"Handle RightTapped on the focused element and inject WM_CONTEXTMENU again.");
        auto buttonHandledCount = std::make_shared<int>(0);
        auto handledRegistration = CreateSafeEventRegistration(xaml_controls::Button, RightTapped);
        handledRegistration.Attach(button, ref new xaml_input::RightTappedEventHandler(
            [buttonHandledCount](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^ args)
            {
                ++*buttonHandledCount;
                args->Handled = true;
            }));
        const bool secondHandled = TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_CONTEXTMENU, 0, c_injectedContextMenuLParam, xamlRoot);
        TestServices::WindowHelper->WaitForIdle();
        handledRegistration.Detach();
        LOG_OUTPUT(L"WM_CONTEXTMENU handled=%d, button handler count=%d, RightTapped count=%d", secondHandled, *buttonHandledCount, observation->count);
        // When the app handles RightTapped, XAML also reports the message as handled; still exactly one RightTapped
        // per message, seen as handled at the root.
        VERIFY_IS_TRUE(secondHandled);
        VERIFY_ARE_EQUAL(1, *buttonHandledCount);
        VERIFY_ARE_EQUAL(2, observation->count);
        VERIFY_IS_TRUE(observation->sourceIsButton);
        VERIFY_IS_TRUE(observation->handled);
    }

    void WindowMessageInputCoverageIntegrationTests::InputLanguageChangeMessageSetsEmptyTextBoxDirection()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            button = ref new xaml_controls::Button();
            button->Content = L"Button";
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 300;
            textBox->TextAlignment = xaml::TextAlignment::DetectFromContent;
            root->Children->Append(button);
            root->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The test uses two known keyboard layouts on the UI thread, US English (left-to-right) and Hebrew
        // (right-to-left), starting from US English, and restores the ambient layout afterwards. Layouts that were not
        // loaded before the test are unloaded again.
        struct KeyboardLayouts
        {
            HKL ambient = nullptr;
            HKL english = nullptr;
            HKL hebrew = nullptr;
            bool englishWasLoaded = false;
            bool hebrewWasLoaded = false;
        };
        auto layouts = std::make_shared<KeyboardLayouts>();
        RunOnUIThread([layouts]()
        {
            layouts->ambient = ::GetKeyboardLayout(0);
            const int count = ::GetKeyboardLayoutList(0, nullptr);
            std::vector<HKL> loaded(count > 0 ? count : 0);
            if (count > 0)
            {
                ::GetKeyboardLayoutList(count, loaded.data());
            }
            layouts->hebrew = ::LoadKeyboardLayoutW(L"0000040D", 0);
            layouts->hebrewWasLoaded = std::find(loaded.begin(), loaded.end(), layouts->hebrew) != loaded.end();
            layouts->english = ::LoadKeyboardLayoutW(L"00000409", KLF_ACTIVATE);
            layouts->englishWasLoaded = std::find(loaded.begin(), loaded.end(), layouts->english) != loaded.end();
        });
        auto restoreLayout = wil::scope_exit([layouts]()
        {
            try
            {
                RunOnUIThread([layouts]()
                {
                    if (layouts->ambient)
                    {
                        ::ActivateKeyboardLayout(layouts->ambient, 0);
                    }
                    if (layouts->hebrew && !layouts->hebrewWasLoaded && layouts->hebrew != layouts->ambient)
                    {
                        ::UnloadKeyboardLayout(layouts->hebrew);
                    }
                    if (layouts->english && !layouts->englishWasLoaded && layouts->english != layouts->ambient)
                    {
                        ::UnloadKeyboardLayout(layouts->english);
                    }
                });
            }
            catch (...)
            {
            }
        });
        LOG_OUTPUT(L"Ambient layout 0x%p; US English layout 0x%p (already loaded=%d); Hebrew layout 0x%p (already loaded=%d)",
            layouts->ambient, layouts->english, layouts->englishWasLoaded, layouts->hebrew, layouts->hebrewWasLoaded);
        VERIFY_IS_NOT_NULL(layouts->english);
        VERIFY_IS_NOT_NULL(layouts->hebrew);
        VERIFY_ARE_EQUAL(0x0409, static_cast<int>(LOWORD(reinterpret_cast<uintptr_t>(layouts->english))));
        VERIFY_ARE_EQUAL(0x040D, static_cast<int>(LOWORD(reinterpret_cast<uintptr_t>(layouts->hebrew))));

        // WM_INPUTLANGCHANGE carries the new input locale (the layout handle) in lParam.
        const UINT englishLocale = static_cast<UINT>(reinterpret_cast<uintptr_t>(layouts->english));
        const UINT hebrewLocale = static_cast<UINT>(reinterpret_cast<uintptr_t>(layouts->hebrew));

        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
        });

        LOG_OUTPUT(L"With a Button focused, XAML handles the input language change.");
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        VERIFY_IS_TRUE(TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_INPUTLANGCHANGE, 0, englishLocale, xamlRoot));
        VERIFY_IS_TRUE(TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_INPUTLANGCHANGE, 0, hebrewLocale, xamlRoot));
        VERIFY_IS_TRUE(TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_INPUTLANGCHANGE, 0, englishLocale, xamlRoot));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(IsSameObject(button, xaml_input::FocusManager::GetFocusedElement(xamlRoot)));
        });

        LOG_OUTPUT(L"Focus the TextBox; empty it, switch the input language and type a digit, for English, Hebrew and English again.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        const auto changeLanguageAndTypeDigit = [&](UINT locale, const wchar_t* name)
        {
            RunOnUIThread([&]()
            {
                textBox->Text = L"";
                ::ActivateKeyboardLayout(reinterpret_cast<HKL>(static_cast<uintptr_t>(locale)), 0);
            });
            TestServices::WindowHelper->WaitForIdle();
            const bool handled = TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_INPUTLANGCHANGE, 0, locale, xamlRoot);
            TestServices::WindowHelper->WaitForIdle();
            // A digit has no direction of its own, so it is placed by the direction of its paragraph.
            TestServices::KeyboardHelper->PressKeySequence(L"1");
            TestServices::WindowHelper->WaitForIdle();

            Platform::String^ text = nullptr;
            float digitX = -1.0f;
            RunOnUIThread([&]()
            {
                text = textBox->Text;
                if (text != nullptr && text->Length() == 1)
                {
                    digitX = textBox->GetRectFromCharacterIndex(0, false).X;
                }
            });
            LOG_OUTPUT(L"%s (0x%08X): handled=%d, text='%s', digit X=%f", name, locale, handled, text ? text->Data() : L"<null>", digitX);
            VERIFY_IS_TRUE(handled);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"1"), text);
            return digitX;
        };

        const float englishDigitX = changeLanguageAndTypeDigit(englishLocale, L"US English");
        const float hebrewDigitX = changeLanguageAndTypeDigit(hebrewLocale, L"Hebrew");
        const float englishAgainDigitX = changeLanguageAndTypeDigit(englishLocale, L"US English again");

        double textBoxWidth = 0.0;
        bool textBoxFocused = false;
        RunOnUIThread([&]()
        {
            textBoxWidth = textBox->ActualWidth;
            textBoxFocused = IsSameObject(textBox, xaml_input::FocusManager::GetFocusedElement(xamlRoot));
        });
        LOG_OUTPUT(L"TextBox width %f", textBoxWidth);
        VERIFY_IS_TRUE(textBoxFocused);

        // In an empty TextBox that detects its alignment from the content, the paragraph takes the direction of the
        // input language: text typed after switching to English starts in the left half, after switching to Hebrew
        // in the right half.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(englishDigitX, 0.0f);
        VERIFY_IS_LESS_THAN(englishDigitX, static_cast<float>(textBoxWidth / 2));
        VERIFY_IS_GREATER_THAN(hebrewDigitX, static_cast<float>(textBoxWidth / 2));
        VERIFY_IS_GREATER_THAN_OR_EQUAL(englishAgainDigitX, 0.0f);
        VERIFY_IS_LESS_THAN(englishAgainDigitX, static_cast<float>(textBoxWidth / 2));

        LOG_OUTPUT(L"With text, the input language change leaves the text and the selection alone.");
        RunOnUIThread([&]()
        {
            textBox->Text = L"abc";
            textBox->Select(1, 1);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_INPUTLANGCHANGE, 0, hebrewLocale, xamlRoot));
        VERIFY_IS_TRUE(TestServices::WindowHelper->InjectWindowMessageAndGetHandled(WM_INPUTLANGCHANGE, 0, englishLocale, xamlRoot));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"abc"), textBox->Text);
            VERIFY_ARE_EQUAL(1, textBox->SelectionStart);
            VERIFY_ARE_EQUAL(1, textBox->SelectionLength);
            VERIFY_IS_TRUE(IsSameObject(textBox, xaml_input::FocusManager::GetFocusedElement(xamlRoot)));
        });
    }

    } } }
} } } }
