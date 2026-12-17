// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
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
    public class MenuBarCoverageTests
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

        // Scenario: a three-item MenuBar with FlowDirection=RightToLeft; with a menu bar item focused and its flyout closed,
        //     press Right and Left repeatedly, starting from the second item.
        // Expected: the arrows are mirrored: Right moves focus to the previous item and Left to the next one, wrapping around
        //     at both ends (second -> first -> third -> first -> second).
        // Failure means: MenuBarItem::OnMenuBarItemKeyDown ignores FlowDirection, so keyboard navigation in right-to-left
        //     layouts moves against the visual direction of the arrow keys.
        [TestMethod]
        public void ArrowKeysAreMirroredBetweenItemsInRightToLeftMenuBar()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var items = new[]
                {
                    FindElement.ById<Button>("FirstItem"),
                    FindElement.ById<Button>("SecondItem"),
                    FindElement.ById<Button>("ThirdItem"),
                };

                Log.Comment("Focus the second item.");
                items[1].SetFocus();
                Wait.ForIdle();
                Verify.AreEqual("SecondItem", GetFocusedItemId(items), "The second item has focus.");

                Log.Comment("Right moves to the previous item in a right-to-left menu bar.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("FirstItem", GetFocusedItemId(items), "Right from the second item focuses the first item.");

                Log.Comment("Right from the first item wraps to the last item.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("ThirdItem", GetFocusedItemId(items), "Right from the first item focuses the last item.");

                Log.Comment("Left moves to the next item, wrapping from the last item to the first.");
                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("FirstItem", GetFocusedItemId(items), "Left from the last item focuses the first item.");

                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("SecondItem", GetFocusedItemId(items), "Left from the first item focuses the second item.");
            }
        }

        // Scenario: in the same right-to-left MenuBar open the second item's flyout, then press Right, Left and Left.
        // Expected: the open flyout follows the mirrored arrows: Right opens the previous item's flyout (first), then Left
        //     opens the next item's flyout (second) and Left again the third item's flyout; only one flyout is open at a time.
        // Failure means: MenuBarItem::OnPresenterKeyDown ignores FlowDirection, so moving between open menus with the arrow
        //     keys goes against the visual direction in right-to-left layouts.
        [TestMethod]
        public void ArrowKeysAreMirroredBetweenOpenFlyoutsInRightToLeftMenuBar()
        {
            using (var setup = new TestSetupHelper("MenuBarCoverage Tests"))
            {
                var second = FindElement.ById<Button>("SecondItem");

                second.Invoke();
                Verify.AreEqual("Second one", GetOpenFlyoutItems(), "Invoking the second item opens its flyout.");

                Log.Comment("Right opens the previous item's flyout.");
                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual("First one", GetOpenFlyoutItems(), "Right opens the first item's flyout and closes the second's.");

                Log.Comment("Left opens the next item's flyout.");
                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("Second one", GetOpenFlyoutItems(), "Left opens the second item's flyout and closes the first's.");

                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual("Third one", GetOpenFlyoutItems(), "Left opens the third item's flyout and closes the second's.");

                KeyboardHelper.PressKey(Key.Escape);
                Verify.AreEqual(string.Empty, GetOpenFlyoutItems(), "Escape closes the open flyout.");
            }
        }

        // Returns the AutomationId of the menu bar item that has keyboard focus, or "none".
        private static string GetFocusedItemId(Button[] items)
        {
            var ids = new[] { "FirstItem", "SecondItem", "ThirdItem" };
            var focused = new List<string>();
            for (int i = 0; i < items.Length; i++)
            {
                if (items[i].HasKeyboardFocus)
                {
                    focused.Add(ids[i]);
                }
            }
            return focused.Count == 0 ? "none" : string.Join(",", focused);
        }

        // Returns the first-entry text of every menu bar flyout that is currently open (comma separated).
        private static string GetOpenFlyoutItems()
        {
            ElementCache.Clear();
            var open = new List<string>();
            foreach (var name in new[] { "First one", "Second one", "Third one" })
            {
                if (TryFindElement.ByName(name) != null)
                {
                    open.Add(name);
                }
            }
            return string.Join(",", open);
        }
    }
}
