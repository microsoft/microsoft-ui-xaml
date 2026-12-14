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
    // Additional NumberBox interaction coverage on the existing "NumberBox Tests" page.
    [TestClass]
    public class NumberBoxCoverageInteractionTests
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

        // Scenario: type 75 into the test NumberBox, press PageDown (LargeChange is 10), then PageUp, then PageDown twice.
        // Expected: PageDown lowers the value by LargeChange (65), PageUp raises it again (75), two PageDowns give 55; the
        //     key is consumed by the NumberBox (the typed text is replaced by the new value).
        // Failure means: NumberBox::OnNumberBoxKeyDown no longer maps PageDown to a negative large step, so the keyboard
        //     could only increase the value in large steps.
        [TestMethod]
        public void VerifyPageDownDecreasesValueByLargeChange()
        {
            using (var setup = new TestSetupHelper("NumberBox Tests"))
            {
                RangeValueSpinner numBox = FindElement.ByName<RangeValueSpinner>("TestNumberBox");
                Verify.IsNotNull(numBox, "The test page should contain TestNumberBox.");
                if (numBox == null)
                {
                    return;
                }

                EnterText(numBox, "75");
                Verify.AreEqual(75, numBox.Value);

                Log.Comment("PageDown lowers the value by LargeChange.");
                KeyboardHelper.PressKey(Key.PageDown);
                Wait.ForIdle();
                Verify.AreEqual(65, numBox.Value);

                Log.Comment("PageUp raises it again.");
                KeyboardHelper.PressKey(Key.PageUp);
                Wait.ForIdle();
                Verify.AreEqual(75, numBox.Value);

                Log.Comment("Repeated PageDown keeps stepping.");
                KeyboardHelper.PressKey(Key.PageDown);
                KeyboardHelper.PressKey(Key.PageDown);
                Wait.ForIdle();
                Verify.AreEqual(55, numBox.Value);

                Log.Comment("PageDown validates typed text first, then steps from it.");
                EnterText(numBox, "30", false);
                KeyboardHelper.PressKey(Key.PageDown);
                Wait.ForIdle();
                Verify.AreEqual(20, numBox.Value);
            }
        }

        // Scenario: on a page that records key presses at page level (handled events included), type 50 into a NumberBox
        //     (LargeChange 10) and press PageDown.
        // Expected: the NumberBox steps the value down by LargeChange (40) and consumes the key: when it reaches the page it is
        //     already handled ("PageDown handled=True").
        // Failure means: NumberBox::OnNumberBoxKeyDown steps the value but leaves PageDown unhandled, so the key would also
        //     reach the surrounding UI (e.g. scroll an enclosing ScrollViewer).
        [TestMethod]
        public void VerifyPageDownIsConsumedByNumberBox()
        {
            using (var setup = new TestSetupHelper("NumberBoxKeyCoverage Tests"))
            {
                RangeValueSpinner numBox = new RangeValueSpinner(FindElement.ById("KeyNumberBox"));
                TextBlock keyText = new TextBlock(FindElement.ById("LastPageDownText"));
                Verify.AreEqual("none", keyText.DocumentText);

                EnterText(numBox, "50");
                Verify.AreEqual(50, numBox.Value);

                KeyboardHelper.PressKey(Key.PageDown);
                Wait.ForIdle();
                Verify.AreEqual(40, numBox.Value);
                Verify.AreEqual("PageDown handled=True", keyText.DocumentText, "The NumberBox must consume PageDown.");
            }
        }

        private static Edit FindTextBox(UIObject parent)
        {
            foreach (UIObject elem in parent.Children)
            {
                if (elem.ClassName.Equals("TextBox"))
                {
                    return new Edit(elem);
                }
            }

            Log.Comment("Did not find TextBox for object " + parent.Name);
            return null;
        }

        private static void EnterText(RangeValueSpinner numBox, string text, bool pressEnter = true)
        {
            Edit edit = FindTextBox(numBox);
            Verify.IsNotNull(edit, "The NumberBox should contain a TextBox.");
            if (edit == null)
            {
                return;
            }

            KeyboardHelper.EnterText(edit, text);
            if (pressEnter)
            {
                KeyboardHelper.PressKey(Key.Enter);
            }

            Wait.ForIdle();
        }
    }
}
