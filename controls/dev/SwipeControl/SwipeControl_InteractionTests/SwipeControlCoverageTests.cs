// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Foundation.Controls;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class SwipeControlCoverageTests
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

        [TestMethod]
        [TestProperty("Description", "A mouse click on a closed SwipeControl whose template has a hit-testable InputEater is tapped on the InputEater, is not marked handled and leaves the control closed.")]
        public void ClickingClosedSwipeControlInputEaterLeavesTapUnhandled()
        {
            using (var setup = new TestSetupHelper("SwipeControlCoverage Tests"))
            {
                var tapResult = new TextBlock(FindElement.ByName("TapResult"));
                Verify.AreEqual("None", tapResult.DocumentText, "No tap has been observed yet.");

                var content = FindElement.ByName("RetemplatedContent");

                Log.Comment("Left-click the content of the retemplated SwipeControl; its InputEater covers the content.");
                InputHelper.LeftClick(content, 5, 5);

                Verify.AreEqual("1:InputEater:unhandled:closed", tapResult.DocumentText,
                    "The tap originates on the InputEater, a closed SwipeControl must not handle it, and the control stays closed.");

                // The second click lands far from the first one (and the template's InputEater disables double-tap
                // recognition), so it is reported as a separate Tapped event rather than a DoubleTapped.
                Log.Comment("Click again at another position: the closed control keeps leaving taps unhandled.");
                InputHelper.LeftClick(content, 80, 5);
                Verify.AreEqual("2:InputEater:unhandled:closed", tapResult.DocumentText);
            }
        }
    }
}
