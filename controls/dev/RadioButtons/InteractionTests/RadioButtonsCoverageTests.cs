// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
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
    [TestClass]
    public class RadioButtonsCoverageTests
    {
        RadioButtonsTestPageElements elements;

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

        // Scenario: 10 string items with AccessKey "r" on the RadioButtons and nothing selected; invoke the access key (Alt, then
        //     "r"). Then select item 0 with the page's button (focus leaves the group) and invoke it again; then select item 3
        //     and invoke it once more.
        // Expected: with no selection the access key puts focus on the first item without selecting it; with an item selected
        //     (0, then 3) it puts focus on that selected item; with focus on an UNselected item inside the group (reached with
        //     Ctrl+Up from the selected item 3) it moves focus back to the selected item and leaves the selection alone.
        // Failure means: RadioButtons::OnAccessKeyInvoked does not move focus into the group when its access key is invoked,
        //     so the access key does nothing for keyboard users.
        [TestMethod]
        public void AccessKeyMovesFocusIntoTheRadioButtons()
        {
            using (var setup = new TestSetupHelper(new[] { "RadioButtons Tests", "RadioButtons Test" }))
            {
                elements = new RadioButtonsTestPageElements();
                SetNumberOfItems(10);

                Verify.IsFalse(HasFocus(), "The RadioButtons start without focus.");
                UseAccessKey();
                WaitForFocusedIndex(0);
                Verify.AreEqual(0, GetFocusedIndex(), "With no selection the access key focuses the first item.");
                Verify.AreEqual(-1, GetSelectedIndex(), "Focusing through the access key does not select.");

                SelectByIndex(0);
                WaitForFocusedIndex(-1);
                Verify.AreEqual(0, GetSelectedIndex());
                Verify.AreEqual(-1, GetFocusedIndex(), "Using the page's button moved focus out of the group.");
                Verify.IsFalse(HasFocus());

                UseAccessKey();
                WaitForFocusedIndex(0);
                Verify.AreEqual(0, GetFocusedIndex(), "With item 0 selected the access key focuses it.");
                Verify.AreEqual(0, GetSelectedIndex());

                SelectByIndex(3);
                WaitForFocusedIndex(-1);
                Verify.AreEqual(3, GetSelectedIndex());
                Verify.IsFalse(HasFocus());

                UseAccessKey();
                WaitForFocusedIndex(3);
                Verify.AreEqual(3, GetFocusedIndex(), "With item 3 selected the access key focuses it.");
                Verify.AreEqual(3, GetSelectedIndex());

                Log.Comment("Move focus to the unselected item 2 inside the group with Ctrl+Up (selection does not follow focus).");
                KeyboardHelper.PressDownModifierKey(ModifierKey.Control);
                KeyboardHelper.PressKey(Key.Up);
                KeyboardHelper.ReleaseModifierKey(ModifierKey.Control);
                WaitForFocusedIndex(2);
                Verify.AreEqual(2, GetFocusedIndex(), "Ctrl+Up moved focus to item 2 inside the group.");
                Verify.AreEqual(3, GetSelectedIndex(), "Ctrl+arrow moves focus without changing the selection.");

                Log.Comment("Invoke the access key while focus is on an unselected item of the group.");
                UseAccessKey();
                WaitForFocusedIndex(3);
                Verify.AreEqual(3, GetFocusedIndex(), "The access key moves focus to the SELECTED item, not the first item or the focused one.");
                Verify.AreEqual(3, GetSelectedIndex(), "Invoking the access key does not change the selection.");
            }
        }

        // Scenario: 3 items in a single column; focus the last item and press the gamepad D-pad down, then focus the first
        //     item and press D-pad up.
        // Expected: each press moves focus out of the RadioButtons in the direction of the press (down: forward to the next
        //     focusable element after the group, the first item of the RadioButtons below it; up: backward to an element above
        //     the group) and the selection stays on the item that was selected.
        // Failure means: RadioButtons::OnChildPreviewKeyDown traps gamepad focus inside the group at its first and last item,
        //     or moves it in the wrong direction (Next/Previous swapped) instead of letting the D-pad leave it.
        [TestMethod]
        public void GamepadDPadLeavesTheRadioButtonsAtItsEdges()
        {
            using (var setup = new TestSetupHelper(new[] { "RadioButtons Tests", "RadioButtons Test" }))
            {
                elements = new RadioButtonsTestPageElements();
                SetNumberOfItems(3);

                FocusItem(2);
                WaitForFocusedIndex(2);
                Verify.AreEqual(2, GetSelectedIndex());
                Verify.AreEqual(2, GetFocusedIndex(), "The last item has focus.");
                var lastItemRectangle = UIObject.Focused.BoundingRectangle;
                GamepadHelper.PressButton(null, GamepadButton.DPadDown);
                WaitForRadioButtonsFocus(false);
                Verify.IsFalse(HasFocus(), "D-pad down from the last item leaves the RadioButtons.");
                Verify.AreEqual(2, GetSelectedIndex(), "Leaving the group does not change the selection.");
                var afterDown = UIObject.Focused;
                Verify.IsNotNull(afterDown, "Something has keyboard focus after D-pad down.");
                Verify.AreEqual("TheRadioButton", afterDown.AutomationId, "D-pad down moves focus forward to the next focusable element after the group (the first item of the RadioButtons below it).");
                Verify.IsTrue(afterDown.BoundingRectangle.Top >= lastItemRectangle.Bottom, "The element that received focus is below the group's last item.");

                FocusItem(0);
                WaitForFocusedIndex(0);
                Verify.AreEqual(0, GetSelectedIndex());
                Verify.AreEqual(0, GetFocusedIndex(), "The first item has focus.");
                var firstItemRectangle = UIObject.Focused.BoundingRectangle;
                GamepadHelper.PressButton(null, GamepadButton.DPadUp);
                WaitForRadioButtonsFocus(false);
                Verify.IsFalse(HasFocus(), "D-pad up from the first item leaves the RadioButtons.");
                Verify.AreEqual(0, GetSelectedIndex(), "Leaving the group does not change the selection.");
                var afterUp = UIObject.Focused;
                Verify.IsNotNull(afterUp, "Something has keyboard focus after D-pad up.");
                Verify.IsTrue(afterUp.BoundingRectangle.Bottom <= firstItemRectangle.Top, "D-pad up moves focus backward to an element above the group's first item.");
                Verify.AreNotEqual("TheRadioButton", afterUp.AutomationId, "D-pad up does not move focus forward to the RadioButtons below.");
            }
        }

        // The page reports focus changes through UI text, which can lag the input by a few ticks: wait (bounded) until the
        // page shows the expected state; the callers then assert the final value, so a timeout is reported as a failed assert.
        void WaitForFocusedIndex(int expected)
        {
            var stopwatch = System.Diagnostics.Stopwatch.StartNew();
            while (GetFocusedIndex() != expected && stopwatch.ElapsedMilliseconds < FocusWaitTimeoutMs)
            {
                Wait.ForIdle();
            }
        }

        void WaitForRadioButtonsFocus(bool expected)
        {
            var stopwatch = System.Diagnostics.Stopwatch.StartNew();
            while (HasFocus() != expected && stopwatch.ElapsedMilliseconds < FocusWaitTimeoutMs)
            {
                Wait.ForIdle();
            }
        }

        const int FocusWaitTimeoutMs = 5000;

        void UseAccessKey()
        {
            // Enter access key display mode with a bare Alt press, then type the key, like the MenuBar access key tests.
            KeyboardHelper.PressDownModifierKey(ModifierKey.Alt);
            KeyboardHelper.ReleaseModifierKey(ModifierKey.Alt);
            Wait.ForIdle();
            TextInput.SendText("r");
            Wait.ForIdle();
        }

        void SetNumberOfItems(int items)
        {
            elements.GetNumberOfItemsTextBlock().SetValue(items.ToString());
            elements.GetSetNumberOfItemsButton().Click();
        }

        void SelectByIndex(int index)
        {
            elements.GetIndexToSelectTextBlock().SetValue(index.ToString());
            elements.GetSelectByIndexButton().Click();
        }

        void FocusItem(int index)
        {
            SelectByIndex(index);
            elements.GetFocusSelectedItemButton().Click();
        }

        bool HasFocus()
        {
            return elements.GetRadioButtonsHasFocusCheckBox().ToggleState == ToggleState.On;
        }

        int GetSelectedIndex()
        {
            return Int32.Parse(elements.GetSelectedIndexTextBlock().DocumentText);
        }

        int GetFocusedIndex()
        {
            return Int32.Parse(elements.GetFocusedIndexTextBlock().DocumentText);
        }
    }
}
