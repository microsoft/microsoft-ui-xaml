// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.NavigationViewTests
{
    [TestClass]
    public class NavigationViewCoveragePart1InteractionTests : NavigationViewTestsBase
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext context)
        {
            TestEnvironment.Initialize(context);
        }

        [TestMethod]
        public void PresenterlessTemplateCancelsOutsideRelease()
        {
            using var mouseController = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper("NavigationView Template Input Tests");
            var target = FindElement.ById("CustomNavItem");
            var outside = FindElement.ById("OutsideNavItem");
            var capture = new TextBlock(FindElement.ById("CustomItemCapture"));
            var outsideMove = new Edit(FindElement.ById("CustomItemOutsideMove"));
            var targetRelease = new Edit(FindElement.ById("CustomItemTargetRelease"));
            var invocations = new TextBlock(FindElement.ById("CustomItemInvocations"));
            var selection = new TextBlock(FindElement.ById("CustomItemSelected"));
            var selectionChanges = new TextBlock(FindElement.ById("CustomItemSelectionChanges"));
            var mouse = PointerInput.Current;
            Verify.AreEqual("Released", capture.GetText());
            Verify.AreEqual("0", invocations.GetText());
            Verify.AreEqual("No selection", selection.GetText());
            Verify.AreEqual("Pending", targetRelease.Value, "No target release should have been reported at setup.");
            using var outsideReleaseWaiter = new ValueChangedEventWaiter(targetRelease, "1:Outside");
            mouse.Move(target.GetClickablePoint());
            Wait.ForIdle();
            Verify.AreEqual("0", selectionChanges.GetText(), "SelectionChanged observation must be armed and empty before the first press.");
            mouse.Press(PointerButtons.Primary);
            try
            {
                Wait.ForIdle();
                Verify.AreEqual("Captured", capture.GetText(), "Without a presenter, the item must capture the press.");
                Verify.AreEqual("0", invocations.GetText(), "A press alone does not invoke.");
                Verify.AreEqual("Pending", outsideMove.Value, "The outside move must not have been sampled yet.");
                using var outsideMoveWaiter = new ValueChangedEventWaiter(outsideMove);
                mouse.Move(outside.GetClickablePoint());
                Verify.IsTrue(outsideMoveWaiter.TryWait(TimeSpan.FromSeconds(5)),
                    "The page must observe a primary-button move over the outside button.");
                Verify.AreEqual("Captured", outsideMove.Value,
                    "The outside move must observe item capture before the mouse button is released.");
                Verify.AreEqual("Pending", targetRelease.Value, "An outside move is not a release.");
            }
            finally
            {
                mouse.Release(PointerButtons.Primary);
            }
            bool receivedOutsideRelease = outsideReleaseWaiter.TryWait(TimeSpan.FromSeconds(5));
            Verify.IsTrue(receivedOutsideRelease, "The target must receive the first primary mouse-up at a point outside its bounds.");
            Wait.ForIdle();
            var observedRelease = targetRelease.Value;
            Verify.AreEqual("1:Outside", observedRelease, "Only the target's first outside release can satisfy this gesture.");
            Verify.AreEqual("Released", capture.GetText());
            Verify.AreEqual("0", invocations.GetText(), "Releasing outside must not invoke the item.");
            Verify.AreEqual("No selection", selection.GetText());
            Verify.AreEqual("0", selectionChanges.GetText(), "The canceled gesture must not raise even a transient SelectionChanged event.");
            if (!receivedOutsideRelease || observedRelease != "1:Outside")
            {
                return;
            }

            using var insideReleaseWaiter = new ValueChangedEventWaiter(targetRelease, "2:Inside");
            mouse.Move(target.GetClickablePoint());
            mouse.Press(PointerButtons.Primary);
            try
            {
                Wait.ForIdle();
                Verify.AreEqual("Captured", capture.GetText(), "A new gesture must be able to capture again.");
                Verify.AreEqual("1:Outside", targetRelease.Value, "The second press must not replace the first release report.");
                Verify.AreEqual("0", selectionChanges.GetText(), "Selection must not change before the inside release.");
            }
            finally
            {
                mouse.Release(PointerButtons.Primary);
            }
            Verify.IsTrue(insideReleaseWaiter.TryWait(TimeSpan.FromSeconds(5)),
                "The target must receive the second primary mouse-up inside its bounds.");
            Wait.ForIdle();
            Verify.AreEqual("2:Inside", targetRelease.Value, "The second release must be observed as a separate inside gesture.");
            Verify.AreEqual("Released", capture.GetText(), "The successful gesture also releases its capture.");
            Verify.AreEqual("1", invocations.GetText(), "Only a completed inside gesture invokes the item.");
            Verify.AreEqual("Custom item", selection.GetText());
            Verify.AreEqual("1", selectionChanges.GetText(), "The same observer must report exactly one SelectionChanged for the inside release.");
        }
    }
}
