// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Real mouse and keyboard input inside the ballpoint pen's configuration flyout (InkToolbarPenConfiguration
    // test page): picking a colour commits and closes the flyout, adjusting the size slider keeps it open, Tab
    // moves between the palette and the slider, and Enter closes the flyout from either.
    [TestClass]
    public class InkToolbarPenConfigurationInteractionTests
    {
        // Default ballpoint palette: index 0 is black, index 1 white, index 7 red (#E61B1B).
        private const string BlackSwatchId = "Color_000000";
        private const string WhiteSwatchId = "Color_FFFFFF";
        private const string RedSwatchId = "Color_E61B1B";
        private const string RedSwatchIndex = "7";

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
        [TestProperty("MUXControlsTestSuite", "SuiteB")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        // Clicking a colour selects it for the pen and closes the flyout. The swatch that is focused when the
        // flyout opens is the selected one, and clicking it again also commits and closes.
        [TestMethod]
        public void ClickingAColorSelectsItAndClosesThePenFlyout()
        {
            using (var setup = new TestSetupHelper("InkToolbarPenConfiguration Tests"))
            {
                var texts = PageTexts.Find();
                if (texts == null)
                {
                    return;
                }
                Verify.AreEqual("0", texts.BrushIndex.DocumentText, "The pen should start on the first colour.");

                if (!OpenPenFlyout(texts))
                {
                    return;
                }
                Verify.IsTrue(WaitForText(texts.Focus, "Swatch:" + BlackSwatchId), "Opening the flyout should focus the selected (black) swatch.");

                var red = FindElement.ById(RedSwatchId);
                Verify.IsNotNull(red, "The red swatch should be found by its automation id.");
                if (red == null)
                {
                    return;
                }
                Log.Comment("Click the red swatch.");
                InputHelper.LeftClick(red);
                Verify.IsTrue(WaitForText(texts.FlyoutState, "Closed"), "Clicking a colour should close the flyout.");
                Verify.IsTrue(WaitForText(texts.BrushIndex, RedSwatchIndex), "Clicking a colour should select it for the pen.");

                if (!OpenPenFlyout(texts))
                {
                    return;
                }
                Verify.IsTrue(WaitForText(texts.Focus, "Swatch:" + RedSwatchId), "Reopening the flyout should focus the newly selected swatch.");

                var focusedRed = FindElement.ById(RedSwatchId);
                Verify.IsNotNull(focusedRed, "The red swatch should be found again after reopening.");
                if (focusedRed == null)
                {
                    return;
                }
                Log.Comment("Click the already focused, selected swatch.");
                InputHelper.LeftClick(focusedRed);
                Verify.IsTrue(WaitForText(texts.FlyoutState, "Closed"), "Clicking the selected colour should also close the flyout.");
                Verify.AreEqual(RedSwatchIndex, texts.BrushIndex.DocumentText, "Clicking the selected colour should keep it selected.");
            }
        }

        // Clicking the size slider (first unfocused, then already focused) changes the pen's width and keeps the
        // flyout open, because a size click is an adjustment rather than a final choice.
        [TestMethod]
        public void ClickingTheSizeSliderAdjustsWidthAndKeepsFlyoutOpen()
        {
            using (var setup = new TestSetupHelper("InkToolbarPenConfiguration Tests"))
            {
                var texts = PageTexts.Find();
                if (texts == null)
                {
                    return;
                }
                bool rangeParsed = TryParseRange(texts.Range.DocumentText, out double min, out double max);
                Verify.IsTrue(rangeParsed, "StrokeWidthRangeText should hold 'min-max' (found '" + texts.Range.DocumentText + "').");
                if (!rangeParsed)
                {
                    return;
                }
                string initialWidth = texts.Width.DocumentText;

                if (!OpenPenFlyout(texts))
                {
                    return;
                }
                var slider = FindElement.ById("PenStrokeWidthSlider");
                Verify.IsNotNull(slider, "The size slider should be found by its automation id.");
                if (slider == null)
                {
                    return;
                }

                Log.Comment("Click the middle of the size slider.");
                InputHelper.LeftClick(slider);
                Verify.IsTrue(WaitForText(texts.Focus, "Slider"), "Clicking the slider should focus it.");
                Verify.IsTrue(WaitForChange(texts.Width, initialWidth), "Clicking the slider should change the pen's width.");
                Verify.AreEqual("Opened", texts.FlyoutState.DocumentText, "A size click should keep the flyout open.");
                string firstWidth = texts.Width.DocumentText;
                VerifyWidthInRange(firstWidth, min, max);

                Log.Comment("Click the already focused slider near its left end.");
                var bounds = slider.BoundingRectangle;
                InputHelper.LeftClick(slider, bounds.Width * 0.15, bounds.Height / 2);
                Verify.IsTrue(WaitForChange(texts.Width, firstWidth), "A second click elsewhere on the slider should change the width again.");
                Verify.AreEqual("Opened", texts.FlyoutState.DocumentText, "A second size click should keep the flyout open.");
                Verify.AreEqual("Slider", texts.Focus.DocumentText, "The slider should keep focus.");
                string secondWidth = texts.Width.DocumentText;
                VerifyWidthInRange(secondWidth, min, max);
                Verify.IsLessThan(ParseWidth(secondWidth), ParseWidth(firstWidth), "A click left of the middle should give a smaller width.");

                KeyboardHelper.PressKey(Key.Escape);
                Verify.IsTrue(WaitForText(texts.FlyoutState, "Closed"), "Escape should close the flyout.");
                Verify.AreEqual(secondWidth, texts.Width.DocumentText, "Closing should keep the chosen width.");
            }
        }

        // Tab moves from the palette to the size slider and Shift+Tab back; an arrow key moves between swatches
        // without closing; Enter closes the flyout from the palette and from the slider.
        [TestMethod]
        public void KeyboardTabMovesBetweenPaletteAndSliderAndEnterCloses()
        {
            using (var setup = new TestSetupHelper("InkToolbarPenConfiguration Tests"))
            {
                var texts = PageTexts.Find();
                if (texts == null)
                {
                    return;
                }
                string width = texts.Width.DocumentText;

                if (!OpenPenFlyout(texts))
                {
                    return;
                }
                Verify.IsTrue(WaitForText(texts.Focus, "Swatch:" + BlackSwatchId), "Opening the flyout should focus the selected swatch.");

                KeyboardHelper.PressKey(Key.Tab);
                Verify.IsTrue(WaitForText(texts.Focus, "Slider"), "Tab should move focus from the palette to the size slider.");
                Verify.AreEqual("Opened", texts.FlyoutState.DocumentText, "Tab should keep the flyout open.");

                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Verify.IsTrue(WaitForText(texts.Focus, "Swatch:" + BlackSwatchId), "Shift+Tab should move focus back to the selected swatch.");
                Verify.AreEqual("Opened", texts.FlyoutState.DocumentText, "Shift+Tab should keep the flyout open.");

                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(WaitForText(texts.Focus, "Swatch:" + WhiteSwatchId), "Right should move focus to the next swatch (white).");
                Verify.AreEqual("Opened", texts.FlyoutState.DocumentText, "An arrow key should keep the flyout open.");
                Log.Comment("Selected colour index after Right: " + texts.BrushIndex.DocumentText);

                KeyboardHelper.PressKey(Key.Enter);
                Verify.IsTrue(WaitForText(texts.FlyoutState, "Closed"), "Enter in the palette should close the flyout.");

                if (!OpenPenFlyout(texts))
                {
                    return;
                }
                Verify.IsTrue(WaitForPrefix(texts.Focus, "Swatch:"), "Reopening the flyout should focus the selected swatch.");
                KeyboardHelper.PressKey(Key.Tab);
                Verify.IsTrue(WaitForText(texts.Focus, "Slider"), "Tab should move focus to the size slider again.");
                KeyboardHelper.PressKey(Key.Enter);
                Verify.IsTrue(WaitForText(texts.FlyoutState, "Closed"), "Enter on the size slider should close the flyout.");
                Verify.AreEqual(width, texts.Width.DocumentText, "Moving focus with the keyboard should not change the pen's width.");
            }
        }

        // Text blocks published by the InkToolbarPenConfiguration test page.
        private sealed class PageTexts
        {
            public UIObject Pen;
            public TextBlock FlyoutState;
            public TextBlock BrushIndex;
            public TextBlock Width;
            public TextBlock Range;
            public TextBlock Focus;

            public static PageTexts Find()
            {
                var setupText = FindElement.ByName<TextBlock>("PenSetupText");
                Verify.IsNotNull(setupText, "PenSetupText should be present.");
                if (setupText == null)
                {
                    return null;
                }
                bool ready = WaitForText(setupText, "Ready");
                Verify.IsTrue(ready, "The test page should finish configuring the toolbar (PenSetupText=" + setupText.DocumentText + ").");
                if (!ready)
                {
                    return null;
                }

                var texts = new PageTexts
                {
                    Pen = FindElement.ById("PenConfigBallpoint"),
                    FlyoutState = FindElement.ByName<TextBlock>("PenFlyoutStateText"),
                    BrushIndex = FindElement.ByName<TextBlock>("SelectedBrushIndexText"),
                    Width = FindElement.ByName<TextBlock>("SelectedStrokeWidthText"),
                    Range = FindElement.ByName<TextBlock>("StrokeWidthRangeText"),
                    Focus = FindElement.ByName<TextBlock>("FocusedElementText"),
                };
                Verify.IsNotNull(texts.Pen, "The ballpoint pen should be found by its automation id.");
                Verify.IsNotNull(texts.FlyoutState, "PenFlyoutStateText should be present.");
                Verify.IsNotNull(texts.BrushIndex, "SelectedBrushIndexText should be present.");
                Verify.IsNotNull(texts.Width, "SelectedStrokeWidthText should be present.");
                Verify.IsNotNull(texts.Range, "StrokeWidthRangeText should be present.");
                Verify.IsNotNull(texts.Focus, "FocusedElementText should be present.");
                if (texts.Pen == null || texts.FlyoutState == null || texts.BrushIndex == null ||
                    texts.Width == null || texts.Range == null || texts.Focus == null)
                {
                    return null;
                }
                Verify.AreEqual("Closed", texts.FlyoutState.DocumentText, "The pen flyout should start closed.");
                return texts;
            }
        }

        // A click on the active ballpoint pen opens its configuration flyout.
        private static bool OpenPenFlyout(PageTexts texts)
        {
            Log.Comment("Click the active ballpoint pen to open its flyout.");
            InputHelper.LeftClick(texts.Pen);
            bool opened = WaitForText(texts.FlyoutState, "Opened");
            Verify.IsTrue(opened, "Clicking the active pen should open its configuration flyout.");
            return opened;
        }

        private static bool TryParseRange(string text, out double min, out double max)
        {
            min = max = 0;
            var parts = text.Split('-');
            return parts.Length == 2 &&
                double.TryParse(parts[0], NumberStyles.Float, CultureInfo.InvariantCulture, out min) &&
                double.TryParse(parts[1], NumberStyles.Float, CultureInfo.InvariantCulture, out max) &&
                min < max;
        }

        private static double ParseWidth(string text)
        {
            return double.Parse(text, NumberStyles.Float, CultureInfo.InvariantCulture);
        }

        private static void VerifyWidthInRange(string text, double min, double max)
        {
            bool parsed = double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out double width);
            Verify.IsTrue(parsed, "The width text should be a number (found '" + text + "').");
            if (parsed)
            {
                Verify.IsTrue(width >= min && width <= max,
                    string.Format(CultureInfo.InvariantCulture, "The width {0} should be within [{1}, {2}].", width, min, max));
            }
        }

        // Bounded wait: the page updates its text from UI-thread work, so allow a few idle passes.
        private static bool WaitForText(TextBlock textBlock, string expected)
        {
            for (int attempt = 0; attempt < 10; attempt++)
            {
                Wait.ForIdle();
                if (textBlock.DocumentText == expected)
                {
                    return true;
                }
            }
            Log.Comment("Expected '" + expected + "' but found '" + textBlock.DocumentText + "'.");
            return false;
        }

        private static bool WaitForPrefix(TextBlock textBlock, string prefix)
        {
            for (int attempt = 0; attempt < 10; attempt++)
            {
                Wait.ForIdle();
                if (textBlock.DocumentText.StartsWith(prefix, StringComparison.Ordinal))
                {
                    return true;
                }
            }
            Log.Comment("Expected text starting with '" + prefix + "' but found '" + textBlock.DocumentText + "'.");
            return false;
        }

        private static bool WaitForChange(TextBlock textBlock, string previous)
        {
            for (int attempt = 0; attempt < 10; attempt++)
            {
                Wait.ForIdle();
                if (textBlock.DocumentText != previous)
                {
                    return true;
                }
            }
            Log.Comment("Expected a change from '" + previous + "'.");
            return false;
        }
    }
}
