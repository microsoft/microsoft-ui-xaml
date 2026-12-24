// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Threading;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using ToggleButton = Microsoft.Windows.Apps.Test.Foundation.Controls.ToggleButton;
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class ProgressRingTests
    {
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

        [TestMethod]
        public void VerifyAxeScanPasses()
        {
            using (var setup = new TestSetupHelper("ProgressRing-Axe"))
            {
                AxeTestHelper.TestForAxeIssues();
            }
        }

        [TestMethod]
        public void ChangeStateTest()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                Log.Comment("Verify IsActive and IsIndeterminate property is set to true by default for testing");

                ToggleButton isActiveCheckBox = FindElement.ByName<ToggleButton>("ShowIsActiveCheckBox");
                ToggleButton isIndeterminateCheckBox = FindElement.ByName<ToggleButton>("ShowIsIndeterminateCheckBox");

                TextBlock isActiveText = FindElement.ByName<TextBlock>("ShowIsActiveText");
                TextBlock isIsIndeterminateText = FindElement.ByName<TextBlock>("ShowIsIndeterminateText");
                TextBlock isPlayingText = FindElement.ByName<TextBlock>("IsPlayingText");
                TextBlock visualStateText = FindElement.ByName<TextBlock>("VisualStateText");
                TextBlock opacityText = FindElement.ByName<TextBlock>("OpacityText");

                Verify.IsTrue(Convert.ToBoolean(isActiveText.DocumentText));
                Verify.IsTrue(Convert.ToBoolean(isIsIndeterminateText.DocumentText));

                Log.Comment("IsActive and IsIndeterminate set to true updates ProgressRing to Active state");

                Verify.AreEqual("Active", visualStateText.DocumentText);

                Log.Comment("Verity that opacity is 1 when Active");
                Verify.AreEqual("1", opacityText.DocumentText);

                Log.Comment("Verify Lottie animation is playing when in Active state");

                Verify.IsTrue(Convert.ToBoolean(isPlayingText.DocumentText));

                Log.Comment("IsActive set to True and IsIndeterminate set to false updates ProgressRing to DeterminateActive state");

                isIndeterminateCheckBox.ToggleAndWait();

                Verify.IsFalse(Convert.ToBoolean(isIsIndeterminateText.DocumentText));

                Verify.AreEqual("DeterminateActive", visualStateText.DocumentText);

                Log.Comment("Verify Lottie animation for Indeterminate player is not playing when in DeterminateActive state");
                Verify.IsFalse(Convert.ToBoolean(isPlayingText.DocumentText));

                Log.Comment("IsActive set to false updates ProgressRing to Inactive state");

                isActiveCheckBox.ToggleAndWait();

                Verify.AreEqual("Inactive", visualStateText.DocumentText);

                Log.Comment("Verify Lottie animation is not playing when in Inactive state");
                Verify.IsFalse(Convert.ToBoolean(isPlayingText.DocumentText));

                Wait.ForIdle();

                Log.Comment("Verity that opacity is 0 when Inactive");
                Verify.AreEqual("0", opacityText.DocumentText);

            }
        }

        [TestMethod]
        public void LottieCustomSourceTest()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                Log.Comment("Navigate to Progress Ring Custom Lottie Source Page");

                Button navigateToCustomLottieSourcePage = FindElement.ByName<Button>("NavigateToCustomLottieSourcePage");

                navigateToCustomLottieSourcePage.InvokeAndWait();

                Log.Comment("Verify IsActive and IsIndeterminate property is set to true by default for testing");

                ToggleButton isActiveCheckBox = FindElement.ByName<ToggleButton>("ShowIsActiveCheckBox_CLS");
                ToggleButton isIndeterminateCheckBox = FindElement.ByName<ToggleButton>("ShowIsIndeterminateCheckBox_CLS");

                TextBlock isActiveText = FindElement.ByName<TextBlock>("ShowIsActiveText");
                TextBlock isIsIndeterminateText = FindElement.ByName<TextBlock>("ShowIsIndeterminateText");
                TextBlock isPlayingText = FindElement.ByName<TextBlock>("IsPlayingText");
                TextBlock visualStateText = FindElement.ByName<TextBlock>("VisualStateText");
                TextBlock opacityText = FindElement.ByName<TextBlock>("OpacityText");

                Verify.IsTrue(Convert.ToBoolean(isActiveText.DocumentText));
                Verify.IsTrue(Convert.ToBoolean(isIsIndeterminateText.DocumentText));

                Log.Comment("IsActive and IsIndeterminate set to true updates ProgressRing to Active state");

                Verify.AreEqual("Active", visualStateText.DocumentText);

                Log.Comment("Verity that opacity is 1 when Active");
                Verify.AreEqual("1", opacityText.DocumentText);

                Log.Comment("Verify Lottie animation is playing when in Active state");

                Verify.IsTrue(Convert.ToBoolean(isPlayingText.DocumentText));

                Log.Comment("IsActive set to True and IsIndeterminate set to false updates ProgressRing to DeterminateActive state");

                isIndeterminateCheckBox.ToggleAndWait();

                Verify.IsFalse(Convert.ToBoolean(isIsIndeterminateText.DocumentText));

                Verify.AreEqual("DeterminateActive", visualStateText.DocumentText);

                Log.Comment("Verify Lottie animation for Indeterminate player is not playing when in DeterminateActive state");
                Verify.IsFalse(Convert.ToBoolean(isPlayingText.DocumentText));

                Log.Comment("IsActive set to false updates ProgressRing to Inactive state");

                isActiveCheckBox.ToggleAndWait();

                Verify.AreEqual("Inactive", visualStateText.DocumentText);

                Log.Comment("Verify Lottie animation is not playing when in Inactive state");
                Verify.IsFalse(Convert.ToBoolean(isPlayingText.DocumentText));

                Wait.ForIdle();

                Log.Comment("Verity that opacity is 0 when Inactive");
                Verify.AreEqual("0", opacityText.DocumentText);
            }
        }

        [TestMethod]
        public void StoryboardAnimationRetemplateTest()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                Log.Comment("Navigate to Progress Ring Storyboard Animation Page");

                Button navigateToStoryBoardAnimationPage = FindElement.ByName<Button>("NavigateToStoryBoardAnimationPage");

                navigateToStoryBoardAnimationPage.InvokeAndWait();

                Log.Comment("Verify IsActive property is set to true by default for testing");

                ToggleButton storyboardAnimationIsActiveCheckBox = FindElement.ByName<ToggleButton>("StoryboardAnimationIsActiveCheckBox");

                TextBlock isActiveText = FindElement.ByName<TextBlock>("ShowIsActiveText");
                TextBlock visualStateText = FindElement.ByName<TextBlock>("VisualStateText");

                Verify.IsTrue(Convert.ToBoolean(isActiveText.DocumentText));

                Log.Comment("IsActive set to true updates ProgressRing to Active state");

                Verify.AreEqual("Active", visualStateText.DocumentText);

                storyboardAnimationIsActiveCheckBox.ToggleAndWait();

                Log.Comment("IsActive set to false updates ProgressRing to Inactive state");
                Verify.AreEqual("Inactive", visualStateText.DocumentText);
            }
        }

        [TestMethod]
        public void ChangeValueTest()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                Log.Comment("Changing Value of ProgressRing");

                CheckBox indeterminateCheckBox = FindElement.ByName<CheckBox>("ShowIsIndeterminateCheckBox");
                indeterminateCheckBox.Uncheck();

                RangeValueSpinner progressRing = FindElement.ByName<RangeValueSpinner>("TestProgressRing");
                Verify.AreEqual(0, progressRing.Value);

                double oldValue = progressRing.Value;

                // NOTE: Interaction tests can only access what accessibility tools see. In this case, we can find the button because we
                // set AutomationProperties.Name on the button in ProgressRingPage.xaml
                Button changeValueButton = FindElement.ByName<Button>("ChangeValueButton");
                changeValueButton.InvokeAndWait();

                double newValue = progressRing.Value;
                double diff = Math.Abs(oldValue - newValue);

                Log.Comment("ProgressRing value changed");
                Verify.IsGreaterThan(diff, 0.0);
            }
        }

        // Scenario: a UIA client, like a screen reader, listens for RangeValue.Value while the test page changes the value and
        //           the Maximum of an active determinate ring, then the value of an indeterminate and of an inactive ring.
        // Expected: the client hears each new value of the active determinate ring once, after coercion, and nothing else.
        // A failure means: a screen reader can't tell how far the ring is, or tells values that nobody sees.
        [TestMethod]
        public void ValueChangesReachUiaClients()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                ToggleButton isActiveCheckBox = FindElement.ByName<ToggleButton>("ShowIsActiveCheckBox");
                ToggleButton isIndeterminateCheckBox = FindElement.ByName<ToggleButton>("ShowIsIndeterminateCheckBox");
                isIndeterminateCheckBox.ToggleAndWait();

                RangeValueSpinner progressRing = FindElement.ByName<RangeValueSpinner>("TestProgressRing");
                Edit valueInput = FindElement.ByName<Edit>("ValueInput");
                Edit maximumInput = FindElement.ByName<Edit>("MaximumInput");
                Button updateValueButton = FindElement.ByName<Button>("UpdateValueButton");
                Button updateMinMaxButton = FindElement.ByName<Button>("UpdateMinMaxButton");

                void SetRingValue(string value)
                {
                    valueInput.SetValue(value);
                    updateValueButton.InvokeAndWait();
                }

                // The events arrive on a UI Automation thread.
                var heardValues = new ConcurrentQueue<double>();
                double awaitedValue = 0;

                using (var waiter = new PropertyChangedEventWaiter(progressRing, Scope.Element, UIProperty.Get("RangeValue.Value")))
                {
                    // Every event is kept, but only the value of the current step ends the wait, so a late event can't.
                    waiter.AddFilter(args =>
                    {
                        double newValue = Convert.ToDouble(((AutomationPropertyChangedEventArgs)args.EventArgs).NewValue);
                        heardValues.Enqueue(newValue);
                        return newValue == Volatile.Read(ref awaitedValue);
                    });

                    // The waiter stops listening when a wait ends, so the steps that have to stay silent also come after this.
                    void ListenFor(double value)
                    {
                        Volatile.Write(ref awaitedValue, value);
                        waiter.Reset();
                    }

                    // Nothing is checked here. The comparison at the end shows everything that was heard.
                    void WaitForValue()
                    {
                        waiter.TryWait(TimeSpan.FromSeconds(5));
                    }

                    ListenFor(40);
                    SetRingValue("40");
                    WaitForValue();

                    Log.Comment("150 is coerced to 100.");
                    ListenFor(100);
                    SetRingValue("150");
                    WaitForValue();

                    Log.Comment("Setting 150 again doesn't change the value. Maximum 50 lowers it to 50.");
                    ListenFor(50);
                    SetRingValue("150");
                    maximumInput.SetValue("50");
                    updateMinMaxButton.InvokeAndWait();
                    WaitForValue();

                    Log.Comment("An indeterminate ring has no value to tell, and an inactive ring is hidden from screen readers.");
                    ListenFor(10);
                    isIndeterminateCheckBox.ToggleAndWait();
                    SetRingValue("20");
                    isIndeterminateCheckBox.ToggleAndWait();
                    isActiveCheckBox.ToggleAndWait();
                    SetRingValue("30");
                    isActiveCheckBox.ToggleAndWait();
                    SetRingValue("10");
                    WaitForValue();
                }

                Verify.AreEqual("40, 100, 50, 10", string.Join(", ", heardValues), "The values that a listening UIA client hears");
            }
        }

        // Scenario: make the ring determinate, then through the test page inputs set Minimum/Maximum to 10/15, then
        //           Maximum 5, then Minimum 15, then 0.1/1.1 and press Change Value; values are read through UIA
        //           RangeValue.
        // Expected: Minimum 10 and Maximum 15 (both changed); a Maximum below Minimum becomes Minimum; a Minimum above
        //           Value raises Value and Maximum to it; with the decimal range Change Value still changes Value.
        // A failure means: range changes would not reach UIA, or the ring's Maximum/Value coercion would break.
        [TestMethod]
        public void UpdateMinMaxTest()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                Log.Comment("Updating Minimum and Maximum value of ProgressBar");

                CheckBox indeterminateCheckBox = FindElement.ByName<CheckBox>("ShowIsIndeterminateCheckBox");
                indeterminateCheckBox.Uncheck();

                RangeValueSpinner progressRing = FindElement.ByName<RangeValueSpinner>("TestProgressRing");

                double oldMinimumInputText = progressRing.Minimum;
                double oldMaximumInputText = progressRing.Maximum;

                Edit minimumInput = FindElement.ByName<Edit>("MinimumInput");
                Edit maximumInput = FindElement.ByName<Edit>("MaximumInput");

                minimumInput.SetValue("10");
                maximumInput.SetValue("15");

                Button updateMinMaxButton = FindElement.ByName<Button>("UpdateMinMaxButton");
                updateMinMaxButton.InvokeAndWait();

                double newMinimumInputText = progressRing.Minimum;
                double newMaximumInputText = progressRing.Maximum;

                Verify.AreEqual(10.0, newMinimumInputText, "Minimum updated");
                Verify.AreEqual(15.0, newMaximumInputText, "Maximum updated");
                Verify.AreNotEqual(oldMinimumInputText, newMinimumInputText, "Minimum changed from its previous value");
                Verify.AreNotEqual(oldMaximumInputText, newMaximumInputText, "Maximum changed from its previous value");

                // Below edge cases are handled by Rangebase

                Log.Comment("Updating Minimum and Maximum when Maximum < Minimum");

                maximumInput.SetValue("5");
                updateMinMaxButton.InvokeAndWait();

                Verify.AreEqual(progressRing.Minimum, progressRing.Maximum, "Maximum updates to equal Minimum");

                Log.Comment("Updating Minimum and Maximum when Minimum > Value");

                minimumInput.SetValue("15");
                updateMinMaxButton.InvokeAndWait();

                Verify.AreEqual(progressRing.Value, progressRing.Minimum, "Value updates to equal Minimum");
                Verify.AreEqual(progressRing.Maximum, progressRing.Minimum, "Maximum also updates to equal Minimum");

                Log.Comment("Updating Minimum and Maximum to be a decimal number");

                minimumInput.SetValue("0.1");
                maximumInput.SetValue("1.1");

                updateMinMaxButton.InvokeAndWait();

                double oldValue = progressRing.Value;

                Button changeValueButton = FindElement.ByName<Button>("ChangeValueButton");
                changeValueButton.InvokeAndWait();

                double newValue = progressRing.Value;
                double diff = Math.Abs(oldValue - newValue);

                Verify.IsGreaterThan(diff, Convert.ToDouble(0), "Value of ProgressBar increments properly within range with decimal Minimum and Maximum");
            }
        }

        [TestMethod]
        public void VerifyIndeterminateProgressRingDoesNotImplementRangeValuePattern()
        {
            using (var setup = new TestSetupHelper("ProgressRing Tests"))
            {
                UIObject progressRing = FindElement.ByName("Busy TestProgressRing");

                Verify.IsNotNull(progressRing);

                RangeValueImplementation rangeValueImplementation = new RangeValueImplementation(progressRing);

                Verify.IsFalse(rangeValueImplementation.IsAvailable);
            }
        }
    }
}
