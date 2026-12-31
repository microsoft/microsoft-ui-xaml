// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ButtonIntegrationTests.h"

#include <cmath>
#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>
#include <generic\ButtonBaseTests.h>

#include <XamlTailored.h>
#include <CommandHelper.h>
#include <ControlHelper.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {


    // Helper class to verify that ICommands can be fired on a tap/click
    // Fires the event Executed when ICOmmand::Execute() runs
    ref class CommandTestHelper : public Microsoft::UI::Xaml::Input::ICommand {
    public:
        virtual event wf::EventHandler<Object^>^ CanExecuteChanged;
        virtual event wf::EventHandler<Object^>^ CanExecuteCalled;
        virtual event wf::EventHandler<Object^>^ Executed;

        virtual bool CanExecute(Platform::Object^ parameter)
        {
            CanExecuteCalled(this, nullptr);
            if (parameter && dynamic_cast<Platform::String^>(parameter) == ActivatingCommandParameter)
            {
                return true;
            }
            return false;
        }

        virtual void Execute(Platform::Object^ parameter)
        {
            Executed(this, nullptr);
        }

        // To test the CommandParameter functionality, I will cache a 'magic' string that when matched will cause CanExecute to return true.
        // This also allows the Execute event to fire.
        property Platform::String ^ ActivatingCommandParameter;
    };

    // Helper class to verify changes to CanExecute without needing to set CommandParameter -
    // setting Button.CommandParameter bypasses CanExecuteChanged since the button updates on the property change instead.
    ref class CommandTestHelperNoParameter sealed : public Microsoft::UI::Xaml::Input::ICommand {
    public:
        virtual event wf::EventHandler<Object^>^ CanExecuteChanged;
        virtual event wf::EventHandler<Object^>^ CanExecuteCalled;
        virtual event wf::EventHandler<Object^>^ Executed;

        CommandTestHelperNoParameter()
        {
            canExecute = false;
        }

        virtual bool CanExecute(Platform::Object^ parameter)
        {
            CanExecuteCalled(this, nullptr);
            return canExecute;
        }

        virtual void Execute(Platform::Object^ parameter)
        {
            Executed(this, nullptr);
        }

        void SetCanExecute(bool canExecute)
        {
            if (this->canExecute != canExecute)
            {
                this->canExecute = canExecute;
                CanExecuteChanged(this, nullptr);
            }
        }

    private:
        bool canExecute;
    };

    bool ButtonIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ButtonIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ButtonIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ButtonIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::Button>::CanInstantiate();
    }

    void ButtonIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::Button>::CanEnterAndLeaveLiveTree();
    }

    void ButtonIntegrationTests::CanClickUsingTap()
    {
        Generic::ButtonBaseTests<xaml_controls::Button>::CanClickUsingTap();
    }

    void ButtonIntegrationTests::CanFireRightTappedEventUsingHold()
    {
        Generic::ButtonBaseTests<xaml_controls::Button>::CanFireRightTappedEventUsingHold();
    }

    void ButtonIntegrationTests::CanRecoverKeyboardInvocationAfterPointerCancellation()
    {
        // Test for https://github.com/microsoft/microsoft-ui-xaml/issues/11148
        Generic::ButtonBaseTests<xaml_primitives::ToggleButton>::CanRecoverKeyboardInvocationAfterPointerCancellation();
    }

    void ButtonIntegrationTests::ValidateUIElementTree()
    {
        ControlHelper::ValidateUIElementTree(
            wf::Size(400, 600),
            1.f,
            [] () {
                xaml_controls::Button^ restButton = nullptr;
                xaml_controls::Button^ pointerOverButton = nullptr;
                xaml_controls::Button^ pressedButton = nullptr;
                xaml_controls::Button^ disabledButton = nullptr;

                xaml_controls::Button^ focusedRestButton = nullptr;
                xaml_controls::Button^ focusedpointerOverButton = nullptr;
                xaml_controls::Button^ focusedPressedButton = nullptr;

                xaml_controls::StackPanel^ rootPanel = nullptr;

                RunOnUIThread([&]()
                {
                    rootPanel = ref new xaml_controls::StackPanel();

                    restButton = ref new xaml_controls::Button();
                    restButton->Content = "Button";
                    rootPanel->Children->Append(restButton);

                    pointerOverButton = ref new xaml_controls::Button();
                    pointerOverButton->Content = "PointerOver Button";
                    rootPanel->Children->Append(pointerOverButton);

                    pressedButton = ref new xaml_controls::Button();
                    pressedButton->Content = "Pressed Button";
                    rootPanel->Children->Append(pressedButton);

                    disabledButton = ref new xaml_controls::Button();
                    disabledButton->Content = "Disabled Button";
                    disabledButton->IsEnabled = false;
                    rootPanel->Children->Append(disabledButton);

                    focusedRestButton = ref new xaml_controls::Button();
                    focusedRestButton->Content = "Focused Rest Button";
                    rootPanel->Children->Append(focusedRestButton);

                    focusedpointerOverButton = ref new xaml_controls::Button();
                    focusedpointerOverButton->Content = "Focused PointerOver Button";
                    rootPanel->Children->Append(focusedpointerOverButton);

                    focusedPressedButton = ref new xaml_controls::Button();
                    focusedPressedButton->Content = "Focused Pressed Button";
                    rootPanel->Children->Append(focusedPressedButton);

                    TestServices::WindowHelper->WindowContent = rootPanel;
                });

                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VisualStateManager::GoToState(pointerOverButton, "PointerOver", false);
                    VisualStateManager::GoToState(pressedButton, "Pressed", false);
                    VisualStateManager::GoToState(focusedRestButton, "Focused", false);
                    VisualStateManager::GoToState(focusedpointerOverButton, "Focused", false);
                    VisualStateManager::GoToState(focusedpointerOverButton, "PointerOver", false);
                    VisualStateManager::GoToState(focusedPressedButton, "Focused", false);
                    VisualStateManager::GoToState(focusedPressedButton, "Pressed", false);
                });
                TestServices::WindowHelper->WaitForIdle();

                return rootPanel;
            }
        );
    }

    void ButtonIntegrationTests::VerifyStatesForMouseInteraction()
    {
        xaml_controls::Button^ dummyButton = nullptr;
        xaml_controls::Button^ testButton = nullptr;
        xaml::VisualStateGroup^ buttonVisualStateGroup = nullptr;
        bool leftButtonDown = false;

        auto dummyPointerArrivedEvent = std::make_shared<Event>();
        auto pointerEnteredEvent = std::make_shared<Event>();
        auto pointerExitedEvent = std::make_shared<Event>();
        auto pointerPressedEvent = std::make_shared<Event>();
        auto pointerReleasedEvent = std::make_shared<Event>();

        xaml_input::PointerEventHandler^ dummyCenterHandler = nullptr;
        auto pointerEnteredHandler = ref new xaml_input::PointerEventHandler(
            [pointerEnteredEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                pointerEnteredEvent->Set();
            });
        auto pointerExitedHandler = ref new xaml_input::PointerEventHandler(
            [pointerExitedEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                pointerExitedEvent->Set();
            });
        auto pointerPressedHandler = ref new xaml_input::PointerEventHandler(
            [pointerPressedEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                pointerPressedEvent->Set();
            });
        auto pointerReleasedHandler = ref new xaml_input::PointerEventHandler(
            [pointerReleasedEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                pointerReleasedEvent->Set();
            });

        TestCleanupWrapper cleanup([&]()
        {
            if (leftButtonDown && testButton != nullptr)
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(testButton, 0, 0, MouseButton::Left);
                }
                catch (...)
                {
                }
            }

            if (dummyButton != nullptr || testButton != nullptr)
            {
                RunOnUIThread([dummyButton, testButton, dummyCenterHandler, pointerEnteredHandler, pointerExitedHandler, pointerPressedHandler, pointerReleasedHandler]()
                {
                    if (dummyButton != nullptr && dummyCenterHandler != nullptr)
                    {
                        dummyButton->RemoveHandler(xaml::UIElement::PointerEnteredEvent, dummyCenterHandler);
                        dummyButton->RemoveHandler(xaml::UIElement::PointerMovedEvent, dummyCenterHandler);
                    }
                    if (testButton != nullptr)
                    {
                        testButton->RemoveHandler(xaml::UIElement::PointerEnteredEvent, pointerEnteredHandler);
                        testButton->RemoveHandler(xaml::UIElement::PointerExitedEvent, pointerExitedHandler);
                        testButton->RemoveHandler(xaml::UIElement::PointerPressedEvent, pointerPressedHandler);
                        testButton->RemoveHandler(xaml::UIElement::PointerReleasedEvent, pointerReleasedHandler);
                    }
                });
            }

            TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        // Interact with a Button with the mouse and make sure that it goes to the correct VSM states.
        // We also verify the values of the IsPointerOver, IsPressed and FocusState properties.

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel
                        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                    <Button x:Name="dummyButton" Content="Button 1" />
                    <Button x:Name="testButton" Content="Test Button" />
                </StackPanel>)"));

            dummyButton = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"dummyButton"));
            testButton = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"testButton"));

            dummyCenterHandler = ref new xaml_input::PointerEventHandler(
                [dummyButton, dummyPointerArrivedEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                {
                    // Filter out EnsureInputReady's probes around (0, 0) in the top-left corner.
                    const auto pos = args->GetCurrentPoint(dummyButton)->Position;
                    if (std::abs(pos.X - static_cast<float>(dummyButton->ActualWidth) / 2.0f) <= 4.0f &&
                        std::abs(pos.Y - static_cast<float>(dummyButton->ActualHeight) / 2.0f) <= 4.0f)
                    {
                        dummyPointerArrivedEvent->Set();
                    }
                });
            dummyButton->AddHandler(xaml::UIElement::PointerEnteredEvent, dummyCenterHandler, true /* handledEventsToo */);
            dummyButton->AddHandler(xaml::UIElement::PointerMovedEvent, dummyCenterHandler, true /* handledEventsToo */);

            // ButtonBase handles PointerPressed and PointerReleased, so attach with handledEventsToo.
            testButton->AddHandler(xaml::UIElement::PointerEnteredEvent, pointerEnteredHandler, true /* handledEventsToo */);
            testButton->AddHandler(xaml::UIElement::PointerExitedEvent, pointerExitedHandler, true /* handledEventsToo */);
            testButton->AddHandler(xaml::UIElement::PointerPressedEvent, pointerPressedHandler, true /* handledEventsToo */);
            testButton->AddHandler(xaml::UIElement::PointerReleasedEvent, pointerReleasedHandler, true /* handledEventsToo */);

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(testButton, 0));
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            VERIFY_IS_TRUE(groups->Size == 2);
            buttonVisualStateGroup = groups->GetAt(0);
        });

        // Move the mouse to a dummy control to be certain that the mouse is not over the test button.
        dummyPointerArrivedEvent->Reset();
        TestServices::InputHelper->MoveMouse(dummyButton);
        dummyPointerArrivedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(testButton->IsPointerOver);
            VERIFY_IS_FALSE(testButton->IsPressed);
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, testButton->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Normal"), buttonVisualStateGroup->CurrentState->Name);
        });

        pointerEnteredEvent->Reset();
        TestServices::InputHelper->MoveMouse(testButton);
        pointerEnteredEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(testButton->IsPointerOver);
            VERIFY_IS_FALSE(testButton->IsPressed);
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, testButton->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"PointerOver"), buttonVisualStateGroup->CurrentState->Name);
        });

        pointerPressedEvent->Reset();
        leftButtonDown = true;
        TestServices::InputHelper->MouseButtonDown(testButton, 0, 0, MouseButton::Left);
        pointerPressedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(testButton->IsPointerOver);
            VERIFY_IS_TRUE(testButton->IsPressed);
            VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, testButton->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Pressed"), buttonVisualStateGroup->CurrentState->Name);
        });

        pointerReleasedEvent->Reset();
        TestServices::InputHelper->MouseButtonUp(testButton, 0, 0, MouseButton::Left);
        leftButtonDown = false;
        pointerReleasedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(testButton->IsPointerOver);
            VERIFY_IS_FALSE(testButton->IsPressed);
            VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, testButton->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"PointerOver"), buttonVisualStateGroup->CurrentState->Name);
        });

        pointerExitedEvent->Reset();
        TestServices::InputHelper->MoveMouse(dummyButton);
        pointerExitedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(testButton->IsPointerOver);
            VERIFY_IS_FALSE(testButton->IsPressed);
            VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, testButton->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Normal"), buttonVisualStateGroup->CurrentState->Name);

            testButton->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(testButton->IsPointerOver);
            VERIFY_IS_FALSE(testButton->IsPressed);
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, testButton->FocusState);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Disabled"), buttonVisualStateGroup->CurrentState->Name);
        });
    }

    void ButtonIntegrationTests::ValidateFootprint()
    {
        TestCleanupWrapper cleanup;

        double const expectedButtonWidth_WithTextContent = 66;
        double const expectedButtonWidth_WithNoContent = 24;
        double const expectedButtonWidth_WithLargeContent = 100 + expectedButtonWidth_WithNoContent;

        double const expectedButtonHeight_WithTextContent = 32;
        double const expectedButtonHeight_WithNoContent = 13;
        double const expectedButtonHeight_WithLargeContent = 100 + expectedButtonHeight_WithNoContent;

        xaml_controls::Button^ buttonWithTextContent;
        xaml_controls::Button^ buttonWithNoContent;
        xaml_controls::Button^ buttonWithLargeContent;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <Button x:Name="buttonWithTextContent" Content="Button"/>
                        <Button x:Name="buttonWithNoContent" />
                        <Button x:Name="buttonWithLargeContent" >
                            <Rectangle Height="100" Width="100" Fill="Red" />
                        </Button>
                    </StackPanel>)"));

            buttonWithTextContent = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonWithTextContent"));
            buttonWithNoContent = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonWithNoContent"));
            buttonWithLargeContent = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonWithLargeContent"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Verify Footprint of Button with text content:
            VERIFY_ARE_EQUAL(expectedButtonWidth_WithTextContent, buttonWithTextContent->ActualWidth);
            VERIFY_ARE_EQUAL(expectedButtonHeight_WithTextContent, buttonWithTextContent->ActualHeight);

            // Verify Footprint of Button with no content:
            VERIFY_ARE_EQUAL(expectedButtonWidth_WithNoContent, buttonWithNoContent->ActualWidth);
            VERIFY_ARE_EQUAL(expectedButtonHeight_WithNoContent, buttonWithNoContent->ActualHeight);

            // Verify Footprint of Button with large content:
            VERIFY_ARE_EQUAL(expectedButtonWidth_WithLargeContent, buttonWithLargeContent->ActualWidth);
            VERIFY_ARE_EQUAL(expectedButtonHeight_WithLargeContent, buttonWithLargeContent->ActualHeight);
        });
    }

    void ButtonIntegrationTests::CanActivateWithClickModeHover()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ button = nullptr;

        auto clickEvent = std::make_shared<Event>();
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->ClickMode = xaml_controls::ClickMode::Hover;
            button->Content = "ButtonContent";

            clickRegistration.Attach(button, [clickEvent]() {clickEvent->Set();} );

            TestServices::WindowHelper->WindowContent = button;
        });

        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->WaitForIdle();

        // Move the mouse off of the repeat button initially.  Otherwise sometimes the system will not
        // correctly detect the mouse is over the button.
        TestServices::InputHelper->MoveMouse(wf::Point(500, 500));
        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->MoveMouse(button);
        clickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void ButtonIntegrationTests::CanExecuteICommands()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button = nullptr;

        CommandTestHelper^ command = ref new CommandTestHelper();
        command->ActivatingCommandParameter = m_commandParameter; // When this is set as the CommandParameter for the button, Command.CanExecute returns true

        auto commandExecutedEvent = std::make_shared<Event>();
        auto canExecuteCalledEvent = std::make_shared<Event>();

        auto commandExecutedRegistration = CreateSafeEventRegistration(CommandTestHelper, Executed);
        auto canExecuteCalledRegistration = CreateSafeEventRegistration(CommandTestHelper, CanExecuteCalled);

        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = "ButtonContent";
            button->Command = command;

            commandExecutedRegistration.Attach(command, [commandExecutedEvent]() {commandExecutedEvent->Set(); });
            canExecuteCalledRegistration.Attach(command, [canExecuteCalledEvent]() {canExecuteCalledEvent->Set(); });

            TestServices::WindowHelper->WindowContent = button;
        });

        // The ICommand helper class will only fire Execute when the CommandProperty passed in is set to the locally defined string object m_commandParameter
        // canExecuteCalledEvent and commandExecutedEvent should not fire in this case
        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->Tap(button);
        VERIFY_IS_FALSE(canExecuteCalledEvent->HasFired());
        VERIFY_IS_FALSE(commandExecutedEvent->HasFired());

        TestServices::InputHelper->LeftMouseClick(button);
        VERIFY_IS_FALSE(canExecuteCalledEvent->HasFired());
        VERIFY_IS_FALSE(commandExecutedEvent->HasFired());

        // Set the ICommand so CanExecute() returns true.  Should cause button.IsEnabled to return true as well
        RunOnUIThread([&]()
        {
            button->CommandParameter = m_commandParameter;
            VERIFY_IS_TRUE(button->IsEnabled);
        });

        TestServices::InputHelper->Tap(button);
        canExecuteCalledEvent->WaitForDefault();
        commandExecutedEvent->WaitForDefault();

        // Let's remove the CommandParameter and verify that the Command does not execute.  Button.IsEnabled should return false
        RunOnUIThread([&]()
        {
            button->CommandParameter = nullptr;
            VERIFY_IS_FALSE(button->IsEnabled);
        });
        canExecuteCalledEvent->Reset();
        commandExecutedEvent->Reset();

        TestServices::InputHelper->Tap(button);
        VERIFY_IS_FALSE(canExecuteCalledEvent->HasFired());
        VERIFY_IS_FALSE(commandExecutedEvent->HasFired());
    }

    void ButtonIntegrationTests::CanDetectChangesToCanExecuteWithoutBeingInVisualTree()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button = nullptr;

        CommandTestHelperNoParameter^ command = ref new CommandTestHelperNoParameter();

        auto loadedEvent = std::make_shared<Event>();
        auto unloadedEvent = std::make_shared<Event>();

        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);
        auto unloadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Unloaded);

        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = "ButtonContent";
            button->Command = command;

            loadedRegistration.Attach(button, [loadedEvent]() { loadedEvent->Set(); });
            unloadedRegistration.Attach(button, [unloadedEvent]() { unloadedEvent->Set(); });
            
            TestServices::WindowHelper->WindowContent = button;
        });

        LOG_OUTPUT(L"Wait for the button to be added the visual tree. It should be disabled since CanExecute is false.");
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Now remove the button from the visual tree.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(button->IsEnabled);

            TestServices::WindowHelper->WindowContent = nullptr;
        });

        unloadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Change CanExecute to true. The button should now be enabled as soon as we add it back to the visual tree.");
        RunOnUIThread([&]()
        {
            command->SetCanExecute(true);
            TestServices::WindowHelper->WindowContent = button;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(button->IsEnabled);
        });
    }

    void ButtonIntegrationTests::CanInheritFromButtonWithoutImplementingIWeakReferenceSource()
    {
        TestCleanupWrapper cleanup;

        class MyButton
            : public wrl::RuntimeClass<wrl::InhibitWeakReferencePolicy, IInspectable, wrl::ComposableBase<IInspectable>>
        {
            InspectableClass(L"MyButton", BaseTrust);
        public:
            _Check_return_ HRESULT RuntimeClassInitialize()
            {
                try
                {
                    Platform::Object^ innerFactory;
                    Platform::Object^ nonDelegatingInnerInspectable;
                    THROW_IF_FAILED(wf::GetActivationFactory(
                        wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.Button").Get(),
                        reinterpret_cast<IInspectable**>(&innerFactory)));
                    safe_cast<xaml_controls::IButtonFactory^>(innerFactory)->CreateInstance(
                        reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(this)),
                        &nonDelegatingInnerInspectable);
                    // No need to SetComposableBasePointers for this test.
                }
                CATCH_RETURN();
                return S_OK;
            }
        };

        RunOnUIThread([&]()
        {
            wrl::ComPtr<MyButton> myButton;
            LOG_OUTPUT(L"Creating MyButton. Expecting no access violation.");
            VERIFY_SUCCEEDED(wrl::MakeAndInitialize<MyButton>(&myButton));
        });
    }

    void ButtonIntegrationTests::ValidateAccentButtonUIElementTree()
    {
        TestCleanupWrapper cleanup;

        ControlHelper::ValidateUIElementTree(
            wf::Size(400, 600),
            1.f,
            // Test setup.
            []()
        {
            xaml_controls::Button^ pointerOverButton = nullptr;
            xaml_controls::Button^ pressedButton = nullptr;

            xaml_controls::StackPanel^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                    LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                                <Button x:Name="RestButton" Content="Rest" Style="{StaticResource AccentButtonStyle}"/>
                                <Button x:Name="PointerOverButton" Content="PointerOver" Style="{StaticResource AccentButtonStyle}"/>
                                <Button x:Name="PressedButton" Content="Pressed" Style="{StaticResource AccentButtonStyle}"/>
                                <Button x:Name="DisabledButton" Content="Disabled" IsEnabled="False" Style="{StaticResource AccentButtonStyle}"/>
                            </StackPanel>)"));

                pointerOverButton = safe_cast<xaml_controls::Button^>(root->FindName(L"PointerOverButton"));
                pressedButton = safe_cast<xaml_controls::Button^>(root->FindName(L"PressedButton"));

                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VisualStateManager::GoToState(pointerOverButton, "PointerOver", false);
                VisualStateManager::GoToState(pressedButton, "Pressed", false);
            });
            TestServices::WindowHelper->WaitForIdle();

            return root;
        });
    }

    void ButtonIntegrationTests::ValidateSettingUICommandSetsProperties()
    {
        CommandHelper::ValidateSettingUICommandSetsProperties<xaml_controls::Button>(
            xaml_controls::Button::CommandProperty,
            xaml_controls::Button::ContentProperty,
            nullptr);
    }

    void ButtonIntegrationTests::ValidateSettingUICommandDoesNotOverwriteProperties()
    {
        CommandHelper::ValidateSettingUICommandDoesNotOverwriteProperties<xaml_controls::Button>(
            xaml_controls::Button::CommandProperty,
            xaml_controls::Button::ContentProperty,
            nullptr);
    }

