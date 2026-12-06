// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowMessageInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>

#include <cmath>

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

    } } }
} } } }
