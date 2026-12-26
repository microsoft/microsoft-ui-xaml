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
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Keyboard and mouse input on InkToolbar buttons and on the items of the stencil dropdown.
    [TestClass]
    public class InkToolbarCoverageTests
    {
        private const string BallpointId = "InkToolbarBallpointPenButton";
        private const string PencilId = "InkToolbarPencilButton";
        private const string HighlighterId = "InkToolbarHighlighterButton";
        private const string EraserId = "InkToolbarEraserButton";
        private const string StencilId = "InkToolbarStencilButton";
        private const string RulerItemId = "InkToolbarStencilRuler";
        private const string ProtractorItemId = "InkToolbarStencilProtractor";
        private static readonly TimeSpan DropDownTimeout = TimeSpan.FromSeconds(5);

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

        // Arrow keys move keyboard focus to the neighbouring toolbar button and wrap around at the ends,
        // also from the stencil button (a toggle button that has no arrow-key handling of its own);
        // moving focus does not change the active tool.
        [TestMethod]
        public void InkToolbarArrowKeysMoveFocusBetweenButtons()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var ballpoint = FindElement.ById(BallpointId);
                var pencil = FindElement.ById(PencilId);
                var highlighter = FindElement.ById(HighlighterId);
                var eraser = FindElement.ById(EraserId);
                var stencil = FindElement.ById(StencilId);
                var activeToolText = FindElement.ById("ActiveToolText");
                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "The ballpoint pen should be the initial active tool.");

                FocusHelper.SetFocus(pencil);
                PressAndWait(Key.Right);
                Verify.IsTrue(highlighter.HasKeyboardFocus, "Right from the pencil should focus the highlighter.");
                PressAndWait(Key.Left);
                Verify.IsTrue(pencil.HasKeyboardFocus, "Left from the highlighter should focus the pencil.");
                PressAndWait(Key.Down);
                Verify.IsTrue(highlighter.HasKeyboardFocus, "Down from the pencil should focus the highlighter.");
                PressAndWait(Key.Up);
                Verify.IsTrue(pencil.HasKeyboardFocus, "Up from the highlighter should focus the pencil.");

                FocusHelper.SetFocus(stencil);
                PressAndWait(Key.Right);
                Verify.IsTrue(ballpoint.HasKeyboardFocus, "Right from the last button should wrap to the first button.");

                FocusHelper.SetFocus(stencil);
                PressAndWait(Key.Left);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Left from the stencil button should focus the eraser.");

                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "Moving focus must not change the active tool.");
            }
        }

        // Enter on an inactive tool button activates it without opening its dropdown; Enter on the active
        // tool opens the dropdown.
        [TestMethod]
        public void InkToolbarEnterActivatesToolThenOpensItsDropDown()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var pencil = FindElement.ById(PencilId);
                var pencilDropDown = new ExpandCollapseImplementation(pencil);
                var activeToolText = FindElement.ById("ActiveToolText");

                try
                {
                    FocusHelper.SetFocus(pencil);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual("InkToolbarPencilButton", activeToolText.GetText(), "Enter on an inactive tool should activate it.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, pencilDropDown.ExpandCollapseState, "Activating a tool with Enter should not open its dropdown.");

                    PressAndWaitForDropDown(pencilDropDown, Key.Enter, true, "Enter on the active tool should open its dropdown.");
                    Verify.AreEqual("InkToolbarPencilButton", activeToolText.GetText(), "Opening the dropdown should keep the pencil active.");

                    PressAndWaitForDropDown(pencilDropDown, Key.Escape, false, "Escape should close the pencil dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(pencilDropDown);
                }
            }
        }

        // Enter on the stencil button first turns a stencil on (through the button's click), and Enter on the
        // checked stencil button opens its dropdown.
        [TestMethod]
        public void InkToolbarEnterOnStencilButtonChecksThenOpensDropDown()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilToggle = new ToggleImplementation(stencil);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);

                try
                {
                    Verify.AreEqual(ToggleState.Off, stencilToggle.ToggleState, "No stencil should be shown at start.");

                    FocusHelper.SetFocus(stencil);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual(ToggleState.On, stencilToggle.ToggleState, "Enter should turn a stencil on.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, stencilDropDown.ExpandCollapseState, "Turning the stencil on should not open the dropdown.");

                    PressAndWaitForDropDown(stencilDropDown, Key.Enter, true, "Enter on the checked stencil button should open its dropdown.");
                    VerifyElement.Found(RulerItemId, FindBy.Id);
                    VerifyElement.Found(ProtractorItemId, FindBy.Id);

                    PressAndWaitForDropDown(stencilDropDown, Key.Escape, false, "Escape should close the stencil dropdown.");
                    Verify.AreEqual(ToggleState.On, stencilToggle.ToggleState, "Closing the dropdown should keep the stencil on.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // Enter toggles an app toggle button on the toolbar (a check box, which ignores Enter on its own).
        [TestMethod]
        public void InkToolbarEnterTogglesAppToggleButton()
        {
            using (var setup = new TestSetupHelper("InkToolbarCoverage Tests"))
            {
                var customToggle = FindElement.ById("CoverageCustomToggleButton");
                var toggle = new ToggleImplementation(customToggle);
                Verify.AreEqual(ToggleState.Off, toggle.ToggleState, "The app toggle should start unchecked.");

                FocusHelper.SetFocus(customToggle);
                PressAndWait(Key.Enter);
                Verify.AreEqual(ToggleState.On, toggle.ToggleState, "Enter should check the app toggle.");
                PressAndWait(Key.Enter);
                Verify.AreEqual(ToggleState.Off, toggle.ToggleState, "A second Enter should uncheck the app toggle.");
                Verify.IsTrue(customToggle.HasKeyboardFocus, "The app toggle should keep focus.");
            }
        }

        // A right click selects a tool and opens its dropdown in one gesture.
        [TestMethod]
        public void InkToolbarRightClickActivatesToolAndOpensDropDown()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var highlighter = FindElement.ById(HighlighterId);
                var highlighterDropDown = new ExpandCollapseImplementation(highlighter);
                var activeToolText = FindElement.ById("ActiveToolText");

                try
                {
                    Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "The ballpoint pen should be the initial active tool.");
                    using (var waiter = highlighterDropDown.GetExpandedWaiter())
                    {
                        InputHelper.RightClick(highlighter, (int)(highlighter.BoundingRectangle.Width / 2), (int)(highlighter.BoundingRectangle.Height / 2));
                        Verify.IsTrue(waiter.TryWait(DropDownTimeout), "A right click should open the highlighter dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual("InkToolbarHighlighterButton", activeToolText.GetText(), "A right click should activate the highlighter.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, highlighterDropDown.ExpandCollapseState, "The highlighter dropdown should be open.");

                    PressAndWaitForDropDown(highlighterDropDown, Key.Escape, false, "Escape should close the highlighter dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(highlighterDropDown);
                }
            }
        }

        // A right click on the stencil button turns a stencil on and opens the stencil dropdown in one gesture.
        [TestMethod]
        public void InkToolbarRightClickOnStencilButtonChecksAndOpensDropDown()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilToggle = new ToggleImplementation(stencil);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);

                try
                {
                    Verify.AreEqual(ToggleState.Off, stencilToggle.ToggleState, "No stencil should be shown at start.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, stencilDropDown.ExpandCollapseState, "The stencil dropdown should start closed.");

                    using (var waiter = stencilDropDown.GetExpandedWaiter())
                    {
                        InputHelper.RightClick(stencil, (int)(stencil.BoundingRectangle.Width / 2), (int)(stencil.BoundingRectangle.Height / 2));
                        Verify.IsTrue(waiter.TryWait(DropDownTimeout), "A right click should open the stencil dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual(ExpandCollapseState.Expanded, stencilDropDown.ExpandCollapseState, "The stencil dropdown should be open.");
                    Verify.AreEqual(ToggleState.On, stencilToggle.ToggleState, "A right click should turn a stencil on.");
                    VerifyElement.Found(RulerItemId, FindBy.Id);
                    VerifyElement.Found(ProtractorItemId, FindBy.Id);

                    PressAndWaitForDropDown(stencilDropDown, Key.Escape, false, "Escape should close the stencil dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // A double click on an inactive tool activates it (first click) and opens its dropdown (second click).
        [TestMethod]
        public void InkToolbarDoubleClickActivatesToolAndOpensDropDown()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var pencil = FindElement.ById(PencilId);
                var pencilDropDown = new ExpandCollapseImplementation(pencil);
                var activeToolText = FindElement.ById("ActiveToolText");

                try
                {
                    Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "The ballpoint pen should be the initial active tool.");
                    using (var waiter = pencilDropDown.GetExpandedWaiter())
                    {
                        InputHelper.LeftDoubleClick(pencil);
                        Verify.IsTrue(waiter.TryWait(DropDownTimeout), "The second click should open the pencil dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual("InkToolbarPencilButton", activeToolText.GetText(), "The first click should activate the pencil.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, pencilDropDown.ExpandCollapseState, "The pencil dropdown should be open.");

                    PressAndWaitForDropDown(pencilDropDown, Key.Escape, false, "Escape should close the pencil dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(pencilDropDown);
                }
            }
        }

        // In the stencil dropdown the arrow keys move focus between the items and wrap around in both
        // directions; Space selects the focused item, which closes the dropdown and shows that stencil.
        [TestMethod]
        public void InkToolbarStencilDropDownArrowKeysWrapAndSpaceSelects()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);

                try
                {
                    ExpandAndWait(stencilDropDown, "The stencil dropdown should open.");
                    var ruler = FindElement.ById(RulerItemId);
                    var protractor = FindElement.ById(ProtractorItemId);

                    FocusHelper.SetFocus(ruler);
                    PressAndWait(Key.Down);
                    Verify.IsTrue(protractor.HasKeyboardFocus, "Down from the ruler item should focus the protractor item.");
                    PressAndWait(Key.Down);
                    Verify.IsTrue(ruler.HasKeyboardFocus, "Down from the last item should wrap to the first item.");
                    PressAndWait(Key.Up);
                    Verify.IsTrue(protractor.HasKeyboardFocus, "Up from the first item should wrap to the last item.");
                    PressAndWait(Key.Up);
                    Verify.IsTrue(ruler.HasKeyboardFocus, "Up from the protractor item should focus the ruler item.");
                    PressAndWait(Key.Right);
                    Verify.IsTrue(protractor.HasKeyboardFocus, "Right should move to the next item.");
                    PressAndWait(Key.Right);
                    Verify.IsTrue(ruler.HasKeyboardFocus, "Right from the last item should wrap to the first item.");
                    PressAndWait(Key.Left);
                    Verify.IsTrue(protractor.HasKeyboardFocus, "Left from the first item should wrap to the last item.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, stencilDropDown.ExpandCollapseState, "Moving focus should keep the dropdown open.");

                    PressAndWaitForDropDown(stencilDropDown, Key.Space, false, "Space on an item should close the dropdown.");
                    Verify.AreEqual(ToggleState.On, new ToggleImplementation(stencil).ToggleState, "Selecting an item should show a stencil.");

                    ExpandAndWait(stencilDropDown, "The stencil dropdown should reopen.");
                    Verify.IsTrue(IsItemSelected(ProtractorItemId), "The protractor item selected with Space should be selected on reopen.");
                    Verify.IsFalse(IsItemSelected(RulerItemId), "The ruler item should not be selected.");
                    PressAndWaitForDropDown(stencilDropDown, Key.Escape, false, "Escape should close the stencil dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // The stencil dropdown's items consume the arrow keys they use for navigation: an app KeyDown handler on the
        // dropdown content (which only sees unhandled key presses) observes none of them, while a key the items do
        // not use (Home) still reaches it.
        [TestMethod]
        public void InkToolbarStencilDropDownItemsMarkArrowKeysHandled()
        {
            using (var setup = new TestSetupHelper("InkToolbarCoverage Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);
                var unhandledKeysText = FindElement.ById("UnhandledStencilDropDownKeysText");
                Verify.AreEqual(0, GetUnhandledStencilKeyCount(unhandledKeysText, "arrows"), "The page should observe the stencil dropdown with no unhandled arrow key yet.");
                Verify.AreEqual(0, GetUnhandledStencilKeyCount(unhandledKeysText, "other"), "The page should observe the stencil dropdown with no other unhandled key yet.");

                try
                {
                    ExpandAndWait(stencilDropDown, "The stencil dropdown should open.");
                    var ruler = FindElement.ById(RulerItemId);
                    var protractor = FindElement.ById(ProtractorItemId);

                    // Each arrow key is checked on its own, and only against the arrow count, so key presses the
                    // items leave unhandled on purpose (non-arrow keys) cannot mask or fake an arrow-key result.
                    FocusHelper.SetFocus(ruler);
                    Verify.IsTrue(ruler.HasKeyboardFocus, "Precondition: the ruler item should have keyboard focus before the arrow keys are pressed.");
                    PressArrowAndVerifyHandled(unhandledKeysText, Key.Down);
                    Verify.IsTrue(protractor.HasKeyboardFocus, "Down should move focus to the protractor item.");
                    PressArrowAndVerifyHandled(unhandledKeysText, Key.Up);
                    Verify.IsTrue(ruler.HasKeyboardFocus, "Up should move focus back to the ruler item.");
                    PressArrowAndVerifyHandled(unhandledKeysText, Key.Right);
                    Verify.IsTrue(protractor.HasKeyboardFocus, "Right should move focus to the protractor item.");
                    PressArrowAndVerifyHandled(unhandledKeysText, Key.Left);
                    Verify.IsTrue(ruler.HasKeyboardFocus, "Left should move focus back to the ruler item.");

                    int otherKeysBeforeHome = GetUnhandledStencilKeyCount(unhandledKeysText, "other");
                    PressAndWait(Key.Home);
                    Verify.AreEqual(otherKeysBeforeHome + 1, GetUnhandledStencilKeyCount(unhandledKeysText, "other"), "A key the items do not use should reach the dropdown content unhandled.");
                    Verify.AreEqual(0, GetUnhandledStencilKeyCount(unhandledKeysText, "arrows"), "Home should not be counted as an unhandled arrow key.");

                    PressAndWaitForDropDown(stencilDropDown, Key.Escape, false, "Escape should close the stencil dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // Clicking a stencil item selects that stencil and closes the dropdown; clicking the selected item
        // again turns the stencil off, so the stencil button is unchecked once the dropdown closes.
        [TestMethod]
        public void InkToolbarStencilDropDownItemClickSelectsAndDeselects()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilToggle = new ToggleImplementation(stencil);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);
                var lastPointerEnteredText = FindElement.ById("LastPointerEnteredStencilItemText");

                try
                {
                    ExpandAndWait(stencilDropDown, "The stencil dropdown should open.");
                    Verify.IsTrue(IsItemSelected(RulerItemId), "The ruler item should be selected when the dropdown opens.");
                    var ruler = FindElement.ById(RulerItemId);
                    var protractor = FindElement.ById(ProtractorItemId);

                    // Hover the ruler item (entered from the protractor item, which the pointer is moved to first so that
                    // it enters it wherever the pointer started) before clicking the protractor item.
                    MoveMouseToCenter(ruler);
                    MoveMouseToCenter(protractor);
                    Verify.AreEqual(ProtractorItemId, lastPointerEnteredText.GetText(), "Precondition: the pointer should have entered the protractor item.");
                    MoveMouseToCenter(ruler);
                    Verify.AreEqual(RulerItemId, lastPointerEnteredText.GetText(), "Moving the pointer to the ruler item's center should raise PointerEntered on it.");
                    using (var waiter = stencilDropDown.GetCollapsedWaiter())
                    {
                        InputHelper.LeftClick(protractor);
                        Verify.IsTrue(waiter.TryWait(DropDownTimeout), "Clicking an item should close the dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, stencilToggle.ToggleState, "Selecting an item should show a stencil.");

                    ExpandAndWait(stencilDropDown, "The stencil dropdown should reopen.");
                    Verify.IsTrue(IsItemSelected(ProtractorItemId), "The clicked protractor item should be selected.");
                    Verify.IsFalse(IsItemSelected(RulerItemId), "The ruler item should no longer be selected.");

                    protractor = FindElement.ById(ProtractorItemId);
                    using (var waiter = stencilDropDown.GetCollapsedWaiter())
                    {
                        InputHelper.LeftClick(protractor);
                        Verify.IsTrue(waiter.TryWait(DropDownTimeout), "Clicking the selected item should close the dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, stencilToggle.ToggleState, "Deselecting the only selected stencil should turn the stencil button off.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // Selecting a stencil item with the mouse raises the UI Automation ElementSelected event for that item, and
        // clicking the selected item again (which deselects it) raises ElementRemovedFromSelection, so assistive
        // technology is told about both changes.
        [TestMethod]
        public void InkToolbarStencilDropDownItemSelectionRaisesUiaEvents()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);

                try
                {
                    ExpandAndWait(stencilDropDown, "The stencil dropdown should open.");
                    Verify.IsFalse(IsItemSelected(ProtractorItemId), "The protractor item should not be selected at start.");
                    var protractor = FindElement.ById(ProtractorItemId);
                    using (var selectedWaiter = new AutomationEventWaiter(SelectionItemPattern.ElementSelectedEvent, protractor, Scope.Element))
                    using (var closedWaiter = stencilDropDown.GetCollapsedWaiter())
                    {
                        InputHelper.LeftClick(protractor);
                        Verify.IsTrue(selectedWaiter.TryWait(DropDownTimeout), "Selecting the protractor item should raise ElementSelected for it.");
                        Verify.IsTrue(closedWaiter.TryWait(DropDownTimeout), "Selecting an item should close the dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, new ToggleImplementation(stencil).ToggleState, "Selecting an item should show a stencil.");

                    ExpandAndWait(stencilDropDown, "The stencil dropdown should reopen.");
                    Verify.IsTrue(IsItemSelected(ProtractorItemId), "The protractor item should be selected on reopen.");
                    protractor = FindElement.ById(ProtractorItemId);
                    using (var removedWaiter = new AutomationEventWaiter(SelectionItemPattern.ElementRemovedFromSelectionEvent, protractor, Scope.Element))
                    using (var closedWaiter = stencilDropDown.GetCollapsedWaiter())
                    {
                        InputHelper.LeftClick(protractor);
                        Verify.IsTrue(removedWaiter.TryWait(DropDownTimeout), "Deselecting the protractor item should raise ElementRemovedFromSelection for it.");
                        Verify.IsTrue(closedWaiter.TryWait(DropDownTimeout), "Clicking the selected item should close the dropdown.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, new ToggleImplementation(stencil).ToggleState, "Deselecting the shown stencil should turn the stencil off.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // Pressing the mouse on one stencil item and releasing it over the other item is not a click: neither item's
        // selection changes and the dropdown stays open.
        [TestMethod]
        public void InkToolbarStencilDropDownItemPressReleasedElsewhereSelectsNothing()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var stencil = FindElement.ById(StencilId);
                var stencilDropDown = new ExpandCollapseImplementation(stencil);

                try
                {
                    ExpandAndWait(stencilDropDown, "The stencil dropdown should open.");
                    var ruler = FindElement.ById(RulerItemId);
                    var protractor = FindElement.ById(ProtractorItemId);
                    Verify.IsTrue(IsItemSelected(RulerItemId), "The ruler item should be selected when the dropdown opens.");
                    Verify.IsFalse(IsItemSelected(ProtractorItemId), "The protractor item should not be selected when the dropdown opens.");

                    bool pressed = false;
                    try
                    {
                        InputHelper.LeftMouseButtonDown(protractor);
                        pressed = true;
                        InputHelper.LeftMouseButtonUp(ruler);
                        pressed = false;
                    }
                    finally
                    {
                        if (pressed)
                        {
                            InputHelper.LeftMouseButtonUp();
                        }
                    }

                    Verify.AreEqual(ExpandCollapseState.Expanded, stencilDropDown.ExpandCollapseState, "Releasing outside the pressed item should keep the dropdown open.");
                    Verify.IsTrue(IsItemSelected(RulerItemId), "The ruler item should stay selected.");
                    Verify.IsFalse(IsItemSelected(ProtractorItemId), "The pressed protractor item should not be selected.");
                    Verify.AreEqual(ToggleState.On, new ToggleImplementation(stencil).ToggleState, "The ruler stencil shown when the dropdown opened should stay shown.");

                    PressAndWaitForDropDown(stencilDropDown, Key.Escape, false, "Escape should close the stencil dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(stencilDropDown);
                }
            }
        }

        // ---- Helpers ----------------------------------------------------------------------------------

        private static void PressAndWait(Key key)
        {
            KeyboardHelper.PressKey(key);
            Wait.ForIdle();
        }

        private static void PressArrowAndVerifyHandled(UIObject unhandledKeysText, Key key)
        {
            int arrowsBefore = GetUnhandledStencilKeyCount(unhandledKeysText, "arrows");
            PressAndWait(key);
            Verify.AreEqual(arrowsBefore, GetUnhandledStencilKeyCount(unhandledKeysText, "arrows"), key + " should be marked handled by the stencil dropdown item.");
        }

        // Reads one count from the page's "arrows=N;other=M" text.
        private static int GetUnhandledStencilKeyCount(UIObject unhandledKeysText, string name)
        {
            string text = unhandledKeysText.GetText();
            string prefix = name + "=";
            foreach (string part in text.Split(';'))
            {
                int count;
                if (part.StartsWith(prefix, StringComparison.Ordinal) &&
                    int.TryParse(part.Substring(prefix.Length), System.Globalization.NumberStyles.None, System.Globalization.CultureInfo.InvariantCulture, out count))
                {
                    return count;
                }
            }
            Verify.Fail("UnhandledStencilDropDownKeysText should report the '" + name + "' count, but it is '" + text + "'.");
            return -1;
        }

        private static void PressAndWaitForDropDown(ExpandCollapseImplementation dropDown, Key key, bool expanded, string message)
        {
            using (var waiter = expanded ? dropDown.GetExpandedWaiter() : dropDown.GetCollapsedWaiter())
            {
                KeyboardHelper.PressKey(key);
                Verify.IsTrue(waiter.TryWait(DropDownTimeout), message);
            }
            Wait.ForIdle();
            Verify.AreEqual(expanded ? ExpandCollapseState.Expanded : ExpandCollapseState.Collapsed, dropDown.ExpandCollapseState, message);
        }

        private static void ExpandAndWait(ExpandCollapseImplementation dropDown, string message)
        {
            using (var waiter = dropDown.GetExpandedWaiter())
            {
                dropDown.Expand();
                Verify.IsTrue(waiter.TryWait(DropDownTimeout), message);
            }
            Wait.ForIdle();
            Verify.AreEqual(ExpandCollapseState.Expanded, dropDown.ExpandCollapseState, message);
        }

        private static void CollapseIfExpanded(ExpandCollapseImplementation dropDown)
        {
            if (dropDown.ExpandCollapseState == ExpandCollapseState.Expanded)
            {
                dropDown.Collapse();
                Wait.ForIdle();
            }
        }

        private static void MoveMouseToCenter(UIObject target)
        {
            var bounds = target.BoundingRectangle;
            InputHelper.MoveMouse(new System.Drawing.Point(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2));
            Wait.ForIdle();
        }

        private static bool IsItemSelected(string automationId)
        {
            var item = FindElement.ById(automationId);
            return new SelectionItemImplementation<UIObject>(item, UIObject.Factory).IsSelected;
        }
    }
}