#ifdef MUX_PRERELEASE
    namespace
    {
        void WaitIdle() { TestServices::WindowHelper->WaitForIdle(); }
        void PressAndWait(Platform::String^ seq) { TestServices::KeyboardHelper->PressKeySequence(seq); WaitIdle(); }
        void PressEnter() { PressAndWait(L"$d$_enter#$u$_enter"); }
        void PressEsc() { PressAndWait(L"$d$_esc#$u$_esc"); }
        void FocusAndWait(xaml_controls::Control^ ctrl) { RunOnUIThread([&]() { ctrl->Focus(xaml::FocusState::Keyboard); }); WaitIdle(); }
        void SetContent(xaml::UIElement^ root) { TestServices::WindowHelper->WindowContent = root; }
        void VerifyDefaulted(xaml_controls::Button^ btn, bool expected) { RunOnUIThread([&]() { VERIFY_ARE_EQUAL(expected, btn->IsDefaulted); }); }
        xaml_controls::Button^ MakeButton(Platform::String^ content, bool isDefault, bool isCancel, int& clicks)
        {
            auto btn = ref new xaml_controls::Button(); btn->Content = content;
            if (isDefault) { btn->IsDefault = true; }
            if (isCancel) { btn->IsCancel = true; }
            btn->Click += ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { clicks++; });
            return btn;
        }
        void AppendAll(xaml_controls::Panel^ panel, std::initializer_list<xaml::UIElement^> items) { for (auto item : items) { panel->Children->Append(item); } }
    }

    void ButtonIntegrationTests::CanInvokeDefaultButtonWithEnter()
    {
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::Button^ defaultButton = nullptr; xaml_controls::Button^ normalButton = nullptr;
        int defaultClicks = 0, normalClicks = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            defaultButton = MakeButton(L"OK", false, false, defaultClicks); normalButton = MakeButton(L"Other", false, false, normalClicks);
            VERIFY_IS_FALSE(defaultButton->IsDefault); VERIFY_IS_FALSE(defaultButton->IsCancel); VERIFY_IS_FALSE(defaultButton->IsDefaulted);
            defaultButton->IsDefault = true; AppendAll(panel, { textBox, defaultButton, normalButton }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(defaultButton, true); VerifyDefaulted(normalButton, false);
        PressEnter(); VERIFY_ARE_EQUAL(1, defaultClicks); VERIFY_ARE_EQUAL(0, normalClicks);
    }

    void ButtonIntegrationTests::CanInvokeCancelButtonWithEscape()
    {
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::Button^ cancelButton = nullptr; int cancelClicks = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            cancelButton = MakeButton(L"Cancel", false, true, cancelClicks); AppendAll(panel, { textBox, cancelButton }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(cancelButton, false);
        PressEsc(); VERIFY_ARE_EQUAL(1, cancelClicks);
    }

    void ButtonIntegrationTests::IsDefaultedTracksFocusAndAcceptsReturn()
    {
        xaml_controls::TextBox^ singleLineTextBox = nullptr; xaml_controls::TextBox^ multiLineTextBox = nullptr;
        xaml_controls::CheckBox^ checkBox = nullptr; xaml_controls::Button^ otherButton = nullptr; xaml_controls::Button^ defaultButton = nullptr;
        int defaultClicks = 0, otherClicks = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); singleLineTextBox = ref new xaml_controls::TextBox();
            multiLineTextBox = ref new xaml_controls::TextBox(); multiLineTextBox->AcceptsReturn = true;
            checkBox = ref new xaml_controls::CheckBox(); checkBox->Content = L"Option";
            otherButton = MakeButton(L"Other", false, false, otherClicks); defaultButton = MakeButton(L"OK", true, false, defaultClicks);
            AppendAll(panel, { singleLineTextBox, multiLineTextBox, checkBox, otherButton, defaultButton }); SetContent(panel);
        });
        WaitIdle();
        FocusAndWait(singleLineTextBox); VerifyDefaulted(defaultButton, true);
        FocusAndWait(multiLineTextBox); VerifyDefaulted(defaultButton, false); PressEnter(); VERIFY_ARE_EQUAL(0, defaultClicks);
        RunOnUIThread([&]() { multiLineTextBox->AcceptsReturn = false; }); WaitIdle(); VerifyDefaulted(defaultButton, true);
        FocusAndWait(checkBox); VerifyDefaulted(defaultButton, true);
        FocusAndWait(otherButton); VerifyDefaulted(defaultButton, false); PressEnter(); VERIFY_ARE_EQUAL(0, defaultClicks); VERIFY_ARE_EQUAL(1, otherClicks);
        FocusAndWait(singleLineTextBox);
        RunOnUIThread([&]() { VERIFY_IS_TRUE(defaultButton->IsDefaulted); defaultButton->IsDefault = false; VERIFY_IS_FALSE(defaultButton->IsDefaulted); });
    }

    void ButtonIntegrationTests::DisabledCollapsedDetachedButtonsAreNotInvoked()
    {
        xaml_controls::StackPanel^ rootPanel = nullptr; xaml_controls::StackPanel^ containerPanel = nullptr;
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::Button^ defaultButton = nullptr; xaml_controls::Button^ cancelButton = nullptr;
        int defaultClicks = 0, cancelClicks = 0;
        RunOnUIThread([&]() {
            rootPanel = ref new xaml_controls::StackPanel(); containerPanel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            defaultButton = MakeButton(L"OK", true, false, defaultClicks); cancelButton = MakeButton(L"Cancel", false, true, cancelClicks);
            AppendAll(containerPanel, { defaultButton, cancelButton }); AppendAll(rootPanel, { textBox, containerPanel }); SetContent(rootPanel);
        });
        WaitIdle(); FocusAndWait(textBox);
        RunOnUIThread([&]() { defaultButton->IsEnabled = false; cancelButton->IsEnabled = false; VERIFY_IS_FALSE(defaultButton->IsDefaulted); });
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(0, defaultClicks); VERIFY_ARE_EQUAL(0, cancelClicks);
        RunOnUIThread([&]() { defaultButton->IsEnabled = true; cancelButton->IsEnabled = true; VERIFY_IS_TRUE(defaultButton->IsDefaulted); containerPanel->Visibility = xaml::Visibility::Collapsed; VERIFY_IS_FALSE(defaultButton->IsDefaulted); });
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(0, defaultClicks); VERIFY_ARE_EQUAL(0, cancelClicks);
        RunOnUIThread([&]() { containerPanel->Visibility = xaml::Visibility::Visible; VERIFY_IS_TRUE(defaultButton->IsDefaulted); containerPanel->Children->Clear(); VERIFY_IS_FALSE(defaultButton->IsDefaulted); });
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(0, defaultClicks); VERIFY_ARE_EQUAL(0, cancelClicks);
    }

    void ButtonIntegrationTests::MultipleDefaultAndCancelButtonsAreDeterministic()
    {
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::Button^ default1 = nullptr; xaml_controls::Button^ default2 = nullptr;
        xaml_controls::Button^ cancel1 = nullptr; xaml_controls::Button^ cancel2 = nullptr;
        int d1 = 0, d2 = 0, c1 = 0, c2 = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            default1 = MakeButton(L"D1", true, false, d1); default2 = MakeButton(L"D2", true, false, d2);
            cancel1 = MakeButton(L"C1", false, true, c1); cancel2 = MakeButton(L"C2", false, true, c2);
            AppendAll(panel, { textBox, default1, default2, cancel1, cancel2 }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(default1, true); VerifyDefaulted(default2, false);
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(1, d1); VERIFY_ARE_EQUAL(0, d2); VERIFY_ARE_EQUAL(1, c1); VERIFY_ARE_EQUAL(0, c2);
        RunOnUIThread([&]() { default1->IsEnabled = false; cancel1->IsEnabled = false; VERIFY_IS_FALSE(default1->IsDefaulted); VERIFY_IS_TRUE(default2->IsDefaulted); });
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(1, d1); VERIFY_ARE_EQUAL(1, d2); VERIFY_ARE_EQUAL(1, c1); VERIFY_ARE_EQUAL(1, c2);
    }

    void ButtonIntegrationTests::NestedPopupScopeIsolatesAndRestoresDefaultAndCancel()
    {
        xaml_controls::TextBox^ mainBox = nullptr; xaml_controls::Button^ mainDef = nullptr; xaml_controls::Button^ mainCan = nullptr;
        xaml_primitives::Popup^ popup = nullptr; xaml_controls::TextBox^ popBox = nullptr; xaml_controls::Button^ popDef = nullptr; xaml_controls::Button^ popCan = nullptr;
        int md = 0, mc = 0, pd = 0, pc = 0;
        RunOnUIThread([&]() {
            auto root = ref new xaml_controls::StackPanel(); mainBox = ref new xaml_controls::TextBox();
            mainDef = MakeButton(L"MainOK", true, false, md); mainCan = MakeButton(L"MainCancel", false, true, mc);
            popup = ref new xaml_primitives::Popup(); popup->IsLightDismissEnabled = false;
            auto popupPanel = ref new xaml_controls::StackPanel(); popBox = ref new xaml_controls::TextBox();
            popDef = MakeButton(L"PopOK", true, false, pd); popCan = MakeButton(L"PopCancel", false, true, pc);
            AppendAll(popupPanel, { popBox, popDef, popCan }); popup->Child = popupPanel;
            AppendAll(root, { mainBox, mainDef, mainCan, popup }); SetContent(root);
        });
        WaitIdle(); FocusAndWait(mainBox); VerifyDefaulted(mainDef, true); VerifyDefaulted(popDef, false);
        RunOnUIThread([&]() { popup->IsOpen = true; }); WaitIdle(); FocusAndWait(popBox);
        VerifyDefaulted(mainDef, false); VerifyDefaulted(popDef, true);
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(0, md); VERIFY_ARE_EQUAL(0, mc); VERIFY_ARE_EQUAL(1, pd); VERIFY_ARE_EQUAL(1, pc);
        RunOnUIThread([&]() { popup->IsOpen = false; }); WaitIdle(); FocusAndWait(mainBox);
        VerifyDefaulted(mainDef, true); VerifyDefaulted(popDef, false);
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(1, md); VERIFY_ARE_EQUAL(1, mc); VERIFY_ARE_EQUAL(1, pd); VERIFY_ARE_EQUAL(1, pc);
    }

    void ButtonIntegrationTests::ModifierKeysDoNotInvokeDefaultButton()
    {
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::Button^ defaultButton = nullptr; int clicks = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            defaultButton = MakeButton(L"OK", true, false, clicks); AppendAll(panel, { textBox, defaultButton }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(textBox);
        PressAndWait(L"$d$_ctrl#$d$_enter#$u$_enter#$u$_ctrl"); VERIFY_ARE_EQUAL(0, clicks);
        PressEnter(); VERIFY_ARE_EQUAL(1, clicks);
    }

    void ButtonIntegrationTests::HyperlinkPriorityAndPopupScopeIsolation()
    {
        xaml_docs::Hyperlink^ mainLink = nullptr; xaml_docs::Hyperlink^ popupLink = nullptr;
        xaml_controls::Button^ mainDef = nullptr; xaml_controls::Button^ mainCan = nullptr; xaml_controls::Button^ popCan = nullptr;
        xaml_primitives::Popup^ popup = nullptr; int linkClicks = 0, md = 0, mc = 0, pc = 0;
        RunOnUIThread([&]() {
            auto root = ref new xaml_controls::StackPanel(); auto mainText = ref new xaml_controls::TextBlock();
            mainLink = ref new xaml_docs::Hyperlink(); auto r1 = ref new xaml_docs::Run(); r1->Text = L"MainLink"; mainLink->Inlines->Append(r1);
            mainLink->Click += ref new wf::TypedEventHandler<xaml_docs::Hyperlink^, xaml_docs::HyperlinkClickEventArgs^>([&](xaml_docs::Hyperlink^, xaml_docs::HyperlinkClickEventArgs^) { linkClicks++; });
            mainText->Inlines->Append(mainLink); mainDef = MakeButton(L"MainOK", true, false, md); mainCan = MakeButton(L"MainCancel", false, true, mc);
            popup = ref new xaml_primitives::Popup(); popup->IsLightDismissEnabled = false;
            auto pp = ref new xaml_controls::StackPanel(); auto pt = ref new xaml_controls::TextBlock();
            popupLink = ref new xaml_docs::Hyperlink(); auto r2 = ref new xaml_docs::Run(); r2->Text = L"PopLink"; popupLink->Inlines->Append(r2); pt->Inlines->Append(popupLink);
            popCan = MakeButton(L"PopCancel", false, true, pc); AppendAll(pp, { pt, popCan }); popup->Child = pp;
            AppendAll(root, { mainText, mainDef, mainCan, popup }); SetContent(root);
        });
        WaitIdle(); RunOnUIThread([&]() { mainLink->Focus(xaml::FocusState::Keyboard); }); WaitIdle();
        VerifyDefaulted(mainDef, false); PressEnter(); VERIFY_ARE_EQUAL(1, linkClicks); VERIFY_ARE_EQUAL(0, md);
        RunOnUIThread([&]() { popup->IsOpen = true; }); WaitIdle(); RunOnUIThread([&]() { popupLink->Focus(xaml::FocusState::Keyboard); }); WaitIdle();
        PressEsc(); VERIFY_ARE_EQUAL(0, mc); VERIFY_ARE_EQUAL(1, pc); RunOnUIThread([&]() { popup->IsOpen = false; });
    }

    void ButtonIntegrationTests::LightDismissPopupAndFocusClearIsolation()
    {
        xaml_controls::StackPanel^ root = nullptr; xaml_controls::TextBox^ textBox = nullptr; xaml_controls::Button^ mainDef = nullptr;
        xaml_primitives::Popup^ popup = nullptr; int md = 0;
        RunOnUIThread([&]() {
            root = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            mainDef = MakeButton(L"MainOK", true, false, md); mainDef->IsTabStop = false;
            popup = ref new xaml_primitives::Popup(); popup->IsLightDismissEnabled = true;
            auto b = ref new xaml_controls::Border(); b->Width = 100; b->Height = 50; popup->Child = b;
            AppendAll(root, { textBox, mainDef, popup }); SetContent(root);
        });
        WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(mainDef, true);
        RunOnUIThread([&]() { popup->IsOpen = true; }); WaitIdle(); VerifyDefaulted(mainDef, false); PressEnter(); VERIFY_ARE_EQUAL(0, md);
        RunOnUIThread([&]() { popup->IsOpen = false; }); WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(mainDef, true);
        RunOnUIThread([&]() { root->Children->RemoveAt(0); }); WaitIdle(); VerifyDefaulted(mainDef, false);
    }

    void ButtonIntegrationTests::ReentrancyAndLifecycleEdgeCases()
    {
        xaml_controls::StackPanel^ root = nullptr; xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ d1 = nullptr; xaml_controls::Button^ d2 = nullptr; xaml_controls::Button^ styled = nullptr; xaml_controls::Button^ mutCan = nullptr;
        int c1 = 0, c2 = 0, cs = 0, cm = 0;
        RunOnUIThread([&]() {
            root = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            d1 = MakeButton(L"D1", true, false, c1); d2 = MakeButton(L"D2", true, false, c2);
            d1->RegisterPropertyChangedCallback(xaml_controls::Button::IsDefaultedProperty,
                ref new xaml::DependencyPropertyChangedCallback([&](xaml::DependencyObject^, xaml::DependencyProperty^) { if (d1->IsDefaulted) { d1->IsEnabled = false; } }));
            auto style = ref new xaml::Style(xaml_controls::Button::typeid);
            style->Setters->Append(ref new xaml::Setter(xaml_controls::Button::IsDefaultProperty, true));
            style->Setters->Append(ref new xaml::Setter(xaml_controls::Button::IsCancelProperty, true));
            styled = MakeButton(L"Styled", false, false, cs); styled->Style = style;
            mutCan = MakeButton(L"MutCan", false, false, cm);
            mutCan->RegisterPropertyChangedCallback(xaml_controls::Button::IsCancelProperty,
                ref new xaml::DependencyPropertyChangedCallback([&](xaml::DependencyObject^, xaml::DependencyProperty^) { if (mutCan->IsCancel) { mutCan->IsCancel = false; } }));
            AppendAll(root, { textBox, d1, d2, styled, mutCan }); SetContent(root);
        });
        WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(d1, false); VerifyDefaulted(d2, true);
        RunOnUIThread([&]() { d2->IsDefault = false; root->Children->RemoveAt(3); styled->Style = nullptr; root->Children->Append(styled); mutCan->IsCancel = true; VERIFY_IS_FALSE(mutCan->IsCancel); });
        WaitIdle(); PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(0, cs); VERIFY_ARE_EQUAL(0, cm);
    }

    void ButtonIntegrationTests::DefaultedVisualStateSurvivesPointerHover()
    {
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::TextBox^ multiBox = nullptr; xaml_controls::Button^ defaultButton = nullptr;
        xaml_media::Brush^ normalBrush = nullptr; xaml_media::Brush^ defaultedBrush = nullptr;
        double normalWidth = 0, normalHeight = 0; int clicks = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            multiBox = ref new xaml_controls::TextBox(); multiBox->AcceptsReturn = true;
            defaultButton = MakeButton(L"OK", true, false, clicks); defaultButton->Margin = xaml::Thickness{ 20, 20, 20, 20 };
            AppendAll(panel, { textBox, multiBox, defaultButton }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(multiBox);
        RunOnUIThread([&]() {
            VERIFY_IS_FALSE(defaultButton->IsDefaulted);
            auto cp = safe_cast<xaml_controls::ContentPresenter^>(xaml_media::VisualTreeHelper::GetChild(defaultButton, 0));
            normalBrush = cp->BorderBrush; normalWidth = defaultButton->ActualWidth; normalHeight = defaultButton->ActualHeight;
        });
        FocusAndWait(textBox);
        RunOnUIThread([&]() {
            VERIFY_IS_TRUE(defaultButton->IsDefaulted);
            auto cp = safe_cast<xaml_controls::ContentPresenter^>(xaml_media::VisualTreeHelper::GetChild(defaultButton, 0));
            defaultedBrush = cp->BorderBrush; VERIFY_IS_NOT_NULL(defaultedBrush); VERIFY_ARE_NOT_EQUAL(normalBrush, defaultedBrush);
            VERIFY_ARE_EQUAL(normalWidth, defaultButton->ActualWidth); VERIFY_ARE_EQUAL(normalHeight, defaultButton->ActualHeight);
        });
        TestServices::InputHelper->MoveMouse(defaultButton); WaitIdle(); TestServices::InputHelper->MoveMouse(textBox); WaitIdle();
        RunOnUIThread([&]() {
            VERIFY_IS_TRUE(defaultButton->IsDefaulted);
            auto cp = safe_cast<xaml_controls::ContentPresenter^>(xaml_media::VisualTreeHelper::GetChild(defaultButton, 0));
            VERIFY_ARE_EQUAL(defaultedBrush, cp->BorderBrush); VERIFY_ARE_NOT_EQUAL(normalBrush, cp->BorderBrush);
        });
    }

    void ButtonIntegrationTests::GlobalAcceleratorsSuppressDefaultAndCancel()
    {
        xaml_controls::CheckBox^ checkBox = nullptr; xaml_controls::Button^ defaultButton = nullptr; xaml_controls::Button^ cancelButton = nullptr;
        int d = 0, c = 0, ea = 0, xa = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); checkBox = ref new xaml_controls::CheckBox(); checkBox->Content = L"Opt";
            defaultButton = MakeButton(L"OK", true, false, d); cancelButton = MakeButton(L"Cancel", false, true, c);
            auto host = ref new xaml_controls::Button(); host->Content = L"Accel";
            auto a1 = ref new xaml_input::KeyboardAccelerator(); a1->Key = wsy::VirtualKey::Enter;
            a1->Invoked += ref new wf::TypedEventHandler<xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^>([&](xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^ e) { ea++; e->Handled = true; });
            auto a2 = ref new xaml_input::KeyboardAccelerator(); a2->Key = wsy::VirtualKey::Escape;
            a2->Invoked += ref new wf::TypedEventHandler<xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^>([&](xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^ e) { xa++; e->Handled = true; });
            host->KeyboardAccelerators->Append(a1); host->KeyboardAccelerators->Append(a2);
            AppendAll(panel, { checkBox, defaultButton, cancelButton, host }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(checkBox); VerifyDefaulted(defaultButton, true);
        PressEnter(); PressEsc(); VERIFY_ARE_EQUAL(1, ea); VERIFY_ARE_EQUAL(0, d); VERIFY_ARE_EQUAL(1, xa); VERIFY_ARE_EQUAL(0, c);
    }

    void ButtonIntegrationTests::ScopeChangeBetweenKeyDownAndKeyUpDoesNotInvoke()
    {
        xaml_controls::TextBox^ mainBox = nullptr; xaml_controls::TextBox^ popBox = nullptr;
        xaml_controls::Button^ mainDef = nullptr; xaml_controls::Button^ popDef = nullptr; xaml_primitives::Popup^ popup = nullptr;
        int mc = 0, pc = 0;
        RunOnUIThread([&]() {
            auto root = ref new xaml_controls::StackPanel(); mainBox = ref new xaml_controls::TextBox(); mainDef = MakeButton(L"MainOK", true, false, mc);
            popup = ref new xaml_primitives::Popup(); popup->IsLightDismissEnabled = false;
            auto pp = ref new xaml_controls::StackPanel(); popBox = ref new xaml_controls::TextBox(); popDef = MakeButton(L"PopOK", true, false, pc);
            AppendAll(pp, { popBox, popDef }); popup->Child = pp; AppendAll(root, { mainBox, mainDef, popup }); SetContent(root);
        });
        WaitIdle(); FocusAndWait(mainBox);
        PressAndWait(L"$d$_enter"); RunOnUIThread([&]() { popup->IsOpen = true; }); WaitIdle(); FocusAndWait(popBox); PressAndWait(L"$u$_enter");
        VERIFY_ARE_EQUAL(0, mc); VERIFY_ARE_EQUAL(0, pc);
        PressAndWait(L"$d$_enter"); RunOnUIThread([&]() { popup->IsOpen = false; }); WaitIdle(); FocusAndWait(mainBox); PressAndWait(L"$u$_enter");
        VERIFY_ARE_EQUAL(0, mc); VERIFY_ARE_EQUAL(0, pc);
    }

    void ButtonIntegrationTests::EnterConsumingControlsSuppressIsDefaulted()
    {
        xaml_controls::TextBox^ textBox = nullptr; xaml_controls::AutoSuggestBox^ suggestBox = nullptr;
        xaml_controls::ComboBox^ comboBox = nullptr; xaml_controls::ListView^ listView = nullptr;
        xaml_controls::Control^ numberBox = nullptr; xaml_controls::Control^ splitButton = nullptr;
        xaml_controls::Button^ defaultButton = nullptr; int clicks = 0, queries = 0;
        RunOnUIThread([&]() {
            auto panel = ref new xaml_controls::StackPanel(); textBox = ref new xaml_controls::TextBox();
            suggestBox = ref new xaml_controls::AutoSuggestBox();
            suggestBox->QuerySubmitted += ref new wf::TypedEventHandler<xaml_controls::AutoSuggestBox^, xaml_controls::AutoSuggestBoxQuerySubmittedEventArgs^>([&](xaml_controls::AutoSuggestBox^, xaml_controls::AutoSuggestBoxQuerySubmittedEventArgs^) { queries++; });
            comboBox = ref new xaml_controls::ComboBox(); comboBox->Items->Append(L"Item1");
            listView = ref new xaml_controls::ListView(); listView->Items->Append(L"Row1");
            numberBox = safe_cast<xaml_controls::Control^>(xaml_markup::XamlReader::Load(L"<NumberBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'/>"));
            splitButton = safe_cast<xaml_controls::Control^>(xaml_markup::XamlReader::Load(L"<SplitButton xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Content='Split'/>"));
            defaultButton = MakeButton(L"OK", true, false, clicks);
            AppendAll(panel, { textBox, suggestBox, comboBox, listView, numberBox, splitButton, defaultButton }); SetContent(panel);
        });
        WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(defaultButton, true);
        FocusAndWait(suggestBox); VerifyDefaulted(defaultButton, false); PressEnter(); VERIFY_ARE_EQUAL(1, queries); VERIFY_ARE_EQUAL(0, clicks);
        FocusAndWait(comboBox); VerifyDefaulted(defaultButton, false);
        RunOnUIThread([&]() { safe_cast<xaml_controls::Control^>(listView->ContainerFromIndex(0))->Focus(xaml::FocusState::Keyboard); }); WaitIdle(); VerifyDefaulted(defaultButton, false);
        FocusAndWait(numberBox); VerifyDefaulted(defaultButton, false); PressEnter(); VERIFY_ARE_EQUAL(0, clicks);
        FocusAndWait(splitButton); VerifyDefaulted(defaultButton, false); PressEnter(); VERIFY_ARE_EQUAL(0, clicks);

        xaml_controls::ContentDialog^ dialog = nullptr; xaml_controls::TextBox^ dlgBox = nullptr; xaml_controls::Button^ dlgDef = nullptr; int dlgClicks = 0;
        RunOnUIThread([&]() {
            dialog = ref new xaml_controls::ContentDialog(); dialog->XamlRoot = textBox->XamlRoot; dialog->PrimaryButtonText = L"DialogOK";
            dialog->DefaultButton = xaml_controls::ContentDialogButton::Primary;
            auto dp = ref new xaml_controls::StackPanel(); dlgBox = ref new xaml_controls::TextBox(); dlgDef = MakeButton(L"InnerOK", true, false, dlgClicks);
            AppendAll(dp, { dlgBox, dlgDef }); dialog->Content = dp; dialog->ShowAsync();
        });
        WaitIdle(); FocusAndWait(dlgBox); VerifyDefaulted(dlgDef, false);
        RunOnUIThread([&]() { dialog->Hide(); }); WaitIdle(); FocusAndWait(textBox); VerifyDefaulted(defaultButton, true);
    }
#endif // MUX_PRERELEASE

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Button
