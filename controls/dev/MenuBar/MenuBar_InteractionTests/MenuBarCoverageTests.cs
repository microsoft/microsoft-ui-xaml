// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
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
    public class MenuBarCoverageTests
    {
        private static readonly TimeSpan EventTimeout = TimeSpan.FromSeconds(5);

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

        // Scenario: a three-item MenuBar with FlowDirection=RightToLeft; with a menu bar item focused and its flyout closed,
        //     press Right and Left repeatedly, starting from the second item.
        // Expected: the arrows are mirrored: Right moves focus to the previous item and Left to the next one, wrapping around
        //     at both ends (second -> first -> third -> first -> second).
        // Failure means: MenuBarItem::OnMenuBarItemKeyDown ignores FlowDirection, so keyboard navigation in right-to-left
        //     layouts moves against the visual direction of the arrow keys.
        [TestMethod]
        public void ArrowKeysAreMirroredBetweenItemsInRightToLeftMenuBar()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var items = new[]
                {
                    FindElement.ById<Button>("FirstItem"),
                    FindElement.ById<Button>("SecondItem"),
                    FindElement.ById<Button>("ThirdItem"),
                };

                Log.Comment("Focus the second item.");
                items[1].SetFocus();
                Wait.ForIdle();
                Verify.AreEqual("SecondItem", GetFocusedItemId(items), "The second item has focus.");

                Log.Comment("Right moves to the previous item in a right-to-left menu bar.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("FirstItem", GetFocusedItemId(items), "Right from the second item focuses the first item.");

                Log.Comment("Right from the first item wraps to the last item.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("ThirdItem", GetFocusedItemId(items), "Right from the first item focuses the last item.");

                Log.Comment("Left moves to the next item, wrapping from the last item to the first.");
                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("FirstItem", GetFocusedItemId(items), "Left from the last item focuses the first item.");

                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("SecondItem", GetFocusedItemId(items), "Left from the first item focuses the second item.");
            }
        }

        // Scenario: in the same right-to-left MenuBar open the second item's flyout, then press Right, Left and Left.
        // Expected: the open flyout follows the mirrored arrows: Right opens the previous item's flyout (first), then Left
        //     opens the next item's flyout (second) and Left again the third item's flyout; only one flyout is open at a time.
        // Failure means: MenuBarItem::OnPresenterKeyDown ignores FlowDirection, so moving between open menus with the arrow
        //     keys goes against the visual direction in right-to-left layouts.
        [TestMethod]
        public void ArrowKeysAreMirroredBetweenOpenFlyoutsInRightToLeftMenuBar()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var second = FindElement.ById<Button>("SecondItem");

                second.Invoke();
                Verify.AreEqual("Second one", GetOpenFlyoutItems(), "Invoking the second item opens its flyout.");

                Log.Comment("Right opens the previous item's flyout.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("First one", GetOpenFlyoutItems(), "Right opens the first item's flyout and closes the second's.");

                Log.Comment("Left opens the next item's flyout.");
                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("Second one", GetOpenFlyoutItems(), "Left opens the second item's flyout and closes the first's.");

                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("Third one", GetOpenFlyoutItems(), "Left opens the third item's flyout and closes the second's.");

                KeyboardHelper.PressKey(Key.Escape);
                Verify.AreEqual(string.Empty, GetOpenFlyoutItems(), "Escape closes the open flyout.");
            }
        }

        // Scenario: open Menu 2 (whose first item is a submenu-owning MenuFlyoutSubItem and second item is an empty
        //     MenuFlyoutSubItem) and press Left on each item.
        // Expected: Left on both a populated and an empty MenuFlyoutSubItem switches to Menu 1 without throwing.
        // Failure means: MenuBarItem::OnPresenterKeyDown suppresses Left on submenu items or indexes Items[0] on empty submenus.
        [TestMethod]
        public void LeftArrowOnSubMenuItemSwitchesToPreviousTopLevelMenu()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu2 = FindElement.ById<Button>("Menu2Item");
                menu2.Invoke();
                Wait.ForIdle();
                var subItem = FindElement.ByName("Menu 2 sub");
                Verify.IsTrue(subItem.HasKeyboardFocus, "Menu 2 sub should have keyboard focus when Menu 2 opens.");

                Log.Comment("Left on a submenu-owning item in a top-level menu switches to the previous top-level menu.");
                KeyboardHelper.PressKey(Key.Left);
                VerifyElement.Found("Menu 1 leaf", FindBy.Name);
                VerifyElement.NotFound("Menu 2 sub", FindBy.Name);

                Log.Comment("Left on an empty submenu-owning item switches to the previous top-level menu without throwing.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 2 sub", FindBy.Name);
                KeyboardHelper.PressKey(Key.Down);
                var emptySub = FindElement.ByName("Empty sub");
                Verify.IsTrue(emptySub.HasKeyboardFocus, "Empty sub should have keyboard focus after pressing Down.");
                KeyboardHelper.PressKey(Key.Left);
                VerifyElement.Found("Menu 1 leaf", FindBy.Name);
                VerifyElement.NotFound("Empty sub", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: open submenus at depth 1 and depth 2 (and a SplitMenuFlyoutItem submenu) inside a MenuBarItem, then
        //     navigate with Left and Right arrows.
        // Expected: Right opens a submenu; Left inside a submenu closes only that submenu and returns focus to its owner;
        //     Right on a leaf item inside a submenu at any depth closes the menu tree and opens the next top-level menu
        //     (wrapping from the last menu to the first).
        // Failure means: sub-presenters do not forward unhandled horizontal arrows to MenuBarItem or submenu owners overwrite Handled.
        [TestMethod]
        public void RightAndLeftArrowNavigationInsideSubMenus()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu2 = FindElement.ById<Button>("Menu2Item");
                menu2.Invoke();
                Wait.ForIdle();
                Verify.IsTrue(FindElement.ByName("Menu 2 sub").HasKeyboardFocus, "Menu 2 sub should be focused.");

                Log.Comment("Right opens the submenu; Left closes it and returns focus to the parent item.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(FindElement.ByName("Sub leaf").HasKeyboardFocus, "Sub leaf should be focused inside the submenu.");

                KeyboardHelper.PressKey(Key.Left);
                VerifyElement.NotFound("Sub leaf", FindBy.Name);
                Verify.IsTrue(FindElement.ByName("Menu 2 sub").HasKeyboardFocus, "Focus should return to Menu 2 sub.");

                Log.Comment("A second Left from the parent submenu item switches to the previous top-level menu.");
                KeyboardHelper.PressKey(Key.Left);
                VerifyElement.Found("Menu 1 leaf", FindBy.Name);
                VerifyElement.NotFound("Menu 2 sub", FindBy.Name);

                Log.Comment("Right from a leaf item inside a submenu advances to the next top-level menu.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 2 sub", FindBy.Name);
                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(FindElement.ByName("Sub leaf").HasKeyboardFocus, "Sub leaf should be focused.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 3 sub", FindBy.Name);
                VerifyElement.NotFound("Sub leaf", FindBy.Name);

                Log.Comment("Right from a leaf item inside the last menu's submenu wraps to the first top-level menu.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(FindElement.ByName("Menu 3 sub leaf").HasKeyboardFocus, "Menu 3 sub leaf should be focused.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 1 leaf", FindBy.Name);
                VerifyElement.NotFound("Menu 3 sub leaf", FindBy.Name);

                Log.Comment("Left from a nested submenu returns to level 1 and keeps level-1 Right navigation working.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 2 sub", FindBy.Name);
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Sub leaf", FindBy.Name);
                KeyboardHelper.PressKey(Key.Down);
                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(FindElement.ByName("Nested leaf").HasKeyboardFocus, "Nested leaf should be focused.");
                KeyboardHelper.PressKey(Key.Left);
                VerifyElement.NotFound("Nested leaf", FindBy.Name);
                Verify.IsTrue(FindElement.ByName("Nested sub").HasKeyboardFocus, "Focus should return to Nested sub at level 1.");
                KeyboardHelper.PressKey(Key.Up);
                Verify.IsTrue(FindElement.ByName("Sub leaf").HasKeyboardFocus, "Sub leaf should be focused after returning to level 1.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 3 sub", FindBy.Name);
                VerifyElement.NotFound("Sub leaf", FindBy.Name);

                Log.Comment("Right directly from a leaf item inside a depth-2 nested submenu advances to Menu 3.");
                KeyboardHelper.PressKey(Key.Left);
                VerifyElement.Found("Menu 2 sub", FindBy.Name);
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Sub leaf", FindBy.Name);
                KeyboardHelper.PressKey(Key.Down);
                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(FindElement.ByName("Nested leaf").HasKeyboardFocus, "Nested leaf should be focused.");
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 3 sub", FindBy.Name);
                VerifyElement.NotFound("Nested leaf", FindBy.Name);
                VerifyElement.NotFound("Sub leaf", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: open Menu 1 and press Right on the D-pad of a gamepad.
        // Expected: Menu 2 opens instead, like with the Right arrow key.
        // Failure means: MenuBarItem::OnPresenterKeyDown ignores gamepad keys in a top-level menu.
        [TestMethod]
        public void GamepadDPadSwitchesOpenTopLevelMenus()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                FindElement.ById<Button>("Menu1Item").Invoke();
                Wait.ForIdle();
                VerifyElement.Found("Menu 1 leaf", FindBy.Name);

                GamepadHelper.PressButton(null, GamepadButton.DPadRight);
                VerifyElement.Found("Menu 2 sub", FindBy.Name);
                VerifyElement.NotFound("Menu 1 leaf", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: open the submenu of Menu 2, where the page tries to move focus from the leaf item to a button outside the
        //     menu and the button cancels the move. Then press Right.
        // Expected: the leaf item keeps focus, and Right closes the menu tree and opens the next top-level menu.
        // Failure means: MenuBarItem::OnGettingFocus stops listening to an open submenu when a focus move out of it is canceled.
        [TestMethod]
        public void RightArrowSwitchesMenusAfterCanceledFocusMoveOutOfSubMenu()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                FindElement.ById<CheckBox>("CancelFocusMoveCheckBox").Check();
                Wait.ForIdle();

                FindElement.ById<Button>("Menu2Item").Invoke();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("Canceled", FindElement.ById<TextBlock>("FocusMoveStatus").DocumentText, "The focus move out of the submenu should be canceled.");
                Verify.IsTrue(FindElement.ByName("Sub leaf").HasKeyboardFocus, "Sub leaf should keep focus.");

                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 3 sub", FindBy.Name);
                VerifyElement.NotFound("Sub leaf", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: navigate to a SplitMenuFlyoutItem inside a MenuBarItem, open its submenu via Right on its secondary button,
        //     and press Right from its leaf item.
        // Expected: Right on the secondary button opens the split submenu instead of switching top-level menus, and Right on
        //     the leaf inside the split submenu advances to Menu 3.
        // Failure means: SplitMenuFlyoutItem::OnKeyDown overwrites Handled after opening its submenu or its sub-presenter is not tracked.
        [TestMethod]
        public void SplitMenuFlyoutItemSubMenuNavigationInMenuBar()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu2 = FindElement.ById<Button>("Menu2Item");
                menu2.Invoke();
                Wait.ForIdle();
                VerifyElement.Found("Menu 2 sub", FindBy.Name);

                KeyboardHelper.PressKey(Key.Down);
                KeyboardHelper.PressKey(Key.Down);
                KeyboardHelper.PressKey(Key.Right);
                KeyboardHelper.PressKey(Key.Right);
                Verify.IsTrue(FindElement.ByName("Split leaf").HasKeyboardFocus, "Right on SplitMenuFlyoutItem secondary button should open its submenu.");

                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 3 sub", FindBy.Name);
                VerifyElement.NotFound("Split leaf", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: a UI Automation client listens to Menu 1 while its menu opens and closes: with Enter and Escape, through the
        //     ExpandCollapse pattern, and with a click and a second click.
        // Expected: each time the client is told about the new ExpandCollapseState, and the item already reports it.
        // Failure means: MenuBarItem doesn't raise the property change, so a screen reader can't say that its menu opened or closed.
        [TestMethod]
        public void OpeningAndClosingMenuRaisesExpandCollapseStateChange()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu1 = FindElement.ById<Button>("Menu1Item");
                var pattern = new ExpandCollapseImplementation(menu1);
                FocusHelper.SetFocus(menu1);

                VerifyStateChange(pattern, ExpandCollapseState.Expanded, "Enter", () => KeyboardHelper.PressKey(Key.Enter));
                VerifyStateChange(pattern, ExpandCollapseState.Collapsed, "Escape", () => KeyboardHelper.PressKey(Key.Escape));

                VerifyStateChange(pattern, ExpandCollapseState.Expanded, "Expand", pattern.Expand);
                VerifyStateChange(pattern, ExpandCollapseState.Collapsed, "Collapse", pattern.Collapse);

                VerifyStateChange(pattern, ExpandCollapseState.Expanded, "a click", () => InputHelper.LeftClick(menu1));
                VerifyStateChange(pattern, ExpandCollapseState.Collapsed, "a second click", () => InputHelper.LeftClick(menu1));
            }
        }

        // Scenario: a UI Automation client listens to Menu 1 and Menu 2. Menu 1 is open, then Right moves on to Menu 2.
        // Expected: the client is told that Menu 1 is collapsed and that Menu 2 is expanded.
        // Failure means: MenuBarItem doesn't raise the property change when one open menu replaces another.
        [TestMethod]
        public void MovingToNextOpenMenuRaisesExpandCollapseStateChangeOnBothItems()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu1 = new ExpandCollapseImplementation(FindElement.ById("Menu1Item"));
                var menu2 = new ExpandCollapseImplementation(FindElement.ById("Menu2Item"));
                menu1.Expand();
                Wait.ForIdle();

                using (var menu1Collapsed = menu1.GetCollapsedWaiter())
                using (var menu2Expanded = menu2.GetExpandedWaiter())
                {
                    KeyboardHelper.PressKey(Key.Right);
                    Verify.IsTrue(menu1Collapsed.TryWait(EventTimeout), "After Right, UI Automation clients should be told that Menu 1 is Collapsed.");
                    Verify.IsTrue(menu2Expanded.TryWait(EventTimeout), "After Right, UI Automation clients should be told that Menu 2 is Expanded.");
                }

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: the page hides Menu 1 in the Opening event of its flyout and opens Menu 2 from there. Click Menu 1, then move
        //     the mouse to Menu 3.
        // Expected: a UI Automation client is told that Menu 1 is collapsed and that Menu 2 is expanded, and Menu 3 opens in place
        //     of Menu 2.
        // Failure can mean: Menu 1 closes late and makes the MenuBar forget that Menu 2 is open, so moving the mouse no longer
        //     switches menus.
        [TestMethod]
        public void HoverSwitchesMenusAfterOpeningRedirectsToAnotherMenu()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu1Item = FindElement.ById<Button>("Menu1Item");
                var menu3Item = FindElement.ById<Button>("Menu3Item");
                var menu1 = new ExpandCollapseImplementation(menu1Item);
                var menu2 = new ExpandCollapseImplementation(FindElement.ById("Menu2Item"));
                var menu3 = new ExpandCollapseImplementation(menu3Item);
                FindElement.ById<CheckBox>("HideDuringOpeningCheckBox").Check();
                FindElement.ById<CheckBox>("OpenNextDuringOpeningCheckBox").Check();
                Wait.ForIdle();

                using (var menu1Collapsed = menu1.GetCollapsedWaiter())
                using (var menu2Expanded = menu2.GetExpandedWaiter())
                {
                    InputHelper.LeftClick(menu1Item);
                    Verify.IsTrue(menu2Expanded.TryWait(EventTimeout), "After a click on Menu 1, UI Automation clients should be told that Menu 2 is Expanded.");
                    Verify.IsTrue(menu1Collapsed.TryWait(EventTimeout), "After a click on Menu 1, UI Automation clients should be told that Menu 1 is Collapsed.");
                }
                Verify.IsTrue(FindElement.ByName("Menu 2 sub").HasKeyboardFocus, "Menu 2 should be open and have focus.");
                VerifyElement.NotFound("Menu 1 leaf", FindBy.Name);
                Verify.AreEqual(ExpandCollapseState.Collapsed, menu1.ExpandCollapseState, "Menu 1 should report that it is closed.");
                Verify.AreEqual(ExpandCollapseState.Expanded, menu2.ExpandCollapseState, "Menu 2 should report that it is open.");

                using (var menu3Expanded = menu3.GetExpandedWaiter())
                {
                    InputHelper.MoveMouse(menu3Item, 0, 0);
                    InputHelper.MoveMouse(menu3Item, 1, 1);
                    Verify.IsTrue(menu3Expanded.TryWait(EventTimeout), "While Menu 2 is open, moving the mouse to Menu 3 should open Menu 3.");
                }
                VerifyElement.Found("Menu 3 sub", FindBy.Name);
                VerifyElement.NotFound("Menu 2 sub", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: the page hides Menu 1 in the Opening event of its flyout, so that the menu doesn't open: first after Expand,
        //     then when Left moves on to it from the open Menu 2. After that the page cancels this Hide in the Closing event.
        // Expected: both times the menu isn't there, a UI Automation client is told that Menu 1 is collapsed, and the item already
        //     reports it. With the Hide canceled, Expand opens the menu, the item reports that, and Right moves on to Menu 2.
        // Failure means: MenuBarItem doesn't look whether its flyout really opened. It keeps reporting a menu that isn't there,
        //     because the flyout raises no Closed event then, or it gives up a menu that is open.
        [TestMethod]
        public void HidingMenuDuringOpeningRaisesExpandCollapseStateChange()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu1 = new ExpandCollapseImplementation(FindElement.ById("Menu1Item"));
                FindElement.ById<CheckBox>("HideDuringOpeningCheckBox").Check();
                Wait.ForIdle();

                VerifyStateChange(menu1, ExpandCollapseState.Collapsed, "a canceled Expand", menu1.Expand);
                VerifyElement.NotFound("Menu 1 leaf", FindBy.Name);

                FindElement.ById<Button>("Menu2Item").Invoke();
                Wait.ForIdle();
                Verify.IsTrue(FindElement.ByName("Menu 2 sub").HasKeyboardFocus, "Menu 2 should be open and have focus.");
                VerifyStateChange(menu1, ExpandCollapseState.Collapsed, "a canceled move with Left", () => KeyboardHelper.PressKey(Key.Left));
                VerifyElement.NotFound("Menu 1 leaf", FindBy.Name);

                FindElement.ById<CheckBox>("CancelHideCheckBox").Check();
                Wait.ForIdle();
                VerifyStateChange(menu1, ExpandCollapseState.Expanded, "Expand with a canceled Hide", menu1.Expand);
                VerifyElement.Found("Menu 1 leaf", FindBy.Name);
                KeyboardHelper.PressKey(Key.Right);
                VerifyElement.Found("Menu 2 sub", FindBy.Name);

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Scenario: the page hides Menu 1 in its flyout's Opening event, reapplies Menu 1's template, and opens the
        //     replacement flyout before the queued cancellation check for the old flyout runs.
        // Expected: the replacement flyout remains open, Menu 1 stays Expanded without raising a stale Collapsed
        //     event, and Right arrow navigation still moves to Menu 2.
        // Failure means: the queued check for the canceled old flyout cleared the replacement flyout's state/handlers.
        [TestMethod]
        public void ReapplyingTemplateAndOpeningReplacementFlyoutDuringCanceledOpeningStaysExpanded()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var menu1 = new ExpandCollapseImplementation(FindElement.ById("Menu1Item"));
                FindElement.ById<CheckBox>("HideDuringOpeningCheckBox").Check();
                FindElement.ById<CheckBox>("ReapplyTemplateDuringOpeningCheckBox").Check();
                Wait.ForIdle();

                using (var collapsedWaiter = menu1.GetCollapsedWaiter())
                {
                    menu1.Expand();
                    Wait.ForIdle();

                    Verify.IsFalse(collapsedWaiter.TryWait(TimeSpan.FromMilliseconds(500)),
                        "The stale check for the canceled flyout must not announce Collapsed while the replacement flyout is open.");
                }

                VerifyElement.Found("Menu 1 leaf", FindBy.Name);
                Verify.AreEqual(ExpandCollapseState.Expanded, menu1.ExpandCollapseState,
                    "Menu 1 should remain Expanded while the replacement flyout is open.");

                KeyboardHelper.PressKey(Key.Right);
                Wait.ForIdle();
                VerifyElement.Found("Menu 2 sub", FindBy.Name);
                Verify.AreEqual(ExpandCollapseState.Collapsed, menu1.ExpandCollapseState,
                    "Moving to Menu 2 should collapse Menu 1.");

                KeyboardHelper.PressKey(Key.Escape);
            }
        }

        // Runs the action and checks that UI Automation clients are told about the new state. Like a screen reader, the filter
        // reads the state when the event arrives, so an event that is raised before the state has changed doesn't count.
        private static void VerifyStateChange(ExpandCollapseImplementation item, ExpandCollapseState newState, string trigger, Action action)
        {
            using (var waiter = newState == ExpandCollapseState.Expanded ? item.GetExpandedWaiter() : item.GetCollapsedWaiter())
            {
                waiter.AddFilter(args => item.ExpandCollapseState == newState);
                action();
                Verify.IsTrue(waiter.TryWait(EventTimeout), $"After {trigger}, UI Automation clients should be told that the menu is {newState}.");
            }
            Wait.ForIdle();
        }

        // Returns the AutomationId of the menu bar item that has keyboard focus, or "none".
        private static string GetFocusedItemId(Button[] items)
        {
            var ids = new[] { "FirstItem", "SecondItem", "ThirdItem" };
            var focused = new List<string>();
            for (int i = 0; i < items.Length; i++)
            {
                if (items[i].HasKeyboardFocus)
                {
                    focused.Add(ids[i]);
                }
            }
            return focused.Count == 0 ? "none" : string.Join(",", focused);
        }

        // Returns the first-entry text of every menu bar flyout that is currently open (comma separated).
        private static string GetOpenFlyoutItems()
        {
            ElementCache.Clear();
            var open = new List<string>();
            foreach (var name in new[] { "First one", "Second one", "Third one" })
            {
                if (TryFindElement.ByName(name) != null)
                {
                    open.Add(name);
                }
            }
            return string.Join(",", open);
        }
    }
}
