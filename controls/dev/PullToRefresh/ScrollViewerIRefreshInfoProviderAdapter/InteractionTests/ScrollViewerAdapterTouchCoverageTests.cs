// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using System.Text.RegularExpressions;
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
using Point = System.Drawing.Point;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Touch gestures on a RefreshContainer around a ScrollViewer: the ScrollViewer adapter redirects the touch
    // manipulation to its InteractionTracker, which drives the pull-to-refresh interaction.
    [TestClass]
    public class ScrollViewerAdapterTouchCoverageTests
    {
        private const int c_pullDistance = 450;
        private const uint c_pullDurationMs = 800;

        // Keeps the whole gesture inside the ScrollViewer: it starts this far from the edge that it moves away from.
        private const int c_edgeInset = 40;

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
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void PullingTopToBottomRefreshes()
        {
            PullAndVerifyRefresh("TopToBottomButton", Direction.South);
        }

        [TestMethod]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void PullingBottomToTopRefreshes()
        {
            PullAndVerifyRefresh("BottomToTopButton", Direction.North);
        }

        [TestMethod]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void PullingLeftToRightRefreshes()
        {
            PullAndVerifyRefresh("LeftToRightButton", Direction.East);
        }

        [TestMethod]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void PullingRightToLeftRefreshes()
        {
            PullAndVerifyRefresh("RightToLeftButton", Direction.West);
        }

        private static void PullAndVerifyRefresh(string directionButton, Direction gesture)
        {
            using (var setup = new TestSetupHelper("ScrollViewerAdapterCoverage Tests"))
            {
                InputHelper.Tap(FindElement.ById(directionButton));
                Wait.ForIdle();

                UIObject scrollViewer = FindElement.ById("PullScrollViewer");
                Verify.IsNotNull(scrollViewer, "Verifying that we found the ScrollViewer of " + directionButton);

                Pull(scrollViewer, gesture);
                LogEdits();

                WaitForEditValue("RefreshCount", "1");
                string states = new Edit(FindElement.ById("StateLog")).Value;

                // A fast pull may jump straight from Idle to Pending: Interacting is optional.
                Verify.IsTrue(Regex.IsMatch(states, "^(Interacting>)?Pending>Refreshing>Idle>"), "The pull went through Pending and Refreshing, actual states: " + states);

                VerifyTranslationsWhilePulling(pullStartsAtFarEnd: gesture == Direction.North || gesture == Direction.West);
                WaitForEditValue("InteractingForRefresh", "False");
            }
        }

        // The adapter's tracker animations move the visualizer from its hidden position beside the content towards the
        // content, and the content away from the edge that the pull starts at, by the distance pulled up to the
        // visualizer's size; the content gives way by at most 40% of that size in the other direction. A pull that
        // refreshed went beyond the execution ratio of that size. The page samples both translations on every frame
        // while the visualizer is Interacting or Pending.
        private static void VerifyTranslationsWhilePulling(bool pullStartsAtFarEnd)
        {
            const double executionRatio = 0.8;
            const double contentGiveWayRatio = 0.4;
            const double tolerance = 1.0;

            double size = ReadEditNumber("VisualizerSize");
            double[] visualizer = ReadEditRange("VisualizerTranslation");
            double[] content = ReadEditRange("ContentTranslation");

            // A pull from the far end mirrors the values: in this frame the visualizer is hidden at -size and fully
            // revealed at 0, and the content moves towards positive values.
            double sign = pullStartsAtFarEnd ? -1.0 : 1.0;
            double visualizerMin = Math.Min(sign * visualizer[0], sign * visualizer[1]);
            double visualizerMax = Math.Max(sign * visualizer[0], sign * visualizer[1]);
            double contentMin = Math.Min(sign * content[0], sign * content[1]);
            double contentMax = Math.Max(sign * content[0], sign * content[1]);
            string values = string.Format(CultureInfo.InvariantCulture, " (size {0}, visualizer {1};{2}, content {3};{4}, pull direction mirrored: {5})",
                size, visualizer[0], visualizer[1], content[0], content[1], pullStartsAtFarEnd);

            Verify.IsTrue(size > 0, "The visualizer has a size along the pull" + values);
            Verify.IsTrue(visualizerMin >= -size - tolerance, "The visualizer never moves further away than its hidden position" + values);
            Verify.IsTrue(visualizerMax <= tolerance, "The visualizer never moves past its fully revealed position" + values);
            Verify.IsTrue(visualizerMax >= -size * (1.0 - executionRatio) - tolerance, "The pull revealed the visualizer beyond the execution ratio" + values);
            Verify.IsTrue(contentMin >= -size * contentGiveWayRatio - tolerance, "The content gives way by at most 40% of the visualizer's size" + values);
            Verify.IsTrue(contentMax <= size + tolerance, "The content moves at most by the visualizer's size" + values);
            Verify.IsTrue(contentMax >= size * executionRatio - tolerance, "The pull moved the content beyond the execution ratio of the visualizer's size" + values);
        }

        private static double[] ReadEditRange(string editName)
        {
            Wait.ForIdle();
            string value = new Edit(FindElement.ById(editName)).Value;
            Log.Comment("Current value for " + editName + ": " + value);
            string[] parts = value.Split(';');
            Verify.AreEqual(2, parts.Length, "The page sampled " + editName + " while the visualizer was Interacting or Pending, actual: '" + value + "'");
            if (parts.Length != 2)
            {
                return new[] { double.NaN, double.NaN };
            }
            return new[] { double.Parse(parts[0], CultureInfo.InvariantCulture), double.Parse(parts[1], CultureInfo.InvariantCulture) };
        }

        // Drags from near the edge that the pull starts at, so that the whole gesture stays inside the ScrollViewer.
        private static void Pull(UIObject scrollViewer, Direction gesture)
        {
            var bounds = scrollViewer.BoundingRectangle;
            Point start;
            switch (gesture)
            {
                case Direction.South:
                    start = new Point(bounds.Left + bounds.Width / 2, bounds.Top + c_edgeInset);
                    break;
                case Direction.North:
                    start = new Point(bounds.Left + bounds.Width / 2, bounds.Bottom - c_edgeInset);
                    break;
                case Direction.East:
                    start = new Point(bounds.Left + c_edgeInset, bounds.Top + bounds.Height / 2);
                    break;
                default:
                    start = new Point(bounds.Right - c_edgeInset, bounds.Top + bounds.Height / 2);
                    break;
            }

            InputHelper.Pan(scrollViewer, start, c_pullDistance, gesture, InputHelper.DefaultPanHoldDuration, 0.0f, c_pullDurationMs);
            Wait.ForIdle();
        }

        [TestMethod]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void ScrollingAwayFromTheStartCancelsThePull()
        {
            using (var setup = new TestSetupHelper("ScrollViewerAdapterCoverage Tests"))
            {
                // The page scrolls the ScrollViewer away from the start as soon as the pull is under way.
                InputHelper.Tap(FindElement.ById("ScrollAwayButton"));
                Wait.ForIdle();

                UIObject scrollViewer = FindElement.ById("PullScrollViewer");
                Verify.IsNotNull(scrollViewer, "Verifying that we found the ScrollViewer");

                Pull(scrollViewer, Direction.South);
                LogEdits();

                string states = new Edit(FindElement.ById("StateLog")).Value;
                Verify.AreEqual(100.0, ReadEditNumber("VerticalOffset"), "The page scrolled the ScrollViewer away from the start twice (50, then 100).");

                // Read by the page while the contact was still held: the first scroll keeps the pull going and the second one
                // ends it. A pull that only ended with the release would still be interacting at the second scroll.
                Verify.AreEqual("50:True;100:False;", new Edit(FindElement.ById("InteractingAtScrollAway")).Value,
                    "IsInteractingForRefresh while the contact is held, after the first and after the second scroll");
                WaitForEditValue("InteractingForRefresh", "False");

                if (states.StartsWith("Pending>", StringComparison.Ordinal))
                {
                    // The pull jumped straight to Pending (the visualizer allows that when the first ratio is already
                    // beyond the execution ratio). Ending the interaction while Pending counts as letting go: it refreshes.
                    Log.Comment("The pull jumped from Idle to Pending: verifying that the scroll-away ended it like a release.");
                    Verify.IsTrue(states.StartsWith("Pending>[offset 50: Pending]Refreshing>Idle>", StringComparison.Ordinal), "The pull went on after the first scroll and the second one ended it, which refreshes from Pending, actual states: " + states);
                    WaitForEditValue("RefreshCount", "1");
                    return;
                }

                Verify.IsTrue(states.StartsWith("Interacting>[offset 50: Interacting]Idle>", StringComparison.Ordinal), "The pull went on after the first scroll and was ended by the second one, without becoming Pending, actual states: " + states);
                Verify.IsFalse(states.Contains("Pending") || states.Contains("Refreshing"), "A pull that is ended by scrolling does not refresh, actual states: " + states);
                Verify.AreEqual("0", new Edit(FindElement.ById("RefreshCount")).Value, "Scrolling away from the start does not refresh.");
            }
        }

        [TestMethod]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void PullingWhileScrolledAwayFromTheStartOnlyPeeks()
        {
            using (var setup = new TestSetupHelper("ScrollViewerAdapterCoverage Tests"))
            {
                InputHelper.Tap(FindElement.ById("ScrolledAwayButton"));
                Wait.ForIdle();

                UIObject scrollViewer = FindElement.ById("PullScrollViewer");
                Verify.IsNotNull(scrollViewer, "Verifying that we found the ScrollViewer");

                Pull(scrollViewer, Direction.South);
                LogEdits();

                // A pull that starts while the ScrollViewer is not at the edge only shows the visualizer.
                string states = new Edit(FindElement.ById("StateLog")).Value;
                Verify.IsTrue(states.StartsWith("Peeking>", StringComparison.Ordinal), "The visualizer peeked, actual states: " + states);
                Verify.IsFalse(states.Contains("Interacting") || states.Contains("Pending") || states.Contains("Refreshing"), "A pull that starts away from the edge does not refresh, actual states: " + states);
                Verify.AreEqual("0", new Edit(FindElement.ById("RefreshCount")).Value, "Pulling while scrolled away from the start does not refresh.");
            }
        }

        [TestMethod]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
        public void SwipingAlongTheOtherAxisScrollsWithoutPulling()
        {
            using (var setup = new TestSetupHelper("ScrollViewerAdapterCoverage Tests"))
            {
                InputHelper.Tap(FindElement.ById("TopToBottomButton"));
                Wait.ForIdle();

                UIObject scrollViewer = FindElement.ById("PullScrollViewer");
                Verify.IsNotNull(scrollViewer, "Verifying that we found the ScrollViewer");
                double horizontalBefore = ReadEditNumber("HorizontalOffset");

                // A top-to-bottom pull only takes vertical manipulations: a horizontal swipe scrolls the ScrollViewer.
                var bounds = scrollViewer.BoundingRectangle;
                var start = new Point(bounds.Left + c_edgeInset, bounds.Top + bounds.Height / 2);
                InputHelper.Pan(scrollViewer, start, c_pullDistance, Direction.East, InputHelper.DefaultPanHoldDuration, 0.0f, c_pullDurationMs);
                Wait.ForIdle();
                LogEdits();

                Verify.IsTrue(ReadEditNumber("HorizontalOffset") < horizontalBefore, "The horizontal swipe scrolled the ScrollViewer.");
                Verify.AreEqual("0", new Edit(FindElement.ById("RefreshCount")).Value, "A swipe along the other axis does not refresh.");

                // The swipe ends with the ScrollViewer's own manipulation: the provider is not left interacting.
                WaitForEditValue("InteractingForRefresh", "False");
            }
        }

        private static void LogEdits()
        {
            foreach (var name in new[] { "RefreshCount", "VerticalOffset", "HorizontalOffset", "StateLog", "VisualizerSize", "VisualizerTranslation", "ContentTranslation", "InteractingForRefresh", "InteractingAtScrollAway" })
            {
                Log.Comment("Page state " + name + " = " + new Edit(FindElement.ById(name)).Value);
            }
        }

        private static double ReadEditNumber(string editName)
        {
            Wait.ForIdle();
            string value = new Edit(FindElement.ById(editName)).Value;
            Log.Comment("Current value for " + editName + ": " + value);
            return double.Parse(value, CultureInfo.InvariantCulture);
        }

        private static void WaitForEditValue(string editName, string editValue)
        {
            Wait.ForIdle();
            Edit edit = new Edit(FindElement.ById(editName));
            Verify.IsNotNull(edit);
            Log.Comment("Current value for " + editName + ": " + edit.Value);
            if (edit.Value != editValue)
            {
                using (var waiter = new ValueChangedEventWaiter(edit, editValue))
                {
                    Log.Comment("Waiting for " + editName + " to be set to " + editValue);
                    bool success = waiter.TryWait(TimeSpan.FromSeconds(3));
                    Log.Comment("Current value for " + editName + ": " + edit.Value);
                    Verify.IsTrue(success || edit.Value == editValue, "Waiting for " + editName + " to become " + editValue);
                }
            }
        }
    }
}
