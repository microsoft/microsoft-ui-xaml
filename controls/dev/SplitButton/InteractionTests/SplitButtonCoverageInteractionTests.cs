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
using Point = System.Drawing.Point;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Interaction tests for the checked visual states of ToggleSplitButton that need real mouse or keyboard input (also with
    // simulated touch), and for the UIA invoke of a SplitButton whose primary button has no Invoke pattern, using the
    // "SplitButtonCoverage" test page.
    [TestClass]
    public class SplitButtonCoverageInteractionTests
    {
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

        // Scenario: on a checked ToggleSplitButton the mouse hovers the secondary (chevron) part, presses it, releases it (which
        //   opens the flyout), and Escape closes the flyout.
        // Expected: CheckedSecondaryPointerOver while hovering, CheckedSecondaryPressed while pressed, CheckedFlyoutOpen while the
        //   flyout is open, a checked closed state afterwards; one Opened and one Closed event; the button stays checked.
        // A failure means: a checked ToggleSplitButton shows the unchecked visuals for its secondary part, or the chevron toggles it.
        [TestMethod]
        [TestProperty("Description", "Verifies the checked secondary-part visual states of ToggleSplitButton under real mouse input.")]
        public void VerifyCheckedToggleSplitButtonSecondaryButtonStates()
        {
            using (var setup = new TestSetupHelper("SplitButtonCoverage Tests"))
            {
                UIObject toggleSplitButton = FindElement.ById("CoverageToggleSplitButton");
                Verify.IsNotNull(toggleSplitButton, "CoverageToggleSplitButton was found.");
                var toggle = new ToggleButton(toggleSplitButton);
                UIObject stateTextBlock = FindElement.ById("ToggleSplitButtonStateTextBlock");
                UIObject openedCountTextBlock = FindElement.ById("FlyoutOpenedCountTextBlock");
                UIObject closedCountTextBlock = FindElement.ById("FlyoutClosedCountTextBlock");

                Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The ToggleSplitButton starts checked.");

                var bounds = toggleSplitButton.BoundingRectangle;
                var secondaryPoint = new Point(bounds.X + bounds.Width - 5, bounds.Y + bounds.Height / 2);

                bool isLeftButtonDown = false;
                try
                {
                    InputHelper.MoveMouse(secondaryPoint);
                    Verify.AreEqual("CheckedSecondaryPointerOver", stateTextBlock.GetText(), "Hovering the chevron of a checked button.");

                    PointerInput.Press(PointerButtons.Primary);
                    isLeftButtonDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("CheckedSecondaryPressed", stateTextBlock.GetText(), "Pressing the chevron of a checked button.");
                    Verify.AreEqual("0", openedCountTextBlock.GetText(), "The flyout opens on release, not on press.");

                    PointerInput.Release(PointerButtons.Primary);
                    isLeftButtonDown = false;
                    Wait.ForIdle();
                    Verify.AreEqual("1", openedCountTextBlock.GetText(), "Releasing on the chevron opens the flyout.");
                    Verify.AreEqual("CheckedFlyoutOpen", stateTextBlock.GetText(), "A checked button with an open flyout.");
                    Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The chevron does not toggle the button.");

                    KeyboardHelper.PressKey(Key.Escape);
                    Wait.ForIdle();
                    Verify.AreEqual("1", closedCountTextBlock.GetText(), "Escape closes the flyout.");
                    string closedState = stateTextBlock.GetText();
                    Log.Comment("CommonStates after closing: " + closedState);
                    Verify.IsTrue(closedState == "Checked" || closedState == "CheckedSecondaryPointerOver",
                        "After closing, the checked button shows Checked or CheckedSecondaryPointerOver, actual: " + closedState);
                    Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The button is still checked.");
                }
                finally
                {
                    if (isLeftButtonDown)
                    {
                        PointerInput.Release(PointerButtons.Primary);
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: the mouse is parked away from a focused, checked ToggleSplitButton; Space is held down and released, then
        //   held down and released again on the now unchecked button.
        // Expected: while Space is down the checked button shows CheckedTouchPressed (and is still checked); releasing Space
        //   toggles it off (Normal); holding Space on the unchecked button shows TouchPressed and releasing it checks it again
        //   (Checked).
        // A failure means: keyboard users get the unchecked pressed visuals on a checked button, or Space does not toggle.
        [TestMethod]
        [TestProperty("Description", "Verifies the keyboard pressed visual state of a checked ToggleSplitButton while Space is held down.")]
        public void VerifyCheckedToggleSplitButtonKeyDownShowsTouchPressedState()
        {
            using (var setup = new TestSetupHelper("SplitButtonCoverage Tests"))
            {
                UIObject toggleSplitButton = FindElement.ById("CoverageToggleSplitButton");
                Verify.IsNotNull(toggleSplitButton, "CoverageToggleSplitButton was found.");
                var toggle = new ToggleButton(toggleSplitButton);
                UIObject stateTextBlock = FindElement.ById("ToggleSplitButtonStateTextBlock");
                UIObject neutralButton = FindElement.ById("NeutralButton");

                InputHelper.MoveMouse(neutralButton, 0, 0);
                toggleSplitButton.SetFocus();
                Wait.ForIdle();
                Verify.IsTrue(toggleSplitButton.HasKeyboardFocus, "The ToggleSplitButton has keyboard focus.");
                Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The ToggleSplitButton starts checked.");
                Verify.AreEqual("Checked", stateTextBlock.GetText(), "A checked button without pointer or key interaction.");

                bool isSpaceDown = false;
                try
                {
                    TextInput.SendText("{SPACE DOWN}");
                    isSpaceDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("CheckedTouchPressed", stateTextBlock.GetText(), "Space held down on a checked button.");
                    Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The button toggles on key up, not on key down.");

                    TextInput.SendText("{SPACE UP}");
                    isSpaceDown = false;
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, toggle.ToggleState, "Releasing Space toggles the button off.");
                    Verify.AreEqual("Normal", stateTextBlock.GetText(), "An unchecked button after the key was released.");

                    TextInput.SendText("{SPACE DOWN}");
                    isSpaceDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("TouchPressed", stateTextBlock.GetText(), "Space held down on an unchecked button.");

                    TextInput.SendText("{SPACE UP}");
                    isSpaceDown = false;
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, toggle.ToggleState, "Releasing Space toggles the button on again.");
                    Verify.AreEqual("Checked", stateTextBlock.GetText(), "A checked button after the key was released.");
                }
                finally
                {
                    if (isSpaceDown)
                    {
                        TextInput.SendText("{SPACE UP}");
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: the mouse hovers the primary part of the checked ToggleSplitButton and moves away (positive control). Then
        //   SplitButtonTestApi.SimulateTouch is turned on through the UIA Toggle pattern of SimulateTouchCheckBox (the mouse
        //   does not move), and the primary part is hovered, clicked, and clicked again.
        // Expected: without simulated touch the hovered checked button shows CheckedPrimaryPointerOver; with simulated touch the
        //   hovered checked button shows plain Checked (touch has no hover visuals), a press shows CheckedTouchPressed, the first
        //   click toggles it off (Normal, TouchPressed while pressed) and the second click checks it again (Checked).
        // A failure means: touch users see mouse hover visuals or unchecked visuals on a checked ToggleSplitButton.
        [TestMethod]
        [TestProperty("Description", "Verifies the checked ToggleSplitButton visual states when the last pointer input is touch.")]
        public void VerifyCheckedToggleSplitButtonUnderSimulatedTouchShowsTouchStates()
        {
            using (var setup = new TestSetupHelper("SplitButtonCoverage Tests"))
            {
                UIObject toggleSplitButton = FindElement.ById("CoverageToggleSplitButton");
                Verify.IsNotNull(toggleSplitButton, "CoverageToggleSplitButton was found.");
                var toggle = new ToggleButton(toggleSplitButton);
                UIObject stateTextBlock = FindElement.ById("ToggleSplitButtonStateTextBlock");
                UIObject neutralButton = FindElement.ById("NeutralButton");
                var simulateTouchToggle = new ToggleImplementation(FindElement.ById("SimulateTouchCheckBox"));

                Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The ToggleSplitButton starts checked.");
                Verify.AreEqual(ToggleState.Off, simulateTouchToggle.ToggleState, "Touch is not simulated initially.");

                var bounds = toggleSplitButton.BoundingRectangle;
                var primaryPoint = new Point(bounds.X + 20, bounds.Y + bounds.Height / 2);

                bool isLeftButtonDown = false;
                try
                {
                    Log.Comment("Positive control: hovering the primary part with the mouse.");
                    InputHelper.MoveMouse(primaryPoint);
                    Verify.AreEqual("CheckedPrimaryPointerOver", stateTextBlock.GetText(), "Hovering the primary part of a checked button with the mouse.");
                    InputHelper.MoveMouse(neutralButton, 0, 0);
                    Verify.AreEqual("Checked", stateTextBlock.GetText(), "A checked button without pointer interaction.");

                    Log.Comment("Simulating touch input through the UIA Toggle pattern of SimulateTouchCheckBox.");
                    simulateTouchToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, simulateTouchToggle.ToggleState);

                    InputHelper.MoveMouse(primaryPoint);
                    Verify.AreEqual("Checked", stateTextBlock.GetText(), "With touch input a hovered checked button shows no pointer-over state.");

                    PointerInput.Press(PointerButtons.Primary);
                    isLeftButtonDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("CheckedTouchPressed", stateTextBlock.GetText(), "Pressing a checked button with touch input.");
                    Verify.AreEqual(ToggleState.On, toggle.ToggleState, "The button toggles on release, not on press.");

                    PointerInput.Release(PointerButtons.Primary);
                    isLeftButtonDown = false;
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, toggle.ToggleState, "Clicking the primary part toggles the button off.");
                    Verify.AreEqual("Normal", stateTextBlock.GetText(), "An unchecked button after a touch click.");

                    PointerInput.Press(PointerButtons.Primary);
                    isLeftButtonDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("TouchPressed", stateTextBlock.GetText(), "Pressing an unchecked button with touch input.");

                    PointerInput.Release(PointerButtons.Primary);
                    isLeftButtonDown = false;
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, toggle.ToggleState, "Clicking the primary part again checks the button.");
                    Verify.AreEqual("Checked", stateTextBlock.GetText(), "A checked, hovered button after a touch click shows plain Checked.");
                }
                finally
                {
                    if (isLeftButtonDown)
                    {
                        PointerInput.Release(PointerButtons.Primary);
                        Wait.ForIdle();
                    }

                    if (simulateTouchToggle.ToggleState != ToggleState.Off)
                    {
                        simulateTouchToggle.Toggle();
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: a SplitButton whose template uses a PrimaryButton that offers no Invoke pattern is invoked twice through
        //   its UIA Invoke pattern; then its primary part is clicked with the mouse (positive control for the template wiring).
        // Expected: each UIA invoke raises SplitButton.Click once, and so does the mouse click.
        // A failure means: assistive technology cannot invoke a SplitButton whose primary button cannot be invoked through UIA.
        [TestMethod]
        [TestProperty("Description", "Verifies UIA Invoke raises SplitButton.Click when the template's PrimaryButton offers no Invoke pattern.")]
        public void VerifyUiaInvokeClicksSplitButtonWithoutPrimaryInvokePattern()
        {
            using (var setup = new TestSetupHelper("SplitButtonCoverage Tests"))
            {
                UIObject splitButton = FindElement.ById("NoInvokePatternSplitButton");
                Verify.IsNotNull(splitButton, "NoInvokePatternSplitButton was found.");
                UIObject clickCountTextBlock = FindElement.ById("NoInvokePatternClickCountTextBlock");
                Verify.AreEqual("0", clickCountTextBlock.GetText(), "No Click was raised yet.");

                var invokableSplitButton = new Button(splitButton);
                invokableSplitButton.Invoke();
                Wait.ForIdle();
                Verify.AreEqual("1", clickCountTextBlock.GetText(), "A UIA invoke raises Click once.");

                invokableSplitButton.Invoke();
                Wait.ForIdle();
                Verify.AreEqual("2", clickCountTextBlock.GetText(), "A second UIA invoke raises Click again.");

                Log.Comment("Positive control: clicking the primary part with the mouse.");
                var bounds = splitButton.BoundingRectangle;
                InputHelper.MoveMouse(new Point(bounds.X + 20, bounds.Y + bounds.Height / 2));
                PointerInput.Press(PointerButtons.Primary);
                PointerInput.Release(PointerButtons.Primary);
                Wait.ForIdle();
                Verify.AreEqual("3", clickCountTextBlock.GetText(), "A mouse click on the primary part raises Click.");
            }
        }
    }
}
