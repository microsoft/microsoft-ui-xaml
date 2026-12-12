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
    // Arrow keys on the PipsPager navigation buttons and the UIA selection-invalidated event, on the existing
    // "PipsPager" test page (TestPipsPager).
    [TestClass]
    public class PipsPagerCoverageInteractionTests : PipsPagerTestBase
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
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
        [TestProperty("Description", "Arrow keys pressed on a navigation button move focus to the selected pip without changing the page: Left/Up act as 'previous' and Right/Down as 'next' in the pager's orientation.")]
        public void ArrowKeysOnNavigationButtonsMoveFocusToSelectedPip()
        {
            using (var setup = new TestSetupHelper("PipsPager Tests"))
            {
                elements = new PipsPagerElements();
                SetPreviousPageButtonVisibilityMode(ButtonVisibilityMode.Visible);
                SetNextPageButtonVisibilityMode(ButtonVisibilityMode.Visible);
                ChangeNumberOfPages(NumberOfPagesOptions.Five);
                VerifyNumberOfPages("5");

                InputHelper.LeftClick(elements.GetNextPageButton());
                VerifySelectedPageIndex(1);

                Log.Comment("Horizontal orientation.");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetNextPageButton(), Key.Left, "Left on the next page button");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetNextPageButton(), Key.Up, "Up on the next page button");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetPreviousPageButton(), Key.Right, "Right on the previous page button");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetPreviousPageButton(), Key.Down, "Down on the previous page button");

                Log.Comment("Vertical orientation.");
                SetOrientation(OrientationType.Vertical);
                Verify.AreEqual("Vertical", GetCurrentOrientation(), "The pager should now be vertical.");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetPreviousPageButton(), Key.Down, "Down on the previous page button (vertical)");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetPreviousPageButton(), Key.Right, "Right on the previous page button (vertical)");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetNextPageButton(), Key.Up, "Up on the next page button (vertical)");
                PressOnButtonAndVerifySelectedPipFocused(elements.GetNextPageButton(), Key.Left, "Left on the next page button (vertical)");

                Verify.AreEqual(1, GetCurrentPageAsInt32(), "Arrow keys only move focus: page 2 stays selected.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A UIA client listening for SelectionPattern.InvalidatedEvent gets it when the page changes, and not when the selected pip is clicked again.")]
        public void SelectionInvalidatedEventRaisedOnPageChange()
        {
            using (var setup = new TestSetupHelper("PipsPager Tests"))
            {
                elements = new PipsPagerElements();
                SetNextPageButtonVisibilityMode(ButtonVisibilityMode.Visible);
                ChangeNumberOfPages(NumberOfPagesOptions.Five);
                VerifyNumberOfPages("5");
                var pager = elements.GetPipsPager();

                using (var waiter = new AutomationEventWaiter(SelectionPattern.InvalidatedEvent, pager, Scope.Element))
                {
                    Wait.ForIdle();
                    InputHelper.LeftClick(elements.GetNextPageButton());
                    Verify.IsTrue(waiter.TryWait(TimeSpan.FromSeconds(5)), "Changing the page should raise SelectionPattern.InvalidatedEvent.");
                }
                Verify.AreEqual(1, GetCurrentPageAsInt32(), "The next page button selected page 2.");

                using (var waiter = new AutomationEventWaiter(SelectionPattern.InvalidatedEvent, pager, Scope.Element))
                {
                    Wait.ForIdle();
                    var selectedPip = FindPipInPager("Page 2");
                    Verify.IsNotNull(selectedPip, "The selected pip 'Page 2' should be found in TestPipsPager.");
                    if (selectedPip == null)
                    {
                        return;
                    }
                    InputHelper.LeftClick(selectedPip);
                    Wait.ForIdle();
                    Verify.IsFalse(waiter.TryWait(TimeSpan.FromSeconds(2)), "Clicking the already selected pip should not raise SelectionPattern.InvalidatedEvent.");
                }
                Verify.AreEqual(1, GetCurrentPageAsInt32(), "Clicking the selected pip keeps page 2 selected.");
            }
        }

        private void PressOnButtonAndVerifySelectedPipFocused(UIObject button, Key key, string description)
        {
            button.SetFocus();
            Wait.ForIdle();
            Verify.IsTrue(button.HasKeyboardFocus, description + ": precondition, the button has keyboard focus.");

            KeyboardHelper.PressKey(key);
            Wait.ForIdle();

            Verify.IsFalse(button.HasKeyboardFocus, description + ": focus should leave the button.");
            var selectedPip = FindPipInPager("Page 2");
            Verify.IsNotNull(selectedPip, description + ": the selected pip should be found.");
            if (selectedPip == null)
            {
                return;
            }
            Verify.IsTrue(selectedPip.HasKeyboardFocus, description + ": the selected pip should get focus.");
            VerifyFocusedPageIndex(1);
            VerifySelectedPageIndex(1);
        }

        // Pips are realized inside the template's ScrollViewer/ItemsRepeater, so they are UIA descendants (not direct
        // children) of TestPipsPager; searching only that pager keeps the vertical pager's pips out of the lookup.
        private UIObject FindPipInPager(string pipName)
        {
            UIObject pip;
            return elements.GetPipsPager().Descendants.TryFind(UICondition.CreateFromName(pipName), out pip) ? pip : null;
        }
    }
}
