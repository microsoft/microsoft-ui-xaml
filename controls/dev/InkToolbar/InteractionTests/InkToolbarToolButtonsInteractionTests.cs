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
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Real mouse and keyboard input on the InkToolbar tool buttons (InkToolbarToolButtons test page).
    [TestClass]
    public class InkToolbarToolButtonsInteractionTests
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

        // A click on the unchecked measuring-tools button checks it and shows a stencil without opening the
        // dropdown (the button ignores the base ToggleButton toggle and lets the toolbar decide); a click on
        // the checked button opens the dropdown instead, and Escape closes it with the stencil still shown.
        [TestMethod]
        public void VerifyStencilButtonClickChecksWithoutOpeningDropDown()
        {
            using (var setup = new TestSetupHelper("InkToolbarToolButtons Tests"))
            {
                if (!WaitForPageReady())
                {
                    return;
                }

                var stencil = FindElement.ById("ToolButtonsStencil");
                var stencilChecked = FindElement.ByName<TextBlock>("StencilCheckedText");
                var isStencilButtonChecked = FindElement.ByName<TextBlock>("IsStencilButtonCheckedText");
                var stencilFlyout = FindElement.ByName<TextBlock>("StencilFlyoutStateText");
                Verify.IsNotNull(stencil, "The stencil button should be found by its automation id.");
                Verify.IsNotNull(stencilChecked, "StencilCheckedText should be present.");
                Verify.IsNotNull(isStencilButtonChecked, "IsStencilButtonCheckedText should be present.");
                Verify.IsNotNull(stencilFlyout, "StencilFlyoutStateText should be present.");
                if (stencil == null || stencilChecked == null || isStencilButtonChecked == null || stencilFlyout == null)
                {
                    return;
                }

                Verify.AreEqual("False", stencilChecked.DocumentText, "The stencil button should start unchecked.");
                Verify.AreEqual("False", isStencilButtonChecked.DocumentText, "No stencil should be shown at start.");
                Verify.AreEqual("Closed", stencilFlyout.DocumentText, "The stencil dropdown should start closed.");

                Log.Comment("Click the unchecked stencil button.");
                InputHelper.LeftClick(stencil);
                Verify.IsTrue(WaitForText(stencilChecked, "True"), "A click should check the stencil button.");
                Verify.IsTrue(WaitForText(isStencilButtonChecked, "True"), "A click should show a stencil.");
                Verify.AreEqual("Closed", stencilFlyout.DocumentText, "The first click should not open the dropdown.");

                Log.Comment("Click the checked stencil button.");
                InputHelper.LeftClick(stencil);
                Verify.IsTrue(WaitForText(stencilFlyout, "Opened"), "A click on the checked stencil button should open the dropdown.");
                Verify.AreEqual("True", stencilChecked.DocumentText, "Opening the dropdown should keep the button checked.");
                Verify.AreEqual("True", isStencilButtonChecked.DocumentText, "Opening the dropdown should keep the stencil shown.");

                Log.Comment("Close the dropdown with Escape.");
                KeyboardHelper.PressKey(Key.Escape);
                Verify.IsTrue(WaitForText(stencilFlyout, "Closed"), "Escape should close the stencil dropdown.");
                Verify.AreEqual("True", stencilChecked.DocumentText, "Closing the dropdown with a stencil shown should keep the button checked.");
                Verify.AreEqual("True", isStencilButtonChecked.DocumentText, "Closing the dropdown should keep the stencil shown.");
            }
        }

        // The eraser's access key (Alt, X) first selects the eraser as the active tool without opening its
        // dropdown; on the active eraser it opens the eraser dropdown. Escape closes it.
        [TestMethod]
        public void VerifyEraserAccessKeySelectsAndOpensEraser()
        {
            using (var setup = new TestSetupHelper("InkToolbarToolButtons Tests"))
            {
                if (!WaitForPageReady())
                {
                    return;
                }

                var activeTool = FindElement.ByName<TextBlock>("ActiveToolText");
                var eraserFlyout = FindElement.ByName<TextBlock>("EraserFlyoutStateText");
                Verify.IsNotNull(activeTool, "ActiveToolText should be present.");
                Verify.IsNotNull(eraserFlyout, "EraserFlyoutStateText should be present.");
                if (activeTool == null || eraserFlyout == null)
                {
                    return;
                }

                Verify.AreNotEqual("InkToolbarEraserButton", activeTool.DocumentText, "The eraser should not be the active tool at start.");
                Verify.AreEqual("Closed", eraserFlyout.DocumentText, "The eraser dropdown should start closed.");

                Log.Comment("Invoke the eraser access key while another tool is active.");
                UseEraserAccessKey();
                Verify.IsTrue(WaitForText(activeTool, "InkToolbarEraserButton"), "The access key should make the eraser the active tool.");
                Verify.AreEqual("Closed", eraserFlyout.DocumentText, "Selecting the eraser should not open its dropdown.");

                Log.Comment("Invoke the eraser access key on the active eraser.");
                UseEraserAccessKey();
                Verify.IsTrue(WaitForText(eraserFlyout, "Opened"), "The access key on the active eraser should open its dropdown.");
                Verify.AreEqual("InkToolbarEraserButton", activeTool.DocumentText, "The eraser should stay the active tool.");
                // PRODUCT CONCERN PC1: OnAccessKeyInvoked's own OpenL3 branch cannot run (self try_as on the
                // composed button returns null); the dropdown opens through the button's access-key click.
                Log.Comment("The dropdown was opened by the ButtonBase access-key invocation (see PC1).");

                KeyboardHelper.PressKey(Key.Escape);
                Verify.IsTrue(WaitForText(eraserFlyout, "Closed"), "Escape should close the eraser dropdown.");
                Verify.AreEqual("InkToolbarEraserButton", activeTool.DocumentText, "Closing the dropdown should keep the eraser active.");
            }
        }

        private static bool WaitForPageReady()
        {
            var setupText = FindElement.ByName<TextBlock>("SetupText");
            Verify.IsNotNull(setupText, "SetupText should be present.");
            if (setupText == null)
            {
                return false;
            }
            bool ready = WaitForText(setupText, "Ready");
            Verify.IsTrue(ready, "The test page should finish configuring the toolbar (SetupText=" + setupText.DocumentText + ").");
            return ready;
        }

        // Access key "X" (set by the test page on the eraser): Alt down, X, Alt up. Alt is released even if a step
        // throws (for example an idle-wait exception), so it is not left held during cleanup.
        private static void UseEraserAccessKey()
        {
            try
            {
                KeyboardHelper.PressDownModifierKey(ModifierKey.Alt);
                KeyboardHelper.PressKey(Key.x);
            }
            finally
            {
                KeyboardHelper.ReleaseModifierKey(ModifierKey.Alt, waitForIdle: false);
            }
            Wait.ForIdle();
        }

        // Bounded wait: the page updates its text from posted toolbar work, so allow a few idle passes.
        private static bool WaitForText(TextBlock textBlock, string expected)
        {
            for (int attempt = 0; attempt < 10; attempt++)
            {
                Wait.ForIdle();
                if (textBlock.DocumentText == expected)
                {
                    return true;
                }
            }
            Log.Comment("Expected '" + expected + "' but found '" + textBlock.DocumentText + "'.");
            return false;
        }
    }
}
