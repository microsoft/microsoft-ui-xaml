// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SliderIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include "FeatureFlags.h"

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>
#include <generic\RangeBaseTests.h>

#include <ControlHelper.h>
#include <CommonInputHelper.h>
#include <TreeHelper.h>
#include <WUCRenderingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace MockDComp;

namespace SliderIntegrationTestTypes
{
    enum class KeyDownMode { PassThrough, AlreadyHandled, DisableBeforeBase };

    // Optionally marks the key handled or disables the Slider before running the base Slider key handling, and records
    // whether the base handling left the key handled.
    ref class KeyDownTrackingSlider : public xaml_controls::Slider
    {
    internal:
        KeyDownTrackingSlider() : Mode(KeyDownMode::PassThrough), KeyDownCount(0), HandledAfterBase(false) {}

        KeyDownMode Mode;
        int KeyDownCount;
        bool HandledAfterBase;

    public:
        virtual void OnKeyDown(xaml_input::KeyRoutedEventArgs^ args) sealed override
        {
            ++KeyDownCount;
            if (Mode == KeyDownMode::AlreadyHandled)
            {
                args->Handled = true;
            }
            else if (Mode == KeyDownMode::DisableBeforeBase)
            {
                IsEnabled = false;
            }
            __super::OnKeyDown(args);
            HandledAfterBase = args->Handled;
        }
    };

    // Shows the Slider value as "custom:<value rounded to an integer>" and counts its calls.
    ref class CountingToolTipConverter sealed : public xaml_data::IValueConverter
    {
    public:
        virtual Platform::Object^ Convert(Platform::Object^ value, ::Windows::UI::Xaml::Interop::TypeName, Platform::Object^, Platform::String^)
        {
            ++m_callCount;
            auto number = dynamic_cast<Platform::IBox<double>^>(value);
            return ref new Platform::String(number ? (L"custom:" + std::to_wstring(std::lround(number->Value))).c_str() : L"custom:none");
        }

        virtual Platform::Object^ ConvertBack(Platform::Object^, ::Windows::UI::Xaml::Interop::TypeName, Platform::Object^, Platform::String^)
        {
            throw ref new Platform::NotImplementedException();
        }

        property int CallCount { int get() { return m_callCount; } }

    private:
        int m_callCount = 0;
    };

    // Returns the text of the thumb's ToolTip when its content is a TextBlock (as in the Slider's default thumb ToolTips).
    Platform::String^ GetThumbToolTipText(xaml::DependencyObject^ thumb)
    {
        auto toolTip = dynamic_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(thumb));
        auto textBlock = toolTip ? dynamic_cast<xaml_controls::TextBlock^>(toolTip->Content) : nullptr;
        return textBlock ? textBlock->Text : nullptr;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Slider {

    bool SliderIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SliderIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SliderIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SliderIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::Slider>::CanInstantiate();
    }

