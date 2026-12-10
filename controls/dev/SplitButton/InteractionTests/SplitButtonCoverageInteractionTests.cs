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
    // Interaction tests for the checked visual states of ToggleSplitButton that need real mouse or keyboard input, using the
    // "SplitButtonCoverage" test page (a checked ToggleSplitButton whose CommonStates visual state is exposed to UIA).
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
    }
}
