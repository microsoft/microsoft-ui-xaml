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
#include <locale.h>
#include <limits>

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

    // What a user changes in the Windows settings, such as the decimal separator, applies only to the user's own regional
    // format. This returns the second locale if the first one is that format.
    const wchar_t* AvoidUserFormat(const wchar_t* locale, const wchar_t* otherLocale)
    {
        return LocaleNameToLCID(locale, 0) == GetUserDefaultLCID() ? otherLocale : locale;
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
        // The thumb ToolTip follows the regional format of the UI thread. This one always has a '.', no user can change it.
        RunOnUIThread([]() { VERIFY_IS_TRUE(!!SetThreadLocale(LOCALE_INVARIANT)); });
        return true;
    }

    bool SliderIntegrationTests::TestCleanup()
    {
        RunOnUIThread([]() { SetThreadLocale(LOCALE_USER_DEFAULT); });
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
            VERIFY_ARE_EQUAL(std::wstring(formatCase.expected), std::wstring(text->Data()));
        }

        // Move focus away so that the thumb ToolTip does not stay open.
        ControlHelper::EnsureFocused(button);
    }

    void SliderIntegrationTests::VerifyThumbToolTipUsesDecimalSeparatorOfRegionalFormat()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Button x:Name="button" Content="Focus target" />
                        <Slider x:Name="slider" Width="200" Minimum="-2000" Maximum="2000" Value="1" StepFrequency="0.5" SmallChange="0.5" />
                    </StackPanel>)"));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The ToolTip takes over the Language of the thumb when it opens, so this closes it first.
        auto openToolTip = [&](const wchar_t* regionalFormat, const wchar_t* language)
        {
            ControlHelper::EnsureFocused(button);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(!!SetThreadLocale(LocaleNameToLCID(regionalFormat, 0)), regionalFormat);
                slider->Language = ref new Platform::String(language);
                slider->Focus(xaml::FocusState::Keyboard);
            });
            TestServices::WindowHelper->WaitForIdle();
        };
        auto readToolTip = [&]()
        {
            std::wstring text;
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto thumb = TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb");
                auto toolTip = safe_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(thumb));
                auto toolTipText = SliderIntegrationTestTypes::GetThumbToolTipText(thumb);
                text = toolTipText ? toolTipText->Data() : L"<no text>";
                VERIFY_ARE_EQUAL(thumb->Language, toolTip->Language);
            });
            return text;
        };

        const wchar_t* const german = SliderIntegrationTestTypes::AvoidUserFormat(L"de-DE", L"de-AT");
        const wchar_t* const english = SliderIntegrationTestTypes::AvoidUserFormat(L"en-US", L"en-GB");
        const wchar_t* const persian = SliderIntegrationTestTypes::AvoidUserFormat(L"fa-IR", L"ps-AF");
        const wchar_t* const pashto = SliderIntegrationTestTypes::AvoidUserFormat(L"ps-AF", L"km-KH");

        LOG_OUTPUT(L"German format, steps of 0.5: the Right key moves the Slider from 1 to 1.5 and the thumb ToolTip shows it.");
        openToolTip(german, german);
        TestServices::KeyboardHelper->Right();
        const std::wstring textAfterKey = readToolTip();
        LOG_OUTPUT(L"ToolTip text '%s'", textAfterKey.c_str());

        struct SeparatorCase
        {
            const wchar_t* regionalFormat;
            const wchar_t* language;
            double stepFrequency;
            double value;
            const wchar_t* expected;
            const char* runtimeLocale = "C";
            const wchar_t* thumbLanguage = nullptr;
        };
        const SeparatorCase cases[] = {
            // An English app on a PC with German formats.
            { german, english, 0.5, -1234.5, L"-1234,5" },
            // Pashto always has its own digits: TextBlock replaces the '.' together with the digits when it draws the text.
            { german, pashto, 0.5, 1.5, L"1.5" },
            // The separator of the Persian format belongs to Persian digits.
            { persian, english, 0.5, 2.5, L"2.5" },
            { english, english, 0.5, 1.5, L"1.5" },
            { english, english, 0.5, -1234.5, L"-1234.5" },
            { english, english, 0.1, -0.04, L"0.0" },
            // An app that gives the C runtime a locale with a ','.
            { english, english, 0.5, 2.5, L"2.5", "de-DE" },
            // A thumb with a Language of its own. The last case, because the thumb keeps it.
            { german, english, 0.5, 1.5, L"1.5", "C", pashto },
        };
        // The C runtime that WinUI shares with the app. A debug build of the tests has another one.
        const auto runtimeSetLocale = reinterpret_cast<decltype(&setlocale)>(GetProcAddress(GetModuleHandleW(L"ucrtbase.dll"), "setlocale"));
        auto restoreRuntimeLocale = wil::scope_exit([runtimeSetLocale]() { runtimeSetLocale(LC_NUMERIC, "C"); });
        std::vector<std::wstring> texts;
        for (const auto& separatorCase : cases)
        {
            if (separatorCase.thumbLanguage)
            {
                RunOnUIThread([&]()
                {
                    TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb")->Language = ref new Platform::String(separatorCase.thumbLanguage);
                });
            }
            openToolTip(separatorCase.regionalFormat, separatorCase.language);
            VERIFY_IS_NOT_NULL(runtimeSetLocale(LC_NUMERIC, separatorCase.runtimeLocale));
            RunOnUIThread([&]()
            {
                slider->StepFrequency = separatorCase.stepFrequency;
                slider->Value = separatorCase.value;
            });
            texts.push_back(readToolTip());
        }

        // Move focus away before checking the texts, so that the thumb ToolTip does not stay open if a check fails.
        ControlHelper::EnsureFocused(button);

        VERIFY_ARE_EQUAL(std::wstring(L"1,5"), textAfterKey, L"The ToolTip at 1.5 in the German format");
        for (size_t i = 0; i < ARRAYSIZE(cases); ++i)
        {
            VERIFY_ARE_EQUAL(std::wstring(cases[i].expected), texts[i],
                WEX::Common::String().Format(L"Value %f, regional format %s, Language %s", cases[i].value, cases[i].regionalFormat, cases[i].language));
        }
    }

    void SliderIntegrationTests::VerifyThumbToolTipShowsVeryLargeValues()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Slider^ slider = nullptr;
        xaml_controls::Button^ button = nullptr;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <Button x:Name="button" Content="Focus target" />
                        <Slider x:Name="slider" Width="200" />
                    </StackPanel>)"));

            slider = safe_cast<xaml_controls::Slider^>(rootPanel->FindName(L"slider"));
            button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct LargeValueCase
        {
            double value;
            double stepFrequency;
            const wchar_t* start;
            size_t length;
        };
        const LargeValueCase cases[] = {
            { 1E+32, 1, L"1000000000000000", 33 },
            { 1E+26, 0.0001, L"1000000000000000", 32 }, // 27 digits, the '.' and 4 decimals
            { (std::numeric_limits<double>::max)(), 1, L"1797693134862315", 309 },
        };

        LOG_OUTPUT(L"Open the thumb ToolTip. A text that is too long for its buffer would end the process.");
        ControlHelper::EnsureFocused(button);
        RunOnUIThread([&]() { slider->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<std::wstring> texts;
        for (const auto& largeValueCase : cases)
        {
            RunOnUIThread([&]()
            {
                slider->StepFrequency = largeValueCase.stepFrequency;
                slider->Maximum = largeValueCase.value;
                slider->Value = largeValueCase.value;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto text = SliderIntegrationTestTypes::GetThumbToolTipText(TreeHelper::GetVisualChildByName(slider, L"HorizontalThumb"));
                texts.push_back(text ? text->Data() : L"<no text>");
            });
        }

        // Move focus away before checking the texts, so that the thumb ToolTip does not stay open if a check fails.
        ControlHelper::EnsureFocused(button);

        for (size_t i = 0; i < ARRAYSIZE(cases); ++i)
        {
            const std::wstring start = cases[i].start;
            const WEX::Common::String message = WEX::Common::String().Format(L"Value %g, StepFrequency %g", cases[i].value, cases[i].stepFrequency);
            VERIFY_ARE_EQUAL(start, texts[i].substr(0, start.length()), message);
            VERIFY_ARE_EQUAL(cases[i].length, texts[i].length(), message);
        }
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

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Slider
