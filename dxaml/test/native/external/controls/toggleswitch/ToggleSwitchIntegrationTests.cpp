// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ToggleSwitchIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include "FeatureFlags.h"

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

#include <ControlHelper.h>
#include <Utils.h>
#include <FocusTestHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ToggleSwitch {

    namespace
    {
        // Event handlers update these counters on the UI thread; read them there too.
        int ReadCounter(const std::shared_ptr<int>& counter)
        {
            int value = -1;
            RunOnUIThread([&]() { value = *counter; });
            return value;
        }
    }

    bool ToggleSwitchIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ToggleSwitchIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ToggleSwitchIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ToggleSwitchIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::ToggleSwitch>::CanInstantiate();
    }

    void ToggleSwitchIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::ToggleSwitch>::CanEnterAndLeaveLiveTree();
    }

    void ToggleSwitchIntegrationTests::DoesFireToggleEvent()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;

        auto toggleSwitchToggledEventRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto toggleSwitchToggledEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            toggleSwitch->IsOn = false;

            toggleSwitchToggledEventRegistration.Attach(toggleSwitch, ref new RoutedEventHandler([&](Platform::Object^, RoutedEventArgs^)
            {
                toggleSwitchToggledEvent->Set();
            }));

            TestServices::WindowHelper->WindowContent = toggleSwitch;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
            toggleSwitch->IsOn = true;
        });

        toggleSwitchToggledEvent->WaitForDefault();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(toggleSwitch->IsOn);
            toggleSwitch->IsOn = false;
        });

        toggleSwitchToggledEvent->WaitForDefault();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
    }

    void ToggleSwitchIntegrationTests::ValidateUIElementTree()
    {
        ControlHelper::ValidateUIElementTree(
            wf::Size(400, 600),
            1.f,
            []()
            {
                xaml_controls::ToggleSwitch^ restOffSwitch = nullptr;
                xaml_controls::ToggleSwitch^ hoverOffSwitch = nullptr;
                xaml_controls::ToggleSwitch^ pressedOffSwitch = nullptr;
                xaml_controls::ToggleSwitch^ disabledOffSwitch = nullptr;

                xaml_controls::ToggleSwitch^ restOnSwitch = nullptr;
                xaml_controls::ToggleSwitch^ hoverOnSwitch = nullptr;
                xaml_controls::ToggleSwitch^ pressedOnSwitch = nullptr;
                xaml_controls::ToggleSwitch^ disabledOnSwitch = nullptr;

                xaml_controls::ToggleSwitch^ focusedRestOffSwitch = nullptr;
                xaml_controls::ToggleSwitch^ focusedHoverOffSwitch = nullptr;
                xaml_controls::ToggleSwitch^ focusedPressedOffSwitch = nullptr;
                xaml_controls::ToggleSwitch^ focusedRestOnSwitch = nullptr;
                xaml_controls::ToggleSwitch^ focusedHoverOnSwitch = nullptr;
                xaml_controls::ToggleSwitch^ focusedPressedOnSwitch = nullptr;

#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
                xaml_controls::ToggleSwitch^ leftHeaderSwitch = nullptr;
#endif

                xaml_controls::StackPanel^ rootPanel = nullptr;

                RunOnUIThread([&]()
                {
                    rootPanel = ref new xaml_controls::StackPanel();
                    rootPanel->Orientation = xaml_controls::Orientation::Horizontal;
                    xaml_controls::StackPanel^ sp1 = ref new xaml_controls::StackPanel();
                    xaml_controls::StackPanel^ sp2 = ref new xaml_controls::StackPanel();
                    rootPanel->Children->Append(sp1);
                    rootPanel->Children->Append(sp2);

                    restOffSwitch = ref new xaml_controls::ToggleSwitch();
                    restOffSwitch->Header = "Rest Off";
                    sp1->Children->Append(restOffSwitch);

                    hoverOffSwitch = ref new xaml_controls::ToggleSwitch();
                    hoverOffSwitch->Header = "Hover Off";
                    sp1->Children->Append(hoverOffSwitch);

                    pressedOffSwitch = ref new xaml_controls::ToggleSwitch();
                    pressedOffSwitch->Header = "Pressed Off";
                    sp1->Children->Append(pressedOffSwitch);

                    disabledOffSwitch = ref new xaml_controls::ToggleSwitch();
                    disabledOffSwitch->Header = "Disabled Off";
                    disabledOffSwitch->IsEnabled = false;
                    sp1->Children->Append(disabledOffSwitch);

                    restOnSwitch = ref new xaml_controls::ToggleSwitch();
                    restOnSwitch->Header = "Rest On";
                    restOnSwitch->IsOn = true;
                    sp1->Children->Append(restOnSwitch);

                    hoverOnSwitch = ref new xaml_controls::ToggleSwitch();
                    hoverOnSwitch->Header = "Hover On";
                    hoverOnSwitch->IsOn = true;
                    sp1->Children->Append(hoverOnSwitch);

                    pressedOnSwitch = ref new xaml_controls::ToggleSwitch();
                    pressedOnSwitch->Header = "Pressed On";
                    pressedOnSwitch->IsOn = true;
                    sp1->Children->Append(pressedOnSwitch);

                    disabledOnSwitch = ref new xaml_controls::ToggleSwitch();
                    disabledOnSwitch->Header = "Disabled On";
                    disabledOnSwitch->IsEnabled = false;
                    disabledOnSwitch->IsOn = true;
                    sp1->Children->Append(disabledOnSwitch);

#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
                    leftHeaderSwitch = ref new xaml_controls::ToggleSwitch();
                    leftHeaderSwitch->Header = "Left Header";
                    leftHeaderSwitch->HeaderPlacement = xaml_controls::ControlHeaderPlacement::Left;
                    sp1->Children->Append(leftHeaderSwitch);
#endif

                    focusedRestOffSwitch = ref new xaml_controls::ToggleSwitch();
                    focusedRestOffSwitch->Header = "Rest Off";
                    sp2->Children->Append(focusedRestOffSwitch);

                    focusedHoverOffSwitch = ref new xaml_controls::ToggleSwitch();
                    focusedHoverOffSwitch->Header = "Hover Off";
                    sp2->Children->Append(focusedHoverOffSwitch);

                    focusedPressedOffSwitch = ref new xaml_controls::ToggleSwitch();
                    focusedPressedOffSwitch->Header = "Pressed Off";
                    sp2->Children->Append(focusedPressedOffSwitch);

                    focusedRestOnSwitch = ref new xaml_controls::ToggleSwitch();
                    focusedRestOnSwitch->Header = "Rest On";
                    focusedRestOnSwitch->IsOn = true;
                    sp2->Children->Append(focusedRestOnSwitch);

                    focusedHoverOnSwitch = ref new xaml_controls::ToggleSwitch();
                    focusedHoverOnSwitch->Header = "Hover On";
                    focusedHoverOnSwitch->IsOn = true;
                    sp2->Children->Append(focusedHoverOnSwitch);

                    focusedPressedOnSwitch = ref new xaml_controls::ToggleSwitch();
                    focusedPressedOnSwitch->Header = "Pressed On";
                    focusedPressedOnSwitch->IsOn = true;
                    sp2->Children->Append(focusedPressedOnSwitch);

                    TestServices::WindowHelper->WindowContent = rootPanel;
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThread([&]()
                {
                    VisualStateManager::GoToState(hoverOffSwitch, "PointerOver", false);
                    VisualStateManager::GoToState(hoverOnSwitch, "PointerOver", false);
                    VisualStateManager::GoToState(focusedHoverOffSwitch, "PointerOver", false);
                    VisualStateManager::GoToState(focusedHoverOnSwitch, "PointerOver", false);

                    VisualStateManager::GoToState(pressedOffSwitch, "Pressed", false);
                    VisualStateManager::GoToState(pressedOnSwitch, "Pressed", false);
                    VisualStateManager::GoToState(focusedPressedOffSwitch, "Pressed", false);
                    VisualStateManager::GoToState(focusedPressedOnSwitch, "Pressed", false);

                    VisualStateManager::GoToState(focusedRestOffSwitch, "Focused", false);
                    VisualStateManager::GoToState(focusedHoverOffSwitch, "Focused", false);
                    VisualStateManager::GoToState(focusedPressedOffSwitch, "Focused", false);
                    VisualStateManager::GoToState(focusedRestOnSwitch, "Focused", false);
                    VisualStateManager::GoToState(focusedHoverOnSwitch, "Focused", false);
                    VisualStateManager::GoToState(focusedPressedOnSwitch, "Focused", false);
                });
                TestServices::WindowHelper->WaitForIdle();

                return rootPanel;
            });
    }

    void ToggleSwitchIntegrationTests::CanPanVerticallyOverToggleSwitchToScroll()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;

        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        auto viewChangedEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            auto scrollViewer = ref new xaml_controls::ScrollViewer();
            scrollViewer->Height = 300;

            viewChangedRegistration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [viewChangedEvent](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
            {
                if (args->IsIntermediate == false)
                {
                    viewChangedEvent->Set();
                }
            }));

            auto stackPanel = ref new xaml_controls::StackPanel();
            stackPanel->Height = 500;
            stackPanel->Orientation = xaml_controls::Orientation::Horizontal;
            scrollViewer->Content = stackPanel;

            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            toggleSwitch->IsOn = false;
            toggleSwitch->FontSize = 20; // Make sure the caption crosses the middle of the control for the PanFromCenter operation below.
            stackPanel->Children->Append(toggleSwitch);

            TestServices::WindowHelper->WindowContent = scrollViewer;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Pan to scroll Down. We use a small relX to make sure we forgive little imprecisions in the horizontal direction.
        TestServices::InputHelper->PanFromCenter(toggleSwitch, 30 /*relX*/, -150 /*relY*/, 1.0 /*velocityFactor*/);
        viewChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify the ToggleSwitch state has not changed.
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Pan to scroll Up. We use a small relX to make sure we forgive little imprecisions in the horizontal direction.
        TestServices::InputHelper->PanFromCenter(toggleSwitch, 30 /*relX*/, 150 /*relY*/, 1.0 /*velocityFactor*/);
        viewChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify the ToggleSwitch state has not changed.
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void ToggleSwitchIntegrationTests::CanPanHorizontallyOverToggleSwitchToSelect()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;

        auto toggleSwitchToggledEventRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto toggleSwitchToggledEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            toggleSwitch->IsOn = false;
            toggleSwitch->Margin = xaml::Thickness({ 75, 75, 75, 75 });
            toggleSwitch->FontSize = 20; // Make sure the caption crosses the middle of the control for the PanFromCenter operation below.
            toggleSwitch->HorizontalAlignment = xaml::HorizontalAlignment::Center;

            toggleSwitchToggledEventRegistration.Attach(toggleSwitch, ref new RoutedEventHandler([&](Platform::Object^, RoutedEventArgs^)
            {
                toggleSwitchToggledEvent->Set();
            }));

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(toggleSwitch);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Pan to toggle state. We use a small relY to make sure we forgive little imprecisions in the vertical direction.
        TestServices::InputHelper->PanFromCenter(toggleSwitch, 150 /*relX*/, 30 /*relY*/, 1.0 /*velocityFactor*/);
        toggleSwitchToggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify the ToggleSwitch state has changed to "On".
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Pan to toggle state. We use a small relY to make sure we forgive little imprecisions in the vertical direction.
        TestServices::InputHelper->PanFromCenter(toggleSwitch, -150 /*relX*/, 30 /*relY*/, 1.0 /*velocityFactor*/);
        toggleSwitchToggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify the ToggleSwitch state has changed to "Off".
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void ToggleSwitchIntegrationTests::CanDragHorizontallyOverToggleSwitchToSelect()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;
        xaml::FrameworkElement^ knob = nullptr;

        auto toggleSwitchToggledEventRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto toggleSwitchToggledEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            toggleSwitch->IsOn = false;

            toggleSwitchToggledEventRegistration.Attach(toggleSwitch, ref new RoutedEventHandler([&](Platform::Object^, RoutedEventArgs^)
            {
                LOG_OUTPUT(L"ToggleSwitch.Toggled event raised.");
                toggleSwitchToggledEvent->Set();
            }));

            TestServices::WindowHelper->WindowContent = toggleSwitch;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Accessing knob element for drag gestures.");
            knob = TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchKnob");
            VERIFY_IS_NOT_NULL(knob);
        });

        LOG_OUTPUT(L"Dragging toggle diagonally to switch state On.");
        // Drag to toggle state. We use a small relY to make sure we forgive little imprecisions in the vertical direction.
        TestServices::InputHelper->DragFromCenter(knob, 20 /*relX*/, 5 /*relY*/, 1.0 /*velocityFactor*/);
        toggleSwitchToggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify the ToggleSwitch state has changed to "On".
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(toggleSwitch->IsOn);
        });

        LOG_OUTPUT(L"Dragging toggle diagonally to switch state Off.");
        // Drag to toggle state. We use a small relY to make sure we forgive little imprecisions in the vertical direction.
        TestServices::InputHelper->DragFromCenter(knob, -20 /*relX*/, 5 /*relY*/, 1.0 /*velocityFactor*/);
        toggleSwitchToggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify the ToggleSwitch state has changed to "Off".
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
    }

    void ToggleSwitchIntegrationTests::ValidateFootprint()
    {
        TestCleanupWrapper cleanup;

        double const expectedToggleSwitchWidth = 154;
        double const expectedToggleSwitchWidth_WithWideHeader = 200;
        double const expectedToggleSwitchWidth_WithWideOnOffContent = 200 + 40 + 12; //content width + switch width + gap width
        double const expectedToggleSwitchTouchableWidth = 72;

        double const expectedToggleSwitchHeight_NoHeader = 40;
        double const expectedToggleSwitchHeight_WithHeader = 23 + expectedToggleSwitchHeight_NoHeader;

        xaml_controls::ToggleSwitch^ toggleSwitch;
        xaml_controls::ToggleSwitch^ toggleSwitchWithHeader;
        xaml_controls::ToggleSwitch^ toggleSwitchWithWideHeader;
        xaml_controls::ToggleSwitch^ toggleSwitchWithWideOnContent;
        xaml_controls::ToggleSwitch^ toggleSwitchWithWideOffContent;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                        <ToggleSwitch x:Name="toggleSwitch" />
                        <ToggleSwitch x:Name="toggleSwitchWithHeader" Header="H" />
                        <ToggleSwitch x:Name="toggleSwitchWithWideHeader">
                            <ToggleSwitch.Header>
                                <Rectangle Height="19" Width="200" Fill="Red" />
                            </ToggleSwitch.Header>
                        </ToggleSwitch>
                        <ToggleSwitch x:Name="toggleSwitchWithWideOnContent" >
                            <ToggleSwitch.OnContent>
                                <Rectangle Height="20" Width="200" Fill="Red" />
                            </ToggleSwitch.OnContent>
                        </ToggleSwitch>
                        <ToggleSwitch x:Name="toggleSwitchWithWideOffContent" >
                            <ToggleSwitch.OffContent>
                                <Rectangle Height="20" Width="200" Fill="Red" />
                            </ToggleSwitch.OffContent>
                        </ToggleSwitch>
                    </StackPanel>)"));

            toggleSwitch = safe_cast<xaml_controls::ToggleSwitch^>(rootPanel->FindName(L"toggleSwitch"));
            toggleSwitchWithHeader = safe_cast<xaml_controls::ToggleSwitch^>(rootPanel->FindName(L"toggleSwitchWithHeader"));
            toggleSwitchWithWideHeader = safe_cast<xaml_controls::ToggleSwitch^>(rootPanel->FindName(L"toggleSwitchWithWideHeader"));
            toggleSwitchWithWideOnContent = safe_cast<xaml_controls::ToggleSwitch^>(rootPanel->FindName(L"toggleSwitchWithWideOnContent"));
            toggleSwitchWithWideOffContent = safe_cast<xaml_controls::ToggleSwitch^>(rootPanel->FindName(L"toggleSwitchWithWideOffContent"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Verify Footprint of ToggleSwitch:
            VERIFY_ARE_EQUAL(expectedToggleSwitchWidth, toggleSwitch->ActualWidth);
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_NoHeader, toggleSwitch->ActualHeight);

            // Verify the touchable area of the ToggleSwitch:
            auto thumb = TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchThumb");
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_NoHeader, thumb->ActualHeight);
            VERIFY_ARE_EQUAL(expectedToggleSwitchTouchableWidth, thumb->ActualWidth);

            // Verify Footprint of Headered ToggleSwitch:
            VERIFY_ARE_EQUAL(expectedToggleSwitchWidth, toggleSwitchWithHeader->ActualWidth);
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_WithHeader, toggleSwitchWithHeader->ActualHeight);

            // Verify the touchable area of the Headered ToggleSwitch:
            thumb = TreeHelper::GetVisualChildByName(toggleSwitchWithHeader, L"SwitchThumb");
            VERIFY_ARE_EQUAL(expectedToggleSwitchTouchableWidth, thumb->ActualWidth);
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_NoHeader, thumb->ActualHeight);

            // Verify footprint of ToggleSwitch with a wide header:
            VERIFY_ARE_EQUAL(expectedToggleSwitchWidth_WithWideHeader, toggleSwitchWithWideHeader->ActualWidth);
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_WithHeader, toggleSwitchWithWideHeader->ActualHeight);

            // Verify the footprint of a ToggleSwitch with wide OnContent
            // Note: Even though the ToggleSwitch is OFF, it should still size to fit the invisible OnContent
            VERIFY_ARE_EQUAL(expectedToggleSwitchWidth_WithWideOnOffContent, toggleSwitchWithWideOnContent->ActualWidth);
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_NoHeader, toggleSwitchWithWideOnContent->ActualHeight);

            // Verify the footprint of a ToggleSwitch with wide OffContent
            VERIFY_ARE_EQUAL(expectedToggleSwitchWidth_WithWideOnOffContent, toggleSwitchWithWideOffContent->ActualWidth);
            VERIFY_ARE_EQUAL(expectedToggleSwitchHeight_NoHeader, toggleSwitchWithWideOffContent->ActualHeight);
        });
    }

    void ToggleSwitchIntegrationTests::CanToggleUsingTapInput()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;

        // Create a toggle switch
        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            toggleSwitch->FontSize = 20; // Make sure the caption crosses the middle of the control for the Tap operation below.
            TestServices::WindowHelper->WindowContent = toggleSwitch;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Tap and verify control gets toggled
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->Tap(toggleSwitch);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->Tap(toggleSwitch);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void ToggleSwitchIntegrationTests::CanToggleUsingSpace()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;

        Event toggledEvent;
        auto toggledEventRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);

        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();

            toggledEventRegistration.Attach(toggleSwitch, [&]() {toggledEvent.Set(); });

            TestServices::WindowHelper->WindowContent = toggleSwitch;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            toggleSwitch->Focus(xaml::FocusState::Keyboard);
        });

        LOG_OUTPUT(L"Press Space to toggle the switch On.");
        TestServices::KeyboardHelper->Space();
        TestServices::WindowHelper->WaitForIdle();
        toggledEvent.WaitForDefault();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(toggleSwitch->IsOn);
        });

        LOG_OUTPUT(L"Press Space to toggle the switch Off.");
        TestServices::KeyboardHelper->Space();
        TestServices::WindowHelper->WaitForIdle();
        toggledEvent.WaitForDefault();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(toggleSwitch->IsOn);
        });

        LOG_OUTPUT(L"Press GamepadA to toggle the switch On and then Off.");
        bool isOnAfterFirstGamepadA = false;
        bool isOnAfterSecondGamepadA = true;
        TestServices::KeyboardHelper->GamepadA();
        TestServices::WindowHelper->WaitForIdle();
        toggledEvent.WaitForDefault();
        RunOnUIThread([&]() { isOnAfterFirstGamepadA = toggleSwitch->IsOn; });

        TestServices::KeyboardHelper->GamepadA();
        TestServices::WindowHelper->WaitForIdle();
        toggledEvent.WaitForDefault();
        RunOnUIThread([&]() { isOnAfterSecondGamepadA = toggleSwitch->IsOn; });

        VERIFY_IS_TRUE(isOnAfterFirstGamepadA);
        VERIFY_IS_FALSE(isOnAfterSecondGamepadA);
    }

    void ToggleSwitchIntegrationTests::DoesNotToggleUsingDirectionalKeys()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;

        Event toggledEvent;
        auto toggledEventRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);

        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();

            toggledEventRegistration.Attach(toggleSwitch, [&]() {toggledEvent.Set(); });

            TestServices::WindowHelper->WindowContent = toggleSwitch;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            toggleSwitch->Focus(xaml::FocusState::Keyboard);
        });

        LOG_OUTPUT(L"Press Home key and validate that the switch has not toggled.");
        RunOnUIThread([&]() { toggleSwitch->IsOn = true; });
        toggledEvent.Reset();
        TestServices::KeyboardHelper->Home();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(toggledEvent.HasFired());
        RunOnUIThread([&]() { VERIFY_IS_TRUE(toggleSwitch->IsOn); });

        LOG_OUTPUT(L"Press End key and validate that the switch has not toggled.");
        RunOnUIThread([&]() { toggleSwitch->IsOn = false; });
        toggledEvent.Reset();
        TestServices::KeyboardHelper->End();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(toggledEvent.HasFired());
        RunOnUIThread([&]() { VERIFY_IS_FALSE(toggleSwitch->IsOn); });

        LOG_OUTPUT(L"Press Up key and validate that the switch has not toggled.");
        RunOnUIThread([&]() { toggleSwitch->IsOn = true; });
        toggledEvent.Reset();
        TestServices::KeyboardHelper->Up();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(toggledEvent.HasFired());
        RunOnUIThread([&]() { VERIFY_IS_TRUE(toggleSwitch->IsOn); });

        LOG_OUTPUT(L"Press Down key and validate that the switch has not toggled.");
        RunOnUIThread([&]() { toggleSwitch->IsOn = false; });
        toggledEvent.Reset();
        TestServices::KeyboardHelper->Down();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(toggledEvent.HasFired());
        RunOnUIThread([&]() { VERIFY_IS_FALSE(toggleSwitch->IsOn); });

        LOG_OUTPUT(L"Press Left key and validate that the switch has not toggled.");
        RunOnUIThread([&]() { toggleSwitch->IsOn = true; });
        toggledEvent.Reset();
        TestServices::KeyboardHelper->Left();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(toggledEvent.HasFired());
        RunOnUIThread([&]() { VERIFY_IS_TRUE(toggleSwitch->IsOn); });

        LOG_OUTPUT(L"Press Right key and validate that the switch has not toggled.");
        RunOnUIThread([&]() { toggleSwitch->IsOn = false; });
        toggledEvent.Reset();
        TestServices::KeyboardHelper->Right();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(toggledEvent.HasFired());
        RunOnUIThread([&]() { VERIFY_IS_FALSE(toggleSwitch->IsOn); });
    }

    void ToggleSwitchIntegrationTests::VerifyCustomTemplateWithCurtainParts()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

        // Curtain bounds 80x30; the knob (20 wide) moves inside 50-wide knob bounds, and its negative left/right margins
        // (-2/-3) extend its travel: 50 - 20 + 2 + 3 = 35.
        const double curtainWidth = 80;
        const double curtainHeight = 30;
        const double knobTravel = 35;
        const double knobBoundsMinusKnob = 30;
        const wchar_t* curtainTemplate =
            LR"(<ControlTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" TargetType="ToggleSwitch">
                    <StackPanel>
                        <ContentPresenter x:Name="HeaderContentPresenter" Content="{TemplateBinding Header}" ContentTemplate="{TemplateBinding HeaderTemplate}" Visibility="Collapsed" />
                        <Grid x:Name="SwitchCurtainBounds" Width="80" Height="30" HorizontalAlignment="Left" Background="Gray">
                            <Grid x:Name="SwitchCurtainClip">
                                <Rectangle x:Name="SwitchCurtain" Width="80" Fill="Blue">
                                    <Rectangle.RenderTransform><TranslateTransform /></Rectangle.RenderTransform>
                                </Rectangle>
                            </Grid>
                            <Grid x:Name="SwitchKnobBounds" Width="50" HorizontalAlignment="Left">
                                <Ellipse x:Name="SwitchKnob" Width="20" Height="20" Margin="-2,0,-3,0" HorizontalAlignment="Left" Fill="Red">
                                    <Ellipse.RenderTransform><TranslateTransform /></Ellipse.RenderTransform>
                                </Ellipse>
                            </Grid>
                            <Thumb x:Name="SwitchThumb">
                                <Thumb.Template><ControlTemplate TargetType="Thumb"><Rectangle Fill="Transparent" /></ControlTemplate></Thumb.Template>
                            </Thumb>
                        </Grid>
                    </StackPanel>
                </ControlTemplate>)";

        xaml_controls::ToggleSwitch^ offSwitch = nullptr;
        xaml_controls::ToggleSwitch^ onSwitch = nullptr;
        xaml_controls::Canvas^ oldThumbHost = nullptr;
        xaml_primitives::Thumb^ oldThumb = nullptr;
        xaml_controls::Panel^ oldThumbParent = nullptr;
        auto offToggledCount = std::make_shared<int>(0);
        auto onToggledCount = std::make_shared<int>(0);
        auto toggledEvent = std::make_shared<Event>();
        auto oldThumbTappedEvent = std::make_shared<Event>();
        auto offToggledRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto onToggledRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto oldThumbTappedRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, TappedEvent);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            offSwitch = ref new xaml_controls::ToggleSwitch();
            offSwitch->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            onSwitch = ref new xaml_controls::ToggleSwitch();
            onSwitch->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            onSwitch->IsOn = true;
            oldThumbHost = ref new xaml_controls::Canvas();
            oldThumbHost->Width = 100;
            oldThumbHost->Height = 60;
            root->Children->Append(offSwitch);
            root->Children->Append(onSwitch);
            root->Children->Append(oldThumbHost);

            offToggledRegistration.Attach(offSwitch, [offToggledCount, toggledEvent]() { ++*offToggledCount; toggledEvent->Set(); });
            onToggledRegistration.Attach(onSwitch, [onToggledCount, toggledEvent]() { ++*onToggledCount; toggledEvent->Set(); });
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Re-template both switches; the default template's thumb is kept and moved into a Canvas.");
        RunOnUIThread([&]()
        {
            oldThumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(offSwitch, L"SwitchThumb"));
            oldThumbParent = dynamic_cast<xaml_controls::Panel^>(xaml_media::VisualTreeHelper::GetParent(oldThumb));
            auto controlTemplate = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(curtainTemplate)));
            offSwitch->Template = controlTemplate;
            onSwitch->Template = controlTemplate;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool oldThumbMoved = false;
        RunOnUIThread([&]()
        {
            // The old template's thumb is still a child of its (now detached) panel.
            unsigned int index = 0;
            if (oldThumbParent && oldThumbParent->Children->IndexOf(oldThumb, &index))
            {
                oldThumbParent->Children->RemoveAt(index);
                oldThumb->Width = 60;
                oldThumb->Height = 40;
                oldThumbHost->Children->Append(oldThumb);
                oldThumbMoved = true;
            }
        });
        VERIFY_IS_TRUE(oldThumbMoved);
        oldThumbTappedRegistration.Attach(oldThumb, ref new xaml_input::TappedEventHandler([oldThumbTappedEvent](Platform::Object^, xaml_input::TappedRoutedEventArgs^)
        {
            oldThumbTappedEvent->Set();
        }));
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Clicking the old template's thumb doesn't toggle the re-templated switch.");
        TestServices::InputHelper->LeftMouseClick(oldThumb);
        oldThumbTappedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        bool offSwitchIsOn = true;
        RunOnUIThread([&]() { offSwitchIsOn = offSwitch->IsOn; });
        VERIFY_IS_FALSE(offSwitchIsOn);
        VERIFY_ARE_EQUAL(0, ReadCounter(offToggledCount));

        LOG_OUTPUT(L"The curtain clip and the TemplateSettings offsets follow the new template's geometry for both IsOn states.");
        bool clipIsRectangle = false;
        wf::Rect clipRect = {};
        double settings[2][4] = {};
        RunOnUIThread([&]()
        {
            auto clip = dynamic_cast<xaml_media::RectangleGeometry^>(TreeHelper::GetVisualChildByName(offSwitch, L"SwitchCurtainClip")->Clip);
            clipIsRectangle = (clip != nullptr);
            if (clip)
            {
                clipRect = clip->Rect;
            }
            xaml_controls::ToggleSwitch^ switches[] = { offSwitch, onSwitch };
            for (int i = 0; i < 2; i++)
            {
                auto templateSettings = switches[i]->TemplateSettings;
                settings[i][0] = templateSettings->KnobOffToOnOffset;
                settings[i][1] = templateSettings->KnobOnToOffOffset;
                settings[i][2] = templateSettings->CurtainOffToOnOffset;
                settings[i][3] = templateSettings->CurtainOnToOffOffset;
            }
        });
        VERIFY_IS_TRUE(clipIsRectangle);
        VERIFY_ARE_EQUAL(0.0f, clipRect.X);
        VERIFY_ARE_EQUAL(0.0f, clipRect.Y);
        VERIFY_ARE_EQUAL(static_cast<float>(curtainWidth), clipRect.Width);
        VERIFY_ARE_EQUAL(static_cast<float>(curtainHeight), clipRect.Height);
        for (int i = 0; i < 2; i++)
        {
            LOG_OUTPUT(L"Switch %d: KnobOffToOn=%f KnobOnToOff=%f CurtainOffToOn=%f CurtainOnToOff=%f", i, settings[i][0], settings[i][1], settings[i][2], settings[i][3]);
            VERIFY_ARE_EQUAL(-knobTravel, settings[i][0]);
            VERIFY_ARE_EQUAL(knobTravel, settings[i][1]);
            VERIFY_ARE_EQUAL(-curtainWidth, settings[i][2]);
            VERIFY_ARE_EQUAL(curtainWidth, settings[i][3]);
        }

        // Presses the new thumb, reads the current-position offsets while it is pressed, releases it and waits for Toggled.
        auto clickNewThumb = [&](xaml_controls::ToggleSwitch^ toggleSwitch, double (&currentOffsets)[4], bool& transformsCleared)
        {
            xaml_primitives::Thumb^ thumb = nullptr;
            auto dragStartedEvent = std::make_shared<Event>();
            auto dragStartedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragStarted);
            RunOnUIThread([&]()
            {
                thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchThumb"));
            });
            dragStartedRegistration.Attach(thumb, [dragStartedEvent]() { dragStartedEvent->Set(); });
            toggledEvent->Reset();

            bool pressed = false;
            auto releaseOnExit = wil::scope_exit([&]()
            {
                if (pressed)
                {
                    try { TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left); } catch (...) {}
                }
            });
            TestServices::InputHelper->MouseButtonDown(thumb, 0, 0, MouseButton::Left);
            pressed = true;
            dragStartedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto templateSettings = toggleSwitch->TemplateSettings;
                currentOffsets[0] = templateSettings->KnobCurrentToOffOffset;
                currentOffsets[1] = templateSettings->KnobCurrentToOnOffset;
                currentOffsets[2] = templateSettings->CurtainCurrentToOffOffset;
                currentOffsets[3] = templateSettings->CurtainCurrentToOnOffset;
            });
            TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left);
            pressed = false;
            toggledEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto knobTransform = TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchKnob")->RenderTransform;
                auto curtainTransform = TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchCurtain")->RenderTransform;
                transformsCleared =
                    knobTransform->ReadLocalValue(xaml_media::TranslateTransform::XProperty) == xaml::DependencyProperty::UnsetValue &&
                    curtainTransform->ReadLocalValue(xaml_media::TranslateTransform::XProperty) == xaml::DependencyProperty::UnsetValue;
            });
        };

        LOG_OUTPUT(L"Pressing the Off switch's thumb reports its knob/curtain at the Off end; the click toggles it On once.");
        double offCurrent[4] = {};
        bool offTransformsCleared = false;
        clickNewThumb(offSwitch, offCurrent, offTransformsCleared);
        VERIFY_ARE_EQUAL(0.0, offCurrent[0]);
        VERIFY_ARE_EQUAL(-knobTravel, offCurrent[1]);
        VERIFY_ARE_EQUAL(0.0, offCurrent[2]);
        VERIFY_ARE_EQUAL(-curtainWidth, offCurrent[3]);
        VERIFY_IS_TRUE(offTransformsCleared);
        RunOnUIThread([&]() { offSwitchIsOn = offSwitch->IsOn; });
        VERIFY_IS_TRUE(offSwitchIsOn);
        VERIFY_ARE_EQUAL(1, ReadCounter(offToggledCount));

        LOG_OUTPUT(L"Pressing the On switch's thumb reports its knob/curtain at the On end; the click toggles it Off once.");
        double onCurrent[4] = {};
        bool onTransformsCleared = false;
        clickNewThumb(onSwitch, onCurrent, onTransformsCleared);
        VERIFY_ARE_EQUAL(knobBoundsMinusKnob, onCurrent[0]);
        VERIFY_ARE_EQUAL(knobBoundsMinusKnob - knobTravel, onCurrent[1]);
        VERIFY_ARE_EQUAL(curtainWidth, onCurrent[2]);
        VERIFY_ARE_EQUAL(0.0, onCurrent[3]);
        VERIFY_IS_TRUE(onTransformsCleared);
        bool onSwitchIsOn = true;
        RunOnUIThread([&]() { onSwitchIsOn = onSwitch->IsOn; });
        VERIFY_IS_FALSE(onSwitchIsOn);
        VERIFY_ARE_EQUAL(1, ReadCounter(onToggledCount));
        VERIFY_ARE_EQUAL(1, ReadCounter(offToggledCount));

        LOG_OUTPUT(L"Without a Header, the header presenter is visible only while a HeaderTemplate is set.");
        xaml::Visibility headerVisibility[3] = { xaml::Visibility::Visible, xaml::Visibility::Collapsed, xaml::Visibility::Visible };
        RunOnUIThread([&]()
        {
            auto headerPresenter = TreeHelper::GetVisualChildByName(offSwitch, L"HeaderContentPresenter");
            headerVisibility[0] = headerPresenter->Visibility;
            offSwitch->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                LR"(<DataTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"><TextBlock Text="Header" /></DataTemplate>)"));
            headerVisibility[1] = headerPresenter->Visibility;
            offSwitch->HeaderTemplate = nullptr;
            headerVisibility[2] = headerPresenter->Visibility;
        });
        VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, headerVisibility[0]);
        VERIFY_ARE_EQUAL(xaml::Visibility::Visible, headerVisibility[1]);
        VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, headerVisibility[2]);

        LOG_OUTPUT(L"While the first switch's thumb is dragged right, its curtain and knob transforms move right by as much as their TemplateSettings current-to-off offsets grow.");
        {
            xaml_primitives::Thumb^ thumb = nullptr;
            xaml_media::TranslateTransform^ curtainTransform = nullptr;
            xaml_media::TranslateTransform^ knobTransform = nullptr;
            wf::Rect thumbBounds = {};
            auto dragStartedEvent = std::make_shared<Event>();
            auto dragDeltaEvent = std::make_shared<Event>();
            auto dragCompletedEvent = std::make_shared<Event>();
            auto dragStartedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragStarted);
            auto dragDeltaRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragDelta);
            auto dragCompletedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragCompleted);
            RunOnUIThread([&]()
            {
                thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(offSwitch, L"SwitchThumb"));
                curtainTransform = safe_cast<xaml_media::TranslateTransform^>(TreeHelper::GetVisualChildByName(offSwitch, L"SwitchCurtain")->RenderTransform);
                knobTransform = safe_cast<xaml_media::TranslateTransform^>(TreeHelper::GetVisualChildByName(offSwitch, L"SwitchKnob")->RenderTransform);
                thumbBounds = ControlHelper::GetBounds(thumb);
            });
            dragStartedRegistration.Attach(thumb, [dragStartedEvent]() { dragStartedEvent->Set(); });
            dragDeltaRegistration.Attach(thumb, [dragDeltaEvent]() { dragDeltaEvent->Set(); });
            dragCompletedRegistration.Attach(thumb, [dragCompletedEvent]() { dragCompletedEvent->Set(); });

            // X of the curtain and knob transforms and the matching CurrentToOff offsets.
            auto readDrag = [&](double (&values)[4])
            {
                RunOnUIThread([&]()
                {
                    values[0] = curtainTransform->X;
                    values[1] = offSwitch->TemplateSettings->CurtainCurrentToOffOffset;
                    values[2] = knobTransform->X;
                    values[3] = offSwitch->TemplateSettings->KnobCurrentToOffOffset;
                });
                LOG_OUTPUT(L"Curtain X %f (CurrentToOff %f), knob X %f (CurrentToOff %f)", values[0], values[1], values[2], values[3]);
            };
            const wf::Point start(thumbBounds.X + thumbBounds.Width / 2, thumbBounds.Y + thumbBounds.Height / 2);
            const wf::Point moved(start.X + 20, start.Y);
            double pressed[4] = {};
            double dragged[4] = {};
            bool buttonDown = false;
            auto releaseOnExit = wil::scope_exit([&]()
            {
                if (buttonDown)
                {
                    try { TestServices::InputHelper->MouseButtonUp(moved, MouseButton::Left); } catch (...) {}
                }
            });
            TestServices::InputHelper->MouseButtonDown(thumb, 0, 0, MouseButton::Left);
            buttonDown = true;
            dragStartedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            readDrag(pressed);
            TestServices::InputHelper->MoveMouse(moved);
            dragDeltaEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            readDrag(dragged);
            TestServices::InputHelper->MouseButtonUp(moved, MouseButton::Left);
            buttonDown = false;
            dragCompletedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            // The drag moves the knob and the curtain toward On, and each transform moves by exactly as much as its offset grew.
            VERIFY_IS_GREATER_THAN(dragged[1], pressed[1]);
            VERIFY_IS_GREATER_THAN(dragged[3], pressed[3]);
            VERIFY_IS_LESS_THAN(std::abs((dragged[0] - pressed[0]) - (dragged[1] - pressed[1])), 0.01);
            VERIFY_IS_LESS_THAN(std::abs((dragged[2] - pressed[2]) - (dragged[3] - pressed[3])), 0.01);
        }
    }

    void ToggleSwitchIntegrationTests::VerifyCanceledDragOrHandledTapDoesNotToggle()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        xaml::UIElement^ thumbContent = nullptr;
        auto toggledCount = std::make_shared<int>(0);
        auto toggledEvent = std::make_shared<Event>();
        auto handleTap = std::make_shared<bool>(true);
        auto contentTappedEvent = std::make_shared<Event>();
        auto dragDeltaEvent = std::make_shared<Event>();
        auto completedCount = std::make_shared<int>(0);
        auto canceledCount = std::make_shared<int>(0);
        auto toggledRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto tappedRegistration = CreateSafeEventRegistration(xaml::UIElement, Tapped);
        auto dragDeltaRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragDelta);
        auto dragCompletedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragCompleted);

        RunOnUIThread([&]()
        {
            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            TestServices::WindowHelper->WindowContent = toggleSwitch;
        });
        toggledRegistration.Attach(toggleSwitch, [toggledCount, toggledEvent]() { ++*toggledCount; toggledEvent->Set(); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchThumb"));
            thumbContent = safe_cast<xaml::UIElement^>(xaml_media::VisualTreeHelper::GetChild(thumb, 0));
        });
        // The thumb's own content handles the tap (when handleTap is set) before it bubbles to the thumb.
        tappedRegistration.Attach(thumbContent, ref new xaml_input::TappedEventHandler([handleTap, contentTappedEvent](Platform::Object^, xaml_input::TappedRoutedEventArgs^ args)
        {
            if (*handleTap)
            {
                args->Handled = true;
            }
            contentTappedEvent->Set();
        }));
        dragDeltaRegistration.Attach(thumb, [dragDeltaEvent]() { dragDeltaEvent->Set(); });
        dragCompletedRegistration.Attach(thumb, ref new xaml_primitives::DragCompletedEventHandler([completedCount, canceledCount](Platform::Object^, xaml_primitives::DragCompletedEventArgs^ args)
        {
            ++*completedCount;
            if (args->Canceled)
            {
                ++*canceledCount;
            }
        }));

        bool isOn = true;
        LOG_OUTPUT(L"A click whose Tapped was already handled inside the thumb doesn't toggle the switch.");
        TestServices::InputHelper->LeftMouseClick(thumb);
        contentTappedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { isOn = toggleSwitch->IsOn; });
        VERIFY_IS_FALSE(isOn);
        VERIFY_ARE_EQUAL(0, ReadCounter(toggledCount));
        VERIFY_ARE_EQUAL(1, ReadCounter(completedCount));
        VERIFY_ARE_EQUAL(0, ReadCounter(canceledCount));

        LOG_OUTPUT(L"Dragging the knob past the midpoint and canceling the thumb drag doesn't toggle the switch.");
        {
            bool pressed = false;
            auto releaseOnExit = wil::scope_exit([&]()
            {
                if (pressed)
                {
                    try { TestServices::InputHelper->MouseButtonUp(thumb, 30, 0, MouseButton::Left); } catch (...) {}
                }
            });
            // MouseDrag leaves the left button pressed.
            pressed = true;
            TestServices::InputHelper->MouseDrag(thumb, 0, 0, thumb, 30, 0, MouseButton::Left);
            dragDeltaEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { thumb->CancelDrag(); });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MouseButtonUp(thumb, 30, 0, MouseButton::Left);
            pressed = false;
        }
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { isOn = toggleSwitch->IsOn; });
        VERIFY_IS_FALSE(isOn);
        VERIFY_ARE_EQUAL(0, ReadCounter(toggledCount));
        VERIFY_ARE_EQUAL(2, ReadCounter(completedCount));
        VERIFY_ARE_EQUAL(1, ReadCounter(canceledCount));

        // ToggleSwitch::DragCompletedHandler returns before clearing its dragging flag when the drag was canceled, so the
        // switch ignores taps and Space until IsEnabled or Visibility changes. Once that is fixed, the IsEnabled cycle below
        // can be removed and the click must still toggle the switch.
        LOG_OUTPUT(L"An unhandled click toggles the switch afterwards.");
        RunOnUIThread([&]()
        {
            *handleTap = false;
            toggleSwitch->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { toggleSwitch->IsEnabled = true; });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(thumb);
        toggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { isOn = toggleSwitch->IsOn; });
        VERIFY_IS_TRUE(isOn);
        VERIFY_ARE_EQUAL(1, ReadCounter(toggledCount));
    }

    void ToggleSwitchIntegrationTests::VerifySpaceIsIgnoredWhileThumbIsPressed()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ToggleSwitch^ toggleSwitch = nullptr;
        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        auto toggledCount = std::make_shared<int>(0);
        auto toggledEvent = std::make_shared<Event>();
        auto dragStartedEvent = std::make_shared<Event>();
        // Handled flag of each Space KeyDown that reached the parent.
        auto spaceKeyDownHandled = std::make_shared<std::vector<bool>>();
        auto toggledRegistration = CreateSafeEventRegistration(xaml_controls::ToggleSwitch, Toggled);
        auto dragStartedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragStarted);
        auto keyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            toggleSwitch = ref new xaml_controls::ToggleSwitch();
            root->Children->Append(toggleSwitch);
            TestServices::WindowHelper->WindowContent = root;
        });
        toggledRegistration.Attach(toggleSwitch, [toggledCount, toggledEvent]() { ++*toggledCount; toggledEvent->Set(); });
        keyDownRegistration.Attach(root, ref new xaml_input::KeyEventHandler([spaceKeyDownHandled](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            if (args->Key == ::Windows::System::VirtualKey::Space)
            {
                spaceKeyDownHandled->push_back(args->Handled);
            }
        }));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(toggleSwitch, L"SwitchThumb"));
        });
        dragStartedRegistration.Attach(thumb, [dragStartedEvent]() { dragStartedEvent->Set(); });

        LOG_OUTPUT(L"Without a pressed thumb, Space toggles the switch and its KeyDown is handled.");
        FocusTestHelper::EnsureFocus(toggleSwitch, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->Space();
        toggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        bool isOn = false;
        std::vector<bool> handledFlags;
        RunOnUIThread([&]()
        {
            isOn = toggleSwitch->IsOn;
            handledFlags = *spaceKeyDownHandled;
        });
        VERIFY_IS_TRUE(isOn);
        VERIFY_ARE_EQUAL(1, ReadCounter(toggledCount));
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(handledFlags.size()));
        VERIFY_IS_TRUE(handledFlags[0]);

        LOG_OUTPUT(L"While the thumb is pressed, Space neither toggles the switch nor handles its KeyDown.");
        {
            bool pressed = false;
            auto releaseOnExit = wil::scope_exit([&]()
            {
                if (pressed)
                {
                    try { TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left); } catch (...) {}
                }
            });
            toggledEvent->Reset();
            TestServices::InputHelper->MouseButtonDown(thumb, 0, 0, MouseButton::Left);
            pressed = true;
            dragStartedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            TestServices::KeyboardHelper->Space();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                isOn = toggleSwitch->IsOn;
                handledFlags = *spaceKeyDownHandled;
            });
            VERIFY_IS_TRUE(isOn);
            VERIFY_ARE_EQUAL(1, ReadCounter(toggledCount));
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(handledFlags.size()));
            VERIFY_IS_FALSE(handledFlags[1]);

            LOG_OUTPUT(L"Releasing the thumb completes the click, which toggles the switch once.");
            TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left);
            pressed = false;
        }
        toggledEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { isOn = toggleSwitch->IsOn; });
        VERIFY_IS_FALSE(isOn);
        VERIFY_ARE_EQUAL(2, ReadCounter(toggledCount));
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ToggleSwitch
