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
            VERIFY_IS_TRUE(groups->Size == 1);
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

    void ButtonIntegrationTests::CanInvokeDefaultButtonWithEnter()
    {
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ defaultButton = nullptr;
        xaml_controls::Button^ normalButton = nullptr;
        int defaultClicks = 0;
        int normalClicks = 0;

        auto defaultClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto normalClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            defaultButton = ref new xaml_controls::Button();
            defaultButton->Content = L"OK";
            normalButton = ref new xaml_controls::Button();
            normalButton->Content = L"Other";

            // Verify defaults before opting in.
            VERIFY_IS_FALSE(defaultButton->IsDefault);
            VERIFY_IS_FALSE(defaultButton->IsCancel);
            VERIFY_IS_FALSE(defaultButton->IsDefaulted);

            defaultButton->IsDefault = true;

            defaultClickReg.Attach(defaultButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                defaultClicks++;
            }));
            normalClickReg.Attach(normalButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                normalClicks++;
            }));

            panel->Children->Append(textBox);
            panel->Children->Append(defaultButton);
            panel->Children->Append(normalButton);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            textBox->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(defaultButton->IsDefaulted);
            VERIFY_IS_FALSE(normalButton->IsDefaulted);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(1, defaultClicks);
        VERIFY_ARE_EQUAL(0, normalClicks);
    }

    void ButtonIntegrationTests::CanInvokeCancelButtonWithEscape()
    {
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ cancelButton = nullptr;
        int cancelClicks = 0;

        auto cancelClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            cancelButton = ref new xaml_controls::Button();
            cancelButton->Content = L"Cancel";
            cancelButton->IsCancel = true;

            cancelClickReg.Attach(cancelButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                cancelClicks++;
            }));

            panel->Children->Append(textBox);
            panel->Children->Append(cancelButton);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            textBox->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(cancelButton->IsDefaulted);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(1, cancelClicks);
    }

    void ButtonIntegrationTests::IsDefaultedTracksFocusAndAcceptsReturn()
    {
        xaml_controls::TextBox^ singleLineTextBox = nullptr;
        xaml_controls::TextBox^ multiLineTextBox = nullptr;
        xaml_controls::CheckBox^ checkBox = nullptr;
        xaml_controls::Button^ otherButton = nullptr;
        xaml_controls::Button^ defaultButton = nullptr;
        int defaultClicks = 0;
        int otherClicks = 0;

        auto defaultClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto otherClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            singleLineTextBox = ref new xaml_controls::TextBox();
            multiLineTextBox = ref new xaml_controls::TextBox();
            multiLineTextBox->AcceptsReturn = true;
            checkBox = ref new xaml_controls::CheckBox();
            checkBox->Content = L"Option";
            otherButton = ref new xaml_controls::Button();
            otherButton->Content = L"Other";
            defaultButton = ref new xaml_controls::Button();
            defaultButton->Content = L"OK";
            defaultButton->IsDefault = true;

            defaultClickReg.Attach(defaultButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                defaultClicks++;
            }));
            otherClickReg.Attach(otherButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                otherClicks++;
            }));

            panel->Children->Append(singleLineTextBox);
            panel->Children->Append(multiLineTextBox);
            panel->Children->Append(checkBox);
            panel->Children->Append(otherButton);
            panel->Children->Append(defaultButton);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        // 1. Focus single-line TextBox -> IsDefaulted is true.
        RunOnUIThread([&]() { singleLineTextBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_TRUE(defaultButton->IsDefaulted); });

        // 2. Focus AcceptsReturn TextBox -> IsDefaulted is false, Enter does NOT click default button.
        RunOnUIThread([&]() { multiLineTextBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_FALSE(defaultButton->IsDefaulted); });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, defaultClicks);

        // 3. Toggle AcceptsReturn to false while focused -> IsDefaulted becomes true.
        RunOnUIThread([&]() { multiLineTextBox->AcceptsReturn = false; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_TRUE(defaultButton->IsDefaulted); });

        // 4. Focus CheckBox (AcceptsReturn=false) -> IsDefaulted remains true.
        RunOnUIThread([&]() { checkBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_TRUE(defaultButton->IsDefaulted); });

        // 5. Focus another Button -> IsDefaulted becomes false; Enter invokes the focused button, not default.
        RunOnUIThread([&]() { otherButton->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_FALSE(defaultButton->IsDefaulted); });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, defaultClicks);
        VERIFY_ARE_EQUAL(1, otherClicks);

        // 6. Focus single-line TextBox then clear IsDefault -> IsDefaulted becomes false.
        RunOnUIThread([&]() { singleLineTextBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(defaultButton->IsDefaulted);
            defaultButton->IsDefault = false;
            VERIFY_IS_FALSE(defaultButton->IsDefaulted);
        });
    }

    void ButtonIntegrationTests::DisabledCollapsedDetachedButtonsAreNotInvoked()
    {
        xaml_controls::StackPanel^ rootPanel = nullptr;
        xaml_controls::StackPanel^ containerPanel = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ defaultButton = nullptr;
        xaml_controls::Button^ cancelButton = nullptr;
        int defaultClicks = 0;
        int cancelClicks = 0;

        auto defaultClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto cancelClickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            rootPanel = ref new xaml_controls::StackPanel();
            containerPanel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            defaultButton = ref new xaml_controls::Button();
            defaultButton->Content = L"OK";
            defaultButton->IsDefault = true;
            cancelButton = ref new xaml_controls::Button();
            cancelButton->Content = L"Cancel";
            cancelButton->IsCancel = true;

            defaultClickReg.Attach(defaultButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                defaultClicks++;
            }));
            cancelClickReg.Attach(cancelButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                cancelClicks++;
            }));

            containerPanel->Children->Append(defaultButton);
            containerPanel->Children->Append(cancelButton);
            rootPanel->Children->Append(textBox);
            rootPanel->Children->Append(containerPanel);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { textBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        // 1. Disabled buttons are not invoked and IsDefaulted is false.
        RunOnUIThread([&]()
        {
            defaultButton->IsEnabled = false;
            cancelButton->IsEnabled = false;
            VERIFY_IS_FALSE(defaultButton->IsDefaulted);
        });
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, defaultClicks);
        VERIFY_ARE_EQUAL(0, cancelClicks);

        // Re-enable -> IsDefaulted becomes true.
        RunOnUIThread([&]()
        {
            defaultButton->IsEnabled = true;
            cancelButton->IsEnabled = true;
            VERIFY_IS_TRUE(defaultButton->IsDefaulted);
        });

        // 2. Collapsed ancestor hides buttons -> IsDefaulted is false, Enter/Escape do not invoke.
        RunOnUIThread([&]()
        {
            containerPanel->Visibility = xaml::Visibility::Collapsed;
            VERIFY_IS_FALSE(defaultButton->IsDefaulted);
        });
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, defaultClicks);
        VERIFY_ARE_EQUAL(0, cancelClicks);

        // Restore visibility -> IsDefaulted becomes true.
        RunOnUIThread([&]()
        {
            containerPanel->Visibility = xaml::Visibility::Visible;
            VERIFY_IS_TRUE(defaultButton->IsDefaulted);
        });

        // 3. Detached buttons -> IsDefaulted is false, Enter/Escape do not invoke.
        RunOnUIThread([&]()
        {
            containerPanel->Children->Clear();
            VERIFY_IS_FALSE(defaultButton->IsDefaulted);
        });
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, defaultClicks);
        VERIFY_ARE_EQUAL(0, cancelClicks);
    }

    void ButtonIntegrationTests::MultipleDefaultAndCancelButtonsAreDeterministic()
    {
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ default1 = nullptr;
        xaml_controls::Button^ default2 = nullptr;
        xaml_controls::Button^ cancel1 = nullptr;
        xaml_controls::Button^ cancel2 = nullptr;
        int default1Clicks = 0;
        int default2Clicks = 0;
        int cancel1Clicks = 0;
        int cancel2Clicks = 0;

        auto d1Reg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto d2Reg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto c1Reg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto c2Reg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            default1 = ref new xaml_controls::Button();
            default1->Content = L"Default1";
            default1->IsDefault = true;
            default2 = ref new xaml_controls::Button();
            default2->Content = L"Default2";
            default2->IsDefault = true;
            cancel1 = ref new xaml_controls::Button();
            cancel1->Content = L"Cancel1";
            cancel1->IsCancel = true;
            cancel2 = ref new xaml_controls::Button();
            cancel2->Content = L"Cancel2";
            cancel2->IsCancel = true;

            d1Reg.Attach(default1, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { default1Clicks++; }));
            d2Reg.Attach(default2, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { default2Clicks++; }));
            c1Reg.Attach(cancel1, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { cancel1Clicks++; }));
            c2Reg.Attach(cancel2, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { cancel2Clicks++; }));

            panel->Children->Append(textBox);
            panel->Children->Append(default1);
            panel->Children->Append(default2);
            panel->Children->Append(cancel1);
            panel->Children->Append(cancel2);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { textBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(default1->IsDefaulted);
            VERIFY_IS_FALSE(default2->IsDefaulted);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, default1Clicks);
        VERIFY_ARE_EQUAL(0, default2Clicks);
        VERIFY_ARE_EQUAL(1, cancel1Clicks);
        VERIFY_ARE_EQUAL(0, cancel2Clicks);

        // Disabling first promotes second deterministically.
        RunOnUIThread([&]()
        {
            default1->IsEnabled = false;
            cancel1->IsEnabled = false;
            VERIFY_IS_FALSE(default1->IsDefaulted);
            VERIFY_IS_TRUE(default2->IsDefaulted);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, default1Clicks);
        VERIFY_ARE_EQUAL(1, default2Clicks);
        VERIFY_ARE_EQUAL(1, cancel1Clicks);
        VERIFY_ARE_EQUAL(1, cancel2Clicks);
    }

    void ButtonIntegrationTests::NestedPopupScopeIsolatesAndRestoresDefaultAndCancel()
    {
        xaml_controls::TextBox^ mainTextBox = nullptr;
        xaml_controls::Button^ mainDefault = nullptr;
        xaml_controls::Button^ mainCancel = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::TextBox^ popupTextBox = nullptr;
        xaml_controls::Button^ popupDefault = nullptr;
        xaml_controls::Button^ popupCancel = nullptr;
        int mainDefaultClicks = 0;
        int mainCancelClicks = 0;
        int popupDefaultClicks = 0;
        int popupCancelClicks = 0;

        auto mdReg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto mcReg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto pdReg = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto pcReg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            mainTextBox = ref new xaml_controls::TextBox();
            mainDefault = ref new xaml_controls::Button();
            mainDefault->Content = L"MainOK";
            mainDefault->IsDefault = true;
            mainCancel = ref new xaml_controls::Button();
            mainCancel->Content = L"MainCancel";
            mainCancel->IsCancel = true;

            popup = ref new xaml_primitives::Popup();
            popup->IsLightDismissEnabled = false;
            auto popupPanel = ref new xaml_controls::StackPanel();
            popupTextBox = ref new xaml_controls::TextBox();
            popupDefault = ref new xaml_controls::Button();
            popupDefault->Content = L"PopupOK";
            popupDefault->IsDefault = true;
            popupCancel = ref new xaml_controls::Button();
            popupCancel->Content = L"PopupCancel";
            popupCancel->IsCancel = true;
            popupPanel->Children->Append(popupTextBox);
            popupPanel->Children->Append(popupDefault);
            popupPanel->Children->Append(popupCancel);
            popup->Child = popupPanel;

            mdReg.Attach(mainDefault, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { mainDefaultClicks++; }));
            mcReg.Attach(mainCancel, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { mainCancelClicks++; }));
            pdReg.Attach(popupDefault, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { popupDefaultClicks++; }));
            pcReg.Attach(popupCancel, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^) { popupCancelClicks++; }));

            root->Children->Append(mainTextBox);
            root->Children->Append(mainDefault);
            root->Children->Append(mainCancel);
            root->Children->Append(popup);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Main scope active before Popup opens.
        RunOnUIThread([&]() { mainTextBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(mainDefault->IsDefaulted);
            VERIFY_IS_FALSE(popupDefault->IsDefaulted);
        });

        // Open Popup and focus inside it -> Popup scope takes over, main scope is isolated.
        RunOnUIThread([&]()
        {
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            popupTextBox->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(mainDefault->IsDefaulted);
            VERIFY_IS_TRUE(popupDefault->IsDefaulted);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, mainDefaultClicks);
        VERIFY_ARE_EQUAL(0, mainCancelClicks);
        VERIFY_ARE_EQUAL(1, popupDefaultClicks);
        VERIFY_ARE_EQUAL(1, popupCancelClicks);

        // Close Popup and restore focus to main window -> main scope restored.
        RunOnUIThread([&]()
        {
            popup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            mainTextBox->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(mainDefault->IsDefaulted);
            VERIFY_IS_FALSE(popupDefault->IsDefaulted);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, mainDefaultClicks);
        VERIFY_ARE_EQUAL(1, mainCancelClicks);
        VERIFY_ARE_EQUAL(1, popupDefaultClicks);
        VERIFY_ARE_EQUAL(1, popupCancelClicks);
    }

    void ButtonIntegrationTests::ModifierKeysDoNotInvokeDefaultButton()
    {
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::Button^ defaultButton = nullptr;
        int defaultClicks = 0;

        auto clickReg = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            defaultButton = ref new xaml_controls::Button();
            defaultButton->Content = L"OK";
            defaultButton->IsDefault = true;

            clickReg.Attach(defaultButton, ref new xaml::RoutedEventHandler([&](Platform::Object^, xaml::RoutedEventArgs^)
            {
                defaultClicks++;
            }));

            panel->Children->Append(textBox);
            panel->Children->Append(defaultButton);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { textBox->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_enter#$u$_enter#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, defaultClicks);

        // Plain Enter afterwards does invoke the default button.
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, defaultClicks);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Button
