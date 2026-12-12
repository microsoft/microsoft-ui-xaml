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
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Keyboard navigation between InkToolbar buttons, keyboard and mouse input in the pen dropdown, Enter on stencil
    // buttons, and the UI Automation announcement of a tool change.
    [TestClass]
    public class InkToolbarKeyboardNavigationTests
    {
        private const string NavigationPage = "InkToolbarKeyboardNavigation Tests";
        private const string DefaultPage = "InkToolbar Tests";
        private const string BallpointId = "InkToolbarBallpointPenButton";
        private const string PencilId = "InkToolbarPencilButton";
        private const string HighlighterId = "InkToolbarHighlighterButton";
        private const string EraserId = "InkToolbarEraserButton";
        private const string StencilId = "InkToolbarStencilButton";
        private const string NavToggleId = "NavCustomToggle";
        private static readonly TimeSpan EventTimeout = TimeSpan.FromSeconds(5);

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

        // Arrow keys move focus to the neighbouring toolbar button in display order, skipping collapsed and disabled
        // buttons (also disabled ones that accept focus), also across the stencil button and the app toggle (which have no
        // arrow-key handling of their own).
        // The toolbar marks the arrow keys handled and does not change the active tool.
        [TestMethod]
        public void InkToolbarArrowKeysSkipCollapsedAndDisabledButtons()
        {
            using (var setup = new TestSetupHelper(NavigationPage))
            {
                var ballpoint = FindElement.ById(BallpointId);
                var eraser = FindElement.ById(EraserId);
                var stencil = FindElement.ById(StencilId);
                var navToggle = FindElement.ById(NavToggleId);
                var activeToolText = FindElement.ById("NavActiveToolText");
                var keyText = FindElement.ById("NavKeyText");
                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "The ballpoint pen should be the initial active tool.");

                SetSwitch("CollapsePencilCheckBox", true);
                SetSwitch("DisableHighlighterCheckBox", true);

                FocusHelper.SetFocus(ballpoint);
                PressAndWait(Key.Right);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Right from the ballpoint pen should skip the collapsed pencil and the disabled highlighter.");
                PressAndVerifyKey(keyText, Key.Right, "Right", true);
                Verify.IsTrue(stencil.HasKeyboardFocus, "Right from the eraser should move to the stencil button.");
                PressAndWait(Key.Right);
                Verify.IsTrue(navToggle.HasKeyboardFocus, "Right from the stencil button should move to the app toggle.");
                PressAndVerifyKey(keyText, Key.Left, "Left", true);
                Verify.IsTrue(stencil.HasKeyboardFocus, "Left from the app toggle should move to the stencil button.");
                PressAndWait(Key.Up);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Up from the stencil button should move to the eraser.");
                PressAndWait(Key.Up);
                Verify.IsTrue(ballpoint.HasKeyboardFocus, "Up from the eraser should skip the disabled highlighter and the collapsed pencil.");
                PressAndWait(Key.Down);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Down from the ballpoint pen should skip the collapsed pencil and the disabled highlighter.");

                SetSwitch("DisableStencilCheckBox", true);
                FocusHelper.SetFocus(navToggle);
                PressAndVerifyKey(keyText, Key.Left, "Left", true);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Left from the app toggle should skip the disabled stencil button.");

                // The built-in tools are radio buttons, which move focus to the next radio button on their own. The next
                // steps end on buttons that radio button navigation never chooses, so only the toolbar can produce them.
                PressAndVerifyKey(keyText, Key.Right, "Right", true);
                Verify.IsTrue(navToggle.HasKeyboardFocus, "Right from the eraser should skip the disabled stencil button and reach the app toggle.");

                SetSwitch("DisableStencilCheckBox", false);
                SetSwitch("CollapseStencilCheckBox", true);
                FocusHelper.SetFocus(eraser);
                PressAndWait(Key.Right);
                Verify.IsTrue(navToggle.HasKeyboardFocus, "Right from the eraser should skip the collapsed stencil button and reach the app toggle.");

                SetSwitch("CollapseStencilCheckBox", false);
                SetSwitch("DisableEraserCheckBox", true);
                FocusHelper.SetFocus(ballpoint);
                PressAndWait(Key.Right);
                Verify.IsTrue(stencil.HasKeyboardFocus,
                    "Right from the ballpoint pen should skip the collapsed pencil and the disabled highlighter and eraser and reach the stencil button.");
                PressAndVerifyKey(keyText, Key.Left, "Left", true);
                Verify.IsTrue(ballpoint.HasKeyboardFocus,
                    "Left from the stencil button should skip the disabled eraser and highlighter and the collapsed pencil.");

                // A disabled button that still accepts focus (AllowFocusWhenDisabled) is skipped as well. The app toggle and
                // the stencil button have no arrow-key handling of their own, so only the toolbar moves focus here.
                SetSwitch("DisableEraserCheckBox", false);
                SetSwitch("FocusWhenDisabledCheckBox", true);
                SetSwitch("DisableStencilCheckBox", true);
                FocusHelper.SetFocus(navToggle);
                PressAndVerifyKey(keyText, Key.Left, "Left", true);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Left from the app toggle should skip the disabled stencil button even though it accepts focus.");
                Verify.IsFalse(stencil.HasKeyboardFocus, "The disabled stencil button should not get focus from the arrow keys.");

                SetSwitch("DisableStencilCheckBox", false);
                SetSwitch("DisableNavToggleCheckBox", true);
                FocusHelper.SetFocus(stencil);
                PressAndVerifyKey(keyText, Key.Right, "Right", true);
                Verify.IsTrue(ballpoint.HasKeyboardFocus,
                    "Right from the stencil button should wrap past the disabled app toggle (which accepts focus) to the first button.");
                SetSwitch("DisableNavToggleCheckBox", false);
                SetSwitch("FocusWhenDisabledCheckBox", false);

                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "Moving focus should not change the active tool.");
            }
        }

        // At either end the arrow keys wrap around, skipping collapsed and disabled buttons; when no other button can take
        // focus, focus stays. Keys other than the arrow keys are left to the app.
        [TestMethod]
        public void InkToolbarArrowKeysWrapAroundAndIgnoreOtherKeys()
        {
            using (var setup = new TestSetupHelper(NavigationPage))
            {
                var ballpoint = FindElement.ById(BallpointId);
                var pencil = FindElement.ById(PencilId);
                var eraser = FindElement.ById(EraserId);
                var stencil = FindElement.ById(StencilId);
                var navToggle = FindElement.ById(NavToggleId);
                var activeToolText = FindElement.ById("NavActiveToolText");
                var keyText = FindElement.ById("NavKeyText");

                FocusHelper.SetFocus(ballpoint);
                PressAndVerifyKey(keyText, Key.Left, "Left", true);
                Verify.IsTrue(navToggle.HasKeyboardFocus, "Left from the first button should wrap to the last button.");
                PressAndWait(Key.Right);
                Verify.IsTrue(ballpoint.HasKeyboardFocus, "Right from the last button should wrap to the first button.");

                // Radio button navigation would wrap from the ballpoint pen to the eraser (the last tool); the toolbar wraps
                // to its last available button.
                SetSwitch("DisableNavToggleCheckBox", true);
                FocusHelper.SetFocus(ballpoint);
                PressAndWait(Key.Left);
                Verify.IsTrue(stencil.HasKeyboardFocus, "Left from the first button should wrap past the disabled app toggle to the stencil button.");

                SetSwitch("CollapseStencilCheckBox", true);
                FocusHelper.SetFocus(ballpoint);
                PressAndWait(Key.Left);
                Verify.IsTrue(eraser.HasKeyboardFocus, "Left from the first button should wrap past the disabled app toggle and the collapsed stencil button.");

                SetSwitch("DisableBallpointCheckBox", true);
                FocusHelper.SetFocus(eraser);
                PressAndWait(Key.Right);
                Verify.IsTrue(pencil.HasKeyboardFocus, "Right from the last available button should wrap past the disabled ballpoint pen.");

                PressAndVerifyKey(keyText, Key.Home, "Home", false);
                Verify.IsTrue(pencil.HasKeyboardFocus, "A key other than the arrow keys should not move focus.");

                // From the app toggle (which has no arrow-key handling of its own) the wrap past the disabled ballpoint pen
                // can only come from the toolbar.
                SetSwitch("DisableNavToggleCheckBox", false);
                FocusHelper.SetFocus(navToggle);
                PressAndWait(Key.Right);
                Verify.IsTrue(pencil.HasKeyboardFocus, "Right from the last button should wrap past the disabled ballpoint pen to the pencil.");

                // Only the app toggle can take focus.
                SetSwitch("CollapsePencilCheckBox", true);
                SetSwitch("DisableHighlighterCheckBox", true);
                SetSwitch("DisableEraserCheckBox", true);
                FocusHelper.SetFocus(navToggle);
                PressAndVerifyKey(keyText, Key.Right, "Right", true);
                Verify.IsTrue(navToggle.HasKeyboardFocus, "With no other available button, Right should keep focus on the app toggle.");
                PressAndVerifyKey(keyText, Key.Left, "Left", true);
                Verify.IsTrue(navToggle.HasKeyboardFocus, "With no other available button, Left should keep focus on the app toggle.");

                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "Moving focus should not change the active tool.");
            }
        }

        // In a toolbar with a single button the arrow keys keep focus on that button, and the toolbar leaves them unhandled
        // (there is nowhere to move), unlike in a toolbar with several buttons.
        [TestMethod]
        public void InkToolbarArrowKeysOnSingleButtonToolbarKeepFocus()
        {
            using (var setup = new TestSetupHelper(NavigationPage))
            {
                var onlyToggle = FindElement.ById("SingleCustomToggle");
                var singleKeyText = FindElement.ById("SingleKeyText");
                FocusHelper.SetFocus(onlyToggle);
                PressAndVerifyKey(singleKeyText, Key.Right, "Right", false);
                Verify.IsTrue(onlyToggle.HasKeyboardFocus, "Right should keep focus on the only button.");
                PressAndVerifyKey(singleKeyText, Key.Left, "Left", false);
                Verify.IsTrue(onlyToggle.HasKeyboardFocus, "Left should keep focus on the only button.");
                Verify.AreEqual(ToggleState.Off, new ToggleImplementation(onlyToggle).ToggleState, "Arrow keys should not toggle the button.");
            }
        }

        // In the pen dropdown Tab moves between the color palette and the stroke width slider, and Enter commits and
        // closes the dropdown without changing the active tool.
        [TestMethod]
        public void InkToolbarPenDropDownKeyboardMovesBetweenSectionsAndEnterCloses()
        {
            using (var setup = new TestSetupHelper(DefaultPage))
            {
                var ballpoint = FindElement.ById(BallpointId);
                var dropDown = new ExpandCollapseImplementation(ballpoint);
                var activeToolText = FindElement.ById("ActiveToolText");
                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "The ballpoint pen should be the initial active tool.");

                try
                {
                    // Select a color other than the default one first, so focus on the selected color cannot be confused
                    // with focus on the first color.
                    ExpandAndWait(dropDown, "The ballpoint pen dropdown should open.");
                    string selectedColorId = ClickUnselectedColor(dropDown, out _);

                    FocusHelper.SetFocus(ballpoint);
                    PressAndWaitForDropDown(dropDown, Key.Enter, true, "Enter on the active pen should open its dropdown.");
                    VerifySelectedColorHasFocus(selectedColorId, "Opening the pen dropdown should focus the selected color.");

                    var slider = FindElement.ById("PenStrokeWidthSlider");
                    PressAndWait(Key.Tab);
                    Verify.IsTrue(slider.HasKeyboardFocus, "Tab from the color palette should move to the stroke width slider.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, dropDown.ExpandCollapseState, "Tab should keep the dropdown open.");

                    PressAndWait(Key.Tab, ModifierKey.Shift);
                    VerifySelectedColorHasFocus(selectedColorId, "Shift+Tab from the stroke width slider should move back to the selected color.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, dropDown.ExpandCollapseState, "Shift+Tab should keep the dropdown open.");

                    PressAndWaitForDropDown(dropDown, Key.Enter, false, "Enter in the color palette should close the dropdown.");
                    Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "Closing the dropdown should keep the ballpoint pen active.");
                }
                finally
                {
                    CollapseIfExpanded(dropDown);
                }
            }
        }

        // A mouse click on a color in the pen dropdown selects that color and closes the dropdown.
        [TestMethod]
        public void InkToolbarPenDropDownColorClickClosesDropDown()
        {
            using (var setup = new TestSetupHelper(DefaultPage))
            {
                var ballpoint = FindElement.ById(BallpointId);
                var dropDown = new ExpandCollapseImplementation(ballpoint);

                try
                {
                    ExpandAndWait(dropDown, "The ballpoint pen dropdown should open.");
                    string targetId = ClickUnselectedColor(dropDown, out string previousId);

                    ExpandAndWait(dropDown, "The ballpoint pen dropdown should reopen.");
                    Verify.IsTrue(IsSelected(FindElement.ById(targetId)), "The clicked color should be the selected color.");
                    Verify.IsFalse(IsSelected(FindElement.ById(previousId)), "The previously selected color should no longer be selected.");
                    VerifySelectedColorHasFocus(targetId, "Reopening the dropdown should focus the clicked color.");
                    PressAndWaitForDropDown(dropDown, Key.Escape, false, "Escape should close the dropdown.");
                }
                finally
                {
                    CollapseIfExpanded(dropDown);
                }
            }
        }

        // Enter on a stencil button that offers one stencil turns it on and off as a two-state button without a dropdown and
        // never shows its extension glyph, also after it offered two stencils in between; Enter on an unchecked stencil button
        // that offers two stencils turns it on as a three-state button without opening the dropdown.
        [TestMethod]
        public void InkToolbarStencilButtonEnterTogglesSingleStencilAndChecksDualStencil()
        {
            using (var setup = new TestSetupHelper(NavigationPage))
            {
                var single = FindElement.ById("SingleStencilButton");
                var singleToggle = new ToggleImplementation(single);
                var singleText = FindElement.ById("SingleStencilStateText");
                Verify.AreEqual(ToggleState.Off, singleToggle.ToggleState, "The one-stencil button should start off.");

                FocusHelper.SetFocus(single);
                PressAndWait(Key.Enter);
                Verify.AreEqual(ToggleState.On, singleToggle.ToggleState, "Enter should turn the one-stencil button on.");
                Verify.AreEqual("button=True;toolbar=True;threeState=False", singleText.GetText(),
                    "The one-stencil button should be a checked two-state button and IsStencilButtonChecked should follow.");
                VerifyElement.NotFound("InkToolbarStencilRuler", FindBy.Id);

                PressAndWait(Key.Enter);
                Verify.AreEqual(ToggleState.Off, singleToggle.ToggleState, "A second Enter should turn the one-stencil button off.");
                Verify.AreEqual("button=False;toolbar=False;threeState=False", singleText.GetText(),
                    "IsStencilButtonChecked should follow the unchecked one-stencil button.");
                VerifyElement.NotFound("InkToolbarStencilRuler", FindBy.Id);
                var singleGlyphText = FindElement.ById("SingleStencilGlyphText");
                Verify.AreEqual("shown=False;timesShown=0", singleGlyphText.GetText(),
                    "A one-stencil button has no dropdown, so its extension glyph should never be shown, not even briefly.");

                // Offering the protractor makes it a two-stencil button: Enter turns it on as a three-state button without
                // opening the dropdown, and its extension glyph shows.
                SetSwitch("SingleStencilProtractorCheckBox", true);
                var singleDropDown = new ExpandCollapseImplementation(single);
                try
                {
                    FocusHelper.SetFocus(single);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual(ToggleState.On, singleToggle.ToggleState, "Enter should turn the now two-stencil button on.");
                    Verify.AreEqual("button=True;toolbar=True;threeState=True", singleText.GetText(),
                        "With two stencils the button should be a checked three-state button.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, singleDropDown.ExpandCollapseState, "Turning the button on should not open its dropdown.");
                    Verify.AreEqual("shown=True;timesShown=1", singleGlyphText.GetText(), "A checked two-stencil button should show its extension glyph.");

                    // Back to one stencil: Enter turns it off again as a two-state button and the glyph stays hidden.
                    SetSwitch("SingleStencilProtractorCheckBox", false);
                    Verify.AreEqual("shown=False;timesShown=1", singleGlyphText.GetText(), "Going back to one stencil should hide the extension glyph.");
                    FocusHelper.SetFocus(single);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual(ToggleState.Off, singleToggle.ToggleState, "Enter should turn the one-stencil button off again.");
                    Verify.AreEqual("button=False;toolbar=False;threeState=False", singleText.GetText(),
                        "A button back to one stencil should be a two-state button again.");
                    Verify.AreEqual("shown=False;timesShown=1", singleGlyphText.GetText(),
                        "The extension glyph should not be shown again once the button offers one stencil.");
                    VerifyElement.NotFound("InkToolbarStencilRuler", FindBy.Id);
                }
                finally
                {
                    CollapseIfExpanded(singleDropDown);
                }

                var dual = FindElement.ById("DualStencilButton");
                var dualToggle = new ToggleImplementation(dual);
                var dualDropDown = new ExpandCollapseImplementation(dual);
                var dualText = FindElement.ById("DualStencilStateText");
                try
                {
                    Verify.AreEqual(ToggleState.Off, dualToggle.ToggleState, "The two-stencil button should start off.");
                    FocusHelper.SetFocus(dual);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual(ToggleState.On, dualToggle.ToggleState, "Enter should turn the two-stencil button on.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, dualDropDown.ExpandCollapseState, "Turning the two-stencil button on should not open its dropdown.");
                    Verify.AreEqual("button=True;toolbar=True;threeState=True", dualText.GetText(),
                        "The two-stencil button should stay a three-state button and IsStencilButtonChecked should follow.");
                }
                finally
                {
                    CollapseIfExpanded(dualDropDown);
                }
            }
        }

        // Enter on a checked two-stencil button opens its dropdown. When the app has removed that dropdown, Enter on the checked
        // button does nothing: no dropdown opens and the stencil stays on. With the dropdown back, Enter opens it again.
        [TestMethod]
        public void InkToolbarCheckedStencilButtonWithoutDropDownIgnoresEnter()
        {
            using (var setup = new TestSetupHelper(NavigationPage))
            {
                var dual = FindElement.ById("DualStencilButton");
                var dualToggle = new ToggleImplementation(dual);
                var dualDropDown = new ExpandCollapseImplementation(dual);
                var dualText = FindElement.ById("DualStencilStateText");
                const string checkedState = "button=True;toolbar=True;threeState=True";
                try
                {
                    FocusHelper.SetFocus(dual);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual(checkedState, dualText.GetText(), "Enter should turn the two-stencil button on.");

                    // Positive control: Enter on the checked button opens its dropdown.
                    PressAndWaitForDropDown(dualDropDown, Key.Enter, true, "Enter on the checked two-stencil button should open its dropdown.");
                    Verify.IsNotNull(FindElement.ById("InkToolbarStencilRuler"), "The open dropdown should show the ruler item.");
                    CollapseIfExpanded(dualDropDown);
                    Verify.AreEqual(ExpandCollapseState.Collapsed, dualDropDown.ExpandCollapseState, "The dropdown should close again.");

                    SetSwitch("RemoveDualStencilDropDownCheckBox", true);
                    FocusHelper.SetFocus(dual);
                    PressAndWait(Key.Enter);
                    Verify.AreEqual(ToggleState.On, dualToggle.ToggleState, "Enter on a checked button without a dropdown should leave it on.");
                    Verify.AreEqual(checkedState, dualText.GetText(), "Enter on a checked button without a dropdown should keep the stencil on.");
                    VerifyElement.NotFound("InkToolbarStencilRuler", FindBy.Id);

                    SetSwitch("RemoveDualStencilDropDownCheckBox", false);
                    FocusHelper.SetFocus(dual);
                    PressAndWaitForDropDown(dualDropDown, Key.Enter, true, "With its dropdown back, Enter should open it again.");
                }
                finally
                {
                    CollapseIfExpanded(dualDropDown);
                }
            }
        }

        // Activating a tool announces it to UI Automation clients: the new tool raises ElementSelected and its name gains
        // the selected state, which the previously active tool loses again; both name changes raise a Name property change.
        [TestMethod]
        public void InkToolbarToolChangeRaisesElementSelectedEvent()
        {
            using (var setup = new TestSetupHelper(DefaultPage))
            {
                var activeToolText = FindElement.ById("ActiveToolText");
                var pencil = FindElement.ById(PencilId);
                var highlighter = FindElement.ById(HighlighterId);
                Verify.AreEqual("InkToolbarBallpointPenButton", activeToolText.GetText(), "The ballpoint pen should be the initial active tool.");

                // Names of the inactive tools, captured before activation so the check does not depend on the UI language.
                var inactiveNames = new System.Collections.Generic.Dictionary<string, string>
                {
                    { PencilId, pencil.Name },
                    { HighlighterId, highlighter.Name },
                };
                Verify.IsFalse(string.IsNullOrEmpty(inactiveNames[PencilId]), "The inactive pencil should have a name.");
                Verify.IsFalse(string.IsNullOrEmpty(inactiveNames[HighlighterId]), "The inactive highlighter should have a name.");

                var previous = FindElement.ById(BallpointId);
                foreach (var (tool, id, typeName) in new[] { (pencil, PencilId, "InkToolbarPencilButton"), (highlighter, HighlighterId, "InkToolbarHighlighterButton") })
                {
                    // Screen readers read the selected state from the name, so both the new and the previous tool announce a
                    // Name change; the new tool also raises ElementSelected.
                    using (var waiter = new AutomationEventWaiter(SelectionItemPattern.ElementSelectedEvent, tool, Scope.Element))
                    using (var nameWaiter = new PropertyChangedEventWaiter(tool, Scope.Element, UIProperty.Get("Name")))
                    using (var previousNameWaiter = new PropertyChangedEventWaiter(previous, Scope.Element, UIProperty.Get("Name")))
                    {
                        InputHelper.LeftClick(tool);
                        Verify.IsTrue(waiter.TryWait(EventTimeout), $"Activating {id} should raise ElementSelected for it.");
                        Verify.IsTrue(nameWaiter.TryWait(EventTimeout), $"Activating {id} should announce its new name with the selected state.");
                        Verify.IsTrue(previousNameWaiter.TryWait(EventTimeout), $"Activating {id} should announce the new name of the previously active {previous.AutomationId}.");
                    }
                    Wait.ForIdle();
                    Verify.AreEqual(typeName, activeToolText.GetText(), $"Clicking {id} should make it the active tool.");
                    var activeName = tool.Name;
                    Verify.AreNotEqual(inactiveNames[id], activeName, $"The name of the active {id} should include its selected state.");
                    Verify.IsTrue(activeName.Contains(inactiveNames[id]),
                        $"The name of the active {id} should keep its tool name. Inactive: '{inactiveNames[id]}', active: '{activeName}'");
                    previous = tool;
                }
                Verify.AreEqual(inactiveNames[PencilId], pencil.Name, "The pencil should lose the selected state when the highlighter becomes active.");
            }
        }

        // ---- Helpers ----------------------------------------------------------------------------------------------

        private static void SetSwitch(string checkBoxId, bool on)
        {
            var checkBox = FindElement.ById<CheckBox>(checkBoxId);
            if (on)
            {
                checkBox.Check();
            }
            else
            {
                checkBox.Uncheck();
            }
            Wait.ForIdle();
            Verify.AreEqual(on ? ToggleState.On : ToggleState.Off, checkBox.ToggleState, $"{checkBoxId} should be {(on ? "on" : "off")}.");
        }

        // Presses the key and checks the toolbar's key observer text ("count:key:handled"): its counter must go up by
        // exactly one, so a report left over from an earlier key press cannot pass, and it must report this key with the
        // expected handled state.
        private static void PressAndVerifyKey(UIObject keyText, Key key, string keyName, bool handled)
        {
            int before = ReadKeyCount(keyText);
            PressAndWait(key);
            var text = keyText.GetText();
            var parts = text.Split(':');
            Verify.AreEqual(3, parts.Length, $"{keyText.AutomationId} should report the last key. Actual: '{text}'");
            Verify.AreEqual((before + 1).ToString(CultureInfo.InvariantCulture), parts[0],
                $"{keyText.AutomationId} should report exactly one new key press for {keyName}. Actual: '{text}'");
            Verify.AreEqual(keyName, parts[1], "The last key that reached the toolbar.");
            Verify.AreEqual(handled ? "handled" : "unhandled", parts[2], $"Whether the toolbar marked {keyName} handled.");
        }

        private static int ReadKeyCount(UIObject keyText)
        {
            var text = keyText.GetText();
            Verify.IsTrue(int.TryParse(text.Split(':')[0], NumberStyles.Integer, CultureInfo.InvariantCulture, out int count),
                $"{keyText.AutomationId} should start with the key press count. Actual: '{text}'");
            return count;
        }

        // The pen dropdown focuses the container of the palette's selected color (InkToolbarPenConfigurationControl::
        // SetFocusToSelectedColor); the focused swatch must be that exact color and report itself selected.
        private static void VerifySelectedColorHasFocus(string expectedColorId, string message)
        {
            var focused = UIObject.Focused;
            Verify.IsNotNull(focused, $"{message} Nothing has focus.");
            Verify.AreEqual(expectedColorId, focused.AutomationId, message);
            Verify.IsTrue(IsSelected(focused), $"{message} The focused color should be the selected one.");
        }

        // In the open pen dropdown, clicks a color that is not selected and waits for the dropdown to close. Returns the
        // clicked color's AutomationId and, in previousId, the color that was selected before.
        private static string ClickUnselectedColor(ExpandCollapseImplementation dropDown, out string previousId)
        {
            previousId = null;
            UIObject target = null;
            foreach (var item in FindElement.ById("PenColorPalette").Children)
            {
                if (!item.AutomationId.StartsWith("Color_", StringComparison.Ordinal))
                {
                    continue;
                }
                if (IsSelected(item))
                {
                    previousId = item.AutomationId;
                }
                else if (target == null)
                {
                    target = item;
                }
            }
            Verify.IsNotNull(previousId, "The palette should have a selected color.");
            Verify.IsNotNull(target, "The palette should offer a color that is not selected.");
            string targetId = target.AutomationId;

            using (var waiter = dropDown.GetCollapsedWaiter())
            {
                InputHelper.LeftClick(target);
                Verify.IsTrue(waiter.TryWait(EventTimeout), "Clicking a color should close the dropdown.");
            }
            Wait.ForIdle();
            Verify.AreEqual(ExpandCollapseState.Collapsed, dropDown.ExpandCollapseState, "The dropdown should be closed after a color is clicked.");
            return targetId;
        }

        private static bool IsSelected(UIObject item)
        {
            return new SelectionItemImplementation<UIObject>(item, UIObject.Factory).IsSelected;
        }

        private static void PressAndWait(Key key, ModifierKey modifier = ModifierKey.None)
        {
            KeyboardHelper.PressKey(key, modifier);
            Wait.ForIdle();
        }

        private static void PressAndWaitForDropDown(ExpandCollapseImplementation dropDown, Key key, bool expanded, string message)
        {
            using (var waiter = expanded ? dropDown.GetExpandedWaiter() : dropDown.GetCollapsedWaiter())
            {
                KeyboardHelper.PressKey(key);
                Verify.IsTrue(waiter.TryWait(EventTimeout), message);
            }
            Wait.ForIdle();
            Verify.AreEqual(expanded ? ExpandCollapseState.Expanded : ExpandCollapseState.Collapsed, dropDown.ExpandCollapseState, message);
        }

        private static void ExpandAndWait(ExpandCollapseImplementation dropDown, string message)
        {
            using (var waiter = dropDown.GetExpandedWaiter())
            {
                dropDown.Expand();
                Verify.IsTrue(waiter.TryWait(EventTimeout), message);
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
    }
}
