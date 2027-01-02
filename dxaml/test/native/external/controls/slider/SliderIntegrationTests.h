// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <CommonInputHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Slider {

    class SliderIntegrationTests : public WEX::TestClass<SliderIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SliderIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"1bb20c90-a558-491b-b76d-55bdb9a46911;57e0de30-efb3-4001-9ccc-b38032fd1974;bdc5c68b-03c1-4217-832c-4c09f99946f4")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(CanInstantiate)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully create a Slider.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanEnterAndLeaveLiveTree)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully add/remove a Slider from the live tree.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoesFireRangeValueChangedEvent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an event is fired whenever the value is changed")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IsRangeValueKeptBetweenMaxAndMin)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the actual value is kept between previously set max and min values.")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateUIETreeHorizontal)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the UI element tree of a Horizontal Slider in various visual states ")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateUIETreeVertical)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the UI element tree of a Vertical Slider in various visual states ")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateFootprint)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the ActualWidth and ActualHeight of Slider.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateThumbTooltip)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the slider's tooltip goes away when the property value is changed.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCanMoveSliderUsingKeyboardVertical)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a vertical slider's value changes as a response to up/down keyboard presses.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCanMoveSliderUsingKeyboardHorizontal)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Horizontal slider's value changes as a response to left/right keyboard presses.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateFireRightTappedEvent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that right tapping/clicking a slider is handled correctly.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateFocusRectangleMovesToThumbWhenEngaged)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that engaging a slider with the gamepad causes the focus rectangle to move to the thumb.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateDCompTreeWhenEngaged)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the DComp tree when sliders are engaged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE") // Move windowed popups to lifted input
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyToolTipShowAndHideForKeyboardAndGamePad)
            TEST_METHOD_PROPERTY(L"Description", L"ToolTip should show on focus with keyboard, but should only show on engagement with GamePad or Remote.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySmallRange)
            TEST_METHOD_PROPERTY(L"Description", L"Ranges <1 should have the thumb at the minimum position when Value == Minimum.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGamepadEngagementModel)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies slider obeys A confirm, B reject gamepad engagement model")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySliderLeavePointOverStateOnPointerCaptureLost)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies when dragging the thumb out of the control and release the button, Slider leave PointOver state")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop") // TODO: - Mouse input helper doesn't work on OneCore
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIsThumbToolTipEnabledProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Slider's IsThumbToolTipEnabled is ignored by the narrator")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardSteppingEdgeCasesOfSlider)
            TEST_METHOD_PROPERTY(L"Description", L"Validates Slider keyboard stepping edge cases: ClearValue(Maximum) restores 100; an arrow key on a pointer-focused Slider steps, switches FocusState to Keyboard and opens the thumb ToolTip; SnapsTo=Ticks steps by TickFrequency; Home jumps to Minimum; stepping back from a Maximum that is not a multiple of SmallChange lands on the last multiple; a key that is already handled or reaches a disabled Slider is ignored.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointerInputOnReversedTickedSlider)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse click on the track of a reversed Slider with SnapsTo=Ticks measures from the far end and snaps to the closest tick, and that dragging the thumb of that Slider only produces tick values.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop") // Mouse input
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThumbDragSnapsToTicksOfSlider)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that dragging the thumb of a Slider with SnapsTo=Ticks raises the thumb's DragDelta and snaps Value and IntermediateValue to the closest tick.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop") // Mouse input
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyArrowKeysOnSliderWithoutUsableStep)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the arrow keys leave Value as it is, also at Maximum, when the step is 0 (SnapsTo=Ticks without TickFrequency, or SmallChange=0), NaN, infinity or too small to change it, and that a subnormal step still works from 0.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointerInputOnSliderWithZeroStep)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that clicking the track and dragging the thumb move a Slider without snapping when StepFrequency is 0 or SnapsTo=Ticks has no TickFrequency, and that a click does so when StepFrequency is infinity or too small to divide by.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop") // Mouse input
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThumbToolTipConverterAndFormattingOfSlider)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that setting ThumbToolTipValueConverter after the template is applied replaces the default ToolTips of both thumbs and that the keyboard thumb ToolTip then shows the converter output, and that the default formatting shows as many decimals as StepFrequency (at most 4).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRetemplatedRightToLeftSlider)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that re-templating a Slider uses the new template parts, rounds the stroke thickness of its FocusVisual{White,Black}{Horizontal,Vertical} rectangles, and that a right-to-left Slider in both orientations steps in the mirrored direction for the Left/Right keys (Up still increases a vertical one), sizes its decrease rectangle from the value and docks the keyboard thumb ToolTip next to the moved thumb.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardThumbToolTipDoesNotCoverHeader)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the thumb ToolTip of a keyboard focused horizontal Slider with a Header opens below the thumb, clear of the Header, and moves back above the thumb once the Header is removed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardThumbToolTipStaysAboveThumbWithoutHeader)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the thumb ToolTip of a keyboard focused horizontal Slider without a Header opens above the thumb, and moves below it once a Header is added.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardThumbToolTipDoesNotCoverStretchedHeader)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Header with no desired width that is stretched across the Slider still moves the keyboard thumb ToolTip below the thumb.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardThumbToolTipDoesNotCoverHeaderWithLargeMargin)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a large SliderTopHeaderMargin does not keep the keyboard thumb ToolTip over the Header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardThumbToolTipStaysAboveThumbWithEmptyHeader)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Header that only has margins, or is an empty string, keeps the keyboard thumb ToolTip above the thumb.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardThumbToolTipStaysAboveThumbWhenNoRoomBelow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the keyboard thumb ToolTip stays above the thumb when it cannot fit below it, without changing ToolTip.Placement.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyReusedThumbToolTipIgnoresSliderHeader)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a thumb ToolTip moved to a Button below the Slider opens above the Button, ignoring the Slider Header.")
        END_TEST_METHOD()

        TEST_METHOD(MinMaxValueSetThroughMarkupWork)

    private:
        static xaml_controls::Panel^ ValidateUIETreeTestSetup(xaml_controls::Orientation orientation);

        void ValidateCanMoveSliderUsingKeyboardHelper(xaml_controls::Orientation orientation);

        void SetupEngagementTest(xaml_controls::Slider^* horizontalSlider, xaml_controls::Slider^* verticalSlider);
        void MoveDownAndEngageSlider(xaml_controls::Slider^ slider);

        // Both of these assume that the Slider has focus:
        void EngageSlider(xaml_controls::Slider^ slider, InputDevice inputDevice);
        void DisengageSlider(xaml_controls::Slider^ slider, InputDevice inputDevice);
        void CommitSlider(xaml_controls::Slider^ slider, InputDevice inputDevice);

        void VerifyNoOpenToolTips(xaml_controls::Slider^ slider);
        void VerifyToolTipOpen(xaml_controls::Slider^ slider);

        void DoVerifyToolTipShowAndHide(InputDevice inputDevice, bool isFocusEngagementEnabledOnSlider, bool toolTipShouldOnlyShowWhenEngaged);
        void VerifyKeyboardThumbToolTipAroundHeader(bool startWithHeader);
        xaml_controls::Slider^ LoadKeyboardToolTipScene(Platform::String^ sliderMarkup);
        void FocusByName(xaml_controls::Slider^ slider, Platform::String^ name);
        void FocusSliderByKeyboard(xaml_controls::Slider^ slider);
        void VerifyThumbToolTipSide(xaml_controls::Slider^ slider, bool expectBelow);
    };

} } } } } }