    void SliderIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::Slider>::CanEnterAndLeaveLiveTree();
    }

    void SliderIntegrationTests::DoesFireRangeValueChangedEvent()
    {
        Generic::RangeBaseTests<xaml_controls::Slider>::DoesFireRangeValueChangedEvent();
    }

    void SliderIntegrationTests::IsRangeValueKeptBetweenMaxAndMin()
    {
        Generic::RangeBaseTests<xaml_controls::Slider>::IsRangeValueKeptBetweenMaxAndMin();
    }

    void SliderIntegrationTests::ValidateUIETreeHorizontal()
    {
        ControlHelper::ValidateUIElementTree(
            wf::Size(400, 700),
            1.f,
            []()
            {
                return ValidateUIETreeTestSetup(xaml_controls::Orientation::Horizontal);
            });
    }

    void SliderIntegrationTests::ValidateUIETreeVertical()
    {
        ControlHelper::ValidateUIElementTree(
            wf::Size(400, 700),
            1.f,
            []()
            {
                return ValidateUIETreeTestSetup(xaml_controls::Orientation::Vertical);
            });
    }

    xaml_controls::Panel^ SliderIntegrationTests::ValidateUIETreeTestSetup(xaml_controls::Orientation orientation)
    {
        xaml_controls::Slider^ restSlider = nullptr;
        xaml_controls::Slider^ hoverSlider = nullptr;
        xaml_controls::Slider^ pressedSlider = nullptr;
        xaml_controls::Slider^ disabledSlider = nullptr;

        xaml_controls::Slider^ tickInlineSlider = nullptr;
        xaml_controls::Slider^ tickOutsideSlider = nullptr;
        xaml_controls::Slider^ topLeftTicksSlider = nullptr;
        xaml_controls::Slider^ bottomRightTicksSlider = nullptr;

#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
        xaml_controls::Slider^ leftHeaderSlider = nullptr;
#endif

        xaml_controls::StackPanel^ rootPanel = nullptr;

        RunOnUIThread([&]()
        {
            rootPanel = ref new xaml_controls::StackPanel();
            rootPanel->IsHitTestVisible = false;

            // We split the Sliders across multiple panel so that we can get two rows
            // of vertical Sliders to fit on screen.
            auto commonStatesPanel = ref new xaml_controls::StackPanel();
            auto ticksPlacementPanel = ref new xaml_controls::StackPanel();
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
            auto headerPlacementPanel = ref new xaml_controls::StackPanel();
#endif
            rootPanel->Children->Append(commonStatesPanel);
            rootPanel->Children->Append(ticksPlacementPanel);
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
            rootPanel->Children->Append(headerPlacementPanel);
#endif

            if (orientation == xaml_controls::Orientation::Vertical)
            {
                commonStatesPanel->Orientation = xaml_controls::Orientation::Horizontal;
                commonStatesPanel->Height = 300;
                ticksPlacementPanel->Orientation = xaml_controls::Orientation::Horizontal;
                ticksPlacementPanel->Height = 300;
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
                headerPlacementPanel->Orientation = xaml_controls::Orientation::Horizontal;
                headerPlacementPanel->Height = 100;
#endif
            }

            restSlider = ref new xaml_controls::Slider();
            restSlider->Header = "Rest Slider";
            restSlider->Value = 50;
            restSlider->Orientation = orientation;
            commonStatesPanel->Children->Append(restSlider);

            hoverSlider = ref new xaml_controls::Slider();
            hoverSlider->Header = "Hover Slider";
            hoverSlider->Value = 50;
            hoverSlider->Orientation = orientation;
            commonStatesPanel->Children->Append(hoverSlider);

            pressedSlider = ref new xaml_controls::Slider();
            pressedSlider->Header = "Pressed Slider";
            pressedSlider->Value = 50;
            pressedSlider->Orientation = orientation;
            commonStatesPanel->Children->Append(pressedSlider);

            disabledSlider = ref new xaml_controls::Slider();
            disabledSlider->Header = "Disabled Slider";
            disabledSlider->Value = 50;
            disabledSlider->IsEnabled = false;
            disabledSlider->Orientation = orientation;
            commonStatesPanel->Children->Append(disabledSlider);

            // Tick placement

            tickInlineSlider = ref new xaml_controls::Slider();
            tickInlineSlider->Header = "Tick Inline";
            tickInlineSlider->Value = 50;
            tickInlineSlider->TickPlacement = xaml_primitives::TickPlacement::Inline;
            tickInlineSlider->TickFrequency = 10;
            tickInlineSlider->Orientation = orientation;
            ticksPlacementPanel->Children->Append(tickInlineSlider);

            tickOutsideSlider = ref new xaml_controls::Slider();
            tickOutsideSlider->Header = "Tick Outside";
            tickOutsideSlider->Value = 50;
            tickOutsideSlider->TickPlacement = xaml_primitives::TickPlacement::Outside;
            tickOutsideSlider->TickFrequency = 10;
            tickOutsideSlider->Orientation = orientation;
            ticksPlacementPanel->Children->Append(tickOutsideSlider);

            topLeftTicksSlider = ref new xaml_controls::Slider();
            topLeftTicksSlider->Header = "Ticks TopLeft";
            topLeftTicksSlider->Value = 0;
            topLeftTicksSlider->TickPlacement = xaml_primitives::TickPlacement::TopLeft;
            topLeftTicksSlider->TickFrequency = 10;
            topLeftTicksSlider->Orientation = orientation;
            ticksPlacementPanel->Children->Append(topLeftTicksSlider);

            bottomRightTicksSlider = ref new xaml_controls::Slider();
            bottomRightTicksSlider->Header = "Ticks BottomRight";
            bottomRightTicksSlider->Value = 100;
            bottomRightTicksSlider->TickPlacement = xaml_primitives::TickPlacement::BottomRight;
            bottomRightTicksSlider->TickFrequency = 10;
            bottomRightTicksSlider->Orientation = orientation;
            ticksPlacementPanel->Children->Append(bottomRightTicksSlider);

#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
            // Header placement
            leftHeaderSlider = ref new xaml_controls::Slider();
            leftHeaderSlider->Header = "Left Header";
            leftHeaderSlider->HeaderPlacement = xaml_controls::ControlHeaderPlacement::Left;
            leftHeaderSlider->Value = 50;
            leftHeaderSlider->Orientation = orientation;
            headerPlacementPanel->Children->Append(leftHeaderSlider);
#endif

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VisualStateManager::GoToState(hoverSlider, "PointerOver", false);
            VisualStateManager::GoToState(pressedSlider, "Pressed", false);
        });
        TestServices::WindowHelper->WaitForIdle();

        return rootPanel;
    }

    void SliderIntegrationTests::ValidateFocusRectangleMovesToThumbWhenEngaged()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Slider^ horizontalSlider = nullptr;
        xaml_controls::Slider^ verticalSlider = nullptr;

        xaml::FrameworkElement^ horizontalSliderFocusBorder = nullptr;
        xaml::FrameworkElement^ horizontalSliderHorizontalThumb = nullptr;
        xaml::FrameworkElement^ horizontalSliderVerticalThumb = nullptr;
        xaml::FrameworkElement^ verticalSliderFocusBorder = nullptr;
        xaml::FrameworkElement^ verticalSliderHorizontalThumb = nullptr;
        xaml::FrameworkElement^ verticalSliderVerticalThumb = nullptr;

        SetupEngagementTest(&horizontalSlider, &verticalSlider);

        RunOnUIThread([&]()
        {
            horizontalSliderFocusBorder = TreeHelper::GetVisualChildByName(horizontalSlider, L"FocusBorder");
            horizontalSliderHorizontalThumb = TreeHelper::GetVisualChildByName(horizontalSlider, L"HorizontalThumb");
            horizontalSliderVerticalThumb = TreeHelper::GetVisualChildByName(horizontalSlider, L"VerticalThumb");
            verticalSliderFocusBorder = TreeHelper::GetVisualChildByName(verticalSlider, L"FocusBorder");
            verticalSliderHorizontalThumb = TreeHelper::GetVisualChildByName(verticalSlider, L"HorizontalThumb");
            verticalSliderVerticalThumb = TreeHelper::GetVisualChildByName(verticalSlider, L"VerticalThumb");

            VERIFY_IS_TRUE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderFocusBorder));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderHorizontalThumb));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderVerticalThumb));
        });

        MoveDownAndEngageSlider(horizontalSlider);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderFocusBorder));
            VERIFY_IS_TRUE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderHorizontalThumb));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderVerticalThumb));
        });

        DisengageSlider(horizontalSlider, InputDevice::Gamepad);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderFocusBorder));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderHorizontalThumb));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(horizontalSliderVerticalThumb));

            VERIFY_IS_TRUE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderFocusBorder));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderHorizontalThumb));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderVerticalThumb));
        });

        MoveDownAndEngageSlider(verticalSlider);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderFocusBorder));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderHorizontalThumb));
            VERIFY_IS_TRUE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderVerticalThumb));
        });

        DisengageSlider(verticalSlider, InputDevice::Gamepad);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderFocusBorder));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderHorizontalThumb));
            VERIFY_IS_FALSE(xaml_controls::Control::GetIsTemplateFocusTarget(verticalSliderVerticalThumb));
        });
    }

    void SliderIntegrationTests::ValidateDCompTreeWhenEngaged()
    {
        WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

        xaml_controls::Slider^ horizontalSlider = nullptr;
        xaml_controls::Slider^ verticalSlider = nullptr;

        SetupEngagementTest(&horizontalSlider, &verticalSlider);

        MoveDownAndEngageSlider(horizontalSlider);

        TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "Horizontal");

        DisengageSlider(horizontalSlider, InputDevice::Gamepad);
        MoveDownAndEngageSlider(verticalSlider);

        TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "Vertical");

        DisengageSlider(verticalSlider, InputDevice::Gamepad);
    }

    void SliderIntegrationTests::ValidateFootprint()
    {
        TestCleanupWrapper cleanup;

        double const expectedSliderWidth = 200;
        double const expectedSliderWidth_Vertical = 32;
        double const expectedSliderWidth_VerticalWithWideHeader = expectedSliderWidth_Vertical + 43;

        double const expectedSliderHeight = 32;
        double const expectedSliderHeight_WithHeader = 19 + 4 + expectedSliderHeight;
        double const expectedSliderHeight_Vertical = 200;

        xaml_controls::Slider^ slider;
        xaml_controls::Slider^ verticalSlider;
        xaml_controls::Slider^ sliderWithHeader;
        xaml_controls::Slider^ verticalSliderWithWideHeader;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" >
                        <Slider x:Name="slider" />
                        <Slider x:Name="sliderWithHeader" Header="Header" />
                        <StackPanel Orientation="Horizontal" Height="200" >
                            <Slider x:Name="verticalSlider" Orientation="Vertical" />
                            <Slider x:Name="verticalSliderWithWideHeader" Orientation="Vertical" >
                                <Slider.Header>
                                    <Rectangle Fill="Red" Height="20" Width="75" />
                                </Slider.Header>
                            </Slider>
                        </StackPanel>
                    </StackPanel>)"));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            verticalSlider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"verticalSlider"));
            sliderWithHeader = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"sliderWithHeader"));
            verticalSliderWithWideHeader = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"verticalSliderWithWideHeader"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Verify Footprint of Slider:
            VERIFY_ARE_EQUAL(expectedSliderWidth, slider->ActualWidth);
            VERIFY_ARE_EQUAL(expectedSliderHeight, slider->ActualHeight);

            // Verify Footprint of Vertical Slider:
            VERIFY_ARE_EQUAL(expectedSliderWidth_Vertical, verticalSlider->ActualWidth);
            VERIFY_ARE_EQUAL(expectedSliderHeight_Vertical, verticalSlider->ActualHeight);

            // Verify Footprint of Slider with Header:
            VERIFY_ARE_EQUAL(expectedSliderWidth, sliderWithHeader->ActualWidth);
            VERIFY_ARE_EQUAL(expectedSliderHeight_WithHeader, sliderWithHeader->ActualHeight);

            // Verify Footprint of Vertical Slider with Header:
            VERIFY_ARE_EQUAL(expectedSliderWidth_VerticalWithWideHeader, verticalSliderWithWideHeader->ActualWidth);
            VERIFY_ARE_EQUAL(expectedSliderHeight_Vertical, verticalSliderWithWideHeader->ActualHeight);
        });
    }

    void SliderIntegrationTests::ValidateThumbTooltip()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider;
        xaml_primitives::Thumb^ thumb;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Orientation="Vertical" Maximum="20" Minimum="0" Value="10" Width="200" Height="200"/>
                </StackPanel>)"
            ));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"VerticalThumb"));
        });

        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MouseButtonDown(thumb, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(slider->XamlRoot);
            auto popup = popups->GetAt(0);
            auto toolTip = popup->Child;
            wf::Rect toolTipBounds = ControlHelper::GetBounds(safe_cast<xaml::FrameworkElement^>(toolTip));

            VERIFY_IS_TRUE(toolTipBounds.Left > 0);
            VERIFY_IS_TRUE(slider->IsThumbToolTipEnabled);
        });

        TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            slider->IsThumbToolTipEnabled = false;
        });

        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MouseButtonDown(thumb, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(slider->XamlRoot);
            auto popup = popups->GetAt(0);
            auto toolTip = popup->Child;
            wf::Rect toolTipBounds = ControlHelper::GetBounds(safe_cast<xaml::FrameworkElement^>(toolTip));

            VERIFY_IS_TRUE(toolTipBounds.Left == 0);
            VERIFY_IS_FALSE(slider->IsThumbToolTipEnabled);
        });

        TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();
    }

    void SliderIntegrationTests::VerifyToolTipShowAndHideForKeyboardAndGamePad()
    {
        TestCleanupWrapper cleanup;

        DoVerifyToolTipShowAndHide(InputDevice::Gamepad,  true  /*isFocusEngagementEnabledOnSlider*/, true  /*toolTipShouldOnlyShowWhenEngaged*/);
        DoVerifyToolTipShowAndHide(InputDevice::Keyboard, true  /*isFocusEngagementEnabledOnSlider*/, false /*toolTipShouldOnlyShowWhenEngaged*/);
        DoVerifyToolTipShowAndHide(InputDevice::Gamepad,  false /*isFocusEngagementEnabledOnSlider*/, false /*toolTipShouldOnlyShowWhenEngaged*/);
        DoVerifyToolTipShowAndHide(InputDevice::Keyboard, false /*isFocusEngagementEnabledOnSlider*/, false /*toolTipShouldOnlyShowWhenEngaged*/);
    }

    void SliderIntegrationTests::VerifySmallRange()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Slider^ slider = nullptr;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Orientation="Horizontal" Maximum="0.9" Minimum="0.1" Value="0.1" Width="200" Height="200"/>
                </StackPanel>)"
            ));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        xaml::FrameworkElement^ decreaseRect = nullptr;
        RunOnUIThread([&]()
        {
            decreaseRect = TreeHelper::GetVisualChildByName(slider, L"HorizontalDecreaseRect");
            VERIFY_ARE_EQUAL(decreaseRect->ActualWidth, 0);
        });
    }

    void SliderIntegrationTests::VerifyGamepadEngagementModel()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ buttonForFocus;
        xaml_controls::Slider^ slider;
        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Center' VerticalAlignment='Center'>
                        <Button x:Name='buttonForFocus' Content='Initial focus here'/>
                        <Slider x:Name="slider" Orientation="Horizontal" IsFocusEngagementEnabled="True" Maximum="20" Minimum="0" Value="10" Width="200" Height="200"/>
                </StackPanel>)"
            ));
            buttonForFocus = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonForFocus"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        ControlHelper::EnsureFocused(buttonForFocus);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 10);
        });

        LOG_OUTPUT(L"Going down and engaging slider"); // test output due to a KeyUp bug is really verbose right now, so I have a lot of markers of test progress
        MoveDownAndEngageSlider(slider);

        LOG_OUTPUT(L"Going to press right on engaged slider");
        CommonInputHelper::Right(InputDevice::Gamepad);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 11);
        });

        LOG_OUTPUT(L"Going to disengage slider");
        DisengageSlider(slider, InputDevice::Gamepad);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 10);
        });

        LOG_OUTPUT(L"Press right on an unengaged slider");

        CommonInputHelper::Right(InputDevice::Gamepad);
        TestServices::WindowHelper->WaitForIdle();

        // The above right shouldn't commit the value
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 10);
        });

        LOG_OUTPUT(L"Returning focus to slider");

        // Return focus back to slider
        ControlHelper::EnsureFocused(slider);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Going to engage slider [2]");

        EngageSlider(slider, InputDevice::Gamepad);

        LOG_OUTPUT(L"Pressing right on an engaged slider");

        CommonInputHelper::Right(InputDevice::Gamepad);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 11);
        });

        LOG_OUTPUT(L"Going to positively 'disengage' with slider to commit the value");

        CommitSlider(slider, InputDevice::Gamepad);

        // Ensure value committed
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 11);
        });

        LOG_OUTPUT(L"Going to engage slider [3]");

        EngageSlider(slider, InputDevice::Gamepad);

        CommonInputHelper::Right(InputDevice::Gamepad);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            slider->RemoveFocusEngagement();
        });

        TestServices::WindowHelper->WaitForIdle();

        // Ensure value discarded
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 11);
        });
    }

    void SliderIntegrationTests::DoVerifyToolTipShowAndHide(InputDevice inputDevice, bool isFocusEngagementEnabledOnSlider, bool toolTipShouldOnlyShowWhenEngaged)
    {
        xaml_controls::Button^ buttonForFocus;
        xaml_controls::Slider^ slider;
        std::shared_ptr<Event> gotFocusEvent = std::make_shared<Event>();
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::Slider, GotFocus);

        LOG_OUTPUT(L"DoVerifyToolTipShowAndHide inputDevice=%s, isFocusEngagementEnabledOnSlider=%d, toolTipShouldOnlyShowWhenEngaged=%d", inputDevice.ToString()->Data(), isFocusEngagementEnabledOnSlider, toolTipShouldOnlyShowWhenEngaged);

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Center' VerticalAlignment='Center'>
                        <Button x:Name='buttonForFocus' Content='Initial focus here'/>
                        <Slider x:Name='slider' />
                    </StackPanel>)"));
            buttonForFocus = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonForFocus"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            slider->IsFocusEngagementEnabled = isFocusEngagementEnabledOnSlider;
            gotFocusRegistration.Attach(slider, [&](){ gotFocusEvent->Set(); });

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        ControlHelper::EnsureFocused(buttonForFocus);

        // Move focus to slider using input device:
        if (inputDevice == InputDevice::Keyboard)
        {
            TestServices::KeyboardHelper->Tab();
        }
        else
        {
            CommonInputHelper::Down(inputDevice);
        }
        gotFocusEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        if (toolTipShouldOnlyShowWhenEngaged)
        {
            VerifyNoOpenToolTips(slider);
            EngageSlider(slider, inputDevice);
            VerifyToolTipOpen(slider);
            DisengageSlider(slider, inputDevice);
            VerifyNoOpenToolTips(slider);
        }
        else
        {
            VerifyToolTipOpen(slider);
        }

        // Move focus away from Slider:
        ControlHelper::EnsureFocused(buttonForFocus);

        VerifyNoOpenToolTips(slider);
    }

    void SliderIntegrationTests::ValidateCanMoveSliderUsingKeyboardVertical()
    {
        ValidateCanMoveSliderUsingKeyboardHelper(xaml_controls::Orientation::Vertical);
    }

    void SliderIntegrationTests::ValidateCanMoveSliderUsingKeyboardHorizontal()
    {
        ValidateCanMoveSliderUsingKeyboardHelper(xaml_controls::Orientation::Horizontal);
    }

    void SliderIntegrationTests::ValidateCanMoveSliderUsingKeyboardHelper(xaml_controls::Orientation orientation)
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ rootPanel;
        xaml_controls::Slider^ slider;
        xaml_controls::Button^ button;

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
               LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Maximum="20" Minimum="0" Value="10" Width="200" Height="200" StepFrequency="1"/>
                        <Button x:Name="button" Content="Focus Me"/>
                </StackPanel>)"
            ));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            slider->Orientation = orientation;
            slider->Focus(FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Increment the slider using the keyboard.
        if (orientation == xaml_controls::Orientation::Vertical)
        {
            TestServices::KeyboardHelper->Up();
        }
        else
        {
            TestServices::KeyboardHelper->Right();
        }
        TestServices::WindowHelper->WaitForIdle();

        // Verify that the slider has been incremented.
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 11);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Undo the increment by doing the inverse operation
        if (orientation == xaml_controls::Orientation::Vertical)
        {
            TestServices::KeyboardHelper->Down();
        }
        else
        {
            TestServices::KeyboardHelper->Left();
        }
        TestServices::WindowHelper->WaitForIdle();

        // Verify that the value reset.
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(slider->Value, 10);
        });

        // Unfocus the slider to remove the tooltip popup. If we don't unfocus, the popup will remain up and crater TAEF.
        RunOnUIThread([&]()
        {
            button->Focus(FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void SliderIntegrationTests::ValidateFireRightTappedEvent()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider;
        auto rightTappedEvent = std::make_shared<Event>();
        auto rightTappedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, RightTapped);

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Orientation="Vertical" Maximum="20" Minimum="0" Value="10" Width="200" Height="200"/>
                </StackPanel>)"
            ));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            TestServices::WindowHelper->WindowContent = rootPanel;

            rightTappedRegistration.Attach(slider, ref new xaml::Input::RightTappedEventHandler([rightTappedEvent](Platform::Object^ sender, xaml::RoutedEventArgs^ e) {
                LOG_OUTPUT(L"Slider has been Right Tapped");
                rightTappedEvent->Set();
            }));
        });

        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Right-tapping the Slider.");
        TestServices::InputHelper->Hold(slider);
        rightTappedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void SliderIntegrationTests::MoveDownAndEngageSlider(xaml_controls::Slider^ slider)
    {
        std::shared_ptr<Event> gotFocusEvent = std::make_shared<Event>();
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::Slider, GotFocus);
        gotFocusRegistration.Attach(slider, [&](){ gotFocusEvent->Set(); });

        std::shared_ptr<Event> focusEngagedEvent = std::make_shared<Event>();
        auto focusEngagedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, FocusEngaged);
        focusEngagedRegistration.Attach(slider, [&](){ focusEngagedEvent->Set(); });

        CommonInputHelper::Down(InputDevice::Gamepad);

        gotFocusEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        CommonInputHelper::Accept(InputDevice::Gamepad);

        focusEngagedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void SliderIntegrationTests::DisengageSlider(xaml_controls::Slider^ slider, InputDevice inputDevice)
    {
        std::shared_ptr<Event> focusDisengagedEvent = std::make_shared<Event>();
        auto focusDisngagedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, FocusDisengaged);
        focusDisngagedRegistration.Attach(slider, [&](){ focusDisengagedEvent->Set(); });

        CommonInputHelper::Cancel(inputDevice);

        focusDisengagedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void SliderIntegrationTests::CommitSlider(xaml_controls::Slider^ slider, InputDevice inputDevice)
    {
        std::shared_ptr<Event> focusDisengagedEvent = std::make_shared<Event>();
        auto focusDisngagedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, FocusDisengaged);
        focusDisngagedRegistration.Attach(slider, [&]() { focusDisengagedEvent->Set(); });

        CommonInputHelper::Accept(inputDevice);

        focusDisengagedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }
    void SliderIntegrationTests::SetupEngagementTest(xaml_controls::Slider^* horizontalSlider, xaml_controls::Slider^* verticalSlider)
    {
        xaml_controls::Button^ buttonForFocus = nullptr;
        xaml_controls::Slider^ horizontalSliderElement = nullptr;
        xaml_controls::Slider^ verticalSliderElement = nullptr;

        std::shared_ptr<Event> loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
               LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Center' VerticalAlignment='Center'>
                        <Button x:Name='buttonForFocus' Content='Initial focus here'/>
                        <Slider x:Name='horizontalSlider' Maximum='20' Minimum='0' Value='10' Width='100' Height='100' StepFrequency='1'/>
                        <Slider x:Name='verticalSlider' Orientation='Vertical' Maximum='20' Minimum='0' Value='10' Width='100' Height='100' StepFrequency='1'/>
                </StackPanel>)"
            ));

            loadedRegistration.Attach(rootPanel, [&](){ loadedEvent->Set(); });

            buttonForFocus = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonForFocus"));
            horizontalSliderElement = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"horizontalSlider"));
            verticalSliderElement = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"verticalSlider"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            buttonForFocus->Focus(xaml::FocusState::Programmatic);
        });

        TestServices::WindowHelper->WaitForIdle();

        *horizontalSlider = horizontalSliderElement;
        *verticalSlider = verticalSliderElement;
    }

    void SliderIntegrationTests::EngageSlider(xaml_controls::Slider^ slider, InputDevice inputDevice)
    {
        std::shared_ptr<Event> focusEngagedEvent = std::make_shared<Event>();
        auto focusEngagedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, FocusEngaged);
        focusEngagedRegistration.Attach(slider, [&](){ focusEngagedEvent->Set(); });

        CommonInputHelper::Accept(inputDevice);

        focusEngagedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void SliderIntegrationTests::VerifyNoOpenToolTips(xaml_controls::Slider^ slider)
    {
        RunOnUIThread([&]()
        {
            auto currentToolTip = TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ToolTip>(slider);
            VERIFY_IS_TRUE(currentToolTip == nullptr, L"There should be no open ToolTips");
        });
    }

    void SliderIntegrationTests::VerifyToolTipOpen(xaml_controls::Slider^ slider)
    {
        RunOnUIThread([&]()
        {
            auto openPopups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(slider->XamlRoot);
            VERIFY_ARE_EQUAL(1u, openPopups->Size, L"There should be exactly one open popup");
            auto currentToolTip = TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ToolTip>(slider);
            VERIFY_IS_TRUE(currentToolTip != nullptr, L"There should be an open ToolTip");
        });
    }

    void SliderIntegrationTests::VerifySliderLeavePointOverStateOnPointerCaptureLost()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider;
        xaml_primitives::Thumb^ thumb;

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        auto pointerEnteredEvent = std::make_shared<Event>();
        auto pointerEnteredRegistration = CreateSafeEventRegistration(xaml_controls::Slider, PointerEntered);

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="200" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Button Content="PlaceHolder" Width="100" Height="100"/>
                        <Slider x:Name="slider" Orientation="Vertical" Maximum="20" Minimum="0" Value="10" Width="100" Height="100"/>
                </StackPanel>)"
            ));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            pointerEnteredRegistration.Attach(slider, [&]() { pointerEnteredEvent->Set(); });

            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"VerticalThumb"));
        });

        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Move mouse to slider.");
        TestServices::InputHelper->MoveMouse(slider);
        pointerEnteredEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(ControlHelper::IsInVisualState(slider, L"CommonStates", L"PointerOver"));

        LOG_OUTPUT(L"Dragging thumb out of the control.");
        TestServices::InputHelper->DragFromCenter(thumb, 0 /* relX */, -150 /* relY */, 0.5 /* velocityFactor */);

        TestServices::WindowHelper->WaitForIdle();

        // Not in PointerOver anymore
        VERIFY_IS_FALSE(ControlHelper::IsInVisualState(slider, L"CommonStates", L"PointerOver"));
    }

    void SliderIntegrationTests::MinMaxValueSetThroughMarkupWork()
    {
        Generic::RangeBaseTests<xaml_controls::Slider>::MinMaxValueSetThroughMarkupWork(L"Slider");
    }

    void SliderIntegrationTests::VerifyIsThumbToolTipEnabledProperty()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ buttonForFocus;
        xaml_controls::Slider^ slider;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Center' VerticalAlignment='Center'>
                        <Button x:Name='buttonForFocus' Content='Initial focus here'/>
                        <Slider x:Name='slider' />
                    </StackPanel>)"));
            buttonForFocus = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"buttonForFocus"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        ControlHelper::EnsureFocused(buttonForFocus);

        LOG_OUTPUT(L"Move focus to slider");
        //We need to use tab key to change focus here because ControlHelper::EnsureFocused is using xaml::FocusState::Programmatic to set focus, which doesn't trigger the event to popup tooltip.
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Verify ThumbToolTip is enabled by default");
        VerifyToolTipOpen(slider);

        LOG_OUTPUT(L"Move focus to button");
        ControlHelper::EnsureFocused(buttonForFocus);
        LOG_OUTPUT(L"Verify ThumbToolTip is closed when out of focus");
        VerifyNoOpenToolTips(slider);

        RunOnUIThread([&]()
        {
            slider->IsThumbToolTipEnabled = false;
        });

        LOG_OUTPUT(L"Move focus to slider");
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Verify ThumbToolTip is disabled");
        VerifyNoOpenToolTips(slider);
    }

    void SliderIntegrationTests::VerifyKeyboardSteppingEdgeCasesOfSlider()
    {
        TestCleanupWrapper cleanup;

        SliderIntegrationTestTypes::KeyDownTrackingSlider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::ToolTip^ thumbToolTip = nullptr;
        double defaultMaximum = 0;

        RunOnUIThread([&]()
        {
            slider = ref new SliderIntegrationTestTypes::KeyDownTrackingSlider();
            slider->Width = 200;
            button = ref new xaml_controls::Button();
            button->Content = L"Focus target";

            auto rootPanel = ref new xaml_controls::StackPanel();
            rootPanel->HorizontalAlignment = xaml::HorizontalAlignment::Center;
            rootPanel->VerticalAlignment = xaml::VerticalAlignment::Center;
            rootPanel->Children->Append(slider);
            rootPanel->Children->Append(button);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Clearing a local Maximum brings back the Slider's default Maximum.
            slider->Maximum = 10;
            slider->ClearValue(xaml_primitives::RangeBase::MaximumProperty);
            defaultMaximum = slider->Maximum;

            slider->Value = 50;
            thumbToolTip = dynamic_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(
                TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb")));
            slider->Focus(xaml::FocusState::Pointer);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(100.0, defaultMaximum);
        VERIFY_IS_NOT_NULL(thumbToolTip);

        struct KeyState
        {
            double value;
            xaml::FocusState focusState;
            bool isToolTipOpen;
            int keyDownCount;
            bool handledAfterBase;
        };
        auto readState = [&]()
        {
            KeyState state = {};
            RunOnUIThread([&]()
            {
                state.value = slider->Value;
                state.focusState = slider->FocusState;
                state.isToolTipOpen = thumbToolTip->IsOpen;
                state.keyDownCount = slider->KeyDownCount;
                state.handledAfterBase = slider->HandledAfterBase;
            });
            return state;
        };
        auto pressAndRead = [&](std::function<void()> press)
        {
            press();
            TestServices::WindowHelper->WaitForIdle();
            return readState();
        };
        auto right = []() { TestServices::KeyboardHelper->Right(); };
        auto left = []() { TestServices::KeyboardHelper->Left(); };

        auto state = readState();
        VERIFY_IS_TRUE(state.focusState == xaml::FocusState::Pointer);
        VERIFY_IS_FALSE(state.isToolTipOpen);

        LOG_OUTPUT(L"An arrow key on a Slider without keyboard focus steps it, gives it keyboard focus and opens the thumb ToolTip.");
        state = pressAndRead(right);
        VERIFY_ARE_EQUAL(51.0, state.value);
        VERIFY_IS_TRUE(state.focusState == xaml::FocusState::Keyboard);
        VERIFY_IS_TRUE(state.isToolTipOpen);
        VERIFY_ARE_EQUAL(1, state.keyDownCount);
        VERIFY_IS_TRUE(state.handledAfterBase);

        LOG_OUTPUT(L"SnapsTo=Ticks steps by TickFrequency instead of SmallChange.");
        RunOnUIThread([&]()
        {
            slider->SnapsTo = xaml_primitives::SliderSnapsTo::Ticks;
            slider->TickFrequency = 25;
            slider->SmallChange = 1;
            slider->Value = 0;
        });
        VERIFY_ARE_EQUAL(25.0, pressAndRead(right).value);
        VERIFY_ARE_EQUAL(50.0, pressAndRead(right).value);
        VERIFY_ARE_EQUAL(25.0, pressAndRead(left).value);

        LOG_OUTPUT(L"Stepping back from a Maximum that is not a multiple of SmallChange lands on the last multiple below it.");
        RunOnUIThread([&]()
        {
            slider->SnapsTo = xaml_primitives::SliderSnapsTo::StepValues;
            slider->Maximum = 10;
            slider->SmallChange = 3;
        });
        LOG_OUTPUT(L"Home jumps to Minimum.");
        VERIFY_ARE_EQUAL(0.0, pressAndRead([]() { TestServices::KeyboardHelper->PressKeySequence(L"$d$_home#$u$_home"); }).value);
        VERIFY_ARE_EQUAL(10.0, pressAndRead([]() { TestServices::KeyboardHelper->End(); }).value);
        VERIFY_ARE_EQUAL(9.0, pressAndRead(left).value);
        VERIFY_ARE_EQUAL(6.0, pressAndRead(left).value);

        LOG_OUTPUT(L"A key that is already handled does not step the Slider.");
        RunOnUIThread([&]() { slider->Mode = SliderIntegrationTestTypes::KeyDownMode::AlreadyHandled; });
        const int keyDownsBefore = readState().keyDownCount;
        state = pressAndRead(right);
        VERIFY_ARE_EQUAL(keyDownsBefore + 1, state.keyDownCount);
        VERIFY_ARE_EQUAL(6.0, state.value);

        LOG_OUTPUT(L"A key that reaches a disabled Slider is neither handled nor applied.");
        RunOnUIThread([&]() { slider->Mode = SliderIntegrationTestTypes::KeyDownMode::DisableBeforeBase; });
        state = pressAndRead(right);
        VERIFY_ARE_EQUAL(keyDownsBefore + 2, state.keyDownCount);
        VERIFY_IS_FALSE(state.handledAfterBase);
        VERIFY_ARE_EQUAL(6.0, state.value);

        // Move focus away so that the thumb ToolTip does not stay open.
        ControlHelper::EnsureFocused(button);
    }

    void SliderIntegrationTests::VerifyPointerInputOnReversedTickedSlider()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml::FrameworkElement^ track = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        double trackWidth = 0;
        double thumbWidth = 0;
        auto newValues = std::make_shared<std::vector<double>>();
        auto valueChangedEvent = std::make_shared<Event>();
        auto valueChangedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, ValueChanged);

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Maximum="100" Value="0" IsDirectionReversed="True" SnapsTo="Ticks" TickFrequency="25" />
                    </StackPanel>)"));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            valueChangedRegistration.Attach(slider, ref new xaml_primitives::RangeBaseValueChangedEventHandler(
                [newValues, valueChangedEvent](Platform::Object^, xaml_primitives::RangeBaseValueChangedEventArgs^ args)
                {
                    newValues->push_back(args->NewValue);
                    valueChangedEvent->Set();
                }));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            track = TreeHelper::GetVisualChildByName(slider, L"HorizontalTemplate");
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb"));
            trackWidth = track->ActualWidth;
            thumbWidth = thumb->ActualWidth;
        });
        LOG_OUTPUT(L"Track width %f, thumb width %f", trackWidth, thumbWidth);
        VERIFY_IS_GREATER_THAN(trackWidth, thumbWidth);
        const double clickableLength = trackWidth - thumbWidth;

        LOG_OUTPUT(L"Click 30%% along the clickable track: reversed, that is 70%% of the range, which snaps to the 75 tick.");
        const int clickOffsetFromCenter = static_cast<int>(std::lround(thumbWidth / 2 + 0.3 * clickableLength - trackWidth / 2));
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, clickOffsetFromCenter, 0);
        valueChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        double valueAfterClick = 0;
        std::vector<double> clickValues;
        wf::Rect thumbBounds = {};
        RunOnUIThread([&]()
        {
            valueAfterClick = slider->Value;
            clickValues = *newValues;
            newValues->clear();
            thumbBounds = ControlHelper::GetBounds(thumb);
        });
        VERIFY_ARE_EQUAL(75.0, valueAfterClick);
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(clickValues.size()));

        LOG_OUTPUT(L"Drag the thumb right by 30%% of the clickable track: reversed, that lowers the value by 30 to 45, which snaps to the 50 tick.");
        valueChangedEvent->Reset();
        const wf::Point dragStart(thumbBounds.X + thumbBounds.Width / 2, thumbBounds.Y + thumbBounds.Height / 2);
        const wf::Point dragEnd(dragStart.X + static_cast<float>(0.3 * clickableLength), dragStart.Y);
        {
            auto releaseMouse = wil::scope_exit([dragEnd]()
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(dragEnd, MouseButton::Left);
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: releasing the mouse button failed.");
                }
            });
            TestServices::InputHelper->MouseDrag(dragStart, dragEnd, MouseButton::Left);
            TestServices::InputHelper->MouseButtonUp(dragEnd, MouseButton::Left);
            releaseMouse.release();
        }
        valueChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        double valueAfterDrag = 0;
        std::vector<double> dragValues;
        RunOnUIThread([&]()
        {
            valueAfterDrag = slider->Value;
            dragValues = *newValues;
        });
        VERIFY_ARE_EQUAL(50.0, valueAfterDrag);
        VERIFY_IS_FALSE(dragValues.empty());
        for (double value : dragValues)
        {
            LOG_OUTPUT(L"Value during the drag: %f", value);
            VERIFY_ARE_EQUAL(0.0, std::fmod(value, 25.0));
        }
    }

    void SliderIntegrationTests::VerifyThumbDragSnapsToTicksOfSlider()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml::FrameworkElement^ track = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        double trackWidth = 0;
        double thumbWidth = 0;
        auto dragDeltaCount = std::make_shared<int>(0);
        auto dragCompletedEvent = std::make_shared<Event>();
        auto dragDeltaRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragDelta);
        auto dragCompletedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragCompleted);

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Maximum="100" Value="0" SnapsTo="Ticks" TickFrequency="25" StepFrequency="1" />
                    </StackPanel>)"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            track = TreeHelper::GetVisualChildByName(slider, L"HorizontalTemplate");
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb"));
            trackWidth = track->ActualWidth;
            thumbWidth = thumb->ActualWidth;
            dragDeltaRegistration.Attach(thumb, ref new xaml_primitives::DragDeltaEventHandler(
                [dragDeltaCount](Platform::Object^, xaml_primitives::DragDeltaEventArgs^) { ++*dragDeltaCount; }));
            dragCompletedRegistration.Attach(thumb, ref new xaml_primitives::DragCompletedEventHandler(
                [dragCompletedEvent](Platform::Object^, xaml_primitives::DragCompletedEventArgs^) { dragCompletedEvent->Set(); }));
        });
        LOG_OUTPUT(L"Track width %f, thumb width %f", trackWidth, thumbWidth);
        VERIFY_IS_GREATER_THAN(trackWidth, thumbWidth);

        // Dragging the thumb itself by 40% of the clickable length moves the value to about 40, which snaps to the 50 tick
        // (a half-tick snap would give 37.5).
        const int dragDistance = static_cast<int>(std::lround(0.4 * (trackWidth - thumbWidth)));
        TestServices::InputHelper->DragFromCenter(thumb, dragDistance, 0, 0.5 /* velocityFactor */);
        VERIFY_IS_TRUE(dragCompletedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();

        double value = -1;
        double intermediateValue = -1;
        int dragDeltas = 0;
        RunOnUIThread([&]()
        {
            value = slider->Value;
            intermediateValue = slider->IntermediateValue;
            dragDeltas = *dragDeltaCount;
            dragDeltaRegistration.Detach();
            dragCompletedRegistration.Detach();
        });
        LOG_OUTPUT(L"Thumb DragDelta raised %d times; Value %f, IntermediateValue %f", dragDeltas, value, intermediateValue);
        VERIFY_IS_GREATER_THAN(dragDeltas, 0);
        VERIFY_ARE_EQUAL(50.0, value);
        VERIFY_ARE_EQUAL(50.0, intermediateValue);
    }

    void SliderIntegrationTests::VerifyArrowKeysOnSliderWithoutUsableStep()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Value="60" SnapsTo="Ticks" TickPlacement="Inline" IsThumbToolTipEnabled="False" />
                    </StackPanel>)"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { slider->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        auto pressAndReadValue = [&](const wchar_t* keyName, std::function<void()> press)
        {
            double value = 0;
            LOG_OUTPUT(L"Press %s", keyName);
            press();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { value = slider->Value; });
            return value;
        };
        auto verifyArrowKeysKeepValue = [&](double value)
        {
            RunOnUIThread([&]() { slider->Value = value; });
            VERIFY_ARE_EQUAL(value, pressAndReadValue(L"Right", []() { TestServices::KeyboardHelper->Right(); }));
            VERIFY_ARE_EQUAL(value, pressAndReadValue(L"Left", []() { TestServices::KeyboardHelper->Left(); }));
            VERIFY_ARE_EQUAL(value, pressAndReadValue(L"Up", []() { TestServices::KeyboardHelper->Up(); }));
            VERIFY_ARE_EQUAL(value, pressAndReadValue(L"Down", []() { TestServices::KeyboardHelper->Down(); }));
        };

        LOG_OUTPUT(L"SnapsTo=Ticks without a TickFrequency, in the middle and at Maximum.");
        verifyArrowKeysKeepValue(60.0);
        verifyArrowKeysKeepValue(100.0);

        LOG_OUTPUT(L"SmallChange=0, in the middle and at Maximum.");
        RunOnUIThread([&]()
        {
            slider->SnapsTo = xaml_primitives::SliderSnapsTo::StepValues;
            slider->SmallChange = 0;
        });
        verifyArrowKeysKeepValue(60.0);
        verifyArrowKeysKeepValue(100.0);

        LOG_OUTPUT(L"SmallChange so small that Value divided by it overflows, in the middle and at Maximum.");
        RunOnUIThread([&]() { slider->SmallChange = (std::numeric_limits<double>::min)(); });
        verifyArrowKeysKeepValue(60.0);
        verifyArrowKeysKeepValue(100.0);

        LOG_OUTPUT(L"A subnormal SmallChange still steps from 0.");
        const double subnormalStep = std::ldexp(1.0, -1023);
        RunOnUIThread([&]()
        {
            slider->SmallChange = subnormalStep;
            slider->Value = 0;
        });
        VERIFY_ARE_EQUAL(subnormalStep, pressAndReadValue(L"Right", []() { TestServices::KeyboardHelper->Right(); }));

        LOG_OUTPUT(L"TickFrequency of NaN and of infinity, with visible tick marks.");
        RunOnUIThread([&]()
        {
            slider->SnapsTo = xaml_primitives::SliderSnapsTo::Ticks;
            slider->TickFrequency = std::numeric_limits<double>::quiet_NaN();
        });
        verifyArrowKeysKeepValue(60.0);
        RunOnUIThread([&]() { slider->TickFrequency = std::numeric_limits<double>::infinity(); });
        verifyArrowKeysKeepValue(60.0);

        LOG_OUTPUT(L"With a TickFrequency the same Slider steps again.");
        RunOnUIThread([&]() { slider->TickFrequency = 10; });
        VERIFY_ARE_EQUAL(70.0, pressAndReadValue(L"Right", []() { TestServices::KeyboardHelper->Right(); }));
    }

    void SliderIntegrationTests::VerifyPointerInputOnSliderWithZeroStep()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml::FrameworkElement^ track = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        double trackWidth = 0;
        double thumbWidth = 0;
        auto valueChangedEvent = std::make_shared<Event>();
        auto dragCompletedEvent = std::make_shared<Event>();
        auto valueChangedRegistration = CreateSafeEventRegistration(xaml_controls::Slider, ValueChanged);
        auto dragCompletedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragCompleted);

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Maximum="1" Value="0" StepFrequency="0" IsThumbToolTipEnabled="False" />
                    </StackPanel>)"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            valueChangedRegistration.Attach(slider, ref new xaml_primitives::RangeBaseValueChangedEventHandler(
                [valueChangedEvent](Platform::Object^, xaml_primitives::RangeBaseValueChangedEventArgs^) { valueChangedEvent->Set(); }));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            track = TreeHelper::GetVisualChildByName(slider, L"HorizontalTemplate");
            thumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb"));
            trackWidth = track->ActualWidth;
            thumbWidth = thumb->ActualWidth;
            dragCompletedRegistration.Attach(thumb, ref new xaml_primitives::DragCompletedEventHandler(
                [dragCompletedEvent](Platform::Object^, xaml_primitives::DragCompletedEventArgs^) { dragCompletedEvent->Set(); }));
        });
        VERIFY_IS_GREATER_THAN(trackWidth, thumbWidth);
        const double clickableLength = trackWidth - thumbWidth;

        auto readValue = [&]()
        {
            double value = 0;
            RunOnUIThread([&]() { value = slider->Value; });
            LOG_OUTPUT(L"Value is %f", value);
            return value;
        };
        // The range is 0 to 1, so a snap to the default StepFrequency of 1 would give 0 or 1.
        auto verifyClickMovesTo = [&](double position)
        {
            valueChangedEvent->Reset();
            const int offsetFromCenter = static_cast<int>(std::lround(thumbWidth / 2 + position * clickableLength - trackWidth / 2));
            TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, offsetFromCenter, 0);
            valueChangedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_LESS_THAN(std::abs(readValue() - position), 0.03);
        };
        auto verifyDragFrom30PercentMovesTo70Percent = [&]()
        {
            dragCompletedEvent->Reset();
            TestServices::InputHelper->DragFromCenter(thumb, static_cast<int>(std::lround(0.4 * clickableLength)), 0, 0.5 /* velocityFactor */);
            VERIFY_IS_TRUE(dragCompletedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_LESS_THAN(std::abs(readValue() - 0.7), 0.05);
        };

        LOG_OUTPUT(L"StepFrequency=0: the Slider follows a click on the track and a drag of the thumb.");
        verifyClickMovesTo(0.3);
        verifyDragFrom30PercentMovesTo70Percent();

        LOG_OUTPUT(L"SnapsTo=Ticks without a TickFrequency: the Slider follows both as well and does not use StepFrequency.");
        RunOnUIThread([&]()
        {
            slider->SnapsTo = xaml_primitives::SliderSnapsTo::Ticks;
            slider->StepFrequency = 1;
        });
        verifyClickMovesTo(0.3);
        verifyDragFrom30PercentMovesTo70Percent();

        LOG_OUTPUT(L"StepFrequency of infinity, and so small that the number of steps overflows.");
        RunOnUIThread([&]()
        {
            slider->SnapsTo = xaml_primitives::SliderSnapsTo::StepValues;
            slider->StepFrequency = std::numeric_limits<double>::infinity();
        });
        verifyClickMovesTo(0.3);
        RunOnUIThread([&]() { slider->StepFrequency = std::numeric_limits<double>::denorm_min(); });
        verifyClickMovesTo(0.6);

        RunOnUIThread([&]() { dragCompletedRegistration.Detach(); });
    }

    void SliderIntegrationTests::VerifyThumbToolTipConverterAndFormattingOfSlider()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_primitives::Thumb^ horizontalThumb = nullptr;
        xaml_primitives::Thumb^ verticalThumb = nullptr;
        Platform::Object^ defaultToolTips[2] = {};
        Platform::Object^ convertedToolTips[2] = {};
        auto converter = ref new SliderIntegrationTestTypes::CountingToolTipConverter();

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Button x:Name="button" Content="Focus target" />
                        <Slider x:Name="slider" Width="200" Maximum="10" Value="4" />
                    </StackPanel>)"));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            horizontalThumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb"));
            verticalThumb = safe_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(slider, L"VerticalThumb"));
            defaultToolTips[0] = xaml_controls::ToolTipService::GetToolTip(horizontalThumb);
            defaultToolTips[1] = xaml_controls::ToolTipService::GetToolTip(verticalThumb);

            // The template has been applied, so this rebuilds the default ToolTips of both thumbs around the converter.
            slider->ThumbToolTipValueConverter = converter;
            convertedToolTips[0] = xaml_controls::ToolTipService::GetToolTip(horizontalThumb);
            convertedToolTips[1] = xaml_controls::ToolTipService::GetToolTip(verticalThumb);
        });
        for (int i = 0; i < 2; ++i)
        {
            VERIFY_IS_NOT_NULL(defaultToolTips[i]);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ToolTip^>(convertedToolTips[i]));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(defaultToolTips[i], convertedToolTips[i]));
        }

        auto focusSliderWithKeyboard = [&]()
        {
            ControlHelper::EnsureFocused(button);
            RunOnUIThread([&]() { slider->Focus(xaml::FocusState::Keyboard); });
            TestServices::WindowHelper->WaitForIdle();
        };
        auto setAndReadText = [&](double stepFrequency, double value)
        {
            Platform::String^ text = nullptr;
            RunOnUIThread([&]()
            {
                slider->StepFrequency = stepFrequency;
                slider->Value = value;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { text = SliderIntegrationTestTypes::GetThumbToolTipText(horizontalThumb); });
            LOG_OUTPUT(L"StepFrequency %f, Value %f: ToolTip text '%s'", stepFrequency, value, text ? text->Data() : L"<null>");
            return text;
        };

        LOG_OUTPUT(L"The keyboard thumb ToolTip shows the app converter's output.");
        focusSliderWithKeyboard();
        VERIFY_ARE_EQUAL(Platform::StringReference(L"custom:7"), setAndReadText(1, 7));
        VERIFY_ARE_EQUAL(Platform::StringReference(L"custom:3"), setAndReadText(1, 3));
        int converterCalls = -1;
        RunOnUIThread([&]() { converterCalls = converter->CallCount; });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(converterCalls, 2);

        LOG_OUTPUT(L"Without a converter, the ToolTip shows as many decimals as StepFrequency has, at most 4.");
        RunOnUIThread([&]() { slider->ClearValue(xaml_controls::Slider::ThumbToolTipValueConverterProperty); });
        focusSliderWithKeyboard();
        struct FormatCase
        {
            double stepFrequency;
            double value;
            const wchar_t* expected;
        };
        const FormatCase cases[] = {
            { 1, 6.4, L"6" },
            { 0.1, 1.23456, L"1.2" },
            { 0.01, 2.34567, L"2.35" },
            { 0.001, 3.45678, L"3.457" },
            { 0.0001, 4.56789, L"4.5679" },
            { 0.00025, 5.67891, L"5.6789" },
        };
        for (const auto& formatCase : cases)
        {
            auto text = setAndReadText(formatCase.stepFrequency, formatCase.value);
            VERIFY_IS_NOT_NULL(text);
            // The formatting uses the C runtime's decimal separator; compare the digits with a '.' separator.
            std::wstring normalized(text->Data());
            std::replace(normalized.begin(), normalized.end(), L',', L'.');
            VERIFY_ARE_EQUAL(std::wstring(formatCase.expected), normalized);
        }

        // Move focus away so that the thumb ToolTip does not stay open.
        ControlHelper::EnsureFocused(button);
    }

    void SliderIntegrationTests::VerifyRetemplatedRightToLeftSlider()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

        xaml_controls::Slider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml::FrameworkElement^ defaultTemplateThumb = nullptr;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Button x:Name="button" Content="Focus target" />
                        <Slider x:Name="slider" FlowDirection="RightToLeft" Width="200" Maximum="10" Value="2" />
                    </StackPanel>)"));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            defaultTemplateThumb = TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb");

            // Both template orientations have 10px thumbs and named black/white focus visual rectangles with fractional
            // stroke thicknesses.
            slider->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                LR"(<ControlTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" TargetType="Slider">
                        <Grid x:Name="SliderContainer" Background="Transparent">
                            <Grid x:Name="HorizontalTemplate">
                                <Grid.ColumnDefinitions>
                                    <ColumnDefinition Width="Auto" />
                                    <ColumnDefinition Width="Auto" />
                                    <ColumnDefinition Width="*" />
                                </Grid.ColumnDefinitions>
                                <Rectangle x:Name="HorizontalDecreaseRect" Fill="Blue" Height="4" />
                                <Thumb x:Name="HorizontalThumb" Grid.Column="1" Width="10" Height="20" DataContext="{TemplateBinding Value}" />
                                <Rectangle x:Name="FocusVisualWhiteHorizontal" Grid.ColumnSpan="3" Stroke="White" StrokeThickness="2.6" />
                                <Rectangle x:Name="FocusVisualBlackHorizontal" Grid.ColumnSpan="3" Stroke="Black" StrokeThickness="1.4" />
                                <Rectangle x:Name="UnroundedRectangle" Grid.ColumnSpan="3" Stroke="Black" StrokeThickness="2.6" />
                            </Grid>
                            <Grid x:Name="VerticalTemplate" Visibility="Collapsed">
                                <Grid.RowDefinitions>
                                    <RowDefinition Height="*" />
                                    <RowDefinition Height="Auto" />
                                    <RowDefinition Height="Auto" />
                                </Grid.RowDefinitions>
                                <Rectangle x:Name="VerticalDecreaseRect" Grid.Row="2" Fill="Blue" Width="4" />
                                <Thumb x:Name="VerticalThumb" Grid.Row="1" Width="20" Height="10" DataContext="{TemplateBinding Value}" />
                                <Rectangle x:Name="FocusVisualWhiteVertical" Grid.RowSpan="3" Stroke="White" StrokeThickness="2.6" />
                                <Rectangle x:Name="FocusVisualBlackVertical" Grid.RowSpan="3" Stroke="Black" StrokeThickness="1.4" />
                            </Grid>
                        </Grid>
                    </ControlTemplate>)"));
        });
        TestServices::WindowHelper->WaitForIdle();

        bool usesNewThumb = false;
        bool newThumbHasToolTip = false;
        double strokeThicknesses[5] = {};
        RunOnUIThread([&]()
        {
            auto thumb = TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb");
            usesNewThumb = thumb != nullptr && !ControlHelper::AreSameObject(thumb, defaultTemplateThumb);
            newThumbHasToolTip = thumb != nullptr && xaml_controls::ToolTipService::GetToolTip(thumb) != nullptr;

            const wchar_t* rectangleNames[] = { L"FocusVisualWhiteHorizontal", L"FocusVisualBlackHorizontal", L"FocusVisualWhiteVertical", L"FocusVisualBlackVertical", L"UnroundedRectangle" };
            for (int i = 0; i < 5; ++i)
            {
                strokeThicknesses[i] = safe_cast<xaml_shapes::Rectangle^>(TreeHelper::GetVisualChildByName(slider, Platform::StringReference(rectangleNames[i])))->StrokeThickness;
            }
        });
        VERIFY_IS_TRUE(usesNewThumb);
        VERIFY_IS_TRUE(newThumbHasToolTip);
        LOG_OUTPUT(L"The focus visual rectangles' stroke thickness is layout-rounded when the template is applied; other rectangles keep theirs.");
        VERIFY_ARE_EQUAL(3.0, strokeThicknesses[0]);
        VERIFY_ARE_EQUAL(1.0, strokeThicknesses[1]);
        VERIFY_ARE_EQUAL(3.0, strokeThicknesses[2]);
        VERIFY_ARE_EQUAL(1.0, strokeThicknesses[3]);
        VERIFY_IS_TRUE(std::abs(strokeThicknesses[4] - 2.6) < 0.001);

        struct TrackState
        {
            double value;
            double decreaseLength;
            bool isToolTipOpen;
            wf::Rect thumbBounds;
            wf::Rect toolTipBounds;
        };
        auto readTrack = [&](bool vertical)
        {
            TrackState state = {};
            RunOnUIThread([&]()
            {
                state.value = slider->Value;
                auto decreaseRect = TreeHelper::GetVisualChildByName(slider, vertical ? L"VerticalDecreaseRect" : L"HorizontalDecreaseRect");
                state.decreaseLength = vertical ? decreaseRect->Height : decreaseRect->Width;
                auto thumb = TreeHelper::GetVisualChildByName(slider, vertical ? L"VerticalThumb" : L"HorizontalThumb");
                auto toolTip = safe_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(thumb));
                state.isToolTipOpen = toolTip->IsOpen;
                state.thumbBounds = ControlHelper::GetBounds(thumb);
                if (state.isToolTipOpen)
                {
                    state.toolTipBounds = ControlHelper::GetBounds(toolTip);
                }
            });
            LOG_OUTPUT(L"Value %f, decrease length %f, thumb (%f, %f, %f, %f), ToolTip open %d (%f, %f, %f, %f)", state.value, state.decreaseLength,
                state.thumbBounds.X, state.thumbBounds.Y, state.thumbBounds.Width, state.thumbBounds.Height, state.isToolTipOpen,
                state.toolTipBounds.X, state.toolTipBounds.Y, state.toolTipBounds.Width, state.toolTipBounds.Height);
            return state;
        };
        auto pressAndRead = [&](std::function<void()> press, bool vertical)
        {
            press();
            TestServices::WindowHelper->WaitForIdle();
            return readTrack(vertical);
        };
        // The keyboard ToolTip is docked to the thumb's new position: centered on it along the track and next to it
        // across the track (less than a thumb width away).
        auto verifyToolTipDockedToThumb = [](const TrackState& state, bool vertical)
        {
            VERIFY_IS_TRUE(state.isToolTipOpen);
            const wf::Rect& thumb = state.thumbBounds;
            const wf::Rect& toolTip = state.toolTipBounds;
            if (vertical)
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs((toolTip.Y + toolTip.Height / 2) - (thumb.Y + thumb.Height / 2)), 2.0f);
                const float gap = (toolTip.X >= thumb.X + thumb.Width) ? toolTip.X - (thumb.X + thumb.Width) : thumb.X - (toolTip.X + toolTip.Width);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(gap, 0.0f);
                VERIFY_IS_LESS_THAN(gap, thumb.Width);
            }
            else
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs((toolTip.X + toolTip.Width / 2) - (thumb.X + thumb.Width / 2)), 2.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(toolTip.Y + toolTip.Height, thumb.Y);
                VERIFY_IS_LESS_THAN(thumb.Y - (toolTip.Y + toolTip.Height), thumb.Height);
            }
        };

        // The decrease rectangle covers Value / Maximum of the 190px the 10px thumb leaves on the 200px track.
        auto state = readTrack(false);
        VERIFY_ARE_EQUAL(38.0, state.decreaseLength);

        RunOnUIThread([&]() { slider->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Right-to-left: the Left key increases the value and the Right key decreases it.");
        state = pressAndRead([]() { TestServices::KeyboardHelper->Left(); }, false);
        VERIFY_ARE_EQUAL(3.0, state.value);
        VERIFY_ARE_EQUAL(57.0, state.decreaseLength);
        verifyToolTipDockedToThumb(state, false);
        state = pressAndRead([]() { TestServices::KeyboardHelper->Right(); }, false);
        VERIFY_ARE_EQUAL(2.0, state.value);
        VERIFY_ARE_EQUAL(38.0, state.decreaseLength);
        verifyToolTipDockedToThumb(state, false);

        LOG_OUTPUT(L"Vertical right-to-left Slider.");
        RunOnUIThread([&]()
        {
            slider->Orientation = xaml_controls::Orientation::Vertical;
            slider->Height = 200;
        });
        TestServices::WindowHelper->WaitForIdle();
        state = readTrack(true);
        VERIFY_ARE_EQUAL(38.0, state.decreaseLength);

        // Give keyboard focus again so that the vertical thumb's ToolTip opens.
        ControlHelper::EnsureFocused(button);
        RunOnUIThread([&]() { slider->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        state = pressAndRead([]() { TestServices::KeyboardHelper->Up(); }, true);
        VERIFY_ARE_EQUAL(3.0, state.value);
        VERIFY_ARE_EQUAL(57.0, state.decreaseLength);
        verifyToolTipDockedToThumb(state, true);

        LOG_OUTPUT(L"Right-to-left vertical: the Left key is mirrored too and increases the value.");
        state = pressAndRead([]() { TestServices::KeyboardHelper->Left(); }, true);
        VERIFY_ARE_EQUAL(4.0, state.value);
        VERIFY_ARE_EQUAL(76.0, state.decreaseLength);
        verifyToolTipDockedToThumb(state, true);

        // Move focus away so that the thumb ToolTip does not stay open.
        ControlHelper::EnsureFocused(button);
    }

    namespace
    {
        std::vector<double> GetTickBarChildOffsets(xaml::FrameworkElement^ tickBar, bool vertical)
        {
            std::vector<double> offsets;
            const int count = xaml_media::VisualTreeHelper::GetChildrenCount(tickBar);
            offsets.reserve(count);
            for (int i = 0; i < count; ++i)
            {
                auto child = safe_cast<xaml::UIElement^>(xaml_media::VisualTreeHelper::GetChild(tickBar, i));
                auto transform = child->TransformToVisual(tickBar);
                auto pt = transform->TransformPoint(wf::Point(0, 0));
                offsets.push_back(vertical ? pt.Y : pt.X);
            }
            return offsets;
        }
    }

    void SliderIntegrationTests::VerifyTicksPropertyRenderingAndXamlParsing()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Minimum="0" Maximum="10" TickPlacement="BottomRight" TickFrequency="5" Ticks="0, 2, 7, 10" />
                    </StackPanel>)"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        unsigned int ticksCount = 0;
        std::vector<double> offsets;
        double tickBarWidth = 0;
        double thumbWidth = 0;
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(slider->Ticks);
            ticksCount = slider->Ticks->Size;
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
            auto thumb = TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb");
            VERIFY_IS_NOT_NULL(tickBar);
            VERIFY_IS_NOT_NULL(thumb);
            tickBarWidth = tickBar->ActualWidth;
            thumbWidth = thumb->ActualWidth;
            offsets = GetTickBarChildOffsets(tickBar, false);
        });

        VERIFY_ARE_EQUAL(4u, ticksCount);
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(offsets.size()));
        const double visualRange = tickBarWidth - thumbWidth;
        VERIFY_IS_GREATER_THAN(visualRange, 0.0);

        const double expectedRatios[] = { 0.0, 0.2, 0.7, 1.0 };
        const double baseOffset = offsets[0];
        for (size_t i = 0; i < 4; ++i)
        {
            const double expected = baseOffset + expectedRatios[i] * visualRange;
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(offsets[i] - expected), 2.0);
        }

        LOG_OUTPUT(L"Ticks renders even when TickFrequency is 0.");
        RunOnUIThread([&]() { slider->TickFrequency = 0; });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
            offsets = GetTickBarChildOffsets(tickBar, false);
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(offsets.size()));

        LOG_OUTPUT(L"Fallback to TickFrequency when Ticks is null or empty.");
        RunOnUIThread([&]()
        {
            slider->TickFrequency = 5;
            slider->Ticks = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
            offsets = GetTickBarChildOffsets(tickBar, false);
        });
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(offsets.size()));

        RunOnUIThread([&]()
        {
            slider->Ticks = ref new xaml_media::DoubleCollection();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
            offsets = GetTickBarChildOffsets(tickBar, false);
        });
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(offsets.size()));
    }

    void SliderIntegrationTests::VerifyTicksPropertyDynamicCollectionChanges()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml_media::DoubleCollection^ ticks = nullptr;

        RunOnUIThread([&]()
        {
            slider = ref new xaml_controls::Slider();
            slider->Width = 300;
            slider->Minimum = 0;
            slider->Maximum = 10;
            slider->TickPlacement = xaml_primitives::TickPlacement::BottomRight;
            slider->TickFrequency = 5;

            ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(0.0);
            ticks->Append(5.0);
            ticks->Append(10.0);
            slider->Ticks = ticks;

            auto rootPanel = ref new xaml_controls::StackPanel();
            rootPanel->HorizontalAlignment = xaml::HorizontalAlignment::Center;
            rootPanel->VerticalAlignment = xaml::VerticalAlignment::Center;
            rootPanel->Children->Append(slider);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto readOffsets = [&]()
        {
            std::vector<double> result;
            RunOnUIThread([&]()
            {
                auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
                result = GetTickBarChildOffsets(tickBar, false);
            });
            return result;
        };

        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(readOffsets().size()));

        LOG_OUTPUT(L"Append invalidates TickBar arrange.");
        RunOnUIThread([&]() { ticks->Append(2.0); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(readOffsets().size()));

        LOG_OUTPUT(L"InsertAt invalidates TickBar arrange.");
        RunOnUIThread([&]() { ticks->InsertAt(1, 8.0); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(5u, static_cast<unsigned int>(readOffsets().size()));

        LOG_OUTPUT(L"RemoveAt invalidates TickBar arrange.");
        RunOnUIThread([&]() { ticks->RemoveAt(0); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(readOffsets().size()));

        LOG_OUTPUT(L"SetAt invalidates TickBar arrange.");
        auto beforeSetAt = readOffsets();
        RunOnUIThread([&]() { ticks->SetAt(0, 1.0); });
        TestServices::WindowHelper->WaitForIdle();
        auto afterSetAt = readOffsets();
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(afterSetAt.size()));
        VERIFY_IS_GREATER_THAN(std::abs(afterSetAt[0] - beforeSetAt[0]), 5.0);

        LOG_OUTPUT(L"Clear falls back to TickFrequency (3 ticks for 0..10 step 5).");
        RunOnUIThread([&]() { ticks->Clear(); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(readOffsets().size()));

        LOG_OUTPUT(L"ReplaceAll invalidates TickBar arrange.");
        RunOnUIThread([&]()
        {
            double values[] = { 3.0, 9.0 };
            auto replacement = ref new Platform::Array<double>(values, 2);
            ticks->ReplaceAll(replacement);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(readOffsets().size()));
    }

    void SliderIntegrationTests::VerifyTicksPropertyOrientationReversedAndEdgeCases()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        RunOnUIThread([&]()
        {
            slider = ref new xaml_controls::Slider();
            slider->Width = 300;
            slider->Minimum = 0;
            slider->Maximum = 10;
            slider->TickPlacement = xaml_primitives::TickPlacement::BottomRight;
            slider->TickFrequency = 5;
            slider->IsDirectionReversed = true;

            auto ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(0.0);
            ticks->Append(2.0);
            ticks->Append(7.0);
            ticks->Append(10.0);
            slider->Ticks = ticks;

            auto rootPanel = ref new xaml_controls::StackPanel();
            rootPanel->HorizontalAlignment = xaml::HorizontalAlignment::Center;
            rootPanel->VerticalAlignment = xaml::VerticalAlignment::Center;
            rootPanel->Children->Append(slider);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Horizontal reversed: tick 0 is at the right end, tick 10 is at the left end.");
        std::vector<double> offsets;
        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
            offsets = GetTickBarChildOffsets(tickBar, false);
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(offsets.size()));
        VERIFY_IS_GREATER_THAN(offsets[0], offsets[1]);
        VERIFY_IS_GREATER_THAN(offsets[1], offsets[2]);
        VERIFY_IS_GREATER_THAN(offsets[2], offsets[3]);
        // Gap between 2 and 7 (0.5) should be larger than gap between 0 and 2 (0.2).
        VERIFY_IS_GREATER_THAN(offsets[1] - offsets[2], offsets[0] - offsets[1]);

        LOG_OUTPUT(L"Vertical normal: tick 0 is at the bottom (larger Y), tick 10 is at the top (smaller Y).");
        RunOnUIThread([&]()
        {
            slider->IsDirectionReversed = false;
            slider->Orientation = xaml_controls::Orientation::Vertical;
            slider->Width = std::numeric_limits<double>::quiet_NaN();
            slider->Height = 300;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"RightTickBar");
            offsets = GetTickBarChildOffsets(tickBar, true);
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(offsets.size()));
        VERIFY_IS_GREATER_THAN(offsets[0], offsets[1]);
        VERIFY_IS_GREATER_THAN(offsets[1], offsets[2]);
        VERIFY_IS_GREATER_THAN(offsets[2], offsets[3]);

        LOG_OUTPUT(L"Vertical reversed: tick 0 is at the top (smaller Y), tick 10 is at the bottom (larger Y).");
        RunOnUIThread([&]() { slider->IsDirectionReversed = true; });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"RightTickBar");
            offsets = GetTickBarChildOffsets(tickBar, true);
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(offsets.size()));
        VERIFY_IS_LESS_THAN(offsets[0], offsets[1]);
        VERIFY_IS_LESS_THAN(offsets[1], offsets[2]);
        VERIFY_IS_LESS_THAN(offsets[2], offsets[3]);

        LOG_OUTPUT(L"Unsorted, duplicate, out-of-range, and NaN ticks are filtered and sorted.");
        RunOnUIThread([&]()
        {
            auto ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(15.0);
            ticks->Append(std::numeric_limits<double>::quiet_NaN());
            ticks->Append(7.0);
            ticks->Append(-3.0);
            ticks->Append(2.0);
            ticks->Append(7.0);
            ticks->Append(0.0);
            slider->Ticks = ticks;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"RightTickBar");
            offsets = GetTickBarChildOffsets(tickBar, true);
        });
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(offsets.size()));
        VERIFY_IS_LESS_THAN(offsets[0], offsets[1]);
        VERIFY_IS_LESS_THAN(offsets[1], offsets[2]);

        LOG_OUTPUT(L"Non-empty Ticks with no valid in-range values renders 0 ticks.");
        RunOnUIThread([&]()
        {
            auto ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(-5.0);
            ticks->Append(std::numeric_limits<double>::quiet_NaN());
            ticks->Append(20.0);
            slider->Ticks = ticks;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto tickBar = TreeHelper::GetVisualChildByName(slider, L"RightTickBar");
            offsets = GetTickBarChildOffsets(tickBar, true);
        });
        VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(offsets.size()));
    }

    void SliderIntegrationTests::VerifyTicksPropertySnappingAndKeyboardStepping()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml::FrameworkElement^ track = nullptr;
        double trackWidth = 0;
        double thumbWidth = 0;

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Minimum="0" Maximum="10" Value="0" SnapsTo="Ticks" TickFrequency="5" SmallChange="1" LargeChange="4" Ticks="0, 2, 7, 10" />
                        <Button x:Name="button" Content="Focus target" />
                    </StackPanel>)"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            track = TreeHelper::GetVisualChildByName(slider, L"HorizontalTemplate");
            auto thumb = TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb");
            trackWidth = track->ActualWidth;
            thumbWidth = thumb->ActualWidth;
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        auto readValue = [&]()
        {
            double val = -1;
            RunOnUIThread([&]() { val = slider->Value; });
            return val;
        };
        auto pressAndRead = [&](std::function<void()> press)
        {
            press();
            TestServices::WindowHelper->WaitForIdle();
            return readValue();
        };

        LOG_OUTPUT(L"Arrow keys step through irregular Ticks 0 -> 2 -> 7 -> 10 and back.");
        VERIFY_ARE_EQUAL(2.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(7.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(10.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(10.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(7.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));
        VERIFY_ARE_EQUAL(2.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));
        VERIFY_ARE_EQUAL(0.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));

        LOG_OUTPUT(L"Up/Down arrow keys also step through irregular ticks.");
        VERIFY_ARE_EQUAL(2.0, pressAndRead([]() { TestServices::KeyboardHelper->Up(); }));
        VERIFY_ARE_EQUAL(7.0, pressAndRead([]() { TestServices::KeyboardHelper->Up(); }));
        VERIFY_ARE_EQUAL(2.0, pressAndRead([]() { TestServices::KeyboardHelper->Down(); }));
        VERIFY_ARE_EQUAL(0.0, pressAndRead([]() { TestServices::KeyboardHelper->Down(); }));

        LOG_OUTPUT(L"Pointer click on track snaps to nearest irregular tick.");
        const double clickableLength = trackWidth - thumbWidth;
        const int clickAt30Pct = static_cast<int>(std::lround(thumbWidth / 2 + 0.3 * clickableLength - trackWidth / 2));
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, clickAt30Pct, 0);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2.0, readValue());

        const int clickAt60Pct = static_cast<int>(std::lround(thumbWidth / 2 + 0.6 * clickableLength - trackWidth / 2));
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, clickAt60Pct, 0);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(7.0, readValue());

        LOG_OUTPUT(L"Unsorted, out-of-range, and NaN ticks step cleanly in sorted order.");
        RunOnUIThread([&]()
        {
            auto ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(15.0);
            ticks->Append(std::numeric_limits<double>::quiet_NaN());
            ticks->Append(8.0);
            ticks->Append(-2.0);
            ticks->Append(3.0);
            slider->Ticks = ticks;
            slider->Value = 0.0;
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(3.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(8.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(3.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));

        LOG_OUTPUT(L"Fallback to TickFrequency when Ticks has no valid in-range ticks or is null.");
        RunOnUIThread([&]()
        {
            auto ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(-5.0);
            ticks->Append(std::numeric_limits<double>::quiet_NaN());
            ticks->Append(20.0);
            slider->Ticks = ticks;
            slider->Value = 0.0;
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(5.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));

        RunOnUIThread([&]()
        {
            slider->Ticks = nullptr;
            slider->Value = 0.0;
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(5.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));

        ControlHelper::EnsureFocused(button);
    }

    void SliderIntegrationTests::VerifyTicksPropertyReviewEdgeCases()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml::FrameworkElement^ track = nullptr;
        double trackWidth = 0;
        double thumbWidth = 0;

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        LOG_OUTPUT(L"1. XamlReader.Load sets Ticks before peer creation; mutating that collection updates TickBar.");
        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Slider x:Name="slider" Width="300" Minimum="0" Maximum="10" Value="0" TickPlacement="BottomRight" SnapsTo="Ticks" Ticks="2, 7" />
                        <Button x:Name="button" Content="Focus target" />
                    </StackPanel>)"));
            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto readTickCount = [&]()
        {
            unsigned int count = 0;
            RunOnUIThread([&]()
            {
                auto tickBar = TreeHelper::GetVisualChildByName(slider, L"BottomTickBar");
                count = static_cast<unsigned int>(GetTickBarChildOffsets(tickBar, false).size());
            });
            return count;
        };
        auto readValue = [&]()
        {
            double val = -1;
            RunOnUIThread([&]() { val = slider->Value; });
            return val;
        };
        auto pressAndRead = [&](std::function<void()> press)
        {
            press();
            TestServices::WindowHelper->WaitForIdle();
            return readValue();
        };

        // Only explicit ticks {2, 7} are rendered in TickBar (no extra marks for Min=0 / Max=10).
        VERIFY_ARE_EQUAL(2u, readTickCount());

        // Mutating the XamlReader-created Ticks collection updates TickBar without replacing Ticks.
        RunOnUIThread([&]() { slider->Ticks->Append(5.0); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(3u, readTickCount());

        RunOnUIThread([&]() { slider->Ticks->RemoveAt(2); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2u, readTickCount());

        LOG_OUTPUT(L"2. Minimum and Maximum remain implicit snap/step endpoints when omitted from Ticks.");
        RunOnUIThread([&]()
        {
            track = TreeHelper::GetVisualChildByName(slider, L"HorizontalTemplate");
            auto thumb = TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb");
            trackWidth = track->ActualWidth;
            thumbWidth = thumb->ActualWidth;
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(2.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(7.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(10.0, pressAndRead([]() { TestServices::KeyboardHelper->Right(); }));
        VERIFY_ARE_EQUAL(7.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));
        VERIFY_ARE_EQUAL(2.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));
        VERIFY_ARE_EQUAL(0.0, pressAndRead([]() { TestServices::KeyboardHelper->Left(); }));

        const double clickableLength = trackWidth - thumbWidth;
        const int clickNearMax = static_cast<int>(std::lround(thumbWidth / 2 + 0.95 * clickableLength - trackWidth / 2));
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, clickNearMax, 0);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(10.0, readValue());

        const int clickNearMin = static_cast<int>(std::lround(thumbWidth / 2 + 0.05 * clickableLength - trackWidth / 2));
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, clickNearMin, 0);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0.0, readValue());

        LOG_OUTPUT(L"3. Float-backed DoubleCollection precision with Maximum=0.1 and Ticks={0, 0.05, 0.1}.");
        RunOnUIThread([&]()
        {
            slider->Minimum = 0.0;
            slider->Maximum = 0.1;
            auto ticks = ref new xaml_media::DoubleCollection();
            ticks->Append(0.0);
            ticks->Append(0.05);
            ticks->Append(0.1);
            slider->Ticks = ticks;
            slider->Value = 0.05;
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(3u, readTickCount());
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(pressAndRead([]() { TestServices::KeyboardHelper->Right(); }) - 0.1), 1e-6);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(pressAndRead([]() { TestServices::KeyboardHelper->Left(); }) - 0.05), 1e-6);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(pressAndRead([]() { TestServices::KeyboardHelper->Left(); }) - 0.0), 1e-6);

        LOG_OUTPUT(L"4. Clearing Ticks with SnapsTo=Ticks and TickFrequency=0 does not produce NaN or throw.");
        RunOnUIThread([&]()
        {
            slider->Minimum = 0.0;
            slider->Maximum = 10.0;
            slider->TickFrequency = 0.0;
            slider->Value = 4.0;
            slider->Ticks->Clear();
            slider->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();

        const double valueAfterRight = pressAndRead([]() { TestServices::KeyboardHelper->Right(); });
        VERIFY_IS_FALSE(std::isnan(valueAfterRight));
        VERIFY_ARE_EQUAL(4.0, valueAfterRight);

        const int clickMid = static_cast<int>(std::lround(thumbWidth / 2 + 0.5 * clickableLength - trackWidth / 2));
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, track, clickMid, 0);
        TestServices::WindowHelper->WaitForIdle();
        const double valueAfterClick = readValue();
        VERIFY_IS_FALSE(std::isnan(valueAfterClick));
        VERIFY_IS_GREATER_THAN_OR_EQUAL(valueAfterClick, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(valueAfterClick, 10.0);

        ControlHelper::EnsureFocused(button);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Slider
