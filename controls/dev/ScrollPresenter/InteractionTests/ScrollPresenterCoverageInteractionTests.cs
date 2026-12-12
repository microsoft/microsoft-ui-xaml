// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Diagnostics;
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
    [TestClass]
    public class ScrollPresenterCoverageInteractionTests : ScrollPresenterTestsBase
    {
        // One mouse wheel notch is 120; the InteractionTracker zooms by a fixed factor per 60 units of Ctrl+wheel delta.
        private const int c_ctrlWheelDelta = 60;

        // Overall budget for one view to settle after an input or a request.
        private const int c_settleBudgetMs = 15000;

        // The zoom factor text box must keep the same value for this long while the ScrollPresenter state is Idle.
        private const int c_stableMs = 1000;

        private const int c_pollMs = 200;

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
        [TestProperty("Description", "Rests on the mandatory zoom snap point 2 (between 1 and 4) and zooms in with one Ctrl+mouse-wheel notch: the impulse ignores the resting snap point, so the zoom rests on the next snap point 4 instead of snapping back to 2.")]
        public void CtrlWheelImpulseSkipsRestingZoomSnapPoint()
        {
            using (var setup = new TestSetupHelper("ScrollPresenter Tests"))
            {
                Log.Comment("Navigating to ScrollPresenterZoomSnapPointsPage");
                UIObject navigateToZoomSnapPointsUIObject = FindElement.ByName("navigateToZoomSnapPoints");
                Verify.IsNotNull(navigateToZoomSnapPointsUIObject, "Verifying that navigateToZoomSnapPoints Button was found");
                new Button(navigateToZoomSnapPointsUIObject).Invoke();
                Wait.ForIdle();

                UIObject scrollPresenterUIObject = FindElement.ByName("markupScrollPresenter");
                Verify.IsNotNull(scrollPresenterUIObject, "Verifying that markupScrollPresenter was found");
                Edit zoomFactorEdit = new Edit(FindElement.ById("txtScrollPresenterZoomFactor"));
                Edit stateEdit = new Edit(FindElement.ById("txtScrollPresenterState"));
                Edit exceptionReportEdit = new Edit(FindElement.ById("txtExceptionReport"));

                // The page only captures ScrollPresenter traces once its Checked handler has subscribed to
                // MUXControlsTestHooks.LoggingMessage. The checkbox is checked in markup, so toggle it off and on to make sure the
                // handler ran, then start from an empty trace log. Traces are dumped on a settle timeout or an unexpected zoom factor.
                EnableScrollPresenterTraces();
                ClearTraces();

                Log.Comment("Measuring one Ctrl+wheel notch from zoom factor 1 without snap points.");
                SendCtrlWheel(scrollPresenterUIObject, c_ctrlWheelDelta);
                double notchZoomFactor = WaitForZoomFactorToSettle(zoomFactorEdit, stateEdit, "after the measuring notch");
                double notchRatio = notchZoomFactor / 1.0;
                Log.Comment("One Ctrl+wheel notch multiplies the zoom factor by " + notchRatio.ToString(CultureInfo.InvariantCulture));
                // The oracle below needs the natural end of a notch from 2 to stay strictly between 2 and the 2-4 midpoint 3,
                // so that only the impulse handling of the resting snap point decides between 2 and 4.
                if (!(notchRatio > 1.0 && notchRatio < 1.5))
                {
                    LogAndClearTraces();
                }
                Verify.IsTrue(notchRatio > 1.0 && notchRatio < 1.5, "One Ctrl+wheel notch zooms in by a small factor: " + notchRatio.ToString(CultureInfo.InvariantCulture));

                Log.Comment("Adding the mandatory zoom snap points 1, 2 and 4.");
                Edit snapPointValueEdit = new Edit(FindElement.ByName("txtMISnapPointValue"));
                Button addSnapPointButton = new Button(FindElement.ByName("btnMIAddSnapPoint"));
                foreach (string value in new string[] { "1", "2", "4" })
                {
                    snapPointValueEdit.SetValue(value);
                    addSnapPointButton.Invoke();
                    Wait.ForIdle();
                }
                Verify.AreEqual(string.Empty, exceptionReportEdit.Value, "No exception while adding the zoom snap points.");

                ClearTraces();
                Log.Comment("ZoomBy(+1) with snap points from " + notchZoomFactor.ToString(CultureInfo.InvariantCulture) + ": the target (2.x) snaps to 2.");
                new Button(FindElement.ByName("btnZoomFactorPlus1With")).Invoke();
                double restingZoomFactor = WaitForZoomFactorToSettle(zoomFactorEdit, stateEdit, "after ZoomBy(+1) with snap points");
                if (restingZoomFactor != 2.0)
                {
                    LogAndClearTraces();
                }
                Verify.AreEqual(2.0, restingZoomFactor, "The view rests on the zoom snap point 2.");

                // Start the measured step from an empty trace log.
                ClearTraces();
                Log.Comment("One Ctrl+wheel notch from the resting snap point 2 (natural end about " + (2.0 * notchRatio).ToString(CultureInfo.InvariantCulture) + ").");
                SendCtrlWheel(scrollPresenterUIObject, c_ctrlWheelDelta);
                double finalZoomFactor = WaitForZoomFactorToSettle(zoomFactorEdit, stateEdit, "after the Ctrl+wheel notch from 2");
                if (finalZoomFactor != 4.0)
                {
                    LogAndClearTraces();
                }
                Verify.AreEqual(4.0, finalZoomFactor, "The impulse skips the resting snap point 2 and rests on the next snap point 4.");
                Verify.AreEqual(string.Empty, exceptionReportEdit.Value, "No exception reported by the page.");

                Log.Comment("Returning to the main ScrollPresenter test page");
                TestSetupHelper.GoBack();
            }
        }

        // Makes sure the page's chkLogScrollPresenterMessages Checked handler has run (it turns on ScrollPresenter info/verbose
        // logging and subscribes to MUXControlsTestHooks.LoggingMessage), by toggling the checkbox off (if needed) and on.
        private void EnableScrollPresenterTraces()
        {
            CheckBox chkLogScrollPresenterMessages = new CheckBox(FindElement.ById("chkLogScrollPresenterMessages"));
            Verify.IsNotNull(chkLogScrollPresenterMessages, "Verifying that chkLogScrollPresenterMessages was found");

            if (chkLogScrollPresenterMessages.ToggleState == ToggleState.On)
            {
                chkLogScrollPresenterMessages.Toggle();
                Wait.ForIdle();
            }

            chkLogScrollPresenterMessages.Toggle();
            Wait.ForIdle();
            Verify.AreEqual(ToggleState.On, chkLogScrollPresenterMessages.ToggleState, "ScrollPresenter trace logging is enabled.");
        }

        private static void SendCtrlWheel(UIObject target, int wheelDelta)
        {
            try
            {
                // Inside the try: PressDownModifierKey sends Control down before it waits for idle, so a failed wait must still release it.
                KeyboardHelper.PressDownModifierKey(ModifierKey.Control);
                InputHelper.RotateWheel(target, wheelDelta);
            }
            finally
            {
                KeyboardHelper.ReleaseModifierKey(ModifierKey.Control);
            }
            Wait.ForIdle();
        }

        // Polls the page's zoom factor text box (formatted with 2 decimals) until the ScrollPresenter state is Idle and the value
        // has been stable for c_stableMs, within an overall c_settleBudgetMs budget. Returns the settled zoom factor. On a timeout
        // the page's ScrollPresenter traces are logged before the failure.
        private double WaitForZoomFactorToSettle(Edit zoomFactorEdit, Edit stateEdit, string context)
        {
            Stopwatch budget = Stopwatch.StartNew();
            Stopwatch stable = Stopwatch.StartNew();
            string lastValue = zoomFactorEdit.Value;
            // Give the view change a chance to start before looking for stability.
            Wait.ForMilliseconds(c_pollMs * 2);

            while (true)
            {
                Wait.ForIdle();
                string value = zoomFactorEdit.Value;
                string state = stateEdit.Value;

                if (value != lastValue)
                {
                    lastValue = value;
                    stable.Restart();
                }
                else if (state == "Idle" && !string.IsNullOrEmpty(value) && stable.ElapsedMilliseconds >= c_stableMs)
                {
                    Log.Comment("Zoom factor settled " + context + ": " + value + " (" + budget.ElapsedMilliseconds + " ms)");
                    return Convert.ToDouble(value, CultureInfo.CurrentCulture);
                }

                if (budget.ElapsedMilliseconds >= c_settleBudgetMs)
                {
                    LogAndClearTraces();
                    Verify.Fail("The zoom factor did not settle " + context + " within " + c_settleBudgetMs + " ms. Last value: '" + value + "', state: " + state);
                    return double.NaN;
                }

                Wait.ForMilliseconds(c_pollMs);
            }
        }
    }
}
