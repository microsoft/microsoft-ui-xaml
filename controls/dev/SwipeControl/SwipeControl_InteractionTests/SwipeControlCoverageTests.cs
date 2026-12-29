// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Common;
using System;
using System.Diagnostics;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class SwipeControlCoverageTests
    {
        // Same touch gesture as SwipeControlTests.PerformSwipe.
        private const int SwipeDistance = 150;
        // Same as the default timeout of SwipeControlTests.WaitForCheckBoxUpdated.
        private const double StateChangeTimeoutMs = 4000;

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS5)] // Touch input injection is only supported on RS5 and up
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
        [TestProperty("Description", "A mouse click on a closed SwipeControl whose template has a hit-testable InputEater is tapped on the InputEater, is not marked handled and leaves the control closed.")]
        public void ClickingClosedSwipeControlInputEaterLeavesTapUnhandled()
        {
            using (var setup = new TestSetupHelper("SwipeControlCoverage Tests"))
            {
                var tapResult = new TextBlock(FindElement.ByName("TapResult"));
                Verify.AreEqual("None", tapResult.DocumentText, "No tap has been observed yet.");

                var content = FindElement.ByName("RetemplatedContent");

                Log.Comment("Left-click the content of the retemplated SwipeControl; its InputEater covers the content.");
                InputHelper.LeftClick(content, 5, 5);

                Verify.AreEqual("1:InputEater:unhandled:closed", tapResult.DocumentText,
                    "The tap originates on the InputEater, a closed SwipeControl must not handle it, and the control stays closed.");

                // The second click lands far from the first one (and the template's InputEater disables double-tap
                // recognition), so it is reported as a separate Tapped event rather than a DoubleTapped.
                Log.Comment("Click again at another position: the closed control keeps leaving taps unhandled.");
                InputHelper.LeftClick(content, 80, 5);
                Verify.AreEqual("2:InputEater:unhandled:closed", tapResult.DocumentText);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Items appended to or replacing the collection of the side a horizontal SwipeControl is open on are revealed without closing it; a right-click on a revealed item neither invokes it nor dismisses the swipe; LeftItems assigned after loading can be revealed.")]
        public void TouchOpenedHorizontalSwipeControlRevealsChangesToItsItems()
        {
            using (var setup = new TestSetupHelper("SwipeControlCoverage Tests"))
            {
                var touchSwipeH = FindElement.ByName("TouchSwipeH");
                Verify.IsNotNull(touchSwipeH, "TouchSwipeH was found.");
                var openCheckBox = new CheckBox(FindElement.ByName("TouchSwipeHOpenCheckBox"));
                var actionResult = new TextBlock(FindElement.ByName("ActionResult"));
                var invokedItems = new TextBlock(FindElement.ByName("InvokedItems"));
                var lastInteractedState = new TextBlock(FindElement.ByName("LastInteractedState"));

                Log.Comment("Swipe to the west to reveal the RightItems.");
                PerformSwipe(touchSwipeH, Direction.West);
                WaitForToggleState(openCheckBox, ToggleState.On, "A touch swipe to the west opens TouchSwipeH on its RightItems.");
                VerifyRevealedItem("RightA", true, "The RightItems item is revealed.");
                Verify.AreEqual("consistent:TouchSwipeH", lastInteractedState.DocumentText,
                    "The opened control is the last interacted one, and the test hooks queried without a control report its state.");

                Log.Comment("Append an item to the RightItems while the control is open on them.");
                InvokePageButton("AppendRightItem", actionResult);
                VerifyRevealedItem("RightB", true, "An item appended to the open side's SwipeItems is revealed.");
                VerifyRevealedItem("RightA", true, "The previously revealed item is still revealed.");
                Verify.AreEqual(ToggleState.On, openCheckBox.ToggleState, "Changing the open side's items does not close the control.");

                Log.Comment("Replace the RightItems collection while the control is open on it.");
                InvokePageButton("ReplaceRightItems", actionResult);
                VerifyRevealedItem("RightC", true, "The item of the new RightItems collection is revealed.");
                VerifyRevealedItem("RightA", false, "Items of the replaced RightItems collection are no longer revealed.");
                VerifyRevealedItem("RightB", false, "Items of the replaced RightItems collection are no longer revealed.");
                Verify.AreEqual(ToggleState.On, openCheckBox.ToggleState, "Replacing the open side's items does not close the control.");

                Log.Comment("Right-click the revealed item.");
                RightClickRevealedItem("RightC");
                Verify.AreEqual(ToggleState.On, openCheckBox.ToggleState, "A right-click on a revealed item inside the control does not dismiss the swipe.");
                Verify.AreEqual("None", invokedItems.DocumentText, "A right-click does not invoke the revealed item.");

                InvokePageButton("CloseAllSwipeControls", actionResult);
                WaitForToggleState(openCheckBox, ToggleState.Off, "SwipeControl.Close() closes the control.");

                Log.Comment("Assign a one-item LeftItems collection to the loaded control, then swipe to the east.");
                InvokePageButton("AssignLeftItems", actionResult);
                PerformSwipe(touchSwipeH, Direction.East);
                WaitForToggleState(openCheckBox, ToggleState.On, "A single-item LeftItems collection assigned after loading can be revealed by a swipe to the east.");
                VerifyRevealedItem("LeftA", true, "The LeftItems item is revealed.");

                Log.Comment("Append to and then replace the LeftItems while the control is open on them.");
                InvokePageButton("AppendLeftItem", actionResult);
                VerifyRevealedItem("LeftB", true, "An item appended to the open side's SwipeItems is revealed.");
                InvokePageButton("ReplaceLeftItems", actionResult);
                VerifyRevealedItem("LeftC", true, "The item of the new LeftItems collection is revealed.");
                VerifyRevealedItem("LeftA", false, "Items of the replaced LeftItems collection are no longer revealed.");
                Verify.AreEqual(ToggleState.On, openCheckBox.ToggleState, "Changing the open side's items does not close the control.");

                InvokePageButton("CloseAllSwipeControls", actionResult);
                WaitForToggleState(openCheckBox, ToggleState.Off, "SwipeControl.Close() closes the control.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A vertical SwipeControl reveals changes to its open TopItems, handles resizing while open, and an Execute item with BehaviorOnInvoked=RemainOpen keeps it open through touch presses, another control's swipe and item changes until Close() is called.")]
        public void TouchOpenedVerticalSwipeControlRevealsChangesAndRemainsOpenAfterExecute()
        {
            using (var setup = new TestSetupHelper("SwipeControlCoverage Tests"))
            {
                var touchSwipeV = FindElement.ByName("TouchSwipeV");
                Verify.IsNotNull(touchSwipeV, "TouchSwipeV was found.");
                var touchSwipeH = FindElement.ByName("TouchSwipeH");
                Verify.IsNotNull(touchSwipeH, "TouchSwipeH was found.");
                var vOpenCheckBox = new CheckBox(FindElement.ByName("TouchSwipeVOpenCheckBox"));
                var vIdleCheckBox = new CheckBox(FindElement.ByName("TouchSwipeVIdleCheckBox"));
                var hOpenCheckBox = new CheckBox(FindElement.ByName("TouchSwipeHOpenCheckBox"));
                var actionResult = new TextBlock(FindElement.ByName("ActionResult"));
                var invokedItems = new TextBlock(FindElement.ByName("InvokedItems"));

                Log.Comment("Swipe to the south to reveal the TopItems (Reveal mode).");
                PerformSwipe(touchSwipeV, Direction.South);
                WaitForToggleState(vOpenCheckBox, ToggleState.On, "A touch swipe to the south opens TouchSwipeV on its TopItems.");
                WaitForToggleState(vIdleCheckBox, ToggleState.On, "TouchSwipeV comes to rest open.");
                VerifyRevealedItem("TopA", true, "The TopItems item is revealed.");

                InvokePageButton("AppendTopItem", actionResult);
                VerifyRevealedItem("TopB", true, "An item appended to the open side's SwipeItems is revealed.");
                InvokePageButton("ReplaceTopItems", actionResult);
                VerifyRevealedItem("TopC", true, "The item of the new TopItems collection is revealed.");
                VerifyRevealedItem("TopA", false, "Items of the replaced TopItems collection are no longer revealed.");
                InvokePageButton("ResizeTouchSwipeV", actionResult);
                VerifyRevealedItem("TopC", true, "Resizing the open control keeps its item revealed.");
                VerifyRevealedItemSize("TopC", touchSwipeH, expectedWidth: 260, expectedHeight: null);
                Verify.AreEqual(ToggleState.On, vOpenCheckBox.ToggleState, "Changing the items and the size of the open control does not close it.");

                InvokePageButton("CloseAllSwipeControls", actionResult);
                WaitForToggleState(vOpenCheckBox, ToggleState.Off, "SwipeControl.Close() closes the control.");
                WaitForToggleState(vIdleCheckBox, ToggleState.On, "TouchSwipeV comes to rest closed.");
                Verify.AreEqual("None", invokedItems.DocumentText, "No item has been invoked yet.");

                Log.Comment("Swipe to the north past the threshold to execute the BottomItems item (Execute mode, RemainOpen).");
                PerformSwipe(touchSwipeV, Direction.North);
                WaitForToggleState(vOpenCheckBox, ToggleState.On, "The Execute item swipe opens TouchSwipeV.");
                WaitForToggleState(vIdleCheckBox, ToggleState.On, "TouchSwipeV comes to rest open.");
                Verify.AreEqual("BottomExecute", invokedItems.DocumentText, "Swiping past the threshold invokes the Execute item once.");
                VerifyRevealedItem("BottomExecute", true, "The executed RemainOpen item stays revealed.");

                Log.Comment("Resize the control while the RemainOpen Execute item is open.");
                InvokePageButton("ResizeTouchSwipeV", actionResult);
                Verify.AreEqual(ToggleState.On, vOpenCheckBox.ToggleState, "Resizing does not close a RemainOpen Execute item.");
                VerifyRevealedItemSize("BottomExecute", touchSwipeH, expectedWidth: 300, expectedHeight: 120);

                Log.Comment("Tap the open control, where the revealed Execute item now covers it: a RemainOpen Execute item does not let the press start a new manipulation.");
                InputHelper.Tap(touchSwipeV);
                Verify.AreEqual("BottomExecute,BottomExecute", invokedItems.DocumentText, "Tapping the revealed Execute item invokes it again.");
                Verify.AreEqual(ToggleState.On, vOpenCheckBox.ToggleState, "A touch press does not close a RemainOpen Execute item.");
                Verify.AreEqual(ToggleState.On, vIdleCheckBox.ToggleState, "A touch press does not move a RemainOpen Execute item.");

                Log.Comment("Swipe another SwipeControl: it closes the last interacted control only when that control may close.");
                PerformSwipe(touchSwipeH, Direction.West);
                WaitForToggleState(hOpenCheckBox, ToggleState.On, "The other control opens.");
                Verify.AreEqual(ToggleState.On, vOpenCheckBox.ToggleState, "Interacting with another SwipeControl does not close a RemainOpen Execute item.");

                Log.Comment("Replace the Execute item in place, then replace the BottomItems collection, while it is open.");
                InvokePageButton("SetBottomItem", actionResult);
                VerifyRevealedItem("BottomExecuteB", true, "The item set into the open side's SwipeItems is revealed.");
                InvokePageButton("ReplaceBottomItems", actionResult);
                VerifyRevealedItem("BottomExecuteC", true, "The item of the new BottomItems collection is revealed.");
                VerifyRevealedItem("BottomExecuteB", false, "Items of the replaced BottomItems collection are no longer revealed.");
                Verify.AreEqual(ToggleState.On, vOpenCheckBox.ToggleState, "Changing the items of an open RemainOpen Execute side does not close it.");

                Log.Comment("SwipeControl.Close() closes a RemainOpen Execute item.");
                InvokePageButton("CloseAllSwipeControls", actionResult);
                WaitForToggleState(vOpenCheckBox, ToggleState.Off, "Close() closes the RemainOpen Execute item.");
                WaitForToggleState(hOpenCheckBox, ToggleState.Off, "Close() closes the other control.");
                Verify.AreEqual("BottomExecute,BottomExecute", invokedItems.DocumentText, "Changing the items and closing the control invoke no item.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Clicking the hit-testable InputEater of a touch-opened SwipeControl closes it and marks the tap handled; after its template is re-applied the control can still be opened by touch.")]
        public void ClickingInputEaterOfTouchOpenedSwipeControlClosesIt()
        {
            using (var setup = new TestSetupHelper("SwipeControlCoverage Tests"))
            {
                var retemplated = FindElement.ByName("RetemplatedSwipeControl");
                Verify.IsNotNull(retemplated, "RetemplatedSwipeControl was found.");
                var openCheckBox = new CheckBox(FindElement.ByName("RetemplatedOpenCheckBox"));
                var idleCheckBox = new CheckBox(FindElement.ByName("RetemplatedIdleCheckBox"));
                var tapResult = new TextBlock(FindElement.ByName("TapResult"));
                var actionResult = new TextBlock(FindElement.ByName("ActionResult"));

                Log.Comment("Swipe to the west to reveal the RightItems.");
                PerformSwipe(retemplated, Direction.West);
                WaitForToggleState(openCheckBox, ToggleState.On, "A touch swipe to the west opens the retemplated SwipeControl.");
                VerifyRevealedItem("Delete", true, "The RightItems item is revealed.");

                Log.Comment("Click the middle of the open control, where its InputEater covers the content.");
                InputHelper.LeftClick(retemplated);
                string[] tap = tapResult.DocumentText.Split(':');
                Verify.AreEqual(4, tap.Length, "TapResult has the form count:source:handled:state, was '" + tapResult.DocumentText + "'.");
                Verify.AreEqual("InputEater", tap[1], "The click is tapped on the InputEater.");
                Verify.AreEqual("handled", tap[2], "An open SwipeControl handles the InputEater tap.");
                WaitForToggleState(openCheckBox, ToggleState.Off, "Tapping the InputEater of an open SwipeControl closes it.");
                // The control reports closed when its closing animation starts and drops the revealed items when it ends.
                WaitForToggleState(idleCheckBox, ToggleState.On, "The closing animation has ended.");

                // Closing a re-templated control is product concern PC-7 and is not exercised here.
                Log.Comment("Re-apply the control template, then open the control by touch.");
                InvokePageButton("ReapplyRetemplatedTemplate", actionResult);
                PerformSwipe(retemplated, Direction.West);
                WaitForToggleState(openCheckBox, ToggleState.On, "A touch swipe to the west opens the control after its template was re-applied.");
                VerifyRevealedItem("Delete", true, "The RightItems item is revealed with the re-applied template.");
            }
        }

        private static void PerformSwipe(UIObject element, Direction direction)
        {
            InputHelper.Pan(element, SwipeDistance, direction, 1500, 0.001f, 100, false);
            Log.Comment("PerformSwipe {0} completed.", direction);
        }

        private static void WaitForToggleState(CheckBox checkBox, ToggleState state, string message)
        {
            var stopwatch = Stopwatch.StartNew();
            while (checkBox.ToggleState != state && stopwatch.ElapsedMilliseconds < StateChangeTimeoutMs)
            {
                // The event of an earlier change can arrive late and end the wait, so wait for the state itself.
                using (var waiter = checkBox.GetToggledWaiter())
                {
                    if (checkBox.ToggleState != state)
                    {
                        Log.Comment("Waiting up to {0} ms for {1} to become {2}.", StateChangeTimeoutMs, checkBox.Name, state);
                        waiter.TryWait(TimeSpan.FromMilliseconds(Math.Max(1, StateChangeTimeoutMs - stopwatch.ElapsedMilliseconds)));
                    }
                }
            }

            Verify.AreEqual(state, checkBox.ToggleState, message);
        }

        // UI Automation Invoke raises no pointer or key input, so it does not dismiss an open swipe.
        private static void InvokePageButton(string name, TextBlock actionResult)
        {
            Log.Comment("Invoke " + name);
            var button = new Button(FindElement.ByName(name));
            button.Invoke();
            Wait.ForIdle();
            Verify.AreEqual(name + ":ok", actionResult.DocumentText, "The page action " + name + " succeeded.");
        }

        private static void VerifyRevealedItem(string itemText, bool expectedFound, string message)
        {
            ElementCache.Clear();
            using (Context.RawContext.Activate())
            {
                if (expectedFound)
                {
                    Verify.IsNotNull(FindElement.ByName(itemText), message);
                }
                else
                {
                    Verify.IsNull(TryFindElement.ByName(itemText), message);
                }
            }
        }

        // A vertical SwipeControl sizes its revealed items to its own width (and, in Execute mode, to its height too).
        // Sizes are compared in screen pixels; TouchSwipeH (Width="300" in the page) gives the DIP-to-pixel scale.
        private static void VerifyRevealedItemSize(string itemText, UIObject referenceSwipeControl, int expectedWidth, int? expectedHeight)
        {
            const double tolerance = 2;
            double scale = referenceSwipeControl.BoundingRectangle.Width / 300.0;
            ElementCache.Clear();
            using (Context.RawContext.Activate())
            {
                UIObject item = FindElement.ByName(itemText);
                Verify.IsNotNull(item, "The revealed item " + itemText + " was found.");
                var itemBounds = item.BoundingRectangle;
                Log.Comment("Item bounds {0}, scale {1}.", itemBounds, scale);
                Verify.IsTrue(Math.Abs(itemBounds.Width - expectedWidth * scale) <= tolerance,
                    "The revealed item " + itemText + " takes the resized control's width (" + expectedWidth + ").");
                if (expectedHeight.HasValue)
                {
                    Verify.IsTrue(Math.Abs(itemBounds.Height - expectedHeight.Value * scale) <= tolerance,
                        "The revealed Execute item " + itemText + " takes the control's height (" + expectedHeight.Value + ").");
                }
            }
        }

        private static void RightClickRevealedItem(string itemText)
        {
            ElementCache.Clear();
            using (Context.RawContext.Activate())
            {
                UIObject item = FindElement.ByName(itemText);
                Verify.IsNotNull(item, "The revealed item " + itemText + " was found.");
                var bounds = item.BoundingRectangle;
                InputHelper.RightClick(item, bounds.Width / 2, bounds.Height / 2);
            }
        }
    }
}
