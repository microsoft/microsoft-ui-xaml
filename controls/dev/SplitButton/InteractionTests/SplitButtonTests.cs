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
    public class SplitButtonTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        [TestMethod]
        public void BasicInteractionTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                SplitButton splitButton = FindElement.ByName<SplitButton>("TestSplitButton");

                TextBlock clickCountTextBlock = FindElement.ByName<TextBlock>("ClickCountTextBlock");
                TextBlock flyoutOpenedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutOpenedCountTextBlock");
                TextBlock flyoutClosedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutClosedCountTextBlock");
                
                Verify.AreEqual("0", clickCountTextBlock.DocumentText);
                ClickPrimaryButton(splitButton);
                Verify.AreEqual("1", clickCountTextBlock.DocumentText);
                VerifyElement.NotFound("TestFlyout", FindBy.Name);

                Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText);
                ClickSecondaryButton(splitButton);
                Verify.AreEqual("1", flyoutOpenedCountTextBlock.DocumentText);
                VerifyElement.Found("TestFlyout", FindBy.Name);

                Verify.AreEqual("0", flyoutClosedCountTextBlock.DocumentText);
                Log.Comment("Close flyout by clicking over the button");
                splitButton.Click();
                Wait.ForIdle();
                Verify.AreEqual("1", flyoutClosedCountTextBlock.DocumentText);
            }
        }

        [TestMethod]
        public void FlyoutPlacementIsRespected()
        {
            var setupOptions = new TestSetupHelper.TestSetupHelperOptions
            {
                AutomationIdOfSafeItemToClick = null
            };

            using (var setup = new TestSetupHelper("SplitButton Tests", setupOptions))
            {
                const int alignmentTolerance = 12;

                SplitButton defaultPlacementSplitButton = FindElement.ByName<SplitButton>("DefaultPlacementSplitButton");
                defaultPlacementSplitButton.ExpandAndWait();

                MenuItem defaultPlacementFlyoutItem = new MenuItem(FindElement.ById("DefaultPlacementFlyoutItem"));
                var defaultButtonBounds = defaultPlacementSplitButton.BoundingRectangle;
                var defaultFlyoutBounds = defaultPlacementFlyoutItem.BoundingRectangle;

                Log.Comment("Verify that an unset placement preserves the existing bottom-left alignment.");
                Verify.IsGreaterThan(defaultFlyoutBounds.Y, defaultButtonBounds.Y + defaultButtonBounds.Height);
                Verify.IsLessThan(Math.Abs(defaultFlyoutBounds.X - defaultButtonBounds.X), alignmentTolerance);

                defaultPlacementSplitButton.CollapseAndWait();

                SplitButton autoPlacementSplitButton = FindElement.ByName<SplitButton>("AutoPlacementSplitButton");
                autoPlacementSplitButton.ExpandAndWait();

                MenuItem autoPlacementFlyoutItem = new MenuItem(FindElement.ById("AutoPlacementFlyoutItem"));
                var autoButtonBounds = autoPlacementSplitButton.BoundingRectangle;
                var autoFlyoutBounds = autoPlacementFlyoutItem.BoundingRectangle;

                Log.Comment("Verify that an explicit Auto placement preserves the existing bottom-left alignment.");
                Verify.IsGreaterThan(autoFlyoutBounds.Y, autoButtonBounds.Y + autoButtonBounds.Height);
                Verify.IsLessThan(Math.Abs(autoFlyoutBounds.X - autoButtonBounds.X), alignmentTolerance);

                autoPlacementSplitButton.CollapseAndWait();

                SplitButton topPlacementSplitButton = FindElement.ByName<SplitButton>("TopPlacementSplitButton");
                topPlacementSplitButton.ExpandAndWait();

                MenuItem topPlacementFlyoutItem = new MenuItem(FindElement.ById("TopPlacementFlyoutItem"));
                var topButtonBounds = topPlacementSplitButton.BoundingRectangle;
                var topFlyoutBounds = topPlacementFlyoutItem.BoundingRectangle;
                var topButtonCenter = topButtonBounds.X + topButtonBounds.Width / 2;
                var topFlyoutCenter = topFlyoutBounds.X + topFlyoutBounds.Width / 2;

                Log.Comment("Verify that an explicit Top placement centers the flyout above the SplitButton.");
                Verify.IsLessThan(topFlyoutBounds.Y + topFlyoutBounds.Height, topButtonBounds.Y);
                Verify.IsLessThan(Math.Abs(topFlyoutCenter - topButtonCenter), alignmentTolerance);

                topPlacementSplitButton.CollapseAndWait();
            }
        }

        [TestMethod]
        public void CommandTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                SplitButton splitButton = FindElement.ByName<SplitButton>("CommandSplitButton");

                CheckBox canExecuteCheckBox = FindElement.ByName<CheckBox>("CanExecuteCheckBox");
                TextBlock executeCountTextBlock = FindElement.ByName<TextBlock>("ExecuteCountTextBlock");

                Log.Comment("Verify that the control starts out enabled");
                Verify.AreEqual(ToggleState.On, canExecuteCheckBox.ToggleState);
                Verify.AreEqual(true, splitButton.IsEnabled);
                Verify.AreEqual("0", executeCountTextBlock.DocumentText);

                Log.Comment("Click primary button to execute command");
                ClickPrimaryButton(splitButton);
                Verify.AreEqual("1", executeCountTextBlock.DocumentText);

                Log.Comment("Click primary button with SPACE key to execute command");
                ClickPrimaryButtonWithKey(splitButton, "SPACE");
                Verify.AreEqual("2", executeCountTextBlock.DocumentText);

                Log.Comment("Click primary button with ENTER key to execute command");
                ClickPrimaryButtonWithKey(splitButton, "ENTER");
                Verify.AreEqual("3", executeCountTextBlock.DocumentText);

                Log.Comment("Use invoke pattern to execute command");
                splitButton.InvokeAndWait();
                Verify.AreEqual("4", executeCountTextBlock.DocumentText);

                Log.Comment("Verify that setting CanExecute to false disables the primary button");
                canExecuteCheckBox.Uncheck();
                Wait.ForIdle();
                ClickPrimaryButton(splitButton);
                Verify.AreEqual("4", executeCountTextBlock.DocumentText);
            }
        }


        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", WindowsOSVersion._22H2)]    // This test is currently failing on 23h2.
        public void TouchTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                SplitButton splitButton = FindElement.ByName<SplitButton>("TestSplitButton");

                CheckBox simulateTouchCheckBox = FindElement.ByName<CheckBox>("SimulateTouchCheckBox");

                TextBlock clickCountTextBlock = FindElement.ByName<TextBlock>("ClickCountTextBlock");
                TextBlock flyoutOpenedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutOpenedCountTextBlock");

                Log.Comment("Check simulate touch mode checkbox");
                simulateTouchCheckBox.Click(); // This conveniently moves the mouse over the checkbox so that it isn't over the split button yet
                Wait.ForIdle();

                Verify.AreEqual("0", clickCountTextBlock.DocumentText);
                Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText);

                Log.Comment("Click primary button in touch mode");
                ClickPrimaryButton(splitButton);
                
                Verify.AreEqual("1", clickCountTextBlock.DocumentText);
                Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText);

                Log.Comment("Click secondary button in touch mode");
                ClickSecondaryButton(splitButton);

                Verify.AreEqual("1", clickCountTextBlock.DocumentText);
                Verify.AreEqual("1", flyoutOpenedCountTextBlock.DocumentText);

                Log.Comment("Close flyout by clicking over the button");
                splitButton.Click();
                Wait.ForIdle();
            }
        }


        [TestMethod]
        public void AccessibilityTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                SplitButton splitButton = FindElement.ByName<SplitButton>("TestSplitButton");

                TextBlock clickCountTextBlock = FindElement.ByName<TextBlock>("ClickCountTextBlock");
                TextBlock flyoutOpenedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutOpenedCountTextBlock");
                TextBlock flyoutClosedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutClosedCountTextBlock");

                Log.Comment("Verify that SplitButton has no accessible children");
                Verify.AreEqual(0, splitButton.Children.Count);

                Verify.AreEqual("0", clickCountTextBlock.DocumentText);
                Log.Comment("Verify that invoking the SplitButton causes a click");
                splitButton.InvokeAndWait();
                Verify.AreEqual("1", clickCountTextBlock.DocumentText);

                Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText);
                Log.Comment("Verify that expanding the SplitButton opens the flyout");
                splitButton.ExpandAndWait();
                Verify.AreEqual("1", flyoutOpenedCountTextBlock.DocumentText);
                Verify.AreEqual(ExpandCollapseState.Expanded, splitButton.ExpandCollapseState);

                Verify.AreEqual("0", flyoutClosedCountTextBlock.DocumentText);
                Log.Comment("Verify that collapsing the SplitButton closes the flyout");
                splitButton.CollapseAndWait();
                Verify.AreEqual("1", flyoutClosedCountTextBlock.DocumentText);
                Verify.AreEqual(ExpandCollapseState.Collapsed, splitButton.ExpandCollapseState);
            }
        }

        [TestMethod]
        public void KeyboardTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                SplitButton splitButton = FindElement.ByName<SplitButton>("TestSplitButton");

                TextBlock clickCountTextBlock = FindElement.ByName<TextBlock>("ClickCountTextBlock");
                TextBlock flyoutOpenedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutOpenedCountTextBlock");
                TextBlock flyoutClosedCountTextBlock = FindElement.ByName<TextBlock>("FlyoutClosedCountTextBlock");

                Verify.AreEqual("0", clickCountTextBlock.DocumentText);
                Log.Comment("Verify that pressing Space on SplitButton causes a click");
                splitButton.SetFocus();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Space);
                Wait.ForIdle();
                Verify.AreEqual("1", clickCountTextBlock.DocumentText);

                Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText);
                Log.Comment("Verify that pressing alt-down on SplitButton opens the flyout");
                KeyboardHelper.PressDownModifierKey(ModifierKey.Alt);
                KeyboardHelper.PressKey(Key.Down);
                KeyboardHelper.ReleaseModifierKey(ModifierKey.Alt);
                Wait.ForIdle();
                Verify.AreEqual("1", flyoutOpenedCountTextBlock.DocumentText);

                Verify.AreEqual("0", flyoutClosedCountTextBlock.DocumentText);
                Log.Comment("Verify that pressing escape closes the flyout");
                KeyboardHelper.PressKey(Key.Escape);
                Wait.ForIdle();
                Verify.AreEqual("1", flyoutClosedCountTextBlock.DocumentText);

                Log.Comment("Verify that F4 opens the flyout");
                splitButton.SetFocus();
                Wait.ForIdle();
                TextInput.SendText("{F4}");
                Wait.ForIdle();
                Verify.AreEqual("2", flyoutOpenedCountTextBlock.DocumentText);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Alt+Down on a SplitButton inside a ListView opens its flyout instead of moving to the next item (GitHub #9947).")]
        public void AltDownInListViewOpensFlyoutTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                VerifyAltDownInListViewOpensFlyout("ListSplitButton0");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Alt+Down on a ToggleSplitButton inside a ListView opens its flyout instead of moving to the next item (GitHub #9947).")]
        public void AltDownInListViewOpensToggleSplitButtonFlyoutTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                VerifyAltDownInListViewOpensFlyout("ListToggleSplitButton2");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Down without Alt on a SplitButton inside a ListView still moves to the next item.")]
        public void DownInListViewMovesToNextItemTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                TextBlock flyoutOpenedCountTextBlock = FindElement.ByName<TextBlock>("ListFlyoutOpenedCountTextBlock");
                TextBlock selectedIndexTextBlock = FindElement.ByName<TextBlock>("ListSelectedIndexTextBlock");

                FocusSplitButtonInListView("ListSplitButton0");
                string selectedIndexBefore = selectedIndexTextBlock.DocumentText;
                Verify.AreNotEqual("1", selectedIndexBefore);

                Log.Comment("Press Down on the SplitButton inside the ListView");
                KeyboardHelper.PressKey(Key.Down);
                Wait.ForIdle();

                Verify.AreEqual("1", selectedIndexTextBlock.DocumentText, "Down should move to the next ListView item");
                Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText, "Down without Alt should not open a flyout");
            }
        }

        private void VerifyAltDownInListViewOpensFlyout(string splitButtonName)
        {
            TextBlock flyoutOpenedCountTextBlock = FindElement.ByName<TextBlock>("ListFlyoutOpenedCountTextBlock");
            TextBlock selectedIndexTextBlock = FindElement.ByName<TextBlock>("ListSelectedIndexTextBlock");

            FocusSplitButtonInListView(splitButtonName);
            string selectedIndexBefore = selectedIndexTextBlock.DocumentText;
            Verify.AreEqual("0", flyoutOpenedCountTextBlock.DocumentText);

            Log.Comment("Press Alt+Down on " + splitButtonName + " inside the ListView");
            KeyboardHelper.PressDownModifierKey(ModifierKey.Alt);
            KeyboardHelper.PressKey(Key.Down);
            KeyboardHelper.ReleaseModifierKey(ModifierKey.Alt);
            Wait.ForIdle();
            Log.Comment("Focused list element after Alt+Down: " + FindElement.ByName<TextBlock>("ListFocusedElementTextBlock").DocumentText);

            Verify.AreEqual(selectedIndexBefore, selectedIndexTextBlock.DocumentText, "Alt+Down should not move to another ListView item");
            Verify.AreEqual("1", flyoutOpenedCountTextBlock.DocumentText, "Alt+Down should open the flyout of the focused SplitButton");

            Log.Comment("Close the flyout");
            KeyboardHelper.PressKey(Key.Escape);
            Wait.ForIdle();
        }

        private void FocusSplitButtonInListView(string splitButtonName)
        {
            TextBlock focusedElementTextBlock = FindElement.ByName<TextBlock>("ListFocusedElementTextBlock");

            FindElement.ByName(splitButtonName).SetFocus();
            Wait.ForIdle();

            // UIA SetFocus can leave keyboard focus on the ListViewItem that contains the SplitButton.
            // Tab then moves focus into the item, the way a keyboard user reaches the SplitButton.
            if (focusedElementTextBlock.DocumentText != splitButtonName)
            {
                Log.Comment("Focus is on '" + focusedElementTextBlock.DocumentText + "', press Tab to move it to " + splitButtonName);
                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();
            }

            Verify.AreEqual(splitButtonName, focusedElementTextBlock.DocumentText, splitButtonName + " should have keyboard focus before the key press");
        }

        [TestMethod]
        public void ToggleTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                SplitButton splitButton = FindElement.ByName<SplitButton>("ToggleSplitButton");

                TextBlock toggleStateTextBlock = FindElement.ByName<TextBlock>("ToggleStateTextBlock");
                TextBlock toggleStateOnClickTextBlock = FindElement.ByName<TextBlock>("ToggleStateOnClickTextBlock");

                Verify.AreEqual("Unchecked", toggleStateTextBlock.DocumentText);
                Verify.AreEqual("Unchecked", toggleStateOnClickTextBlock.DocumentText);

                Log.Comment("Click primary button to check button");
                using (var toggleStateWaiter = new PropertyChangedEventWaiter(splitButton, Scope.Element, UIProperty.Get("Toggle.ToggleState")))
                {
                    ClickPrimaryButton(splitButton);
                    Verify.IsTrue(toggleStateWaiter.TryWait(TimeSpan.FromSeconds(1)), "Waiting for the Toggle.ToggleState event should succeed");
                }

                Verify.AreEqual("Checked", toggleStateTextBlock.DocumentText);
                Verify.AreEqual("Checked", toggleStateOnClickTextBlock.DocumentText);

                Log.Comment("Click primary button to uncheck button");
                ClickPrimaryButton(splitButton);

                Verify.AreEqual("Unchecked", toggleStateTextBlock.DocumentText);
                Verify.AreEqual("Unchecked", toggleStateOnClickTextBlock.DocumentText);

                Log.Comment("Clicking secondary button should not change toggle state");
                ClickSecondaryButton(splitButton);

                Verify.AreEqual("Unchecked", toggleStateTextBlock.DocumentText);
                Verify.AreEqual("Unchecked", toggleStateOnClickTextBlock.DocumentText);
            }
        }

        [TestMethod]
        public void ToggleAccessibilityTest()
        {
            using (var setup = new TestSetupHelper("SplitButton Tests"))
            {
                ToggleButton toggleButton = FindElement.ByName<ToggleButton>("ToggleSplitButton");

                TextBlock toggleStateTextBlock = FindElement.ByName<TextBlock>("ToggleStateTextBlock");

                Verify.AreEqual("Unchecked", toggleStateTextBlock.DocumentText);
                Verify.AreEqual(ToggleState.Off, toggleButton.ToggleState);
                
                Log.Comment("Verify that toggling the SplitButton works");
                toggleButton.Toggle();
                Wait.ForIdle();

                Verify.AreEqual("Checked", toggleStateTextBlock.DocumentText);
                Verify.AreEqual(ToggleState.On, toggleButton.ToggleState);
            }
        }

        public void ClickPrimaryButton(SplitButton splitButton)
        {
            Log.Comment("Click primary button area");
            splitButton.Click(PointerButtons.Primary, 5, splitButton.BoundingRectangle.Height / 2);
            Wait.ForIdle();
        }

        public void ClickPrimaryButtonWithKey(SplitButton splitButton, string key)
        {
            Log.Comment("Click primary button area with %s key", key);
            splitButton.SendKeys("{" + key + "}");
            Wait.ForIdle();
        }

        public void ClickSecondaryButton(SplitButton splitButton)
        {
            Log.Comment("Click secondary button area");
            splitButton.Click(PointerButtons.Primary, splitButton.BoundingRectangle.Width - 5, splitButton.BoundingRectangle.Height / 2);
            Wait.ForIdle();
        }
    }
}
 