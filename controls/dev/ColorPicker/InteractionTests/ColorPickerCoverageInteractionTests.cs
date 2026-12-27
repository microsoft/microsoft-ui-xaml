// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Threading;

using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Additional ColorPicker interaction coverage: pointer selection on every spectrum component ordering (including
    // drags outside the spectrum), large keyboard steps in a range with a single colour name and into a colour name whose
    // hue range wraps around 0, a ColorPickerSlider that is not hosted by a ColorPicker and a ColorSpectrum whose template
    // never lets it build a colour map.
    [TestClass]
    public class ColorPickerCoverageInteractionTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        // Scenario: on the (Hue, Saturation) box spectrum, press in the centre and drag the mouse far beyond the left,
        //     right, top and bottom edges; then, for (Hue, Value), (Value, Hue), (Saturation, Value), (Value, Saturation) and
        //     (Saturation, Hue), click at its own unequal x/y fractions after starting from a colour whose third component is
        //     not the default.
        // Expected: points outside the spectrum are clamped to its edge (left = exactly the lowest hue 0, right = exactly the
        //     highest hue 359, top = exactly full saturation 100, bottom = exactly zero saturation, the other axis stays where
        //     the press was; the top-left corner is exactly pure red #FF0000 and the bottom-left corner exactly white #FFFFFF,
        //     which exposes a one-pixel clamp error that the rounded HSV text boxes hide); a click selects the two displayed
        //     components at that position (hue/saturation/value fractions as the ordering dictates) and
        //     leaves the component that the spectrum does not display exactly as it was.
        // Failure means: ColorSpectrum::UpdateColorFromPoint stops clamping the pointer to the bitmap, maps a component
        //     ordering to the wrong axis, or overwrites the third (non-displayed) colour component.
        [TestMethod]
        public void VerifyColorSpectrumPointerSelectionClampsAndKeepsThirdDimension()
        {
            using (var setup = SetupColorPickerPage())
            {
                SelectTextBoxes(ColorChannels.HSV);
                ColorSpectrum colorSpectrum = new ColorSpectrum(FindElement.ById(ColorPickerTests.ColorSpectrumAutomationId));
                int width = colorSpectrum.BoundingRectangle.Width;
                int height = colorSpectrum.BoundingRectangle.Height;

                Log.Comment("(Hue, Saturation): dragging beyond the left edge selects the lowest hue.");
                setup.ExecuteAndWaitForColorChange(() => InputHelper.MouseDragDistance(colorSpectrum, width, Direction.West, 1500));
                Wait.ForIdle();
                int[] hsv = GetHsvTextBoxValues();
                Verify.AreEqual(0, hsv[0], "Hue after dragging past the left edge is exactly the lowest hue: " + hsv[0]);
                Verify.IsLessThanOrEqual(Math.Abs(hsv[1] - 50), 3, "Saturation stays at the vertical centre: " + hsv[1]);
                Verify.AreEqual(100, hsv[2], "Value is not displayed by the spectrum and must not change.");

                Log.Comment("(Hue, Saturation): dragging beyond the right edge selects the highest hue.");
                setup.ExecuteAndWaitForColorChange(() => InputHelper.MouseDragDistance(colorSpectrum, width, Direction.East, 1500));
                Wait.ForIdle();
                hsv = GetHsvTextBoxValues();
                Verify.AreEqual(359, hsv[0], "Hue after dragging past the right edge is exactly the highest hue: " + hsv[0]);
                Verify.IsLessThanOrEqual(Math.Abs(hsv[1] - 50), 3, "Saturation stays at the vertical centre: " + hsv[1]);
                Verify.AreEqual(100, hsv[2], "Value is not displayed by the spectrum and must not change.");

                Log.Comment("(Hue, Saturation): dragging beyond the top edge selects full saturation.");
                setup.ExecuteAndWaitForColorChange(() => InputHelper.MouseDragDistance(colorSpectrum, height, Direction.North, 1500));
                Wait.ForIdle();
                hsv = GetHsvTextBoxValues();
                Verify.IsLessThanOrEqual(Math.Abs(hsv[0] - 180), 4, "Hue stays at the horizontal centre: " + hsv[0]);
                Verify.AreEqual(100, hsv[1], "Saturation after dragging past the top edge is exactly full: " + hsv[1]);
                Verify.AreEqual(100, hsv[2]);

                Log.Comment("(Hue, Saturation): dragging beyond the bottom edge selects zero saturation.");
                setup.ExecuteAndWaitForColorChange(() => InputHelper.MouseDragDistance(colorSpectrum, height, Direction.South, 1500));
                Wait.ForIdle();
                hsv = GetHsvTextBoxValues();
                Verify.IsLessThanOrEqual(Math.Abs(hsv[0] - 180), 4, "Hue stays at the horizontal centre: " + hsv[0]);
                Verify.AreEqual(0, hsv[1], "Saturation after dragging past the bottom edge is exactly zero: " + hsv[1]);
                Verify.AreEqual(100, hsv[2]);

                // The integer HSV text boxes hide a one-pixel clamp error (about 0.3% saturation), so check the exact colour at
                // the corners. The expected colours are the HSV->RGB conversion of the corner values: hue 0, saturation 100,
                // value 100 is pure red #FF0000; saturation 0, value 100 is white #FFFFFF whatever the hue.
                Log.Comment("(Hue, Saturation): dragging beyond the top-left corner selects exactly pure red.");
                setup.ExecuteAndWaitForColorChange(() => InputHelper.MouseDragDistance(colorSpectrum, width * 2, Direction.NorthWest, 1500));
                Wait.ForIdle();
                VerifyHsvTextBoxes(0, 100, 100);
                Verify.AreEqual("#FF0000", GetHexText().ToUpperInvariant(), "The top-left corner is pure red.");

                Log.Comment("(Hue, Saturation): dragging beyond the bottom-left corner selects exactly white.");
                setup.ExecuteAndWaitForColorChange(() => InputHelper.MouseDragDistance(colorSpectrum, width * 2, Direction.SouthWest, 1500));
                Wait.ForIdle();
                VerifyHsvTextBoxes(0, 0, 100);
                Verify.AreEqual("#FFFFFF", GetHexText().ToUpperInvariant(), "The bottom-left corner is white.");

                // Each ordering is clicked at its own, unequal x/y fractions so that a swapped axis gives a different colour.
                // Expected values follow from the spectrum's documented axes: hue grows to the right (0..359), value is
                // highest at the top, saturation at the top for (Hue, Saturation) and at the left/bottom otherwise, and the
                // start colour fixes the component that the ordering does not display.
                var orderings = new[]
                {
                    // (Hue, Value): x -> hue, y -> value (top = 100).
                    new { Id = "ColorSpectrumComponentsHueValue", Start = new[] { 255, 128, 128 }, X = 0.20, Y = 0.70, Hue = 72, Saturation = 50, Value = 30 },
                    // (Value, Hue): x -> value (left = 100), y -> hue (top = 0).
                    new { Id = "ColorSpectrumComponentsValueHue", Start = new[] { 255, 128, 128 }, X = 0.30, Y = 0.80, Hue = 287, Saturation = 50, Value = 70 },
                    // (Saturation, Value): x -> saturation, y -> value (top = 100).
                    new { Id = "ColorSpectrumComponentsSaturationValue", Start = new[] { 0, 0, 255 }, X = 0.60, Y = 0.20, Hue = 240, Saturation = 60, Value = 80 },
                    // (Value, Saturation): x -> value (left = 100), y -> saturation (top = 0).
                    new { Id = "ColorSpectrumComponentsValueSaturation", Start = new[] { 0, 0, 255 }, X = 0.15, Y = 0.65, Hue = 240, Saturation = 65, Value = 85 },
                    // (Saturation, Hue): x -> saturation (left = 100), y -> hue (top = 0); the start colour's value (50) is kept.
                    new { Id = "ColorSpectrumComponentsSaturationHue", Start = new[] { 128, 64, 64 }, X = 0.25, Y = 0.40, Hue = 144, Saturation = 75, Value = 50 },
                };

                foreach (var ordering in orderings)
                {
                    Log.Comment("Components {0}.", ordering.Id);
                    WaitForColorSpectrumReload(() => new ComboBox(FindElement.ById("ColorSpectrumComponentsComboBox")).SelectItemById(ordering.Id));
                    SetColorSpectrumColor(ordering.Start[0], ordering.Start[1], ordering.Start[2]);

                    double x = ordering.X * (width - 1);
                    double y = ordering.Y * (height - 1);
                    setup.ExecuteAndWaitForColorChange(() => InputHelper.LeftClick(colorSpectrum, x, y));
                    Wait.ForIdle();

                    hsv = GetHsvTextBoxValues();
                    Log.Comment("HSV after the click: ({0}, {1}, {2}).", hsv[0], hsv[1], hsv[2]);
                    Verify.IsLessThanOrEqual(Math.Abs(hsv[0] - ordering.Hue), 4, ordering.Id + " hue " + hsv[0] + " expected about " + ordering.Hue);
                    Verify.IsLessThanOrEqual(Math.Abs(hsv[1] - ordering.Saturation), 4, ordering.Id + " saturation " + hsv[1] + " expected about " + ordering.Saturation);
                    Verify.IsLessThanOrEqual(Math.Abs(hsv[2] - ordering.Value), 4, ordering.Id + " value " + hsv[2] + " expected about " + ordering.Value);
                }
            }
        }

        // Scenario: restrict the (Hue, Value) spectrum's value range to 0-3% (every colour in it is a dark near-black with
        //     one display name), select a colour inside it (value 1%) and press Ctrl+Up on the spectrum.
        // Expected: there is no other colour name to step to, so the search wraps around the whole range and stops: the
        //     value stays inside the allowed range and is not reset to the minimum (1-3%); hue and saturation are untouched;
        //     the control does not hang.
        // Failure means: ColorHelpers FindNextNamedColor no longer stops when it has wrapped around the whole range
        //     without meeting a different colour name (it would loop forever, leave the range or fall back to the minimum).
        [TestMethod]
        public void VerifyLargeStepWithUniformColorNameRangeStaysInRange()
        {
            using (var setup = SetupColorPickerPage())
            {
                SelectTextBoxes(ColorChannels.HSV);

                WaitForColorSpectrumReload(() => new ComboBox(FindElement.ById("ColorSpectrumComponentsComboBox")).SelectItemById("ColorSpectrumComponentsHueValue"));
                SetMaxValue(3);
                SetColorSpectrumColor(3, 0, 0);
                VerifyHsvTextBoxes(0, 100, 1);

                FindElement.ById(ColorPickerTests.ColorSpectrumAutomationId).SetFocus();
                Wait.ForIdle();

                Log.Comment("Ctrl+Up on the Value axis: no other colour name exists in 0-3%, so the step must stay in range.");
                KeyboardHelper.PressKey(Key.Up, ModifierKey.Control, 1);
                Wait.ForIdle();

                int[] hsv = GetHsvTextBoxValues();
                Log.Comment("HSV after Ctrl+Up: ({0}, {1}, {2}).", hsv[0], hsv[1], hsv[2]);
                Verify.IsTrue(hsv[2] >= 1 && hsv[2] <= 3, "Value after Ctrl+Up in the single-name range 0-3% stays in the range and is not reset to the minimum 0: " + hsv[2]);
                Verify.AreEqual(0, hsv[0], "Hue is not on the changed axis.");
                Verify.AreEqual(100, hsv[1], "Saturation is not displayed by the spectrum and must not change.");
            }
        }

        // Scenario: on a page with a ColorPickerSlider outside any ColorPicker, focus the slider and press Right.
        // Expected: the standalone slider has no colour to step: Right neither changes its value (100) nor is consumed
        //     by it (the key reaches the page unhandled).
        // Failure means: ColorPickerSlider::OnKeyDown assumes a parent ColorPicker (a null parent would crash the key
        //     handler) or consumes/moves a slider that has no colour context.
        [TestMethod]
        public void VerifyStandaloneColorPickerSliderIgnoresArrowKeys()
        {
            using (var setup = new TestSetupHelper("ColorPickerSliderCoverage Tests"))
            {
                TextBlock valueText = new TextBlock(FindElement.ById("SliderValueText"));
                TextBlock keyText = new TextBlock(FindElement.ById("LastRightKeyText"));
                Verify.AreEqual("Value: 100", valueText.DocumentText);

                FindElement.ById("StandaloneSlider").SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Right);
                Wait.ForIdle();
                Verify.AreEqual("Value: 100", valueText.DocumentText, "Right must not change a slider that has no ColorPicker.");
                Verify.AreEqual("Right handled=False", keyText.DocumentText, "The slider does not consume the key without a ColorPicker.");
            }
        }

        // Scenario: with a UI Automation property-changed listener registered, the page creates a brand-new ColorPicker,
        //     collapses its third-dimension slider and changes the slider's value from code in the same handler.
        // Expected: a collapsed element has no automation peer (FromElement returns null), a property-changed listener
        //     exists at that moment (the page reports it), the change is applied (40) and the slider's value-changed
        //     handler tolerates the missing peer (no crash): "peer=none;listener=True;value=40".
        // Failure means: ColorPickerSlider::OnValueChangedEvent dereferences the automation peer without checking that
        //     one exists (a ColorPicker-hosted slider that is collapsed would crash), or the listener was not active so the
        //     peer check was never reached.
        [TestMethod]
        public void VerifyColorPickerSliderValueChangeWithListenerButNoPeerIsTolerated()
        {
            using (var setup = new TestSetupHelper("ColorPickerSliderCoverage Tests"))
            {
                Button listenerTarget = new Button(FindElement.ById("ListenerTargetButton"));
                Button nudgeButton = new Button(FindElement.ById("NudgeNewParentedSliderButton"));
                TextBlock resultText = new TextBlock(FindElement.ById("ParentedSliderResultText"));
                Verify.AreEqual("none", resultText.DocumentText);

                using (var waiter = new PropertyChangedEventWaiter(listenerTarget, Scope.Element, UIProperty.Get("Name")))
                {
                    nudgeButton.Invoke();
                    Wait.ForIdle();
                }

                Verify.AreEqual("peer=none;listener=True;value=40", resultText.DocumentText,
                    "The collapsed slider must have had no peer, an automation listener must have been active, and the change must have been applied.");
            }
        }

        // Scenario: a ColorSpectrum whose template has only LayoutRoot and InputTarget (none of the spectrum shapes), so it
        //     never builds its colour map. Click its input target, then press Right.
        // Expected: the press reaches the spectrum (the press handler gives it keyboard focus) but selects no colour: no
        //     ColorChanged, the colour stays pure blue #FF0000FF. Right then steps the hue from 240 to 241 (#FF0400FF,
        //     exactly one ColorChanged), which shows that the control is live and only the pointer selection was skipped.
        // Failure means: ColorSpectrum::UpdateColorFromPoint no longer ignores pointer input that arrives while there is no
        //     colour map (it would index the empty map: crash or an arbitrary colour).
        [TestMethod]
        public void VerifyColorSpectrumWithoutColorMapIgnoresPointerPress()
        {
            using (var setup = new TestSetupHelper("ColorPickerSliderCoverage Tests"))
            {
                UIObject spectrum = FindElement.ById("MapLessSpectrum");
                TextBlock resultText = new TextBlock(FindElement.ById("MapLessSpectrumText"));
                Verify.AreEqual("changes=0;color=#FF0000FF", resultText.DocumentText, "Initial colour of the spectrum without a colour map.");
                Verify.IsFalse(spectrum.HasKeyboardFocus, "The spectrum is not focused before the click.");

                InputHelper.LeftClick(spectrum);
                Wait.ForIdle();

                Verify.IsTrue(spectrum.HasKeyboardFocus, "The press reached the spectrum's input target (its press handler focuses the spectrum).");
                Verify.AreEqual("changes=0;color=#FF0000FF", resultText.DocumentText, "A press without a colour map must not select a colour.");

                KeyboardHelper.PressKey(Key.Right);
                Wait.ForIdle();

                Verify.AreEqual("changes=1;color=#FF0400FF", resultText.DocumentText, "Right steps the hue of the focused spectrum from 240 to 241.");
            }
        }

        // Scenario: at saturation and value 40%, the page finds with the spectrum's own colour names (its colour-name tooltip)
        //     the colour name of hue 0 and how far it extends: hues upper..359 and 0..lower (one range that wraps around 0).
        //     It selects the hue just before that range (upper - 1). Focus the (Hue, Saturation) spectrum and press Ctrl+Right.
        // Expected: a large step selects the middle of the next colour name's hue range. That range has (360 - upper) +
        //     (lower + 1) hues; when its part above 0 is the longer one (checked as a precondition) its middle lies past
        //     359 and wraps to upper + length / 2 - 360 (within 2 hues: the step works in whole hues), which is inside
        //     0..lower and has the wrapped colour name. Saturation and value stay 40%. Ctrl+Left then steps back out of that
        //     range, across 0, to the previous colour name: a hue between lower and upper with a different name.
        // Failure means: ColorHelpers FindNextNamedColor no longer brings a middle that lies past the maximum hue back into
        //     the 0..359 range (it would select a hue above 359), no longer finds the middle of a range that wraps around 0,
        //     or stops a large step before it reaches a different colour name.
        [TestMethod]
        public void VerifyLargeHueStepIntoRangeWrappingZeroSelectsItsMiddle()
        {
            using (var setup = new TestSetupHelper("ColorPickerSliderCoverage Tests"))
            {
                new Button(FindElement.ById("PrepareWrapScenarioButton")).Invoke();
                Wait.ForIdle();

                string scenario = new TextBlock(FindElement.ById("WrapScenarioText")).DocumentText;
                Log.Comment("Scenario: " + scenario);
                var scenarioValues = ParseKeyValues(scenario);
                Verify.IsTrue(scenarioValues.ContainsKey("upper") && scenarioValues.ContainsKey("lower") && scenarioValues.ContainsKey("name"), "The page must report the wrapped colour name and its range: " + scenario);
                if (!scenarioValues.ContainsKey("upper") || !scenarioValues.ContainsKey("lower") || !scenarioValues.ContainsKey("name"))
                {
                    return;
                }

                string wrapName = scenarioValues["name"];
                int upper = int.Parse(scenarioValues["upper"], CultureInfo.InvariantCulture);
                int lower = int.Parse(scenarioValues["lower"], CultureInfo.InvariantCulture);
                int partBelow360 = 360 - upper;
                int partAbove0 = lower + 1;
                Verify.AreNotEqual("?", wrapName, "The spectrum must show a colour name.");
                Verify.IsTrue(upper <= 359 && upper > lower, "The colour name of hue 0 must also cover the hues just below 360: " + scenario);
                Verify.IsTrue(partAbove0 > partBelow360 + 2, "Precondition: the part of the wrapped range above 0 (" + partAbove0 + " hues) is longer than the part below 360 (" + partBelow360 + " hues).");

                TextBlock resultText = new TextBlock(FindElement.ById("WrapResultText"));
                Verify.AreEqual("none", resultText.DocumentText);

                FindElement.ById("WrapSpectrum").SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Right, ModifierKey.Control, 1);
                Wait.ForIdle();

                string result = resultText.DocumentText;
                Log.Comment("Result: " + result);
                var resultValues = ParseKeyValues(result);
                Verify.IsTrue(resultValues.ContainsKey("hue"), "Ctrl+Right must change the colour: " + result);
                if (!resultValues.ContainsKey("hue"))
                {
                    return;
                }

                int hue = int.Parse(resultValues["hue"], CultureInfo.InvariantCulture);
                int expectedHue = upper + (partBelow360 + partAbove0) / 2 - 360;
                Verify.IsLessThanOrEqual(Math.Abs(hue - expectedHue), 2, "The hue is the middle of the wrapped range, about " + expectedHue + ": " + hue);
                Verify.IsTrue(hue >= 0 && hue <= lower, "The middle wraps into the part of the range above 0 (0.." + lower + "): " + hue);
                Verify.AreEqual(wrapName, resultValues["name"], "The selected colour has the wrapped colour name.");
                Verify.AreEqual("40", resultValues["saturation"], "Saturation is not on the stepped axis.");
                Verify.AreEqual("40", resultValues["value"], "Value is not displayed by a (Hue, Saturation) spectrum.");

                Log.Comment("Ctrl+Left steps back out of the wrapped range, across 0, to the previous colour name.");
                KeyboardHelper.PressKey(Key.Left, ModifierKey.Control, 1);
                Wait.ForIdle();

                result = resultText.DocumentText;
                Log.Comment("Result: " + result);
                resultValues = ParseKeyValues(result);
                Verify.IsTrue(resultValues.ContainsKey("hue") && resultValues.ContainsKey("name"), "Ctrl+Left must report the new colour: " + result);
                if (!resultValues.ContainsKey("hue") || !resultValues.ContainsKey("name"))
                {
                    return;
                }

                hue = int.Parse(resultValues["hue"], CultureInfo.InvariantCulture);
                Verify.AreNotEqual(wrapName, resultValues["name"], "Ctrl+Left selects the previous colour name, not another colour of the wrapped range.");
                Verify.IsTrue(hue > lower && hue < upper, "The previous colour name lies outside the wrapped range " + upper + "..359, 0.." + lower + ": " + hue);
                Verify.AreEqual("40", resultValues["saturation"], "Saturation is not on the stepped axis.");
            }
        }

        // Parses "key=value;key=value" texts that the test pages report.
        private static Dictionary<string, string> ParseKeyValues(string text)
        {
            var values = new Dictionary<string, string>();
            foreach (string pair in text.Split(';'))
            {
                int separator = pair.IndexOf('=');
                if (separator > 0)
                {
                    values[pair.Substring(0, separator)] = pair.Substring(separator + 1);
                }
            }

            return values;
        }

        private static ColorPickerTests.ColorPickerTestSetupHelper SetupColorPickerPage()
        {
            var setup = new ColorPickerTests.ColorPickerTestSetupHelper("ColorPicker Tests");

            // The spectrum is built asynchronously and cannot be used before; the test page checks a box whenever
            // SpectrumRectangle.Fill changes.
            Log.Comment("Wait until the color spectrum image has loaded.");
            CheckBox cb = new CheckBox(FindElement.ById("ColorSpectrumLoadedCheckBox"));
            using (var waiter = cb.GetToggledWaiter())
            {
                if (cb.ToggleState != ToggleState.On)
                {
                    waiter.Wait();
                }
            }

            SetCheckBox("AlphaEnabledCheckBox", false);
            SetCheckBox("MoreButtonVisibleCheckBox", false);

            setup.StartTrackingColorChanges();
            Wait.ForIdle();
            return setup;
        }

        private static void SetCheckBox(string automationId, bool isChecked)
        {
            CheckBox checkBox = new CheckBox(FindElement.ById(automationId));
            if (isChecked && checkBox.ToggleState != ToggleState.On || !isChecked && checkBox.ToggleState != ToggleState.Off)
            {
                checkBox.Toggle();
                Wait.ForIdle();
            }
        }

        private static void SelectTextBoxes(ColorChannels channels)
        {
            if (ColorPickerTests.GetCurrentlySelectedChannels() != channels)
            {
                new ComboBox(FindElement.ById(ColorPickerTests.ColorRepresentationComboBoxAutomationId)).SelectItemById(
                    channels == ColorChannels.RGB ? ColorPickerTests.RGBComboBoxItemAutomationId : ColorPickerTests.HSVComboBoxItemAutomationId);
            }
        }

        private static int[] GetHsvTextBoxValues()
        {
            return new[]
            {
                int.Parse(new Edit(FindElement.ById(ColorPickerTests.HueTextBoxAutomationId)).Value),
                int.Parse(new Edit(FindElement.ById(ColorPickerTests.SaturationTextBoxAutomationId)).Value),
                int.Parse(new Edit(FindElement.ById(ColorPickerTests.ValueTextBoxAutomationId)).Value),
            };
        }

        private static string GetHexText()
        {
            return new Edit(FindElement.ById(ColorPickerTests.HexTextBoxAutomationId)).Value;
        }

        private static void VerifyHsvTextBoxes(int expectedHue, int expectedSaturation, int expectedValue)
        {
            int[] actual = GetHsvTextBoxValues();
            Log.Comment("Expecting HSV = ({0}, {1}, {2}). Actual HSV = ({3}, {4}, {5}).", expectedHue, expectedSaturation, expectedValue, actual[0], actual[1], actual[2]);
            Verify.AreEqual(expectedHue, actual[0]);
            Verify.AreEqual(expectedSaturation, actual[1]);
            Verify.AreEqual(expectedValue, actual[2]);
        }

        private static void SetColorSpectrumColor(int red, int green, int blue)
        {
            ColorSpectrum colorSpectrum = new ColorSpectrum(FindElement.ById(ColorPickerTests.ColorSpectrumAutomationId));
            string colorString = "#FF" + red.ToString("X2") + green.ToString("X2") + blue.ToString("X2");

            Log.Comment("Setting ColorSpectrum color to {0}.", colorString);
            colorSpectrum.SetValue(colorString);
            Wait.ForIdle();
        }

        private static void SetMaxValue(double maxValue)
        {
            Log.Comment("Setting MaxValue to {0}.", maxValue);
            RangeValueSlider maxValueSlider = new RangeValueSlider(FindElement.ById("MaximumValueSlider"));
            WaitForColorSpectrumReload(() => maxValueSlider.SetValue(maxValue));
        }

        // The test page checks ColorSpectrumLoadedCheckBox whenever SpectrumRectangle.Fill changes. After a Shape, Components
        // or range change, ColorSpectrum sets a new Fill only once the ThreadPool rebuild has completed and the map used for
        // pointer hit-testing has been replaced, so an Off->On transition marks the end of the rebuild.
        private static void WaitForColorSpectrumReload(Action action)
        {
            CheckBox cb = new CheckBox(FindElement.ById("ColorSpectrumLoadedCheckBox"));

            // Clear the checkbox before arming the waiter, so that our own On->Off toggle cannot satisfy it.
            if (cb.ToggleState != ToggleState.Off)
            {
                cb.Toggle();
                Wait.ForIdle();
            }

            Verify.AreEqual(ToggleState.Off, cb.ToggleState, "ColorSpectrumLoadedCheckBox should be cleared before the reload.");

            using (var waiter = cb.GetToggledWaiter())
            {
                waiter.AddFilter(_ => cb.ToggleState == ToggleState.On);
                action();
                Log.Comment("Waiting for the color spectrum image to be reloaded...");
                waiter.Wait();
            }

            Wait.ForIdle();
        }
    }
}
