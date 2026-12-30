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
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Mouse-driven AnnotatedScrollBar scenarios on AnnotatedScrollBarCoveragePage: the detail label ToolTip with
    // DetailLabelRequested content (DataTemplate and DataTemplateSelector DetailLabelTemplate), Click/Drag Scrolling kinds
    // with IScrollController.IsScrollingWithMouseChanged, disabling the control while the pointer is captured, and
    // clicking while the controller is detached from the ScrollPresenter.
    [TestClass]
    public class AnnotatedScrollBarCoverageInteractionTests
    {
        private const string c_incrementButtonId = "PART_VerticalIncrementRepeatButton";

        // Offsets from the Increment RepeatButton's clickable point (top of the control) into PART_VerticalGrid.
        private const int c_gridOffsetY1 = 100;
        private const int c_gridOffsetY2 = 160;
        private const int c_gridOffsetY3 = 220;

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
        [TestProperty("MUXControlsTestSuite", "SuiteB")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
            Context.RawContext.Activate();
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        [TestMethod]
        [TestProperty("Description", "Hovers PART_VerticalGrid with DetailLabelRequested content: the detail label ToolTip opens with the requested content in the DataTemplate DetailLabelTemplate at the pointer offset; a pointer move at the same vertical offset does not request a new detail label; leaving the control closes the ToolTip.")]
        public void DetailLabelToolTipShowsRequestedContentWithDataTemplate()
        {
            using (var setup = new TestSetupHelper(new[] { "AnnotatedScrollBar Tests", "navigateToCoverage" }))
            {
                Button incrementButton = new Button(FindElement.ById(c_incrementButtonId));
                Verify.IsNotNull(incrementButton, "Increment RepeatButton found");
                CheckBox chkDetailLabelContent = new CheckBox(FindElement.ById("chkDetailLabelContent"));

                Log.Comment("Enable detail label content.");
                chkDetailLabelContent.Toggle();
                Wait.ForIdle();

                Log.Comment("Hover the AnnotatedScrollBar.");
                InputHelper.MoveMouse(incrementButton, 0, c_gridOffsetY1);
                WaitForEditValue("txtToolTipIsOpen", "True");

                Verify.AreEqual("Template", ReadEdit("txtToolTipTemplateKind"), "The DataTemplate DetailLabelTemplate is applied to the ToolTip content");
                string toolTipContent = ReadEdit("txtToolTipContent");
                Verify.IsTrue(toolTipContent.StartsWith("Detail ", StringComparison.Ordinal), "ToolTip shows the requested content: " + toolTipContent);
                int requestedCount = ReadEditInt("txtDetailLabelRequestedCount");
                Verify.IsTrue(requestedCount >= 1, "DetailLabelRequested raised: " + requestedCount);

                double[] placementRect = ReadEditDoubles("txtToolTipPlacementRect", 4);
                Verify.IsTrue(placementRect[1] > 0.0, "PlacementRect.Y is the pointer offset inside the grid: " + placementRect[1]);

                Log.Comment("Move the pointer horizontally at the same vertical offset.");
                InputHelper.MoveMouse(incrementButton, -2, c_gridOffsetY1);
                Wait.ForIdle();
                Verify.AreEqual("True", ReadEdit("txtToolTipIsOpen"), "ToolTip stays open");
                VerifyDetailLabelRequestsForPointerMoves(ReadEdit("txtEventLog"));

                Log.Comment("Move the pointer to another vertical offset.");
                int requestedCountBeforeNewOffset = ReadEditInt("txtDetailLabelRequestedCount");
                InputHelper.MoveMouse(incrementButton, -2, c_gridOffsetY2);
                Wait.ForIdle();
                Verify.IsTrue(ReadEditInt("txtDetailLabelRequestedCount") > requestedCountBeforeNewOffset, "A detail label is requested for a new vertical offset");
                VerifyDetailLabelRequestsForPointerMoves(ReadEdit("txtEventLog"));

                Log.Comment("Leave the AnnotatedScrollBar.");
                InputHelper.MoveMouse(chkDetailLabelContent, 0, 0);
                WaitForEditValue("txtToolTipIsOpen", "False");
                Verify.AreEqual("0", ReadEdit("txtScrollingCount"), "Hovering does not scroll");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Hovers PART_VerticalGrid with a DataTemplateSelector DetailLabelTemplate: the ToolTip content uses the selector (and no DataTemplate); switching back to a DataTemplate re-applies the DataTemplate on the next hover.")]
        public void DetailLabelToolTipAppliesDetailLabelTemplateSelector()
        {
            using (var setup = new TestSetupHelper(new[] { "AnnotatedScrollBar Tests", "navigateToCoverage" }))
            {
                Button incrementButton = new Button(FindElement.ById(c_incrementButtonId));
                Verify.IsNotNull(incrementButton, "Increment RepeatButton found");
                CheckBox chkDetailLabelContent = new CheckBox(FindElement.ById("chkDetailLabelContent"));
                CheckBox chkUseDetailLabelTemplateSelector = new CheckBox(FindElement.ById("chkUseDetailLabelTemplateSelector"));

                chkDetailLabelContent.Toggle();
                Log.Comment("Use a DataTemplateSelector DetailLabelTemplate.");
                chkUseDetailLabelTemplateSelector.Toggle();
                Wait.ForIdle();
                Verify.AreEqual("0", ReadEdit("txtSelectorCallCount"), "Selector not used before hovering");

                InputHelper.MoveMouse(incrementButton, 0, c_gridOffsetY1);
                WaitForEditValue("txtToolTipIsOpen", "True");
                Verify.AreEqual("Selector", ReadEdit("txtToolTipTemplateKind"), "The DataTemplateSelector (without a DataTemplate) is applied to the ToolTip content");
                Verify.IsTrue(ReadEditInt("txtSelectorCallCount") >= 1, "The selector chose the ToolTip content template");
                Verify.IsTrue(ReadEdit("txtToolTipContent").StartsWith("Detail ", StringComparison.Ordinal), "ToolTip shows the requested content");

                Log.Comment("Leave the control and switch back to the DataTemplate.");
                InputHelper.MoveMouse(chkDetailLabelContent, 0, 0);
                WaitForEditValue("txtToolTipIsOpen", "False");
                chkUseDetailLabelTemplateSelector.Toggle();
                Wait.ForIdle();

                InputHelper.MoveMouse(incrementButton, 0, c_gridOffsetY2);
                WaitForEditValue("txtToolTipIsOpen", "True");
                Verify.AreEqual("Template", ReadEdit("txtToolTipTemplateKind"), "The DataTemplate replaces the selector on the next hover");

                InputHelper.MoveMouse(chkDetailLabelContent, 0, 0);
                WaitForEditValue("txtToolTipIsOpen", "False");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Presses, drags and releases the mouse on PART_VerticalGrid: Scrolling is raised with kind Click then Drag (increasing offsets), IScrollController.IsScrollingWithMouseChanged reports true on press and false on release, and the attached ScrollView scrolls.")]
        public void MouseClickAndDragRaiseScrollingKindsAndIsScrollingWithMouseChanged()
        {
            using (var setup = new TestSetupHelper(new[] { "AnnotatedScrollBar Tests", "navigateToCoverage" }))
            {
                Button incrementButton = new Button(FindElement.ById(c_incrementButtonId));
                Verify.IsNotNull(incrementButton, "Increment RepeatButton found");
                Verify.AreEqual("0", ReadEdit("txtScrollViewOffset"), "Initial ScrollView offset");
                Verify.AreEqual(string.Empty, ReadEdit("txtIsScrollingWithMouseChanges"), "No IsScrollingWithMouse change yet");

                double clickOffset = 0.0;
                bool buttonDown = false;
                try
                {
                    Log.Comment("Press the left mouse button on the grid.");
                    InputHelper.LeftMouseButtonDown(incrementButton, 0, c_gridOffsetY1);
                    buttonDown = true;
                    WaitForEditValue("txtIsScrollingWithMouseChanges", "True");
                    // The press raises one Click Scrolling event; pointer moves while pressed (including one reported at the
                    // press position) raise Drag Scrolling events.
                    VerifyScrollingKinds(1);
                    VerifyClickRequestsScrollToClickOffset(ReadEdit("txtEventLog"), 1);
                    clickOffset = ReadEditDouble("txtLastScrollingOffset");
                    Verify.IsTrue(clickOffset > 0.0, "Click offset is below the top: " + clickOffset);

                    Log.Comment("Drag down while pressed.");
                    InputHelper.MoveMouse(incrementButton, 0, c_gridOffsetY2);
                    Wait.ForIdle();
                    Verify.AreEqual("Drag", ReadEdit("txtLastScrollingKind"), "Moving while pressed raises a Drag Scrolling event");
                    double dragOffset = ReadEditDouble("txtLastScrollingOffset");
                    Verify.IsTrue(dragOffset > clickOffset, "Dragging down increases the offset: " + dragOffset + " > " + clickOffset);
                    Verify.IsTrue(ReadEditInt("txtScrollingCount") >= 2, "Drag Scrolling event(s) after the Click");
                    Verify.AreEqual("True", ReadEdit("txtIsScrollingWithMouseChanges"), "IsScrollingWithMouse changed only once while pressed");
                }
                finally
                {
                    if (buttonDown)
                    {
                        InputHelper.LeftMouseButtonUp();
                    }
                }

                WaitForEditValue("txtIsScrollingWithMouseChanges", "True,False");
                Wait.ForIdle();
                Verify.IsTrue(ReadEditDouble("txtScrollViewOffset") > 0.0, "The attached ScrollView scrolled");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Disables the AnnotatedScrollBar from its first Drag Scrolling event while the mouse pointer is captured by PART_VerticalGrid: the capture is released, CanScroll becomes false and further mouse moves do not scroll; re-enabling restores CanScroll.")]
        public void DisablingDuringMouseDragReleasesPointerCapture()
        {
            using (var setup = new TestSetupHelper(new[] { "AnnotatedScrollBar Tests", "navigateToCoverage" }))
            {
                Button incrementButton = new Button(FindElement.ById(c_incrementButtonId));
                Verify.IsNotNull(incrementButton, "Increment RepeatButton found");
                CheckBox chkDisableOnDrag = new CheckBox(FindElement.ById("chkDisableOnDrag"));
                WaitForEditValue("txtCanScroll", "True"); // The ScrollPresenter makes the attached controller scrollable.

                chkDisableOnDrag.Toggle();
                Wait.ForIdle();

                bool buttonDown = false;
                try
                {
                    InputHelper.LeftMouseButtonDown(incrementButton, 0, c_gridOffsetY1);
                    buttonDown = true;
                    VerifyScrollingKinds(1);

                    Log.Comment("Drag: the page disables the control from the first Drag Scrolling event.");
                    InputHelper.MoveMouse(incrementButton, 0, c_gridOffsetY2);
                    WaitForEditValue("txtIsEnabled", "False");
                    Verify.AreEqual("Drag", ReadEdit("txtLastScrollingKind"), "The control was disabled from a Drag Scrolling event");
                    Verify.AreEqual("1", ReadEdit("txtCapturesBeforeDisable"), "PART_VerticalGrid had captured the mouse pointer");
                    Verify.AreEqual("0", ReadEdit("txtCapturesAfterDisable"), "Disabling released the pointer capture");
                    Verify.AreEqual("False", ReadEdit("txtCanScroll"), "A disabled control cannot scroll");

                    int scrollingCount = ReadEditInt("txtScrollingCount");
                    Log.Comment("Keep dragging while disabled.");
                    InputHelper.MoveMouse(incrementButton, 0, c_gridOffsetY3);
                    Wait.ForIdle();
                    Verify.AreEqual(scrollingCount, ReadEditInt("txtScrollingCount"), "No Scrolling while disabled");
                }
                finally
                {
                    if (buttonDown)
                    {
                        InputHelper.LeftMouseButtonUp();
                    }
                }

                Button btnEnable = new Button(FindElement.ById("btnEnable"));
                btnEnable.Invoke();
                WaitForEditValue("txtIsEnabled", "True");
                Verify.AreEqual("True", ReadEdit("txtCanScroll"), "Re-enabling restores CanScroll");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Clicks PART_VerticalGrid while the controller is detached from the ScrollPresenter: a Click Scrolling event is raised but the ScrollView does not scroll; after re-attaching, a click scrolls it.")]
        public void ClickWithDetachedControllerRaisesScrollingOnly()
        {
            using (var setup = new TestSetupHelper(new[] { "AnnotatedScrollBar Tests", "navigateToCoverage" }))
            {
                Button incrementButton = new Button(FindElement.ById(c_incrementButtonId));
                Verify.IsNotNull(incrementButton, "Increment RepeatButton found");
                CheckBox chkDetachController = new CheckBox(FindElement.ById("chkDetachController"));

                Log.Comment("Detach the controller.");
                chkDetachController.Toggle();
                Wait.ForIdle();

                InputHelper.LeftClick(incrementButton, 0, c_gridOffsetY2);
                Wait.ForIdle();
                VerifyScrollingKinds(1);
                Verify.IsTrue(ReadEditDouble("txtLastScrollingOffset") > 0.0, "Click offset below the top");
                Verify.AreEqual("0", ReadEdit("txtScrollViewOffset"), "The ScrollView does not scroll for a detached controller");

                Log.Comment("Re-attach the controller and click again.");
                chkDetachController.Toggle();
                Wait.ForIdle();
                InputHelper.LeftClick(incrementButton, 0, c_gridOffsetY2);
                Wait.ForIdle();
                VerifyScrollingKinds(2);
                VerifyClickRequestsScrollToClickOffset(ReadEdit("txtEventLog"), 0);
                Verify.IsTrue(ReadEditDouble("txtScrollViewOffset") > 0.0, "The ScrollView scrolls once the controller is re-attached");
            }
        }

        // Checks the page's event journal (PART_VerticalGrid pointer events, DetailLabelRequested and ToolTip Opened/Closed, in
        // the order they were raised). The control handles each pointer event before the page's journal handler, so a
        // detail label request caused by a move is the journal entry right before that move. Two-sided contract:
        //  - a move to a new vertical offset (including the first move) requests a detail label;
        //  - a move at the same vertical offset as the previous move while the ToolTip is open does not.
        // Both kinds of moves must occur in the journal (the second kind after the ToolTip opened and the horizontal move).
        private static void VerifyDetailLabelRequestsForPointerMoves(string journal)
        {
            string[] entries = journal.Split(';');
            bool isOpen = false;
            string lastMoveOffset = null;
            int newOffsetMoves = 0;
            int unchangedOffsetMovesWhileOpen = 0;
            for (int i = 0; i < entries.Length; i++)
            {
                string entry = entries[i];
                if (entry == "Opened")
                {
                    isOpen = true;
                }
                else if (entry == "Closed")
                {
                    isOpen = false;
                }
                else if (entry.StartsWith("Move@", StringComparison.Ordinal))
                {
                    string offset = entry.Substring("Move@".Length);
                    bool requested = i > 0 && entries[i - 1] == "Requested";
                    if (offset != lastMoveOffset)
                    {
                        newOffsetMoves++;
                        Verify.IsTrue(requested,
                            "A detail label is requested for journal entry #" + i + " (" + entry + "): new offset (previous move offset: " + (lastMoveOffset ?? "none") + ")");
                    }
                    else if (isOpen)
                    {
                        unchangedOffsetMovesWhileOpen++;
                        Verify.IsFalse(requested,
                            "No detail label requested for journal entry #" + i + " (" + entry + "): unchanged offset while the ToolTip is open");
                    }
                    lastMoveOffset = offset;
                }
            }
            Verify.IsTrue(newOffsetMoves >= 1, "The journal contains pointer moves to a new offset: " + newOffsetMoves);
            Verify.IsTrue(unchangedOffsetMovesWhileOpen >= 1, "The journal contains pointer moves at an unchanged offset while the ToolTip is open: " + unchangedOffsetMovesWhileOpen);
        }

        // Verifies from the page's event journal that a press's Click Scrolling event is followed by a ScrollToRequested (raised
        // to the attached consumer) for the same offset: a click scrolls to the clicked offset. clickNumber counts the Click
        // entries in the journal from 1; 0 selects the last one.
        private static void VerifyClickRequestsScrollToClickOffset(string journal, int clickNumber)
        {
            string[] entries = journal.Split(';');
            int clickCount = 0;
            foreach (string entry in entries)
            {
                if (entry.StartsWith("Scrolling:Click@", StringComparison.Ordinal))
                {
                    clickCount++;
                }
            }
            int targetClick = clickNumber == 0 ? clickCount : clickNumber;
            int clicks = 0;
            for (int i = 0; i < entries.Length; i++)
            {
                if (!entries[i].StartsWith("Scrolling:Click@", StringComparison.Ordinal) || ++clicks != targetClick)
                {
                    continue;
                }
                string clickOffset = entries[i].Substring("Scrolling:Click@".Length);
                // Only the click's own request counts: stop at the next Scrolling event (e.g. a same-position Drag), whose
                // ScrollToRequested would otherwise mask a missing click request.
                for (int j = i + 1; j < entries.Length && !entries[j].StartsWith("Scrolling:", StringComparison.Ordinal); j++)
                {
                    if (entries[j].StartsWith("ScrollTo@", StringComparison.Ordinal))
                    {
                        Verify.AreEqual(clickOffset, entries[j].Substring("ScrollTo@".Length), "The click requests a scroll to the clicked offset");
                        return;
                    }
                }
                Verify.Fail("No ScrollToRequested journaled after click #" + clickNumber + " (offset " + clickOffset + ")");
                return;
            }
            Verify.Fail("Click #" + clickNumber + " not found in the event journal");
        }

        // Verifies the Scrolling kinds recorded by the page since navigation: every mouse press on PART_VerticalGrid raises one
        // Click (the first event), and any other event is a Drag raised by a pointer move while pressed.
        private static void VerifyScrollingKinds(int expectedClickCount)
        {
            string[] kinds = ReadEdit("txtScrollingKinds").Split(',');
            Verify.AreEqual(kinds.Length, ReadEditInt("txtScrollingCount"), "One recorded kind per Scrolling event");
            Verify.AreEqual("Click", kinds[0], "The first Scrolling event is the press (Click)");
            int clickCount = 0;
            foreach (string kind in kinds)
            {
                Verify.IsTrue(kind == "Click" || kind == "Drag", "Pointer input raises Click or Drag Scrolling events only: " + kind);
                if (kind == "Click")
                {
                    clickCount++;
                }
            }
            Verify.AreEqual(expectedClickCount, clickCount, "One Click Scrolling event per press");
        }

        private static string ReadEdit(string automationId)
        {
            Edit edit = new Edit(FindElement.ById(automationId));
            Verify.IsNotNull(edit, automationId + " found");
            string value = edit.Value;
            Log.Comment(automationId + ": " + value);
            return value;
        }

        private static int ReadEditInt(string automationId)
        {
            return int.Parse(ReadEdit(automationId), CultureInfo.InvariantCulture);
        }

        private static double ReadEditDouble(string automationId)
        {
            return double.Parse(ReadEdit(automationId), CultureInfo.InvariantCulture);
        }

        private static double[] ReadEditDoubles(string automationId, int expectedCount)
        {
            string[] parts = ReadEdit(automationId).Split(',');
            Verify.AreEqual(expectedCount, parts.Length, automationId + " value count");
            var values = new double[expectedCount];
            for (int i = 0; i < expectedCount && i < parts.Length; i++)
            {
                values[i] = double.Parse(parts[i], CultureInfo.InvariantCulture);
            }
            return values;
        }

        private static void WaitForEditValue(string automationId, string expectedValue)
        {
            Wait.ForIdle();
            Edit edit = new Edit(FindElement.ById(automationId));
            Verify.IsNotNull(edit, automationId + " found");
            if (edit.Value != expectedValue)
            {
                using (var waiter = new ValueChangedEventWaiter(edit, expectedValue))
                {
                    Log.Comment("Waiting for " + automationId + " to be " + expectedValue);
                    bool success = waiter.TryWait(TimeSpan.FromSeconds(5));
                    if (!success && edit.Value != expectedValue)
                    {
                        Verify.Fail(automationId + " is '" + edit.Value + "', expected '" + expectedValue + "'");
                    }
                }
            }
            Log.Comment(automationId + ": " + edit.Value);
        }
    }
}
