// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;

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
    public class CommandBarFlyoutCoverageTests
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

        // Scenario: a CommandBarFlyout whose primary commands are [button, AppBarElementContainer hosting a Button] is shown;
        //     focus the button inside the container and press Down and then Up.
        // Expected: the arrow keys do not move focus out of the embedded button (it is not one of the flyout's navigable
        //     commands) and do not dismiss the flyout; Escape then closes it.
        // Failure means: CommandBarFlyoutCommandBar::OnKeyDown mishandles Up/Down when no navigable command has focus (for
        //     example by looping forever or moving focus to an unrelated command).
        [TestMethod]
        public void UpAndDownKeysDoNotMoveFocusOutOfAnEmbeddedElement()
        {
            using (var setup = new TestSetupHelper("CommandBarFlyoutCoverage Tests"))
            {
                Log.Comment("Show the CommandBarFlyout.");
                FindElement.ById<Button>("ShowFlyoutButton").InvokeAndWait();

                var innerButton = FindElement.ById<Button>("ContainerButton");
                Verify.IsNotNull(innerButton, "The button hosted by the AppBarElementContainer is shown.");

                Log.Comment("Give focus to the embedded button.");
                innerButton.SetFocus();
                Wait.ForIdle();
                Verify.AreEqual("ContainerButton", GetFocusedCommandId(), "The embedded button has keyboard focus.");

                Log.Comment("Press Down: focus stays on the embedded button and the key is consumed by the command bar.");
                Verify.AreEqual("none", GetKeyHandledText(), "No arrow key has been recorded yet.");
                KeyboardHelper.PressKey(Key.Down);
                Wait.ForIdle();
                Verify.AreEqual("ContainerButton", GetFocusedCommandId(), "Down does not move focus out of the embedded button.");
                Verify.AreEqual("Down:True", GetKeyHandledText(), "The command bar marks the Down key as handled even though no command could take focus.");

                Log.Comment("Press Up: focus stays on the embedded button and the key is consumed by the command bar.");
                KeyboardHelper.PressKey(Key.Up);
                Wait.ForIdle();
                Verify.AreEqual("ContainerButton", GetFocusedCommandId(), "Up does not move focus out of the embedded button.");
                Verify.AreEqual("Up:True", GetKeyHandledText(), "The command bar marks the Up key as handled even though no command could take focus.");

                Log.Comment("Press Escape: the flyout closes.");
                KeyboardHelper.PressKey(Key.Escape);
                VerifyElement.NotFound("ContainerButton", FindBy.Id);
            }
        }

        // Returns the last Up/Down key state recorded by the test page ("none" before any, "Down:True" etc. afterwards).
        private static string GetKeyHandledText()
        {
            return FindElement.ById<TextBlock>("KeyHandledTextBlock").DocumentText;
        }

        // Returns the AutomationId of the flyout command that has keyboard focus ("none" if no command has it).
        private static string GetFocusedCommandId()
        {
            foreach (var id in new[] { "FirstPrimaryButton", "ContainerButton", "SecondaryButton" })
            {
                var element = TryFindElement.ById<Button>(id);
                if (element != null && element.HasKeyboardFocus)
                {
                    return id;
                }
            }
            return "none";
        }
    }
}
