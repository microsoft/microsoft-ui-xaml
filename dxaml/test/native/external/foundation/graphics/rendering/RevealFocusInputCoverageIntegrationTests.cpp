// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RevealFocusInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>

#include <map>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics {

    namespace
    {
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

        // Switches the application to Reveal focus visuals and returns a guard that restores the previous kind on the
        // UI thread. The guard must not throw while the stack unwinds.
        auto UseRevealFocusVisuals()
        {
            auto previous = std::make_shared<xaml::FocusVisualKind>(xaml::FocusVisualKind::HighVisibility);
            RunOnUIThread([previous]()
            {
                *previous = xaml::Application::Current->FocusVisualKind;
                xaml::Application::Current->FocusVisualKind = xaml::FocusVisualKind::Reveal;
                VERIFY_ARE_EQUAL(xaml::FocusVisualKind::Reveal, xaml::Application::Current->FocusVisualKind);
            });

            return wil::scope_exit([previous]()
            {
                try
                {
                    RunOnUIThread([previous]()
                    {
                        xaml::Application::Current->FocusVisualKind = *previous;
                    });
                }
                catch (...)
                {
                }
            });
        }

        xaml_controls::Button^ CreateLargeButton(Platform::String^ name, int row, int column)
        {
            auto button = ref new xaml_controls::Button();
            button->Name = name;
            button->Content = name;
            // Larger than the smallest size for which the focus light travels between elements, so that focus moves
            // exercise the traveling-light path (the light itself is not verified).
            button->Width = 200;
            button->Height = 100;
            button->Margin = xaml::ThicknessHelper::FromUniformLength(10);
            xaml_controls::Grid::SetRow(button, row);
            xaml_controls::Grid::SetColumn(button, column);
            return button;
        }
    }

    bool RevealFocusInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RevealFocusInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RevealFocusInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RevealFocusInputCoverageIntegrationTests::RevealFocusFollowsArrowKeyNavigationInAllDirections()
    {
        TestCleanupWrapper cleanup;
        auto restoreFocusVisuals = UseRevealFocusVisuals();

        // TL TR
        // BL BR
        xaml_controls::Grid^ grid = nullptr;
        std::map<std::wstring, xaml_controls::Button^> buttons;
        RunOnUIThread([&]()
        {
            grid = ref new xaml_controls::Grid();
            grid->XYFocusKeyboardNavigation = xaml_input::XYFocusKeyboardNavigationMode::Enabled;
            grid->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            grid->VerticalAlignment = xaml::VerticalAlignment::Top;
            grid->RowDefinitions->Append(ref new xaml_controls::RowDefinition());
            grid->RowDefinitions->Append(ref new xaml_controls::RowDefinition());
            grid->ColumnDefinitions->Append(ref new xaml_controls::ColumnDefinition());
            grid->ColumnDefinitions->Append(ref new xaml_controls::ColumnDefinition());
            buttons[L"TL"] = CreateLargeButton(L"TL", 0, 0);
            buttons[L"TR"] = CreateLargeButton(L"TR", 0, 1);
            buttons[L"BL"] = CreateLargeButton(L"BL", 1, 0);
            buttons[L"BR"] = CreateLargeButton(L"BR", 1, 1);
            for (const auto& entry : buttons)
            {
                grid->Children->Append(entry.second);
            }
            TestServices::WindowHelper->WindowContent = grid;
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(buttons[L"TL"], xaml::FocusState::Keyboard);

        enum class Arrow { Right, Down, Left, Up };
        struct Step
        {
            Arrow key;
            const wchar_t* from;
            const wchar_t* to;
        };
        const Step steps[] =
        {
            { Arrow::Right, L"TL", L"TR" },
            { Arrow::Down,  L"TR", L"BR" },
            { Arrow::Left,  L"BR", L"BL" },
            { Arrow::Up,    L"BL", L"TL" },
        };

        for (const auto& step : steps)
        {
            auto target = buttons[step.to];
            auto source = buttons[step.from];
            auto gotFocusEvent = std::make_shared<Event>();
            auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::Button, GotFocus);
            gotFocusRegistration.Attach(target, [gotFocusEvent]() { gotFocusEvent->Set(); });

            LOG_OUTPUT(L"Arrow key %d: focus moves from %s to %s.", static_cast<int>(step.key), step.from, step.to);
            switch (step.key)
            {
            case Arrow::Right: TestServices::KeyboardHelper->Right(); break;
            case Arrow::Down: TestServices::KeyboardHelper->Down(); break;
            case Arrow::Left: TestServices::KeyboardHelper->Left(); break;
            case Arrow::Up: TestServices::KeyboardHelper->Up(); break;
            }
            gotFocusEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(IsSameObject(target, xaml_input::FocusManager::GetFocusedElement(grid->XamlRoot)));
                VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, target->FocusState);
                VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, source->FocusState);
                VERIFY_ARE_EQUAL(xaml::FocusVisualKind::Reveal, xaml::Application::Current->FocusVisualKind);
            });
        }
    }

    void RevealFocusInputCoverageIntegrationTests::RevealFocusedButtonPressAndReleaseWithSpace()
    {
        TestCleanupWrapper cleanup;
        auto restoreFocusVisuals = UseRevealFocusVisuals();

        xaml_controls::Button^ button = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            button = ref new xaml_controls::Button();
            button->Content = L"Press me";
            button->Width = 200;
            button->Height = 100;
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);

        auto clickCount = std::make_shared<int>(0);
        auto clickEvent = std::make_shared<Event>();
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
        clickRegistration.Attach(button, [clickCount, clickEvent]()
        {
            ++*clickCount;
            clickEvent->Set();
        });

        for (int press = 1; press <= 2; ++press)
        {
            LOG_OUTPUT(L"Press %d: hold Space.", press);
            clickEvent->Reset();
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ ");
            auto releaseSpace = wil::scope_exit([]()
            {
                try
                {
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ ");
                }
                catch (...)
                {
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Pressed but not clicked while the key is held.
                VERIFY_IS_TRUE(button->IsPressed);
                VERIFY_ARE_EQUAL(press - 1, *clickCount);
                VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, button->FocusState);
            });

            LOG_OUTPUT(L"Press %d: release Space.", press);
            TestServices::KeyboardHelper->PressKeySequence(L"$u$_ ");
            releaseSpace.release();
            clickEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(button->IsPressed);
                VERIFY_ARE_EQUAL(press, *clickCount);
                VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, button->FocusState);
            });
        }
    }

    } }
} } } }
