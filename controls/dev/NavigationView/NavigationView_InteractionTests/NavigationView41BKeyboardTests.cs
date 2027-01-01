// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.NavigationViewTests
{
    [TestClass]
    public partial class NavigationView41BKeyboardTests : NavigationViewTestsBase
    {
        private const string TestPageAutomationName = "NavigationView 41B Keyboard Tests";

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestMethod]
        public void HomeAndEndSkipDisabledBoundariesWithoutChangingSelection()
        {
            using (var setup = new TestSetupHelper(TestPageAutomationName))
            {
                var middle = FindElement.ById("NV41BSelected");
                var first = FindElement.ById("NV41BParent");
                var last = FindElement.ById("NV41BLast");
                var disabledFirst = FindElement.ById("NV41BDisabledFirst");
                var disabledLast = FindElement.ById("NV41BDisabledLast");
                var selected = UIProperty.Get("SelectionItem.IsSelected");
                VerifyArranged(disabledFirst, "disabled first item");
                VerifyArranged(first, "first enabled item");
                VerifyArranged(middle, "initially selected item");
                VerifyArranged(last, "last enabled item");
                VerifyArranged(disabledLast, "disabled last item");
                middle.SetFocus();
                Wait.ForIdle();
                Verify.IsTrue(middle.HasKeyboardFocus);
                Verify.IsFalse(disabledFirst.IsEnabled);
                Verify.IsFalse(disabledLast.IsEnabled);
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)));

                KeyboardHelper.PressKey(Key.End);
                Wait.ForIdle();
                Verify.AreEqual(true, last.HasKeyboardFocus, "End should reach the last enabled menu item.");
                Verify.IsFalse(disabledLast.HasKeyboardFocus);
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)));
                Verify.AreEqual(false, Convert.ToBoolean(last.GetProperty(selected)));

                KeyboardHelper.PressKey(Key.Home);
                Wait.ForIdle();
                Verify.AreEqual(true, first.HasKeyboardFocus, "Home should reach the first enabled menu item.");
                Verify.IsFalse(disabledFirst.HasKeyboardFocus);
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)));
                Verify.AreEqual(false, Convert.ToBoolean(first.GetProperty(selected)));
            }
        }

        [TestMethod]
        public void UpFallsBackToParentWhenItsExpandedChildCannotTakeFocus()
        {
            using (var setup = new TestSetupHelper(TestPageAutomationName))
            {
                var parent = FindElement.ById("NV41BParent");
                var child = FindElement.ById("NV41BDisabledChild");
                var middle = FindElement.ById("NV41BSelected");
                var selected = UIProperty.Get("SelectionItem.IsSelected");
                VerifyArranged(parent, "expanded parent");
                VerifyArranged(child, "disabled child");
                VerifyArranged(middle, "initially selected sibling");
                Verify.IsGreaterThan(child.BoundingRectangle.Top, parent.BoundingRectangle.Top, "The disabled child must be displayed below its parent.");
                Verify.IsGreaterThan(middle.BoundingRectangle.Top, child.BoundingRectangle.Top, "The selected sibling must be below the expanded branch.");
                Verify.AreEqual("Fixture XY: RootGrid=Disabled; MenuItemsHost=Disabled", middle.GetProperty(UIProperty.Get("HelpText")),
                    "Disable directional focus on the template root and active menu repeater so neither mimics the control's Up fallback.");
                Verify.IsFalse(child.IsEnabled, "The expanded child must be present but unable to accept focus.");
                middle.SetFocus();
                Wait.ForIdle();
                Verify.IsTrue(middle.HasKeyboardFocus);
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)), "Up must start from the selected sibling.");

                KeyboardHelper.PressKey(Key.Up);
                Wait.ForIdle();
                Verify.AreEqual(true, parent.HasKeyboardFocus, "Up should fall back to the enabled parent, not the disabled child.");
                Verify.IsFalse(child.HasKeyboardFocus);
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)), "Focus movement alone must not change selection.");
                Verify.AreEqual(false, Convert.ToBoolean(parent.GetProperty(selected)));
            }
        }

        [TestMethod]
        public void TabAndShiftTabEnterAndExitMenuWhenSelectedItemIsDisabled()
        {
            using (var setup = new TestSetupHelper(TestPageAutomationName))
            {
                var togglePaneButton = new Button(FindElement.ById("TogglePaneButton"));
                var disabledFirst = FindElement.ById("NV41BDisabledFirst");
                var firstEnabled = FindElement.ById("NV41BParent");
                var lastEnabled = FindElement.ById("NV41BLast");
                var afterMenuButton = new Button(FindElement.ById("NV41BSelectDisabledButton"));
                var selected = UIProperty.Get("SelectionItem.IsSelected");

                // Positive control 1: with the default enabled middle item selected, Tab from TogglePaneButton
                // must redirect to that middle item rather than stopping on the first enabled item.
                var middle = FindElement.ById("NV41BSelected");
                togglePaneButton.SetFocus();
                Wait.ForIdle();
                Verify.IsTrue(togglePaneButton.HasKeyboardFocus);

                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(middle.HasKeyboardFocus, "Tab into the menu with an enabled middle SelectedItem must redirect to that selected item.");

                afterMenuButton.Invoke();
                Wait.ForIdle();
                Verify.IsFalse(disabledFirst.IsEnabled, "Precondition: the selected item must be disabled.");
                Verify.AreEqual(true, Convert.ToBoolean(disabledFirst.GetProperty(selected)), "Precondition: the disabled item must be selected.");

                togglePaneButton.SetFocus();
                Wait.ForIdle();
                Verify.IsTrue(togglePaneButton.HasKeyboardFocus);

                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(firstEnabled.HasKeyboardFocus, "Tab into the menu with a disabled SelectedItem must land on the first enabled item.");

                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(afterMenuButton.HasKeyboardFocus, "Tab from the menu must move focus to the control after the NavigationView menu.");

                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Wait.ForIdle();
                Verify.IsTrue(lastEnabled.HasKeyboardFocus, "Shift+Tab into the menu with a disabled SelectedItem must land on the last enabled item.");

                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Wait.ForIdle();
                Verify.IsTrue(togglePaneButton.HasKeyboardFocus, "Shift+Tab from the menu must return focus to TogglePaneButton.");

                // Positive control 2: a disabled selected first item with AllowFocusWhenDisabled=true still
                // receives Shift+Tab redirect from afterMenuButton (proving OnRepeaterGettingFocus redirected
                // away from lastEnabled).
                var allowFocusDisabledButton = new Button(FindElement.ById("NV41BAllowFocusDisabledButton"));
                allowFocusDisabledButton.Invoke();
                Wait.ForIdle();

                afterMenuButton.SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Wait.ForIdle();
                Verify.IsTrue(disabledFirst.HasKeyboardFocus, "Shift+Tab into the menu with AllowFocusWhenDisabled=true on the disabled SelectedItem must still redirect to it.");

                // Selected enabled child under a Collapsed expanded parent must not trap Tab focus.
                var selectCollapsedChildButton = new Button(FindElement.ById("NV41BSelectCollapsedChildButton"));
                selectCollapsedChildButton.Invoke();
                Wait.ForIdle();

                togglePaneButton.SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(middle.HasKeyboardFocus, "Tab into the menu when the selected child's ancestor is Collapsed must land on the first visible enabled item.");
            }
        }

        [TestMethod]
        public void TabAndShiftTabFocusTheChildOfASelectedItemThatIsNotATabStop()
        {
            using (var setup = new TestSetupHelper(TestPageAutomationName))
            {
                var togglePaneButton = new Button(FindElement.ById("TogglePaneButton"));
                var firstEnabled = FindElement.ById("NV41BParent");
                var middle = FindElement.ById("NV41BSelected");
                var afterMenuButton = new Button(FindElement.ById("NV41BSelectDisabledButton"));
                var selected = UIProperty.Get("SelectionItem.IsSelected");

                new Button(FindElement.ById("NV41BNonTabStopWithChildButton")).Invoke();
                Wait.ForIdle();
                var selectedAction = FindElement.ById("NV41BSelectedAction");
                Verify.IsNotNull(selectedAction, "The selected item must contain a button.");

                togglePaneButton.SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(selectedAction.HasKeyboardFocus, "Tab into the menu must focus the button inside the selected item.");
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)));
                Verify.AreEqual(false, Convert.ToBoolean(firstEnabled.GetProperty(selected)), "Entering the menu must not select another item.");

                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(afterMenuButton.HasKeyboardFocus, "Tab from the button must leave the menu.");

                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Wait.ForIdle();
                Verify.IsTrue(selectedAction.HasKeyboardFocus, "Shift+Tab into the menu must focus the button inside the selected item.");
                Verify.AreEqual(true, Convert.ToBoolean(middle.GetProperty(selected)), "Entering the menu must not select another item.");

                // With nothing focusable inside, Tab must still enter the menu.
                new Button(FindElement.ById("NV41BNonTabStopWithoutChildButton")).Invoke();
                Wait.ForIdle();
                togglePaneButton.SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
                Verify.IsTrue(firstEnabled.HasKeyboardFocus, "Tab into the menu must land on the first enabled item when the selected item cannot take focus.");
            }
        }

        private static void VerifyArranged(UIObject item, string description)
        {
            Verify.IsNotNull(item, "The test page must expose the " + description + " through UI Automation.");
            var bounds = item.BoundingRectangle;
            Verify.IsGreaterThan(bounds.Width, 0, "The " + description + " must have an arranged width.");
            Verify.IsGreaterThan(bounds.Height, 0, "The " + description + " must have an arranged height.");
        }
    }
}
