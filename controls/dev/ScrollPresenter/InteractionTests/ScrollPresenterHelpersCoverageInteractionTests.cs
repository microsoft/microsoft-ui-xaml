// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Globalization;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Mouse-wheel tests for the impulse applicable zones of repeated scroll and zoom snap points that sit next to an irregular
    // snap point. A mouse-wheel notch produces impulse inertia (InteractionTracker.IsInertiaFromImpulse), in which the snap value
    // the ScrollPresenter rests on is ignored. Every scenario first measures one notch on a page without snap points and verifies
    // that its natural resting position lies inside the zone the scenario relies on, so each expected snap value is discriminating.
    // Also verifies ScrollControllerPanRequestedEventArgs with the PointerPoint of a real mouse press.
    [TestClass]
    public class ScrollPresenterHelpersCoverageInteractionTests : ScrollPresenterTestsBase
    {
        // One mouse-wheel notch.
        private const int c_mouseWheelNotch = 120;
        // Half a notch, used with the Control key to zoom. The InteractionTracker changes the scale by a factor of 1.1 for each 60 wheel delta.
        private const int c_mouseWheelHalfNotch = 60;
        // The longest observed animated view change took 5.4 seconds (ScrollPresenterTestsWithInputHelper).
        private const double c_settleTimeoutMs = 9000;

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

        [TestMethod]
        [TestProperty("Description", "With a repeated scroll snap point followed by an irregular one, a mouse-wheel notch from the last repetition rests on the irregular snap point.")]
        public void ScrollWheelImpulseFromLastRepetitionRestsOnNextSnapPoint()
        {
            // Repeated snap point with repetitions 0 and 3000 in [0, 5500] (End is not a repetition), then an irregular snap point at 8000.
            // Resting on the last repetition 3000, impulse inertia ignores 3000: the repeated snap point's impulse zone ends at 3000 and the
            // irregular snap point's impulse zone starts at 3000, so a natural resting position inside (3000, 5500) rests on 8000.
            const double lastRepetition = 3000.0;
            const double repeatedEnd = 5500.0;
            const double nextSnapPoint = 8000.0;

            using (var setup = new TestSetupHelper("ScrollPresenter Tests"))
            {
                double notchDistance = MeasureScrollWheelNotchDistance();
                Verify.IsLessThan(notchDistance, repeatedEnd - lastRepetition, "One notch from 3000 must naturally rest before the repeated snap point's End");

                ScrollSnapPointsPage page = ScrollSnapPointsPage.Navigate();
                VerifyAreClose(0.0, page.ReadOffset(), "Initial vertical offset");

                page.AddRepeatedSnapPoint(offset: 0, interval: 3000, start: 0, end: 5500);
                page.AddIrregularSnapPoint(value: 8000);
                page.VerifyNoException();

                Log.Comment("A wheel notch from the first repetition 0 skips it and rests on the next repetition.");
                InputHelper.RotateWheel(page.ScrollPresenter, -c_mouseWheelNotch);
                VerifyAreClose(lastRepetition, page.WaitForSettledOffset(), "Offset after a notch from the first repetition");

                Log.Comment("A wheel notch from the last repetition 3000 skips it and rests on the irregular snap point after the repeated range.");
                InputHelper.RotateWheel(page.ScrollPresenter, -c_mouseWheelNotch);
                VerifyAreClose(nextSnapPoint, page.WaitForSettledOffset(), "Offset after a notch from the last repetition");

                TestSetupHelper.GoBack();
            }
        }

        [TestMethod]
        [TestProperty("Description", "With an irregular scroll snap point followed by a repeated one, a mouse-wheel notch back from the first repetition rests on the irregular snap point.")]
        public void ScrollWheelImpulseFromFirstRepetitionRestsOnPreviousSnapPoint()
        {
            // Irregular snap point at 0, then a repeated snap point with repetitions 2500 and 5500 in [1000, 5500] (Start is not a repetition).
            // Resting on the first repetition 2500, impulse inertia ignores 2500: the irregular snap point's impulse zone extends to 2500,
            // so a natural resting position inside (1000, 2500) rests on 0.
            const double previousSnapPoint = 0.0;
            const double repeatedStart = 1000.0;
            const double firstRepetition = 2500.0;

            using (var setup = new TestSetupHelper("ScrollPresenter Tests"))
            {
                double notchDistance = MeasureScrollWheelNotchDistance();
                Verify.IsLessThan(notchDistance, repeatedStart, "One notch from 0 must naturally rest before the repeated snap point's Start");
                Verify.IsLessThan(notchDistance, firstRepetition - repeatedStart, "One notch back from 2500 must naturally rest after the repeated snap point's Start");

                ScrollSnapPointsPage page = ScrollSnapPointsPage.Navigate();
                VerifyAreClose(0.0, page.ReadOffset(), "Initial vertical offset");

                page.AddIrregularSnapPoint(value: 0);
                page.AddRepeatedSnapPoint(offset: 2500, interval: 3000, start: 1000, end: 5500);
                page.VerifyNoException();

                Log.Comment("A wheel notch from the irregular snap point 0 rests on the first repetition.");
                InputHelper.RotateWheel(page.ScrollPresenter, -c_mouseWheelNotch);
                VerifyAreClose(firstRepetition, page.WaitForSettledOffset(), "Offset after a notch down from the irregular snap point");

                Log.Comment("A wheel notch back from the first repetition 2500 skips it and rests on the irregular snap point before the repeated range.");
                InputHelper.RotateWheel(page.ScrollPresenter, c_mouseWheelNotch);
                VerifyAreClose(previousSnapPoint, page.WaitForSettledOffset(), "Offset after a notch up from the first repetition");

                TestSetupHelper.GoBack();
            }
        }

        [TestMethod]
        [TestProperty("Description", "With a repeated zoom snap point followed by an irregular one, a Ctrl+mouse-wheel zoom-in from the last repetition rests on the irregular snap point.")]
        public void ZoomWheelImpulseFromLastRepetitionRestsOnNextSnapPoint()
        {
            // Repeated zoom snap point with repetitions 1 and 5 in [1, 7] (End is not a repetition), then a zoom snap point at 9.
            // Resting on the last repetition 5, impulse inertia ignores 5, so a natural resting zoom factor inside (5, 7) rests on 9.
            const double lastRepetition = 5.0;
            const double repeatedEnd = 7.0;
            const double nextSnapPoint = 9.0;

            using (var setup = new TestSetupHelper("ScrollPresenter Tests"))
            {
                double notchFactor = MeasureZoomWheelNotchFactor();
                Verify.IsLessThan(notchFactor, repeatedEnd / lastRepetition, "One zoom-in step from 5 must naturally rest before the repeated snap point's End");

                ZoomSnapPointsPage page = ZoomSnapPointsPage.Navigate();

                page.AddRepeatedSnapPoint(offset: 1, interval: 4, start: 1, end: 7);
                page.AddIrregularSnapPoint(value: 9);
                page.VerifyNoException();

                Log.Comment("A zoom-in step from the first repetition 1 skips it and rests on the next repetition.");
                page.RotateWheelWithControlKey(c_mouseWheelHalfNotch);
                VerifyAreClose(lastRepetition, page.WaitForSettledZoomFactor(), "ZoomFactor after a zoom-in step from the first repetition");

                Log.Comment("A zoom-in step from the last repetition 5 skips it and rests on the zoom snap point after the repeated range.");
                page.RotateWheelWithControlKey(c_mouseWheelHalfNotch);
                VerifyAreClose(nextSnapPoint, page.WaitForSettledZoomFactor(), "ZoomFactor after a zoom-in step from the last repetition");

                TestSetupHelper.GoBack();
            }
        }

        [TestMethod]
        [TestProperty("Description", "With an irregular zoom snap point followed by a repeated one, a Ctrl+mouse-wheel zoom-out from the first repetition rests on the irregular snap point.")]
        public void ZoomWheelImpulseFromFirstRepetitionRestsOnPreviousSnapPoint()
        {
            // Zoom snap point at 1, then a repeated zoom snap point with repetitions 4 and 8 in [2, 9] (Start is not a repetition).
            // Resting on the first repetition 4, impulse inertia ignores 4, so a natural resting zoom factor inside (2, 4) rests on 1.
            const double previousSnapPoint = 1.0;
            const double repeatedStart = 2.0;
            const double firstRepetition = 4.0;

            using (var setup = new TestSetupHelper("ScrollPresenter Tests"))
            {
                double notchFactor = MeasureZoomWheelNotchFactor();
                Verify.IsLessThan(notchFactor, firstRepetition / repeatedStart, "One zoom-out step from 4 must naturally rest after the repeated snap point's Start");

                ZoomSnapPointsPage page = ZoomSnapPointsPage.Navigate();

                page.AddIrregularSnapPoint(value: 1);
                page.AddRepeatedSnapPoint(offset: 4, interval: 4, start: 2, end: 9);
                page.VerifyNoException();

                Log.Comment("A zoom-in step from the zoom snap point 1 rests on the first repetition.");
                page.RotateWheelWithControlKey(c_mouseWheelHalfNotch);
                VerifyAreClose(firstRepetition, page.WaitForSettledZoomFactor(), "ZoomFactor after a zoom-in step from the zoom snap point");

                Log.Comment("A zoom-out step from the first repetition 4 skips it and rests on the zoom snap point before the repeated range.");
                page.RotateWheelWithControlKey(-c_mouseWheelHalfNotch);
                VerifyAreClose(previousSnapPoint, page.WaitForSettledZoomFactor(), "ZoomFactor after a zoom-out step from the first repetition");

                TestSetupHelper.GoBack();
            }
        }

        [TestMethod]
        [TestProperty("Description", "A ScrollControllerPanRequestedEventArgs created from the PointerPoint of a real mouse press returns that PointerPoint, Handled defaults to False and round-trips per instance.")]
        public void PanRequestedEventArgsReturnTheMousePointerPoint()
        {
            using (var setup = new TestSetupHelper("ScrollPresenter Tests"))
            {
                Log.Comment("Navigating to ScrollPresenterPanRequestedEventArgsPage");
                UIObject navigateButton = FindElement.ByName("navigateToPanRequestedEventArgs");
                Verify.IsNotNull(navigateButton, "navigateToPanRequestedEventArgs Button was found");
                new Button(navigateButton).Invoke();
                Wait.ForIdle();

                UIObject pointerSource = FindElement.ByName("pointerSource");
                Verify.IsNotNull(pointerSource, "pointerSource was found");
                Edit resultTextBox = new Edit(FindElement.ByName("txtPanRequestedEventArgsResult"));
                Verify.AreEqual(string.Empty, resultTextBox.Value ?? string.Empty, "No result before the press");

                Log.Comment("Left-clicking the pointer source: its PointerPressed handler creates the event args from e.GetCurrentPoint(null).");
                using (ValueChangedEventWaiter waiter = new ValueChangedEventWaiter(resultTextBox))
                {
                    InputHelper.LeftClick(pointerSource);
                    Verify.IsTrue(waiter.TryWait(TimeSpan.FromSeconds(5)), "The page reported the event args");
                }
                Wait.ForIdle();

                Log.Comment("Result: " + resultTextBox.Value);
                Verify.AreEqual(
                    "PointerDeviceType=Mouse, SamePointerId=True, SameTimestamp=True, SamePosition=True, Handled=False, HandledAfterSetTrue=True, OtherHandled=False, HandledAfterSetFalse=False",
                    resultTextBox.Value,
                    "ScrollControllerPanRequestedEventArgs.PointerPoint is the provided mouse PointerPoint, Handled defaults to False, round-trips and is per instance");

                TestSetupHelper.GoBack();
            }
        }

        // Navigates to the scroll snap points page, which has no snap points, rotates the mouse wheel by one notch from offset 0 and
        // returns the natural resting offset. Navigates back to the main ScrollPresenter page.
        private double MeasureScrollWheelNotchDistance()
        {
            ScrollSnapPointsPage page = ScrollSnapPointsPage.Navigate();
            VerifyAreClose(0.0, page.ReadOffset(), "Initial vertical offset of the measurement page");

            InputHelper.RotateWheel(page.ScrollPresenter, -c_mouseWheelNotch);
            double distance = page.WaitForSettledOffset();
            Log.Comment("Natural resting offset of one mouse-wheel notch without snap points: " + distance.ToString(CultureInfo.InvariantCulture));
            Verify.IsGreaterThan(distance, 0.0, "One mouse-wheel notch scrolls the ScrollPresenter");

            TestSetupHelper.GoBack();
            return distance;
        }

        // Navigates to the zoom snap points page, which has no snap points, zooms in by one Ctrl+wheel step from zoom factor 1 and
        // returns the natural resting zoom factor. Navigates back to the main ScrollPresenter page.
        private double MeasureZoomWheelNotchFactor()
        {
            ZoomSnapPointsPage page = ZoomSnapPointsPage.Navigate();

            page.RotateWheelWithControlKey(c_mouseWheelHalfNotch);
            double factor = page.WaitForSettledZoomFactor();
            Log.Comment("Natural resting zoom factor of one Ctrl+mouse-wheel step without snap points: " + factor.ToString(CultureInfo.InvariantCulture));
            Verify.IsGreaterThan(factor, 1.0, "One Ctrl+mouse-wheel step zooms the ScrollPresenter in");

            TestSetupHelper.GoBack();
            return factor;
        }

        // The pages format values with two decimals ("F2").
        private static void VerifyAreClose(double expected, double actual, string message)
        {
            Verify.IsLessThanOrEqual(Math.Abs(expected - actual), 0.01,
                string.Format(CultureInfo.InvariantCulture, "{0}: expected {1}, actual {2}", message, expected, actual));
        }

        // Waits until the ScrollPresenter's State text box shows Idle after a view change was started, then returns the value text box's number.
        private static double WaitForSettledValue(Edit valueTextBox, Edit stateTextBox, string valueName)
        {
            const double normalStepTimeoutMs = 100;
            const double idleStepTimeoutMs = 600;
            int maxUnsuccessfulWaits = (int)(idleStepTimeoutMs / normalStepTimeoutMs);
            int unsuccessfulWaits = 0;
            // While the State is still Idle, wait longer for the view change to start.
            double waitMs = stateTextBox.Value == "Idle" ? idleStepTimeoutMs : normalStepTimeoutMs;
            // TryWait returns early on value changes, so the overall budget is measured rather than summed from the requested timeouts.
            System.Diagnostics.Stopwatch stopwatch = System.Diagnostics.Stopwatch.StartNew();

            Wait.ForIdle();
            using (ValueChangedEventWaiter waiter = new ValueChangedEventWaiter(valueTextBox))
            {
                do
                {
                    waiter.Reset();
                    if (waiter.TryWait(TimeSpan.FromMilliseconds(waitMs)))
                    {
                        unsuccessfulWaits = 0;
                    }
                    else
                    {
                        unsuccessfulWaits++;
                    }
                    waitMs = normalStepTimeoutMs;
                    Wait.ForIdle();
                }
                while (stateTextBox.Value != "Idle" && stopwatch.ElapsedMilliseconds < c_settleTimeoutMs && unsuccessfulWaits <= maxUnsuccessfulWaits);
            }

            Log.Comment(valueName + " settled at '" + valueTextBox.Value + "' with State '" + stateTextBox.Value + "' after " + stopwatch.ElapsedMilliseconds.ToString(CultureInfo.InvariantCulture) + " ms");
            Verify.AreEqual("Idle", stateTextBox.Value, "The ScrollPresenter reaches the Idle state after the view change");
            // The page writes the value with the app's current culture, which is also this process' culture on the test machine.
            return Convert.ToDouble(valueTextBox.Value, CultureInfo.CurrentCulture);
        }

        private static void SetNumber(Edit textBox, double value)
        {
            textBox.SetValue(value.ToString(CultureInfo.CurrentCulture));
        }

        // ScrollPresenterScrollSnapPointsPage: 300x500 ScrollPresenter over a 10000-high content with vertical snap points.
        private class ScrollSnapPointsPage
        {
            public UIObject ScrollPresenter { get; private set; }
            private Edit offsetTextBox;
            private Edit stateTextBox;
            private Edit exceptionTextBox;

            public static ScrollSnapPointsPage Navigate()
            {
                Log.Comment("Navigating to ScrollSnapPointsPage");
                UIObject navigateButton = FindElement.ByName("navigateToScrollSnapPoints");
                Verify.IsNotNull(navigateButton, "navigateToScrollSnapPoints Button was found");
                new Button(navigateButton).Invoke();
                Wait.ForIdle();

                var page = new ScrollSnapPointsPage();
                page.ScrollPresenter = FindElement.ByName("markupScrollPresenter");
                Verify.IsNotNull(page.ScrollPresenter, "markupScrollPresenter was found");
                page.offsetTextBox = new Edit(FindElement.ById("txtScrollPresenterOffset"));
                page.stateTextBox = new Edit(FindElement.ById("txtScrollPresenterState"));
                page.exceptionTextBox = new Edit(FindElement.ById("txtExceptionReport"));
                return page;
            }

            // The offset text box is empty until the first ViewChanged notification, while the vertical offset is still 0.
            public double ReadOffset()
            {
                string text = offsetTextBox.Value;
                return string.IsNullOrEmpty(text) ? 0.0 : Convert.ToDouble(text, CultureInfo.CurrentCulture);
            }

            public double WaitForSettledOffset()
            {
                return WaitForSettledValue(offsetTextBox, stateTextBox, "VerticalOffset");
            }

            public void AddIrregularSnapPoint(double value)
            {
                Log.Comment("Adding ScrollSnapPoint " + value.ToString(CultureInfo.InvariantCulture));
                SetNumber(new Edit(FindElement.ByName("txtMISnapPointValue")), value);
                new Button(FindElement.ByName("btnMIAddSnapPoint")).Invoke();
                Wait.ForIdle();
            }

            public void AddRepeatedSnapPoint(double offset, double interval, double start, double end)
            {
                Log.Comment(string.Format(CultureInfo.InvariantCulture, "Adding RepeatedScrollSnapPoint offset={0}, interval={1}, start={2}, end={3}", offset, interval, start, end));
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointOffset")), offset);
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointInterval")), interval);
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointStart")), start);
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointEnd")), end);
                new Button(FindElement.ByName("btnMRAddSnapPoint")).Invoke();
                Wait.ForIdle();
            }

            public void VerifyNoException()
            {
                Verify.AreEqual(string.Empty, exceptionTextBox.Value ?? string.Empty, "The page reported no exception while adding snap points");
            }
        }

        // ScrollPresenterZoomSnapPointsPage: 300x500 ScrollPresenter over a 2400x1400 image with zoom snap points.
        private class ZoomSnapPointsPage
        {
            public UIObject ScrollPresenter { get; private set; }
            private Edit zoomFactorTextBox;
            private Edit stateTextBox;
            private Edit exceptionTextBox;

            public static ZoomSnapPointsPage Navigate()
            {
                Log.Comment("Navigating to ZoomSnapPointsPage");
                UIObject navigateButton = FindElement.ByName("navigateToZoomSnapPoints");
                Verify.IsNotNull(navigateButton, "navigateToZoomSnapPoints Button was found");
                new Button(navigateButton).Invoke();
                Wait.ForIdle();

                var page = new ZoomSnapPointsPage();
                page.ScrollPresenter = FindElement.ByName("markupScrollPresenter");
                Verify.IsNotNull(page.ScrollPresenter, "markupScrollPresenter was found");
                page.zoomFactorTextBox = new Edit(FindElement.ById("txtScrollPresenterZoomFactor"));
                page.stateTextBox = new Edit(FindElement.ById("txtScrollPresenterState"));
                page.exceptionTextBox = new Edit(FindElement.ById("txtExceptionReport"));
                return page;
            }

            public void RotateWheelWithControlKey(int wheelDelta)
            {
                Log.Comment("Ctrl+mouse-wheel delta " + wheelDelta.ToString(CultureInfo.InvariantCulture));
                try
                {
                    // Inside the try: PressDownModifierKey sends Control down before it waits for idle, so a failed wait must still release it.
                    KeyboardHelper.PressDownModifierKey(ModifierKey.Control);
                    InputHelper.RotateWheel(ScrollPresenter, wheelDelta);
                }
                finally
                {
                    KeyboardHelper.ReleaseModifierKey(ModifierKey.Control);
                }
            }

            public double WaitForSettledZoomFactor()
            {
                return WaitForSettledValue(zoomFactorTextBox, stateTextBox, "ZoomFactor");
            }

            public void AddIrregularSnapPoint(double value)
            {
                Log.Comment("Adding ZoomSnapPoint " + value.ToString(CultureInfo.InvariantCulture));
                SetNumber(new Edit(FindElement.ByName("txtMISnapPointValue")), value);
                new Button(FindElement.ByName("btnMIAddSnapPoint")).Invoke();
                Wait.ForIdle();
            }

            public void AddRepeatedSnapPoint(double offset, double interval, double start, double end)
            {
                Log.Comment(string.Format(CultureInfo.InvariantCulture, "Adding RepeatedZoomSnapPoint offset={0}, interval={1}, start={2}, end={3}", offset, interval, start, end));
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointOffset")), offset);
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointInterval")), interval);
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointStart")), start);
                SetNumber(new Edit(FindElement.ByName("txtMRSnapPointEnd")), end);
                new Button(FindElement.ByName("btnMRAddSnapPoint")).Invoke();
                Wait.ForIdle();
            }

            public void VerifyNoException()
            {
                Verify.AreEqual(string.Empty, exceptionTextBox.Value ?? string.Empty, "The page reported no exception while adding snap points");
            }
        }
    }
}
