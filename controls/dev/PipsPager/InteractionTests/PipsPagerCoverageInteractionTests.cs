// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Threading;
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
    // Arrow keys on the PipsPager navigation buttons and the UIA events for a page change, on the existing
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

        [TestMethod]
        [TestProperty("Description", "A screen reader is told which page is shown each time the user changes the page with a navigation button or a pip, and not when code changes it.")]
        public void PageChangedByUserIsAnnounced()
        {
            using (var setup = new TestSetupHelper("PipsPager Tests"))
            {
                elements = new PipsPagerElements();
                SetPreviousPageButtonVisibilityMode(ButtonVisibilityMode.Visible);
                SetNextPageButtonVisibilityMode(ButtonVisibilityMode.Visible);
                ChangeNumberOfPages(NumberOfPagesOptions.Five);
                VerifyNumberOfPages("5");

                VerifyAnnouncements(() =>
                {
                    ClickAndVerifySelectedPageIndex(elements.GetNextPageButton(), 1);
                    ClickAndVerifySelectedPageIndex(elements.GetNextPageButton(), 2);
                    ClickAndVerifySelectedPageIndex(elements.GetPreviousPageButton(), 1);

                    Log.Comment("The selected pip changes nothing, another pip does.");
                    ClickAndVerifySelectedPageIndex(FindPipInPager("Page 2"), 1);
                    ClickAndVerifySelectedPageIndex(FindPipInPager("Page 4"), 3);

                    Log.Comment("Going to the last page disables the button that was pressed.");
                    ClickAndVerifySelectedPageIndex(elements.GetNextPageButton(), 4);
                    Verify.IsFalse(elements.GetNextPageButton().IsEnabled, "The next page button is disabled on the last page.");
                    ClickAndVerifySelectedPageIndex(elements.GetPreviousPageButton(), 3);

                    Log.Comment("This button sets SelectedPageIndex from code, so page 5 is not announced here.");
                    ClickAndVerifySelectedPageIndex(FindElement.ByName("Skip To Last Page"), 4);
                    ClickAndVerifySelectedPageIndex(elements.GetPreviousPageButton(), 3);
                },
                "Page 2 of 5 selected",
                "Page 3 of 5 selected",
                "Page 2 of 5 selected",
                "Page 4 of 5 selected",
                "Page 5 of 5 selected",
                "Page 4 of 5 selected",
                "Page 4 of 5 selected");
            }
        }

        [TestMethod]
        [TestProperty("Description", "With an infinite number of pages, a page change by the user is announced without a page count.")]
        public void PageChangedByUserIsAnnouncedWithInfinitePages()
        {
            using (var setup = new TestSetupHelper("PipsPager Tests"))
            {
                elements = new PipsPagerElements();
                SetNextPageButtonVisibilityMode(ButtonVisibilityMode.Visible);
                VerifyNumberOfPages("Infinite");

                VerifyAnnouncements(() =>
                {
                    ClickAndVerifySelectedPageIndex(elements.GetNextPageButton(), 1);
                    ClickAndVerifySelectedPageIndex(elements.GetNextPageButton(), 2);
                },
                "Page 2 selected",
                "Page 3 selected");
            }
        }

        private void ClickAndVerifySelectedPageIndex(UIObject element, int expectedIndex)
        {
            InputHelper.LeftClick(element);
            VerifySelectedPageIndex(expectedIndex);
        }

        // Runs the actions with a UIA client that listens to the pager like a screen reader does.
        private void VerifyAnnouncements(Action userActions, params string[] expected)
        {
            var automation = (UIAutomationClient.IUIAutomation5)new UIAutomationClient.CUIAutomation8Class();
            // 30011 is UIA_AutomationIdPropertyId.
            var pager = automation.GetRootElement().FindFirst(UIAutomationClient.TreeScope.TreeScope_Descendants,
                automation.CreatePropertyCondition(30011, "TestPipsPager"));
            Verify.IsNotNull(pager, "The pager should be reachable from a UIA client.");

            var recorder = new NotificationRecorder();
            automation.AddNotificationEventHandler(pager, UIAutomationClient.TreeScope.TreeScope_Subtree, null, recorder);
            try
            {
                userActions();
                Verify.AreEqual(string.Join(" | ", expected), string.Join(" | ", recorder.WaitForTexts(expected.Length)),
                    "Each page change by the user should be announced once.");
            }
            finally
            {
                automation.RemoveAllEventHandlers();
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

        private sealed class NotificationRecorder : UIAutomationClient.IUIAutomationNotificationEventHandler
        {
            private readonly object _gate = new object();
            private readonly List<string> _texts = new List<string>();

            public void HandleNotificationEvent(UIAutomationClient.IUIAutomationElement sender, UIAutomationClient.NotificationKind kind,
                UIAutomationClient.NotificationProcessing processing, string displayString, string activityId)
            {
                lock (_gate)
                {
                    _texts.Add(displayString);
                    Monitor.Pulse(_gate);
                }
            }

            // UIA delivers events on its own thread. Waits up to 5 seconds for each expected text, then until 1 second
            // passes without another one, so that an extra announcement is noticed too.
            public List<string> WaitForTexts(int count)
            {
                lock (_gate)
                {
                    while (Monitor.Wait(_gate, TimeSpan.FromSeconds(_texts.Count < count ? 5 : 1)))
                    {
                    }
                    return new List<string>(_texts);
                }
            }
        }
    }
}
