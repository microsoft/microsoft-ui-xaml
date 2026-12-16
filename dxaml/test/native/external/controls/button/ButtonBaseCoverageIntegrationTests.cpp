// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ButtonBaseCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <KeyboardInjectionOverride.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {

    namespace
    {
        // Clicks of the Button and presses/releases seen by its parent, including handled ones (held by handlers
        // through a shared_ptr).
        struct PointerLog
        {
            int clicks = 0;
            int pressed = 0;
            int pressedHandled = 0;
            int released = 0;
            int releasedHandled = 0;
        };

        // Sets ButtonBase.ClickMode through its identifier.
        void SetClickModeValue(xaml_controls::Button^ button, xaml_controls::ClickMode mode)
        {
            button->SetValue(xaml_primitives::ButtonBase::ClickModeProperty, ref new Platform::Box<xaml_controls::ClickMode>(mode));
        }

        // Reads ButtonBase.ClickMode through its identifier; -1 if the value is not a ClickMode.
        int GetClickModeValue(xaml_controls::Button^ button)
        {
            try
            {
                return static_cast<int>(safe_cast<xaml_controls::ClickMode>(button->GetValue(xaml_primitives::ButtonBase::ClickModeProperty)));
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Reading ClickModeProperty threw 0x%08x.", e->HResult);
                return -1;
            }
        }
    }

    bool ButtonBaseCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ButtonBaseCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ButtonBaseCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ButtonBaseCoverageIntegrationTests::HoverClickModeIgnoresPointerPressAndRelease()
    {
        TestCleanupWrapper cleanup;

        auto log = std::make_shared<PointerLog>();
        auto clickEvent = std::make_shared<Event>();
        xaml_controls::Button^ button = nullptr;
        xaml_controls::Border^ neutral = nullptr;
        bool isPressedAfterHover = false;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();

            // The mouse rests here, away from the button, whenever hover state matters.
            neutral = ref new xaml_controls::Border();
            neutral->Width = 40;
            neutral->Height = 40;
            neutral->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            neutral->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Children->Append(neutral);

            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"Hover");
            button->Width = 200;
            button->Height = 100;
            button->HorizontalAlignment = xaml::HorizontalAlignment::Center;
            button->VerticalAlignment = xaml::VerticalAlignment::Center;
            button->Click += ref new xaml::RoutedEventHandler(
                [log, clickEvent](Platform::Object^, xaml::RoutedEventArgs^)
                {
                    ++log->clicks;
                    clickEvent->Set();
                });
            root->Children->Append(button);

            auto countOnRoot = [&](xaml::RoutedEvent^ routedEvent, int PointerLog::* total, int PointerLog::* handled)
            {
                root->AddHandler(routedEvent, ref new xaml_input::PointerEventHandler(
                    [log, total, handled](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                    {
                        ++((*log).*total);
                        if (args->Handled)
                        {
                            ++((*log).*handled);
                        }
                    }), true /*handledEventsToo*/);
            };
            countOnRoot(xaml::UIElement::PointerPressedEvent, &PointerLog::pressed, &PointerLog::pressedHandled);
            countOnRoot(xaml::UIElement::PointerReleasedEvent, &PointerLog::released, &PointerLog::releasedHandled);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Park the mouse away first, so a pointer resting over the new button cannot click it early.
        TestServices::InputHelper->MoveMouse(neutral);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_controls::ClickMode::Release, button->ClickMode);
            SetClickModeValue(button, xaml_controls::ClickMode::Hover);
            VERIFY_ARE_EQUAL(xaml_controls::ClickMode::Hover, button->ClickMode);
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::ClickMode::Hover), GetClickModeValue(button));
            VERIFY_ARE_EQUAL(0, log->clicks);
            VERIFY_IS_FALSE(button->IsPointerOver);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Move the mouse onto the Hover button: it clicks.");
        TestServices::InputHelper->MoveMouse(button);
        clickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->clicks);
            VERIFY_IS_TRUE(button->IsPointerOver);
            isPressedAfterHover = button->IsPressed;
            VERIFY_ARE_EQUAL(0, log->pressed);
            VERIFY_ARE_EQUAL(0, log->released);
        });

        LOG_OUTPUT(L"Click the Hover button twice with the left mouse button: no clicks, nothing handled.");
        TestServices::InputHelper->LeftMouseClick(button);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->pressed);
            VERIFY_ARE_EQUAL(0, log->pressedHandled);
            VERIFY_ARE_EQUAL(1, log->released);
            VERIFY_ARE_EQUAL(0, log->releasedHandled);
            VERIFY_ARE_EQUAL(1, log->clicks);
            VERIFY_ARE_EQUAL(isPressedAfterHover, button->IsPressed);
            VERIFY_IS_TRUE(button->IsPointerOver);
        });

        TestServices::InputHelper->LeftMouseClick(button);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->pressed);
            VERIFY_ARE_EQUAL(0, log->pressedHandled);
            VERIFY_ARE_EQUAL(2, log->released);
            VERIFY_ARE_EQUAL(0, log->releasedHandled);
            VERIFY_ARE_EQUAL(1, log->clicks);
            VERIFY_ARE_EQUAL(isPressedAfterHover, button->IsPressed);
            VERIFY_ARE_EQUAL(xaml_controls::ClickMode::Hover, button->ClickMode);
        });

        LOG_OUTPUT(L"Leave and re-enter the Hover button: it clicks again on entry.");
        TestServices::InputHelper->MoveMouse(neutral);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(button->IsPointerOver);
            VERIFY_IS_FALSE(button->IsPressed);
            VERIFY_ARE_EQUAL(1, log->clicks);
        });

        clickEvent->Reset();
        TestServices::InputHelper->MoveMouse(button);
        clickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->clicks);
            VERIFY_ARE_EQUAL(2, log->pressed);
            VERIFY_ARE_EQUAL(2, log->released);
        });

        LOG_OUTPUT(L"Switch to ClickMode Release through the property: entering no longer clicks, a click is handled and clicks.");
        TestServices::InputHelper->MoveMouse(neutral);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            SetClickModeValue(button, xaml_controls::ClickMode::Release);
            VERIFY_ARE_EQUAL(xaml_controls::ClickMode::Release, button->ClickMode);
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::ClickMode::Release), GetClickModeValue(button));
        });

        TestServices::InputHelper->MoveMouse(button);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(button->IsPointerOver);
            VERIFY_ARE_EQUAL(2, log->clicks);
        });

        clickEvent->Reset();
        TestServices::InputHelper->LeftMouseClick(button);
        clickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3, log->clicks);
            VERIFY_ARE_EQUAL(3, log->pressed);
            VERIFY_ARE_EQUAL(1, log->pressedHandled);
            VERIFY_ARE_EQUAL(3, log->released);
            VERIFY_ARE_EQUAL(1, log->releasedHandled);
            VERIFY_IS_FALSE(button->IsPressed);
        });
    }

    void ButtonBaseCoverageIntegrationTests::OtherKeyCancelsSpacePress()
    {
        TestCleanupWrapper cleanup;

        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        auto clicks = std::make_shared<int>(0);
        auto clickEvent = std::make_shared<Event>();
        xaml_controls::Button^ button = nullptr;

        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(L"Keyboard");
            button->Click += ref new xaml::RoutedEventHandler(
                [clicks, clickEvent](Platform::Object^, xaml::RoutedEventArgs^)
                {
                    ++(*clicks);
                    clickEvent->Set();
                });

            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Center;
            root->VerticalAlignment = xaml::VerticalAlignment::Center;
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        ControlHelper::EnsureFocused(button);

        // Holds Space, then presses and releases another key before Space goes up; reads IsPressed while Space is still down.
        bool pressedWithSpaceDown = false;
        bool pressedAfterOtherKey = true;
        bool spaceDown = false;
        bool otherKeyDown = false;
        // Releases keys still held when an injection, a wait or a verify fails before their key-up, so later input tests
        // are not affected. The key-ups are injected without another wait.
        auto releaseKeysOnExit = wil::scope_exit([&]()
        {
            if (otherKeyDown)
            {
                ReleaseKeysNoThrow({ L"a" });
            }
            if (spaceDown)
            {
                ReleaseKeysNoThrow({ L"space" });
            }
        });
        spaceDown = true;
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_space");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { pressedWithSpaceDown = button->IsPressed; });
        otherKeyDown = true;
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_a#$u$_a");
        otherKeyDown = false;
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { pressedAfterOtherKey = button->IsPressed; });
        TestServices::KeyboardHelper->PressKeySequence(L"$u$_space");
        spaceDown = false;
        TestServices::WindowHelper->WaitForIdle();

        int clicksAfterCanceledPress = -1;
        bool pressedAfterSpaceUp = true;
        RunOnUIThread([&]()
        {
            clicksAfterCanceledPress = *clicks;
            pressedAfterSpaceUp = button->IsPressed;
        });
        LOG_OUTPUT(L"Space down: IsPressed=%d; after the other key: IsPressed=%d; after Space up: IsPressed=%d, clicks=%d",
            pressedWithSpaceDown, pressedAfterOtherKey, pressedAfterSpaceUp, clicksAfterCanceledPress);
        VERIFY_IS_TRUE(pressedWithSpaceDown);
        VERIFY_IS_FALSE(pressedAfterOtherKey);
        VERIFY_IS_FALSE(pressedAfterSpaceUp);
        VERIFY_ARE_EQUAL(0, clicksAfterCanceledPress);

        LOG_OUTPUT(L"A plain Space press still clicks the Button.");
        spaceDown = true;
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_space#$u$_space");
        spaceDown = false;
        clickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        int clicksAfterSpace = -1;
        RunOnUIThread([&]() { clicksAfterSpace = *clicks; });
        VERIFY_ARE_EQUAL(1, clicksAfterSpace);
    }

} } } } } }
