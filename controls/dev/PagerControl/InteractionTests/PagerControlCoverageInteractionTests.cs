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
    // Arrow keys between the PagerControl buttons and the UIA selection-invalidated event, on the existing
    // "PagerControl" test page (TestPager, 5 pages).
    [TestClass]
    public class PagerControlCoverageInteractionTests : PagerControlTestBase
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
        [TestProperty("Description", "Left and Right move keyboard focus between neighbouring PagerControl buttons (number panel and edge buttons) without changing the page.")]
        public void ArrowKeysMoveFocusAcrossPagerButtons()
        {
            using (var setup = new TestSetupHelper("PagerControl Tests"))
            {
                elements = new PagerControlTestPageElements();
                SetNumberPanelDisplayMode();
                VerifyNumberPanelDisplayMode();
                SelectPageInNumberPanel(2);
                VerifyPageChanged(1);

                var page2 = elements.GetNumberPanelButton("Page 2");
                var page3 = elements.GetNumberPanelButton("Page 3");
                var page4 = elements.GetNumberPanelButton("Page 4");
                var page5 = elements.GetNumberPanelButton("Page 5");

                FocusAndVerify(page3);
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(page4.HasKeyboardFocus, "Right from 'Page 3' should focus 'Page 4'.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(page5.HasKeyboardFocus, "Right from 'Page 4' should focus 'Page 5'.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(elements.GetNextPageButton().HasKeyboardFocus, "Right from the last number button should focus the next page button.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(page5.HasKeyboardFocus, "Left from the next page button should focus 'Page 5'.");

                PressKeyAndWait(Key.Left);
                PressKeyAndWait(Key.Left);
                Verify.IsTrue(page3.HasKeyboardFocus, "Two Lefts from 'Page 5' should focus 'Page 3'.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(page2.HasKeyboardFocus, "Left from 'Page 3' should focus 'Page 2'.");

                Verify.AreEqual(1, GetCurrentPageAsInt(), "Arrow keys only move focus: page 2 stays the current page.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A UIA client listening for SelectionPattern.InvalidatedEvent gets it when the page changes, and not when the current page is selected again.")]
        public void SelectionInvalidatedEventRaisedOnPageChange()
        {
            using (var setup = new TestSetupHelper("PagerControl Tests"))
            {
                elements = new PagerControlTestPageElements();
                SetNumberPanelDisplayMode();
                VerifyNumberPanelDisplayMode();
                var pager = elements.GetPagerControl();

                using (var waiter = new AutomationEventWaiter(SelectionPattern.InvalidatedEvent, pager, Scope.Element))
                {
                    Wait.ForIdle();
                    SelectPageInNumberPanel(3);
                    Verify.IsTrue(waiter.TryWait(TimeSpan.FromSeconds(5)), "Changing the page should raise SelectionPattern.InvalidatedEvent.");
                }
                Verify.AreEqual(2, GetCurrentPageAsInt(), "Page 3 is the current page.");

                using (var waiter = new AutomationEventWaiter(SelectionPattern.InvalidatedEvent, pager, Scope.Element))
                {
                    Wait.ForIdle();
                    SelectPageInNumberPanel(3);
                    Verify.IsFalse(waiter.TryWait(TimeSpan.FromSeconds(2)), "Selecting the current page again should not raise SelectionPattern.InvalidatedEvent.");
                }
                Verify.AreEqual(2, GetCurrentPageAsInt(), "Selecting page 3 again keeps it current.");

                using (var waiter = new AutomationEventWaiter(SelectionPattern.InvalidatedEvent, pager, Scope.Element))
                {
                    Wait.ForIdle();
                    InputHelper.LeftClick(elements.GetNextPageButton());
                    Verify.IsTrue(waiter.TryWait(TimeSpan.FromSeconds(5)), "The next page button should raise SelectionPattern.InvalidatedEvent.");
                }
                Verify.AreEqual(3, GetCurrentPageAsInt(), "The next page button selected page 4.");
            }
        }

        private static void FocusAndVerify(UIObject element)
        {
            Verify.IsNotNull(element, "Element to focus");
            element.SetFocus();
            Wait.ForIdle();
            Verify.IsTrue(element.HasKeyboardFocus, "'" + element.Name + "' should have keyboard focus.");
        }

        private static void PressKeyAndWait(Key key)
        {
            KeyboardHelper.PressKey(key);
            Wait.ForIdle();
        }
    }
}
