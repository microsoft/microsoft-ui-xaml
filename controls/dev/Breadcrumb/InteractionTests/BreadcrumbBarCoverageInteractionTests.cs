// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using System.Linq;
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
    // Gamepad, keyboard, access key and mouse input on BreadcrumbBar, on the "BreadcrumbBarCoverage" test page.
    //
    // Page layout (one element per row, so tab-order moves are distinguishable from left/right moves):
    //   BeforeBreadcrumbButton
    //   CoverageBreadcrumbBar (AccessKey J): Root, Folder, Sub, Current - fits, no ellipsis
    //   AfterBreadcrumbButton
    //   DisableSubItemCheckBox (disables the 'Sub' container)
    //   RightToLeftCheckBox (sets CoverageBreadcrumbBar.FlowDirection to RightToLeft while checked)
    //   DisableXYNavigationCheckBox (sets XYFocusKeyboardNavigation of CoverageBreadcrumbBar's items repeater to Disabled while checked)
    //   ReplaceItemsSourceButton (replaces CoverageBreadcrumbBar's items with Home, Docs), CaptureDropDownPointerCheckBox (while
    //   checked, a pressed drop-down item captures the pointer)
    //   BeforeOverflowButton
    //   OverflowBreadcrumbBar (AccessKey M, 220 wide): three long ancestors are hidden behind the ellipsis, 'Current'
    //   LastClickedItemTextBlock, LastClickedIndexTextBlock, ClickCountTextBlock (ItemClicked of both bars)
    //   DropDownStatesTextBlock: "<item>:<state>;" for each EllipsisDropDownItemCommonStates change of a drop-down item
    //   FocusedElementTextBlock: the element that last got focus ("CoverageBreadcrumbBar[<repeater index>]" for that bar's
    //   containers, otherwise the element name, or its type name if unnamed)
    //   ArrowKeyDownTextBlock: "<count>:<key>:Handled|Unhandled" for the last Left/Right KeyDown from CoverageBreadcrumbBar
    //   DropDownPointerPressedTextBlock: "<item>:Left|Right|Other;" for each PointerPressed reaching a drop-down item, plus
    //   "<item>:Captured;" and "<item>:CaptureLost;" while CaptureDropDownPointerCheckBox is checked
    //   XYNavigationStateTextBlock: XYFocusKeyboardNavigation of CoverageBreadcrumbBar's items repeater after DisableXYNavigationCheckBox changed
    [TestClass]
    public class BreadcrumbBarCoverageInteractionTests
    {
        private const string PageName = "BreadcrumbBarCoverage Tests";
        private const string SecondAncestor = "Second level with a long name";
        private const string ThirdAncestor = "Third level with a long name";
        private const string RootAncestor = "Root folder with a long name";

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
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
        [TestProperty("Description", "Gamepad D-pad 'next' on the last item moves focus to the next tab stop and D-pad 'previous' on the first item moves it backwards out of the visible items, in left-to-right and right-to-left bars, where the keyboard arrows keep focus on the item.")]
        public void GamepadDPadMovesFocusOutOfBreadcrumbBarAtEdges()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var bar = FindElement.ById("CoverageBreadcrumbBar");
                var root = GetItem(bar, "Root");
                var folder = GetItem(bar, "Folder");
                var sub = GetItem(bar, "Sub");
                var current = GetItem(bar, "Current");
                var after = FindElement.ById("AfterBreadcrumbButton");

                Log.Comment("Left-to-right: D-pad Left on the first item.");
                EnterBarWithTab(root);
                PressKeyAndWait(Key.Left);
                Verify.IsTrue(root.HasKeyboardFocus, "Keyboard Left on the first item should keep focus on it.");
                GamepadHelper.PressButton(root, GamepadButton.DPadLeft);
                Wait.ForIdle();
                VerifyFocusMovedBackwardsOutOfItems(root, new[] { folder, sub, current }, "D-pad Left on the first item");

                Log.Comment("Left-to-right: D-pad Right on the last item.");
                EnterBarWithTab(root);
                PressKeyAndWait(Key.Right);
                PressKeyAndWait(Key.Right);
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(current.HasKeyboardFocus, "Precondition: three Rights reach the last item.");
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(current.HasKeyboardFocus, "Keyboard Right on the last item should keep focus on it.");
                GamepadHelper.PressButton(current, GamepadButton.DPadRight);
                Wait.ForIdle();
                Verify.IsTrue(after.HasKeyboardFocus, "D-pad Right on the last item should move focus to the next tab stop (below the bar).");
                Verify.AreEqual("AfterBreadcrumbButton", GetText("FocusedElementTextBlock"), "The page should report the button below the bar as focused.");
                Verify.IsFalse(current.HasKeyboardFocus, "The last item should no longer have focus.");

                Log.Comment("Control: D-pad Right inside the bar moves to the next item like the Right key.");
                EnterBarWithTab(root);
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(folder.HasKeyboardFocus, "Precondition: 'Folder' has focus.");
                GamepadHelper.PressButton(folder, GamepadButton.DPadRight);
                Wait.ForIdle();
                Verify.IsTrue(sub.HasKeyboardFocus, "D-pad Right on 'Folder' should focus 'Sub'.");

                Log.Comment("Right-to-left: Left is 'next' and Right is 'previous'.");
                var rightToLeft = FindElement.ById<CheckBox>("RightToLeftCheckBox");
                rightToLeft.Check();
                Wait.ForIdle();
                try
                {
                    EnterBarWithTab(root);
                    PressKeyAndWait(Key.Right);
                    Verify.IsTrue(root.HasKeyboardFocus, "Right-to-left: keyboard Right on the first item should keep focus on it.");
                    GamepadHelper.PressButton(root, GamepadButton.DPadRight);
                    Wait.ForIdle();
                    VerifyFocusMovedBackwardsOutOfItems(root, new[] { folder, sub, current }, "Right-to-left: D-pad Right on the first item");

                    EnterBarWithTab(root);
                    PressKeyAndWait(Key.Left);
                    PressKeyAndWait(Key.Left);
                    PressKeyAndWait(Key.Left);
                    Verify.IsTrue(current.HasKeyboardFocus, "Right-to-left: three Lefts reach the last item.");
                    PressKeyAndWait(Key.Left);
                    Verify.IsTrue(current.HasKeyboardFocus, "Right-to-left: keyboard Left on the last item should keep focus on it.");
                    GamepadHelper.PressButton(current, GamepadButton.DPadLeft);
                    Wait.ForIdle();
                    Verify.IsTrue(after.HasKeyboardFocus, "Right-to-left: D-pad Left on the last item should move focus to the next tab stop.");
                    Verify.AreEqual("AfterBreadcrumbButton", GetText("FocusedElementTextBlock"), "Right-to-left: the page should report the button below the bar as focused.");
                }
                finally
                {
                    rightToLeft.Uncheck();
                    Wait.ForIdle();
                }

                Verify.AreEqual("0", GetText("ClickCountTextBlock"), "Focus moves should not raise ItemClicked.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "With the framework's arrow-key directional navigation switched off for the bar, Left/Right keyboard navigation is done by the BreadcrumbBar itself (the arrow KeyDown arrives handled and focus moves) and skips an item that cannot take focus (disabled) in both directions, and stops on it again once it is enabled.")]
        public void KeyboardNavigationSkipsDisabledItem()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var bar = FindElement.ById("CoverageBreadcrumbBar");
                var root = GetItem(bar, "Root");
                var folder = GetItem(bar, "Folder");
                var sub = GetItem(bar, "Sub");
                var current = GetItem(bar, "Current");

                var disableXY = FindElement.ById<CheckBox>("DisableXYNavigationCheckBox");
                var disableSub = FindElement.ById<CheckBox>("DisableSubItemCheckBox");
                disableXY.Check();
                Wait.ForIdle();
                try
                {
                    // Only the BreadcrumbBar's own handling can move focus with Left/Right from here on: if it did not move
                    // focus, the framework would not do it either and the KeyDown would arrive unhandled.
                    Verify.AreEqual("Disabled", GetText("XYNavigationStateTextBlock"), "Precondition: the framework's arrow-key navigation is off for the bar's items.");

                    disableSub.Check();
                    Wait.ForIdle();
                    Verify.IsFalse(sub.IsEnabled, "Precondition: the 'Sub' item is disabled.");

                    EnterBarWithTab(root);
                    PressArrowKeyHandledByBar(Key.Right, "Right from 'Root'");
                    Verify.IsTrue(folder.HasKeyboardFocus, "Right from 'Root' focuses 'Folder'.");
                    Verify.AreEqual("CoverageBreadcrumbBar[2]", GetText("FocusedElementTextBlock"), "The page should report 'Folder' (index 2) as focused.");

                    PressArrowKeyHandledByBar(Key.Right, "Right from 'Folder' over the disabled 'Sub'");
                    Verify.IsTrue(current.HasKeyboardFocus, "Right from 'Folder' should skip the disabled 'Sub' and focus 'Current'.");
                    Verify.IsFalse(sub.HasKeyboardFocus, "The disabled item should not get focus.");
                    Verify.IsFalse(folder.HasKeyboardFocus, "Focus should have left 'Folder'.");
                    Verify.AreEqual("CoverageBreadcrumbBar[4]", GetText("FocusedElementTextBlock"), "The page should report 'Current' (index 4) as focused.");

                    PressArrowKeyHandledByBar(Key.Left, "Left from 'Current' over the disabled 'Sub'");
                    Verify.IsTrue(folder.HasKeyboardFocus, "Left from 'Current' should skip the disabled 'Sub' and focus 'Folder'.");
                    Verify.IsFalse(sub.HasKeyboardFocus, "The disabled item should not get focus.");
                    Verify.AreEqual("CoverageBreadcrumbBar[2]", GetText("FocusedElementTextBlock"), "The page should report 'Folder' (index 2) as focused.");

                    disableSub.Uncheck();
                    Wait.ForIdle();
                    Verify.IsTrue(sub.IsEnabled, "Precondition: the 'Sub' item is enabled again.");

                    EnterBarWithTab(root);
                    PressKeyAndWait(Key.Right);
                    Verify.IsTrue(folder.HasKeyboardFocus, "Precondition: Right from 'Root' focuses 'Folder'.");
                    PressArrowKeyHandledByBar(Key.Right, "Right from 'Folder' to the enabled 'Sub'");
                    Verify.IsTrue(sub.HasKeyboardFocus, "Once enabled, Right from 'Folder' should stop on 'Sub'.");
                    Verify.AreEqual("CoverageBreadcrumbBar[3]", GetText("FocusedElementTextBlock"), "The page should report 'Sub' (index 3) as focused.");
                }
                finally
                {
                    disableXY.Uncheck();
                    Wait.ForIdle();
                }

                Verify.AreEqual("0", GetText("ClickCountTextBlock"), "Focus moves should not raise ItemClicked.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "The BreadcrumbBar's access key moves focus to its first item, keeps focus on the item that has it when focus is already inside the bar, and moves focus to the ellipsis of an overflowing bar whose focus was last on the ellipsis, without raising ItemClicked.")]
        public void AccessKeyFocusesBreadcrumbItem()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var bar = FindElement.ById("CoverageBreadcrumbBar");
                var root = GetItem(bar, "Root");
                var before = FindElement.ById("BeforeBreadcrumbButton");

                FocusAndVerify(before);
                UseAccessKey("J");
                Verify.IsTrue(root.HasKeyboardFocus, "The access key should put focus on the first item.");
                Verify.IsFalse(before.HasKeyboardFocus, "Focus should have left the button.");

                Log.Comment("Access key while keyboard focus is on another item of the bar.");
                var folder = GetItem(bar, "Folder");
                EnterBarWithTab(root);
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(folder.HasKeyboardFocus, "Precondition: Right from 'Root' focuses 'Folder'.");
                Verify.AreEqual("CoverageBreadcrumbBar[2]", GetText("FocusedElementTextBlock"), "Precondition: the page reports 'Folder' (index 2) as focused.");
                UseAccessKey("J");
                Verify.IsTrue(folder.HasKeyboardFocus, "The access key should keep focus on the bar's focused item 'Folder'.");
                Verify.IsFalse(root.HasKeyboardFocus, "The access key should not move focus back to the first item.");
                Verify.AreEqual("CoverageBreadcrumbBar[2]", GetText("FocusedElementTextBlock"), "No other element of the page should have received focus.");

                Log.Comment("Overflowing bar: tabbing in puts focus on the ellipsis.");
                var overflowBar = FindElement.ById("OverflowBreadcrumbBar");
                var beforeOverflow = FindElement.ById("BeforeOverflowButton");
                FocusAndVerify(beforeOverflow);
                PressKeyAndWait(Key.Tab);
                var ellipsis = overflowBar.Children[0];
                Verify.IsTrue(ellipsis.HasKeyboardFocus, "Precondition: tabbing into the overflowing bar focuses the ellipsis.");

                FocusAndVerify(beforeOverflow);
                UseAccessKey("M");
                Verify.IsFalse(beforeOverflow.HasKeyboardFocus, "The access key should move focus into the overflowing bar.");
                Verify.IsTrue(ellipsis.HasKeyboardFocus, "The access key should give focus back to the ellipsis.");

                Verify.AreEqual("0", GetText("ClickCountTextBlock"), "Access keys should not raise ItemClicked.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Mouse input on drop-down items of the ellipsis flyout: hover shows PointerOver, a left press shows Pressed, the release raises ItemClicked for that item and closes the flyout; holding the right button down on an item does not show Pressed and releasing it does not click, and leaving an item returns it to Normal.")]
        public void MouseOnDropDownItemsUpdatesStatesAndClicks()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var overflowBar = FindElement.ById("OverflowBreadcrumbBar");

                OpenEllipsisFlyout(overflowBar);
                var second = GetDropDownItem(SecondAncestor);
                if (second == null)
                {
                    return;
                }

                InputHelper.MoveMouse(second, 0, 0);
                Verify.IsTrue(GetText("DropDownStatesTextBlock").Contains(SecondAncestor + ":PointerOver;"),
                    "Hovering a drop-down item should show PointerOver. Log: " + GetText("DropDownStatesTextBlock"));

                bool pressed = false;
                try
                {
                    InputHelper.LeftMouseButtonDown(second);
                    pressed = true;
                    string log = GetText("DropDownStatesTextBlock");
                    Verify.IsTrue(log.IndexOf(SecondAncestor + ":Pressed;", StringComparison.Ordinal) > log.IndexOf(SecondAncestor + ":PointerOver;", StringComparison.Ordinal),
                        "Pressing the left button should show Pressed after PointerOver. Log: " + log);
                    Verify.AreEqual("0", GetText("ClickCountTextBlock"), "A press alone should not raise ItemClicked.");

                    InputHelper.LeftMouseButtonUp(second);
                    pressed = false;
                }
                finally
                {
                    if (pressed)
                    {
                        InputHelper.LeftMouseButtonUp();
                    }
                }

                Verify.AreEqual("1", GetText("ClickCountTextBlock"), "Releasing the left button on the item should raise ItemClicked once.");
                Verify.AreEqual(SecondAncestor, GetText("LastClickedItemTextBlock"), "ItemClicked.Item should be the clicked drop-down item.");
                Verify.AreEqual("1", GetText("LastClickedIndexTextBlock"), "ItemClicked.Index should be the item's index in the ItemsSource.");
                VerifyElement.NotFound("PART_EllipsisFlyout", FindBy.Id);

                Log.Comment("Right button press and release on another drop-down item.");
                OpenEllipsisFlyout(overflowBar);
                var third = GetDropDownItem(ThirdAncestor);
                var root = GetDropDownItem(RootAncestor);
                if (third == null || root == null)
                {
                    return;
                }

                InputHelper.MoveMouse(third, 0, 0);
                bool rightDown = false;
                try
                {
                    PointerInput.Move(third.GetClickablePoint());
                    PointerInput.Press(PointerButtons.Secondary);
                    rightDown = true;
                    Wait.ForIdle();
                    string pressedLog = GetText("DropDownPointerPressedTextBlock");
                    Verify.IsTrue(pressedLog.Contains(ThirdAncestor + ":Right;"), "Precondition: the right button press should reach the drop-down item. Log: " + pressedLog);
                    string whileHeld = GetText("DropDownStatesTextBlock");
                    Verify.IsFalse(whileHeld.Contains(ThirdAncestor + ":Pressed;"), "Holding the right button down should not show Pressed. Log: " + whileHeld);

                    PointerInput.Release(PointerButtons.Secondary);
                    rightDown = false;
                    Wait.ForIdle();
                }
                finally
                {
                    if (rightDown)
                    {
                        PointerInput.Release(PointerButtons.Secondary);
                        Wait.ForIdle();
                    }
                }
                string afterRightClick = GetText("DropDownStatesTextBlock");
                Verify.IsTrue(afterRightClick.Contains(ThirdAncestor + ":PointerOver;"), "Hovering the item should show PointerOver. Log: " + afterRightClick);
                Verify.IsFalse(afterRightClick.Contains(ThirdAncestor + ":Pressed;"), "A right button press should not show Pressed. Log: " + afterRightClick);
                Verify.AreEqual("1", GetText("ClickCountTextBlock"), "Releasing the right button should not raise ItemClicked.");
                VerifyElement.Found("PART_EllipsisFlyout", FindBy.Id);

                InputHelper.MoveMouse(root, 0, 0);
                string afterLeaving = GetText("DropDownStatesTextBlock");
                int thirdPointerOver = afterLeaving.LastIndexOf(ThirdAncestor + ":PointerOver;", StringComparison.Ordinal);
                Verify.IsTrue(afterLeaving.IndexOf(ThirdAncestor + ":Normal;", thirdPointerOver, StringComparison.Ordinal) > thirdPointerOver,
                    "Leaving the item should return it to Normal. Log: " + afterLeaving);
                Verify.IsTrue(afterLeaving.Contains(RootAncestor + ":PointerOver;"), "The newly hovered item should show PointerOver. Log: " + afterLeaving);

                PressKeyAndWait(Key.Escape);
                VerifyElement.NotFound("PART_EllipsisFlyout", FindBy.Id);
                Verify.AreEqual("1", GetText("ClickCountTextBlock"), "Closing the flyout should not raise ItemClicked.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "After the BreadcrumbBar's items were replaced by fewer items, so that the item that last had focus no longer exists, the bar's access key moves focus to the first of the new items.")]
        public void AccessKeyFocusesFirstItemAfterFocusedItemWasRemoved()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var bar = FindElement.ById("CoverageBreadcrumbBar");
                var root = GetItem(bar, "Root");
                var current = GetItem(bar, "Current");
                var after = FindElement.ById("AfterBreadcrumbButton");

                EnterBarWithTab(root);
                PressKeyAndWait(Key.Right);
                PressKeyAndWait(Key.Right);
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(current.HasKeyboardFocus, "Precondition: three Rights from 'Root' focus 'Current'.");
                Verify.AreEqual("CoverageBreadcrumbBar[4]", GetText("FocusedElementTextBlock"), "Precondition: the page reports 'Current' (index 4) as focused.");

                FocusAndVerify(after);
                new Button(FindElement.ById("ReplaceItemsSourceButton")).Invoke();
                Wait.ForIdle();
                string focusedAfterReplace = GetText("FocusedElementTextBlock");
                Log.Comment("Focused element after replacing the items: '" + focusedAfterReplace + "'.");
                Verify.IsFalse(focusedAfterReplace.StartsWith("CoverageBreadcrumbBar", StringComparison.Ordinal),
                    "Precondition: replacing the items does not move focus into the bar (which would reset its focused item).");
                FocusAndVerify(after);

                var home = GetItem(bar, "Home");
                GetItem(bar, "Docs");
                Verify.IsFalse(bar.Children.Any(child => child.Name == "Current"), "Precondition: the old items are gone.");

                UseAccessKey("J");
                Verify.IsTrue(home.HasKeyboardFocus, "The access key should put focus on the first new item.");
                Verify.IsFalse(after.HasKeyboardFocus, "Focus should have left the button.");
                Verify.AreEqual("CoverageBreadcrumbBar[1]", GetText("FocusedElementTextBlock"), "The page should report 'Home' (index 1) as focused.");
                Verify.AreEqual("0", GetText("ClickCountTextBlock"), "Access keys should not raise ItemClicked.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A hovered drop-down item of the ellipsis flyout that loses its pointer capture (the page captures the pointer on a right button press, releasing the button ends the capture) does not show Pressed, does not raise ItemClicked, keeps the flyout open and shows PointerOver again when the mouse moves within it.")]
        public void DropDownItemPointerCaptureLossDoesNotClick()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var captureCheckBox = FindElement.ById<CheckBox>("CaptureDropDownPointerCheckBox");
                captureCheckBox.Check();
                Wait.ForIdle();

                var overflowBar = FindElement.ById("OverflowBreadcrumbBar");
                OpenEllipsisFlyout(overflowBar);
                var third = GetDropDownItem(ThirdAncestor);
                if (third == null)
                {
                    return;
                }

                InputHelper.MoveMouse(third, 0, 0);
                string hovered = GetText("DropDownStatesTextBlock");
                int pointerOver = hovered.IndexOf(ThirdAncestor + ":PointerOver;", StringComparison.Ordinal);
                Verify.IsTrue(pointerOver >= 0, "Precondition: hovering the item shows PointerOver. Log: " + hovered);
                Verify.IsFalse(hovered.IndexOf(ThirdAncestor + ":Normal;", pointerOver, StringComparison.Ordinal) > pointerOver,
                    "Precondition: the hovered item is not back to Normal yet. Log: " + hovered);

                bool rightDown = false;
                try
                {
                    PointerInput.Move(third.GetClickablePoint());
                    PointerInput.Press(PointerButtons.Secondary);
                    rightDown = true;
                    Wait.ForIdle();
                    PointerInput.Release(PointerButtons.Secondary);
                    rightDown = false;
                    Wait.ForIdle();
                }
                finally
                {
                    if (rightDown)
                    {
                        PointerInput.Release(PointerButtons.Secondary);
                        Wait.ForIdle();
                    }
                }

                string pointerLog = GetText("DropDownPointerPressedTextBlock");
                Verify.IsTrue(pointerLog.Contains(ThirdAncestor + ":Right;" + ThirdAncestor + ":Captured;"), "Precondition: the right button press should reach the item and capture the pointer. Log: " + pointerLog);
                Verify.IsTrue(pointerLog.Contains(ThirdAncestor + ":CaptureLost;"), "Precondition: releasing the button should end the capture. Log: " + pointerLog);

                string afterRelease = GetText("DropDownStatesTextBlock");
                Verify.IsFalse(afterRelease.Contains(ThirdAncestor + ":Pressed;"), "A right button press should not show Pressed. Log: " + afterRelease);
                Verify.AreEqual("0", GetText("ClickCountTextBlock"), "Losing the capture should not raise ItemClicked.");
                VerifyElement.Found("PART_EllipsisFlyout", FindBy.Id);

                // The item currently leaves PointerOver on any capture loss (BreadcrumbBarItem::OnPointerCaptureLost), even for
                // the mouse that is still over it; framework controls keep PointerOver for the mouse (PC-8), so neither is
                // asserted. The item must not be stuck: moving the mouse within it shows PointerOver.
                InputHelper.MoveMouse(third, 10, 0);
                string afterMove = GetText("DropDownStatesTextBlock");
                Verify.IsTrue(afterMove.EndsWith(ThirdAncestor + ":PointerOver;", StringComparison.Ordinal),
                    "After the capture loss, hovering the item should show PointerOver. Log: " + afterMove);
                Verify.AreEqual("0", GetText("ClickCountTextBlock"), "Moving the mouse should not raise ItemClicked.");

                PressKeyAndWait(Key.Escape);
                VerifyElement.NotFound("PART_EllipsisFlyout", FindBy.Id);
            }
        }

        private static void OpenEllipsisFlyout(UIObject overflowBar)
        {
            var ellipsis = overflowBar.Children[0];
            Verify.IsFalse(ellipsis.IsOffscreen, "Precondition: the ellipsis of the overflowing bar is visible.");
            InputHelper.LeftClick(ellipsis);
            Wait.ForIdle();
            VerifyElement.Found("PART_EllipsisFlyout", FindBy.Id);
        }

        private static UIObject GetDropDownItem(string name)
        {
            var flyout = FindElement.ById("PART_EllipsisFlyout");
            if (flyout == null)
            {
                Verify.Fail("The ellipsis flyout is not open.");
                return null;
            }
            var item = flyout.Children.FirstOrDefault(child => child.Name == name);
            if (item == null)
            {
                Verify.Fail("Drop-down item '" + name + "' was not found.");
            }
            return item;
        }

        private static UIObject GetItem(UIObject bar, string name)
        {
            var item = bar.Children.FirstOrDefault(child => child.Name == name);
            Verify.IsNotNull(item, "BreadcrumbBar item '" + name + "' should be found.");
            return item;
        }

        // Tabs into CoverageBreadcrumbBar from the button above it. Keyboard focus entering the bar lands on its first
        // visible item, which also resets the bar's remembered focus position.
        private static void EnterBarWithTab(UIObject firstItem)
        {
            FocusAndVerify(FindElement.ById("BeforeBreadcrumbButton"));
            PressKeyAndWait(Key.Tab);
            Verify.IsTrue(firstItem.HasKeyboardFocus, "Tabbing into the bar should focus '" + firstItem.Name + "'.");
        }

        // 'Previous' from the first visible item leaves the bar for the button above it; the hidden (0x0) ellipsis must not
        // take focus, and 'next' would be the button below the bar or a later item.
        private static void VerifyFocusMovedBackwardsOutOfItems(UIObject firstItem, UIObject[] laterItems, string description)
        {
            Verify.IsFalse(firstItem.HasKeyboardFocus, description + ": focus should leave the first item.");
            foreach (var item in laterItems)
            {
                Verify.IsFalse(item.HasKeyboardFocus, description + ": focus should not move forward to '" + item.Name + "'.");
            }
            Verify.IsFalse(FindElement.ById("AfterBreadcrumbButton").HasKeyboardFocus, description + ": focus should not move to the next tab stop.");

            string focused = GetText("FocusedElementTextBlock");
            Log.Comment(description + ": focused element is '" + focused + "'.");
            Verify.AreEqual("BeforeBreadcrumbButton", focused,
                description + ": focus should move backwards to the button above the bar.");
        }

        private static void FocusAndVerify(UIObject element)
        {
            element.SetFocus();
            Wait.ForIdle();
            Verify.IsTrue(element.HasKeyboardFocus, "'" + element.Name + "' should have keyboard focus.");
        }

        private static void PressKeyAndWait(Key key, ModifierKey modifiers = ModifierKey.None)
        {
            KeyboardHelper.PressKey(key, modifiers);
            Wait.ForIdle();
        }

        // Presses Left/Right and verifies that the KeyDown which bubbled out of CoverageBreadcrumbBar was already handled, i.e.
        // the BreadcrumbBar moved focus itself (the page logs "<count>:<key>:Handled|Unhandled" for each such KeyDown).
        private static void PressArrowKeyHandledByBar(Key key, string description)
        {
            string before = GetText("ArrowKeyDownTextBlock");
            int count = string.IsNullOrEmpty(before) ? 0 : int.Parse(before.Split(':')[0], CultureInfo.InvariantCulture);
            PressKeyAndWait(key);
            Verify.AreEqual(string.Format(CultureInfo.InvariantCulture, "{0}:{1}:Handled", count + 1, key), GetText("ArrowKeyDownTextBlock"),
                description + ": exactly one arrow KeyDown should come out of the bar, handled by the BreadcrumbBar.");
        }

        private static void UseAccessKey(string accessKey)
        {
            Log.Comment("Press Alt, then " + accessKey);
            KeyboardHelper.PressDownModifierKey(ModifierKey.Alt);
            KeyboardHelper.ReleaseModifierKey(ModifierKey.Alt);
            Wait.ForIdle();
            TextInput.SendText(accessKey);
            Wait.ForIdle();
        }

        private static string GetText(string automationId)
        {
            return FindElement.ById<TextBlock>(automationId).DocumentText;
        }
    }
}
