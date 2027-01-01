// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using Common;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Threading.Tasks;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;


namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.NavigationViewTests
{
    [TestClass]
    public class EventTests : NavigationViewTestsBase
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        [TestProperty("MUXControlsTestEnabledForPhone", "True")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestMethod]
        public void NavigationViewItemRemovedDuringPenPressCancelsInteraction()
        {
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            using var pen = new SyntheticPen(waitForApp: true);
            var start = FindElement.ById("DragItem").GetClickablePoint();
            pen.Press(start);
            Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
            new Button(FindElement.ById("DetachDragItem")).Invoke();
            Wait.ForIdle();
            new Button(FindElement.ById("AttachDragItem")).Invoke();
            Wait.ForIdle();
            pen.Move(new System.Drawing.Point(start.X + 24, start.Y));
            pen.Release();
            Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
            pen.Press(start);
            pen.Move(new System.Drawing.Point(start.X + 24, start.Y));
            pen.Release();
            Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
        }

        [TestMethod]
        public void NavigationViewItemSamePenHoverDoesNotDrag()
        {
            foreach (bool top in new[] { false, true })
            {
                using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
                if (top) { new CheckBox(FindElement.ById("TopMode")).Check(); }
                using var pen = new SyntheticPen(waitForApp: true);
                var start = FindElement.ById("DragItem").GetClickablePoint();
                pen.Hover(start);
                pen.Press(start);
                pen.Release();
                int hoverCount = int.Parse(new TextBlock(FindElement.ById("HoverMoveCount")).GetText());
                pen.Hover(new System.Drawing.Point(start.X + 24, start.Y));
                Verify.IsTrue(int.Parse(new TextBlock(FindElement.ById("HoverMoveCount")).GetText()) > hoverCount);
                Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastHoverDevice")).GetText());
                Verify.AreEqual(new TextBlock(FindElement.ById("LastPressPointerId")).GetText(),
                    new TextBlock(FindElement.ById("LastHoverPointerId")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
                Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();
                pen.Press(start);
                pen.Move(new System.Drawing.Point(start.X + 24, start.Y));
                pen.Release();
                Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
                Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            }
        }

        [TestMethod]
        public void NavigationViewItemPenDisableDuringPressCanRestart()
        {
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            using var pen = new SyntheticPen(waitForApp: true);
            var start = FindElement.ById("DragItem").GetClickablePoint();
            pen.Hover(start);
            pen.Press(start);
            new Button(FindElement.ById("DisableDragItem")).Invoke();
            pen.Move(new System.Drawing.Point(start.X + 24, start.Y));
            pen.Release();
            Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
            new Button(FindElement.ById("EnableDragItem")).Invoke();
            pen.Press(start);
            pen.Move(new System.Drawing.Point(start.X + 24, start.Y));
            pen.Release();
            Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
            pen.Press(start);
            pen.Release();
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
        }

        [TestMethod]
        public void NavigationViewItemMousePressCapturesItem()
        {
            using var controller = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            var mouse = PointerInput.Current;
            mouse.Move(FindElement.ById("DragItem").GetClickablePoint());
            mouse.Press(PointerButtons.Primary);
            try
            {
                Wait.ForIdle();
                Verify.AreEqual("Item", new TextBlock(FindElement.ById("PressCaptureOwner")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
            }
            finally
            {
                mouse.Release(PointerButtons.Primary);
            }
            Wait.ForIdle();
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
        }

        [TestMethod]
        public void NavigationViewItemDisableDuringPressCancelsInteraction()
        {
            using var controller = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            var mouse = PointerInput.Current;
            var source = FindElement.ById("DragItem");
            mouse.Move(source.GetClickablePoint());
            mouse.Press(PointerButtons.Primary);
            try
            {
                new Button(FindElement.ById("DisableDragItem")).Invoke();
                mouse.Move(FindElement.ById("DropTarget").GetClickablePoint());
            }
            finally
            {
                mouse.Release(PointerButtons.Primary);
            }
            Wait.ForIdle();
            Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
            new Button(FindElement.ById("EnableDragItem")).Invoke();
            InputHelper.LeftClick(source);
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
        }

        [TestMethod]
        public void NavigationViewItemKeyboardInvokeAfterCanceledDrag()
        {
            using var controller = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            InputHelper.MouseDragToTarget(FindElement.ById("DragItem"), FindElement.ById("DropTarget"));
            Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
            new Button(FindElement.ById("FocusDragItem")).Invoke();
            KeyboardHelper.PressKey(Key.Enter);
            Wait.ForIdle();
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
        }

        [TestMethod]
        public void NavigationViewItemMouseDragStarting()
        {
            VerifyNavigationViewItemDragStarting(PointerInputType.Mouse);
        }

        [TestMethod]
        public void NavigationViewItemPenDragStarting()
        {
            VerifyNavigationViewItemDragStarting(PointerInputType.Pen);
        }

        private static void VerifyNavigationViewItemDragStarting(PointerInputType inputType)
        {
            using var inputController = InputController.Activate(inputType);
            foreach (bool topMode in new[] { false, true })
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
                {
                    if (topMode)
                    {
                        new CheckBox(FindElement.ById("TopMode")).Check();
                        Wait.ForIdle();
                    }

                    int expectedDragCount = 0;
                    var sourceIds = topMode ? new[] { "DragItem" } : new[] { "DragItem", "NestedDragItem" };
                    foreach (var sourceId in sourceIds)
                    {
                        for (int attempt = 0; attempt < 2; ++attempt)
                        {
                            // Cancel at DragStarting to isolate gesture detection and capture cleanup
                            // from the system drag/drop service.
                            InputHelper.MouseDragToTarget(FindElement.ById(sourceId), FindElement.ById("DropTarget"));
                            Verify.AreEqual(inputType.ToString(), new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                            Verify.AreEqual((++expectedDragCount).ToString(), new TextBlock(FindElement.ById("DragCount")).GetText());
                            Verify.AreEqual(sourceId, new TextBlock(FindElement.ById("DragSource")).GetText());
                            // The drag starts just past the threshold, inside the item, and the system
                            // drag loop delivers no PointerExited.
                            Verify.AreEqual("False", new TextBlock(FindElement.ById("DragStartPointerOver")).GetText());
                            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                            VerifyNavigationViewDragStateReset();
                        }
                    }

                    InputHelper.LeftClick(FindElement.ById("DragItem"));
                    Wait.ForIdle();
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();

                    InputHelper.MouseDragToTarget(FindElement.ById("DragItem"), FindElement.ById("DropTarget"));
                    Verify.AreEqual((++expectedDragCount).ToString(), new TextBlock(FindElement.ById("DragCount")).GetText());
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();

                    new CheckBox(FindElement.ById("Draggable")).Uncheck();
                    Wait.ForIdle();
                    InputHelper.MouseDragToTarget(FindElement.ById("DragItem"), FindElement.ById("DropTarget"));
                    Verify.AreEqual(expectedDragCount.ToString(), new TextBlock(FindElement.ById("DragCount")).GetText());
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();

                    InputHelper.LeftClick(FindElement.ById("DragItem"));
                    Wait.ForIdle();
                    Verify.AreEqual("2", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();
                }
            }
        }

        [TestMethod]
        public void NavigationViewItemPenDragStartingWithDeferral()
        {
            using var inputController = InputController.Activate(PointerInputType.Pen);
            foreach (bool topMode in new[] { false, true })
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
                {
                    if (topMode)
                    {
                        new CheckBox(FindElement.ById("TopMode")).Check();
                    }
                    new CheckBox(FindElement.ById("DeferDragStart")).Check();
                    Wait.ForIdle();

                    for (int attempt = 0; attempt < 2; ++attempt)
                    {
                        try
                        {
                            InputHelper.MouseDragToTarget(FindElement.ById("DragItem"), FindElement.ById("DropTarget"));
                            Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                            Verify.AreEqual((attempt + 1).ToString(), new TextBlock(FindElement.ById("DragCount")).GetText());
                            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                            Verify.IsTrue(new Button(FindElement.ById("CompleteDragDeferral")).IsEnabled);
                            VerifyNavigationViewDragStateReset();
                        }
                        finally
                        {
                            var completeDeferral = new Button(FindElement.ById("CompleteDragDeferral"));
                            if (completeDeferral.IsEnabled)
                            {
                                completeDeferral.Invoke();
                            }
                            Wait.ForIdle();
                        }
                    }

                    InputHelper.LeftClick(FindElement.ById("DragItem"));
                    Wait.ForIdle();
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();
                }
            }
        }

        [TestMethod]
        public void NavigationViewItemPenTapDoesNotDragOnHover()
        {
            VerifyNavigationViewItemTapDoesNotDragOnHover(PointerInputType.Pen);
        }

        [TestMethod]
        public void NavigationViewItemMouseClickDoesNotDragOnHover()
        {
            VerifyNavigationViewItemTapDoesNotDragOnHover(PointerInputType.Mouse);
        }

        private static void VerifyNavigationViewItemTapDoesNotDragOnHover(PointerInputType inputType)
        {
            using var inputController = InputController.Activate(inputType);
            foreach (bool topMode in new[] { false, true })
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
                {
                    if (topMode)
                    {
                        new CheckBox(FindElement.ById("TopMode")).Check();
                        Wait.ForIdle();
                    }

                    var source = FindElement.ById("DragItem");
                    var bounds = source.BoundingRectangle;
                    for (int attempt = 1; attempt <= 3; ++attempt)
                    {
                        var center = new System.Drawing.Point(
                            (int)(bounds.Left + bounds.Width / 2), (int)(bounds.Top + bounds.Height / 2));
                        PointerInput.Move(center);
                        // Pen injection supports whole gestures but not separate press/release.
                        PointerInput.ClickDrag(center, PointerButtons.Primary, 100);
                        Wait.ForIdle();
                        Verify.AreEqual(inputType.ToString(), new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                        Verify.AreEqual(attempt.ToString(), new TextBlock(FindElement.ById("InvocationCount")).GetText());

                        int hoverMoves = int.Parse(new TextBlock(FindElement.ById("HoverMoveCount")).GetText());
                        // This legacy-wrapper guard uses mouse hover; SyntheticPen tests cover same-pen hover.
                        using (InputController.Activate(PointerInputType.Mouse))
                        {
                            foreach (double fraction in new[] { 0.7, 0.3 })
                            {
                                PointerInput.Move(new System.Drawing.Point(
                                    (int)(bounds.Left + bounds.Width * fraction), (int)(bounds.Top + bounds.Height / 2)));
                                Wait.ForIdle();
                            }
                        }
                        Verify.IsTrue(int.Parse(new TextBlock(FindElement.ById("HoverMoveCount")).GetText()) > hoverMoves);
                        Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
                        Verify.AreEqual(attempt.ToString(), new TextBlock(FindElement.ById("InvocationCount")).GetText());
                        VerifyNavigationViewDragStateReset();
                    }

                    InputHelper.MouseDragToTarget(source, FindElement.ById("DropTarget"));
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
                    Verify.AreEqual("3", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();

                    InputHelper.LeftClick(source);
                    Verify.AreEqual("4", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();
                }
            }
        }

        [TestMethod]
        public void NavigationViewItemPenSubthresholdExitClearsHover()
        {
            using var inputController = InputController.Activate(PointerInputType.Pen);
            foreach (bool topMode in new[] { false, true })
            {
                using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
                if (topMode)
                {
                    new CheckBox(FindElement.ById("TopMode")).Check();
                    Wait.ForIdle();
                }

                new Button(FindElement.ById("Snapshot")).Invoke();
                Wait.ForIdle();
                double scale = double.Parse(new TextBlock(FindElement.ById("ItemRasterizationScale")).GetText(), CultureInfo.InvariantCulture);
                double width = double.Parse(new TextBlock(FindElement.ById("ItemWidth")).GetText(), CultureInfo.InvariantCulture);
                var bounds = FindElement.ById("DragItem").BoundingRectangle;
                double right = bounds.Left + bounds.Width / 2 + width * scale / 2;
                var start = new System.Drawing.Point((int)(right - 5 * scale), (int)(bounds.Top + bounds.Height / 2));
                var end = new System.Drawing.Point((int)(right + scale), start.Y);
                PointerInput.Move(start);
                Wait.ForIdle();
                // The legacy PointerInput wrapper cannot inject pen hover, so the hover state before the
                // press is not checked; the press itself enters the item.

                // Pen injection supports whole gestures but not separate press/release.
                PointerInput.ClickDrag(end, PointerButtons.Primary, 500);
                Wait.ForIdle();
                Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
                VerifyNavigationViewDragStateReset();
                Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                Verify.AreEqual("False", new TextBlock(FindElement.ById("ItemPointerOver")).GetText());
            }
        }

        [TestMethod]
        public void NavigationViewItemPenDragWithinBounds()
        {
            using var inputController = InputController.Activate(PointerInputType.Pen);
            foreach (bool topMode in new[] { false, true })
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
                {
                    if (topMode)
                    {
                        new CheckBox(FindElement.ById("TopMode")).Check();
                        Wait.ForIdle();
                    }

                    // The whole gesture stays inside the item. Dragging horizontally avoids panning
                    // the pane's vertical ScrollViewer with the pen.
                    var bounds = FindElement.ById("DragItem").BoundingRectangle;
                    int y = (int)(bounds.Top + bounds.Height / 2);
                    PointerInput.Move(new System.Drawing.Point((int)(bounds.Left + bounds.Width * 0.8), y));
                    PointerInput.ClickDrag(new System.Drawing.Point((int)(bounds.Left + bounds.Width * 0.5), y), PointerButtons.Primary, 2000);
                    Wait.ForIdle();

                    Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
                    // The system drag loop does not deliver PointerExited, so the item must not
                    // enter the drag in a hover state it cannot leave.
                    Verify.AreEqual("False", new TextBlock(FindElement.ById("DragStartPointerOver")).GetText());
                    Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                    VerifyNavigationViewDragStateReset();
                }
            }
        }
        [TestMethod]
        public void NavigationViewItemRetemplateDuringPointerPress()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
            {
                new CheckBox(FindElement.ById("RetemplateOnPress")).Check();
                InputHelper.LeftClick(FindElement.ById("DragItem"));
                Wait.ForIdle();
                Verify.AreEqual("1", new TextBlock(FindElement.ById("RetemplateCount")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();

                new CheckBox(FindElement.ById("RetemplateOnPress")).Uncheck();
                InputHelper.LeftClick(FindElement.ById("DragItem"));
                Wait.ForIdle();
                Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();
            }
        }

        [TestMethod]
        public void NavigationViewItemPenRetemplateDuringPressDoesNotDrag()
        {
            using var inputController = InputController.Activate(PointerInputType.Pen);
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
            {
                new CheckBox(FindElement.ById("RetemplateOnPress")).Check();
                Wait.ForIdle();

                // The retemplate ends the item's press and releases its capture. Pen capture
                // release may not raise PointerCaptureLost, so moving must not start a drag.
                // Pen injection supports whole gestures but not separate press/release.
                var bounds = FindElement.ById("DragItem").BoundingRectangle;
                int y = (int)(bounds.Top + bounds.Height / 2);
                PointerInput.Move(new System.Drawing.Point((int)(bounds.Left + bounds.Width * 0.2), y));
                PointerInput.ClickDrag(new System.Drawing.Point((int)(bounds.Left + bounds.Width * 0.8), y), PointerButtons.Primary, 2000);
                Wait.ForIdle();
                Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                Verify.AreEqual("1", new TextBlock(FindElement.ById("RetemplateCount")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();

                new CheckBox(FindElement.ById("RetemplateOnPress")).Uncheck();
                Wait.ForIdle();
                InputHelper.MouseDragToTarget(FindElement.ById("DragItem"), FindElement.ById("DropTarget"));
                Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();
            }
        }

        [TestMethod]
        public void NavigationViewItemPenDrop()
        {
            // InputHelper.MouseDragToTarget's one-shot mouse gesture does not complete a system drop
            // on the test machine. Pen uses the same item-owned capture and drag-detection path.
            using var inputController = InputController.Activate(PointerInputType.Pen);
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
            {
                new CheckBox(FindElement.ById("CancelDrag")).Uncheck();
                Wait.ForIdle();
                InputHelper.MouseDragToTarget(FindElement.ById("DragItem"), FindElement.ById("DropTarget"));
                Wait.RetryUntilEvalFuncSuccessOrTimeout(
                    () => new TextBlock(FindElement.ById("CompletionResult")).GetText() == "Copy",
                    retryTimoutByMilliseconds: 10000);
                Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
                Verify.AreEqual("DragItem", new TextBlock(FindElement.ById("DroppedText")).GetText());
                Verify.AreEqual("Copy", new TextBlock(FindElement.ById("CompletionResult")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();
                // No PointerExited arrives during the system drag loop; the pointer ended on the target.
                Verify.AreEqual("False", new TextBlock(FindElement.ById("ItemPointerOver")).GetText());
            }
        }

        [TestMethod]
        public void NavigationViewItemMouseDrop()
        {
            using var inputController = InputController.Activate(PointerInputType.Mouse);
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" }))
            {
                new CheckBox(FindElement.ById("CancelDrag")).Uncheck();
                Wait.ForIdle();
                var mouse = PointerInput.Current;
                var start = FindElement.ById("DragItem").GetClickablePoint();
                var end = FindElement.ById("DropTarget").GetClickablePoint();
                mouse.Move(start);
                Wait.ForIdle();
                mouse.Press(PointerButtons.Primary);
                try
                {
                    // Separate small moves keep the system drag loop fed; a one-shot gesture
                    // does not complete a mouse drop on the test machine.
                    for (int step = 1; step <= 20; ++step)
                    {
                        mouse.Move(new System.Drawing.Point(
                            start.X + (end.X - start.X) * step / 20, start.Y + (end.Y - start.Y) * step / 20));
                        System.Threading.Thread.Sleep(50);
                    }
                    mouse.Move(new System.Drawing.Point(end.X + 4, end.Y));
                    System.Threading.Thread.Sleep(200);
                }
                finally
                {
                    mouse.Release(PointerButtons.Primary);
                }
                Wait.RetryUntilEvalFuncSuccessOrTimeout(
                    () => new TextBlock(FindElement.ById("CompletionResult")).GetText() == "Copy",
                    retryTimoutByMilliseconds: 10000);
                Verify.AreEqual("Mouse", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                Verify.AreEqual("1", new TextBlock(FindElement.ById("DragCount")).GetText());
                Verify.AreEqual("False", new TextBlock(FindElement.ById("DragStartPointerOver")).GetText());
                Verify.AreEqual("DragItem", new TextBlock(FindElement.ById("DroppedText")).GetText());
                Verify.AreEqual("Copy", new TextBlock(FindElement.ById("CompletionResult")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                VerifyNavigationViewDragStateReset();
                // No PointerExited arrives during the system drag loop; the pointer ended on the target.
                Verify.AreEqual("False", new TextBlock(FindElement.ById("ItemPointerOver")).GetText());
            }
        }

        [TestMethod]
        public void NavigationViewItemPenBarrelPressDuringMousePressResetsPressedState()
        {
            using var inputController = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            using var pen = new SyntheticPen(waitForApp: true);
            var mouse = PointerInput.Current;
            var start = FindElement.ById("DragItem").GetClickablePoint();
            mouse.Move(start);
            mouse.Press(PointerButtons.Primary);
            try
            {
                Wait.ForIdle();
                Verify.AreEqual("Item", new TextBlock(FindElement.ById("PressCaptureOwner")).GetText());
                // A secondary press from another pointer replaces the mouse press without starting a new one.
                pen.PressBarrel(start);
                pen.Release();
                Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                // Check while the pen still hovers: its PointerExited would refresh the visual state.
                VerifyNavigationViewDragStateReset();
                pen.LeaveRange();
            }
            finally
            {
                mouse.Release(PointerButtons.Primary);
            }
            Wait.ForIdle();
            Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
            InputHelper.LeftClick(FindElement.ById("DragItem"));
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
        }

        [TestMethod]
        // Not injectable on the test VMs: no PointerCaptureLost reached the item for the mouse when the
        // synthetic pen press replaced it (CaptureLostDisableCount stayed 0, item enabled at the pen press),
        // so the application never disabled the item. Kept for manual runs with real mouse + pen.
        [TestProperty("Ignore", "True")]
        public void NavigationViewItemDisabledByCaptureLostRejectsPenPress()

        {
            using var inputController = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            using var pen = new SyntheticPen(waitForApp: true);
            var mouse = PointerInput.Current;
            var start = FindElement.ById("DragItem").GetClickablePoint();
            new CheckBox(FindElement.ById("DisableOnCaptureLost")).Check();
            Wait.ForIdle();
            mouse.Move(start);
            mouse.Press(PointerButtons.Primary);
            try
            {
                Wait.ForIdle();
                Verify.AreEqual("Item", new TextBlock(FindElement.ById("PressCaptureOwner")).GetText());
                // The pen press ends the mouse press; the application disables the item from the mouse
                // PointerCaptureLost. Whether that runs inside the pen press (before it is accepted) or
                // after it depends on when the capture-loss callout is raised; check the matching cell.
                pen.Press(start);
                Verify.AreEqual("Pen", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
                string enabledAtPenPress = new TextBlock(FindElement.ById("PressItemEnabled")).GetText();
                bool disabledByPenPress = new TextBlock(FindElement.ById("CaptureLostDisableCount")).GetText() != "0";
                Log.Comment("Item enabled when the pen press reached it: " + enabledAtPenPress + "; disabled by then: " + disabledByPenPress);
                if (enabledAtPenPress == "False")
                {
                    // Disabled inside the release callout: the press must not be accepted.
                    Verify.AreEqual("None", new TextBlock(FindElement.ById("PressCaptureOwner")).GetText());
                }
                pen.Move(new System.Drawing.Point(start.X + 24, start.Y));
                pen.Release();
                pen.LeaveRange();
                if (disabledByPenPress)
                {
                    Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
                    Verify.AreEqual("0", new TextBlock(FindElement.ById("InvocationCount")).GetText());
                }
            }
            finally
            {
                mouse.Release(PointerButtons.Primary);
            }
            Wait.ForIdle();
            Verify.AreNotEqual("0", new TextBlock(FindElement.ById("CaptureLostDisableCount")).GetText(), "The application disabled the item");
            VerifyNavigationViewDragStateReset();
            new CheckBox(FindElement.ById("DisableOnCaptureLost")).Uncheck();
            new Button(FindElement.ById("EnableDragItem")).Invoke();
            Wait.ForIdle();
            InputHelper.LeftClick(FindElement.ById("DragItem"));
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            VerifyNavigationViewDragStateReset();
        }

        [TestMethod]
        public void NavigationViewItemAppReleaseHandlerDoesNotCancelClick()
        {
            using var inputController = InputController.Activate(PointerInputType.Mouse);
            using var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Drag Test" });
            // An application PointerReleased handler on the item releases its pointer captures.
            new CheckBox(FindElement.ById("ReleaseCaptureOnRelease")).Check();
            Wait.ForIdle();
            InputHelper.LeftClick(FindElement.ById("DragItem"));
            Wait.ForIdle();
            Verify.AreEqual("Mouse", new TextBlock(FindElement.ById("LastPointerDevice")).GetText());
            Verify.AreEqual("1", new TextBlock(FindElement.ById("InvocationCount")).GetText());
            Verify.AreEqual("0", new TextBlock(FindElement.ById("DragCount")).GetText());
            VerifyNavigationViewDragStateReset();
        }

        private static void VerifyNavigationViewDragStateReset()
        {
            new Button(FindElement.ById("Snapshot")).Invoke();
            Wait.ForIdle();
            Verify.AreEqual("0", new TextBlock(FindElement.ById("CaptureCount")).GetText());
            Verify.AreEqual("None", new TextBlock(FindElement.ById("PressedStates")).GetText());
        }

        [TestMethod]
        public void VerifyCorrectNumberOfEventsRaised()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Test" }))
            using (var orientation = new OrientationResetHelper())
            {
                TextBlock itemInvokedCountTextBlock = new TextBlock(FindElement.ByName("NumberOfItemInvokedEventsRaisedTextBlock"));
                TextBlock selectionChangedCountTextBlock = new TextBlock(FindElement.ByName("NumberOfSelectionChangedEventsRaisedTextBlock"));

                Log.Comment("Verify that only one SelectionChanged event was raised.");
                Verify.AreEqual(itemInvokedCountTextBlock.GetText(), "0");
                Verify.AreEqual(selectionChangedCountTextBlock.GetText(), "1");

                Log.Comment("Invoke MusicItem.");
                // The item's bounding rectangle includes its selection indicator, which animates after the first click. Click
                // the point the item has now, so that the second click doesn't depend on how far the animation is.
                System.Drawing.Point item1 = FindElement.ByName("Music").GetClickablePoint();
                InputHelper.LeftClick(item1);
                Wait.ForText(itemInvokedCountTextBlock, text => text == "1", "the first ItemInvoked event");

                Log.Comment("Verify event counts.");
                Verify.AreEqual(itemInvokedCountTextBlock.GetText(), "1");
                Verify.AreEqual(selectionChangedCountTextBlock.GetText(), "2");

                Log.Comment("Invoke selected item (MusicItem).");
                InputHelper.LeftClick(item1);
                Wait.ForText(itemInvokedCountTextBlock, text => text == "2", "the second ItemInvoked event");
                Verify.AreEqual(itemInvokedCountTextBlock.GetText(), "2");
                Verify.AreEqual(selectionChangedCountTextBlock.GetText(), "2");

                Log.Comment("Clear event counters.");
                Button resetEventCounters = new Button(FindElement.ByName("ResetEventCounters"));
                resetEventCounters.Invoke();
                Wait.ForIdle();
                Verify.AreEqual(itemInvokedCountTextBlock.GetText(), "0");
                Verify.AreEqual(selectionChangedCountTextBlock.GetText(), "0");

                Log.Comment("Verify that switching pane mode to top does not raise any events.");
                orientation.Flip();
                Verify.AreEqual(itemInvokedCountTextBlock.GetText(), "0");
                Verify.AreEqual(selectionChangedCountTextBlock.GetText(), "0");

                Log.Comment("Verify that switching pane mode to auto does not raise any events.");
                orientation.Flip();
                Verify.AreEqual(itemInvokedCountTextBlock.GetText(), "0");
                Verify.AreEqual(selectionChangedCountTextBlock.GetText(), "0");
            }
        }

        [TestMethod]
        public void VerifyEventsReturnExpectedDataTypesMenuItems()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Test" }))
            {
                const string navigationViewItemType = "Microsoft.UI.Xaml.Controls.NavigationViewItem";
                const string stringType = "System.String";

                var itemInvokedItemType = new Edit(FindElement.ById("ItemInvokedItemType"));
                var itemInvokedItemContainerType = new Edit(FindElement.ById("ItemInvokedItemContainerType"));
                var selectionChangedItemtype = new Edit(FindElement.ById("SelectionChangedItemType"));
                var selectionChangedItemContainerType = new Edit(FindElement.ById("SelectionChangedItemContainerType"));

                Log.Comment("Click music item");
                var menuItem = FindElement.ByName("Music");
                InputHelper.LeftClick(menuItem);
                Wait.ForIdle();

                Log.Comment("Verify that item invoked returns expected parameters.");
                Verify.IsTrue(itemInvokedItemType.Value == stringType);
                Verify.IsTrue(itemInvokedItemContainerType.Value == navigationViewItemType);

                Log.Comment("Verify that selection changed event returns expected parameters");
                Verify.IsTrue(selectionChangedItemtype.Value == navigationViewItemType);
                Verify.IsTrue(selectionChangedItemContainerType.Value == navigationViewItemType);
            }
        }

        [TestMethod]
        public void VerifyEventsReturnExpectedDataTypesMenuItemsSource()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Init Test" }))
            {
                const string navigationViewItemType = "Microsoft.UI.Xaml.Controls.NavigationViewItem";
                const string itemType = "System.String";

                var itemInvokedItemType = new Edit(FindElement.ById("ItemInvokedItemType"));
                var itemInvokedItemContainerType = new Edit(FindElement.ById("ItemInvokedItemContainerType"));
                var selectionChangedItemtype = new Edit(FindElement.ById("SelectionChangedItemType"));
                var selectionChangedItemContainerType = new Edit(FindElement.ById("SelectionChangedItemContainerType"));

                Log.Comment("Click music item");
                var menuItem = FindElement.ByName("Music");
                InputHelper.LeftClick(menuItem);
                Wait.ForIdle();

                Log.Comment("Verify that item invoked returns expected parameters.");
                Verify.IsTrue(itemInvokedItemType.Value == itemType);
                Verify.IsTrue(itemInvokedItemContainerType.Value == navigationViewItemType);

                Log.Comment("Verify that selection changed event returns expected parameters");
                Verify.IsTrue(selectionChangedItemtype.Value == itemType);
                Verify.IsTrue(selectionChangedItemContainerType.Value == navigationViewItemType);
            }
        }

        [TestMethod]
        public void VerifyEventsReturnExpectedDataTypesItemTemplate()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView ItemTemplate Test" }))
            {
                const string navigationViewItemType = "Microsoft.UI.Xaml.Controls.NavigationViewItem";
                const string itemType = "MUXControlsTestApp.Customer";

                var itemInvokedItemType = new Edit(FindElement.ById("ItemInvokedItemType"));
                var itemInvokedItemContainerType = new Edit(FindElement.ById("ItemInvokedItemContainerType"));
                var selectionChangedItemtype = new Edit(FindElement.ById("SelectionChangedItemType"));
                var selectionChangedItemContainerType = new Edit(FindElement.ById("SelectionChangedItemContainerType"));

                Log.Comment("Click Michael item");
                var menuItem = FindElement.ByName("Michael");
                InputHelper.LeftClick(menuItem);
                Wait.ForIdle();

                Log.Comment("Verify that item invoked returns expected parameters.");
                Verify.IsTrue(itemInvokedItemType.Value == itemType);
                Verify.IsTrue(itemInvokedItemContainerType.Value == navigationViewItemType);

                Log.Comment("Verify that selection changed event returns expected parameters");
                Verify.IsTrue(selectionChangedItemtype.Value == itemType);
                Verify.IsTrue(selectionChangedItemContainerType.Value == navigationViewItemType);
            }
        }

        [TestMethod]
        public void VerifyLightDismissDoesntSendDuplicateEvents()
        {
            var testScenarios = RegressionTestScenario.BuildLeftNavRegressionTestScenarios();
            foreach (var testScenario in testScenarios)
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", testScenario.TestPageName }))
                {
                    CheckBox isPaneOpenCheckBox = new CheckBox(FindElement.ById("IsPaneOpenCheckBox"));
                    Verify.AreEqual(ToggleState.On, isPaneOpenCheckBox.ToggleState, "IsPaneOpen expected to be True");

                    SetNavViewWidth(ControlWidth.Medium);
                    WaitAndAssertPaneStatus(PaneOpenStatus.Closed);

                    PaneOpenCloseTestCaseRetry(3, () =>
                    {
                        // recover from the exception if needed
                        if (isPaneOpenCheckBox.ToggleState != ToggleState.Off)
                        {
                            using (var waiter = isPaneOpenCheckBox.GetToggledWaiter())
                            {
                                isPaneOpenCheckBox.Toggle();
                                waiter.Wait();
                            }
                            WaitAndAssertPaneStatus(PaneOpenStatus.Closed);
                        }

                        Verify.AreEqual(ToggleState.Off, isPaneOpenCheckBox.ToggleState, "IsPaneOpen expected to be False");

                        Log.Comment("Reset the event count");
                        new Button(FindElement.ById("ClosingEventCountResetButton")).Invoke();
                        Wait.ForIdle();

                        Log.Comment("Open the pane");
                        using (var waiter = isPaneOpenCheckBox.GetToggledWaiter())
                        {
                            isPaneOpenCheckBox.Toggle();
                            waiter.Wait();
                        }
                        WaitAndAssertPaneStatus(PaneOpenStatus.Opened);

                        Verify.AreEqual(ToggleState.On, isPaneOpenCheckBox.ToggleState, "IsPaneOpen expected to be True");

                        var closingCounts = new Edit(FindElement.ByName("ClosingEventCountTextBlock"));
                        var expectedString = "1-1";

                        //  trigger a light dismiss
                        KeyboardHelper.PressKey(Key.Left, ModifierKey.Alt);
                        Wait.ForIdle();

                        WaitAndAssertPaneStatus(PaneOpenStatus.Closed);
                        Verify.AreEqual(ToggleState.Off, isPaneOpenCheckBox.ToggleState, "IsPaneOpen expected to be False");
                        Verify.AreEqual(expectedString, closingCounts.GetText());
                    });
                }
            }
        }

        [TestMethod]
        public void BackRequestedTest()
        {
            var testScenarios = RegressionTestScenario.BuildLeftNavRegressionTestScenarios();
            foreach (var testScenario in testScenarios)
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", testScenario.TestPageName }))
                {
                    TextBlock textBlock = new TextBlock(FindElement.ByName("BackRequestedStateTextBlock"));
                    Button button = new Button(FindElement.ByName("NavigationViewBackButton"));
                    CheckBox checkBox = new CheckBox(FindElement.ByName("BackButtonEnabledCheckbox"));

                    Verify.AreEqual("Test Not Started [2]", textBlock.DocumentText);

                    checkBox.Check();
                    Wait.ForIdle();

                    button.Invoke();
                    Wait.ForIdle();

                    Verify.AreEqual("Back was requested", textBlock.DocumentText);
                }
            }
        }

        [TestMethod]
        public void BackButtonCornerClickRaisesBackRequestedTest()
        {
            // Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/5306:
            // a real click in the NavigationView's top-left corner must reach the back button.
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Test" }))
            {
                TextBlock textBlock = new TextBlock(FindElement.ByName("BackRequestedStateTextBlock"));
                CheckBox checkBox = new CheckBox(FindElement.ByName("BackButtonEnabledCheckbox"));
                Button resetButton = new Button(FindElement.ByName("BackRequestedStateResetButton"));

                checkBox.Check();
                Wait.ForIdle();

                foreach (var paneDisplayMode in new[] { "Left", "LeftCompact", "LeftMinimal", "Top" })
                {
                    Log.Comment("PaneDisplayMode: " + paneDisplayMode);
                    var paneDisplayModeComboBox = new ComboBox(FindElement.ByName("PaneDisplayModeCombobox"));
                    paneDisplayModeComboBox.SelectItemByName(paneDisplayMode);
                    Wait.ForIdle();

                    UIObject navView = FindElement.ById("NavView");
                    Button backButton = new Button(FindElement.ByName("NavigationViewBackButton"));
                    var navViewBounds = navView.BoundingRectangle;
                    var backBounds = backButton.BoundingRectangle;
                    Log.Comment($"NavView: {navViewBounds}, BackButton: {backBounds}");

                    resetButton.Invoke();
                    Wait.ForIdle();
                    Verify.AreEqual("Test reset", textBlock.DocumentText);

                    Log.Comment("Click the NavigationView's top-left corner");
                    InputHelper.LeftClick(navView, 1, 1);
                    Wait.ForIdle();
                    Verify.AreEqual("Back was requested", textBlock.DocumentText);

                    resetButton.Invoke();
                    Wait.ForIdle();
                    Log.Comment("Click the NavigationView's top edge above the back button");
                    InputHelper.LeftClick(navView, backBounds.X - navViewBounds.X + backBounds.Width / 3, 1);
                    Wait.ForIdle();
                    Verify.AreEqual("Back was requested", textBlock.DocumentText);
                }
            }
        }

        [TestMethod]
        public void MenuItemInvokedTest()
        {
            var testScenarios = RegressionTestScenario.BuildTopNavRegressionTestScenarios();
            foreach (var testScenario in testScenarios)
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", testScenario.TestPageName }))
                {
                    Log.Comment("Click games item");
                    UIObject menuItem = FindElement.ByName("Games");
                    InputHelper.LeftClick(menuItem);
                    Wait.ForIdle();
                    TextBlock header = new TextBlock(FindElement.ByName("Games as header"));
                    Verify.AreEqual("Games as header", header.DocumentText);

                    menuItem = FindElement.ByName("Music");

                    Log.Comment("Verify XButton1 mouse button click does not change selection");
                    InputHelper.Click(menuItem, PointerButtons.XButton1);
                    Wait.ForIdle();
                    Verify.AreEqual("Games as header", header.DocumentText);

                    Log.Comment("Verify XButton2 mouse button click does not change selection");
                    InputHelper.Click(menuItem, PointerButtons.XButton2);
                    Wait.ForIdle();
                    Verify.AreEqual("Games as header", header.DocumentText);

                    Log.Comment("Verify Secondary mouse button click does not change selection");
                    InputHelper.Click(menuItem, PointerButtons.Secondary);
                    Wait.ForIdle();
                    Verify.AreEqual("Games as header", header.DocumentText);

                    Log.Comment("Left Click music item");
                    InputHelper.LeftClick(menuItem);
                    Wait.ForIdle();
                    Verify.AreEqual("Music as header", header.DocumentText);

                    if (testScenario.IsLeftNavTest)
                    {
                        Log.Comment("Bring Settings into view.");
                        FindElement.ByName<Button>("BringSettingsIntoViewButton").Invoke();
                        Wait.ForIdle();
                    }

                    Log.Comment("Click settings item");
                    menuItem = FindElement.ByName("Settings");
                    InputHelper.LeftClick(menuItem);
                    Wait.ForIdle();
                    header = new TextBlock(FindElement.ByName("Settings as header"));
                    Verify.AreEqual("Settings as header", header.DocumentText);

                    Log.Comment("Move mouse to upper left to ensure that tooltip on settings closes.");
                    TestEnvironment.Application.CoreWindow.MovePointer(0, 0);
                    Wait.ForIdle();
                }
            }
        }

        [TestMethod]
        public void SettingsItemClickTest()
        {
            var testScenarios = RegressionTestScenario.BuildAllRegressionTestScenarios();
            foreach (var testScenario in testScenarios)
            {
                using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", testScenario.TestPageName }))
                {
                    if (testScenario.IsLeftNavTest)
                    {
                        Log.Comment("Bring Settings into view.");
                        FindElement.ByName<Button>("BringSettingsIntoViewButton").Invoke();
                        Wait.ForIdle();
                    }

                    UIObject settingsItem = FindElement.ByName("Settings");

                    settingsItem.SetFocus();
                    Wait.ForIdle();

                    Log.Comment("Click settings");
                    settingsItem.Click();
                    Wait.ForIdle();

                    Log.Comment("Verify settings is selected");
                    TextBlock header = new TextBlock(FindElement.ByName("Settings as header"));
                    Verify.AreEqual("Settings as header", header.DocumentText);
                }
            }
        }

        [TestMethod]
        public void VerifyNavigationViewItemResponseToClickAfterBeingMovedBetweenFrames()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView Init Test" }))
            {
                var myLocationButton = FindElement.ByName<Button>("MyLocation");
                var switchFrameButton = FindElement.ByName<Button>("SwitchFrame");
                var result = new TextBlock(FindElement.ByName("MyLocationResult"));

                Log.Comment("Click on MyLocation Item and verify it's on Frame1");
                myLocationButton.Click();
                Wait.ForIdle();
                Verify.AreEqual(result.GetText(), "Frame1");

                Log.Comment("Click on SwitchFrame");
                switchFrameButton.Click();
                Wait.ForIdle();

                // tree structure changed and rebuild the cache.
                ElementCache.Clear();

                Log.Comment("Click on MyLocation Item and verify it's on Frame2");
                myLocationButton = FindElement.ByName<Button>("MyLocation");
                myLocationButton.Click();
                Wait.ForIdle();
                Verify.AreEqual(result.GetText(), "Frame2");
            }
        }

        [TestMethod]
        public void VerifyHoldingKeyOnlyInvokesOnce()
        {
            using (var setup = new TestSetupHelper(new[] { "NavigationView Tests", "NavigationView compact pane length test" }))
            {
                Verify.AreEqual("0", GetInvokeCount());
                var homeItem = FindElement.ByName("NavViewInvokeItem");
                FocusHelper.SetFocus(homeItem);

                KeyboardHelper.PressKey(Key.Enter);

                Verify.AreEqual("1", GetInvokeCount());

                KeyboardHelper.HoldKeyMilliSeconds(Key.Enter, 2000);
                Wait.ForIdle();
                // Should have invoked once, not multiple times
                Verify.AreEqual("2", GetInvokeCount());
            }

            string GetInvokeCount()
            {
                var textBlock = new TextBlock(FindElement.ByName("HomeItemInvokedCount"));
                return textBlock.GetText();
            }
        }
    }
}
