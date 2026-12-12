// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using MUXTestInfra.Shared.Infra;

using Point = System.Drawing.Point;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Drives the InkPresenter of a real InkCanvas with injected mouse input on the "InkPresenter Coverage"
    // test page: erasing (StrokesErased), unprocessed input (pen hover, mouse hover on 19H1+, input processing mode
    // None and right-button drags), IsInputEnabled (including a stroke canceled and an unprocessed pointer lost by
    // disabling input during a drag), the SimpleSinglePointer predefined configuration, the default (pen-only) input
    // device types, custom drying with real strokes and presenter queries from a wet-stroke handler.
    [TestClass]
    public class InkPresenterCoverageInteractionTests
    {
        private const string PageName = "InkPresenter Coverage Tests";
        private static readonly TimeSpan EventTimeout = TimeSpan.FromSeconds(10);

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

        [TestMethod]
        public void ErasingModeMouseDragRaisesStrokesErasedAndRemovesStroke()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");

                // Ink one horizontal stroke through the center.
                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Primary);
                var afterInk = WaitForCounters(c => c["collected"] == 1, "one StrokesCollected");
                Verify.AreEqual(1L, afterInk["collectedStrokes"], "StrokesCollected should report one stroke.");
                Verify.IsGreaterThan(afterInk["started"], 0L, "StrokeInput.StrokeStarted should be raised for a mouse stroke.");
                Verify.IsGreaterThan(afterInk["continued"], 0L, "StrokeInput.StrokeContinued should be raised for a mouse stroke.");
                Verify.IsGreaterThan(afterInk["ended"], 0L, "StrokeInput.StrokeEnded should be raised for a mouse stroke.");
                Verify.AreEqual(0L, afterInk["erased"], "Inking should not raise StrokesErased.");
                Verify.AreEqual(1, ReadStrokeCount(), "The container should hold the inked stroke.");

                // Erase it with a mouse drag along it. (A quick perpendicular drag across the thin stroke did not erase it
                // on the VM; a drag along the stroke does.)
                Invoke("ModeErasingButton");
                MouseDrag(canvas, -80, 0, 80, 0, PointerButtons.Primary);
                var afterErase = WaitForCounters(c => c["erased"] == 1, "one StrokesErased");
                Verify.AreEqual(1L, afterErase["erasedStrokes"], "StrokesErased should report one stroke.");
                Verify.AreEqual(afterInk["lastCollectedId"], afterErase["lastErasedId"], "StrokesErased should report the stroke that was inked.");
                Verify.AreEqual(1L, afterErase["collected"], "Erasing should not raise StrokesCollected.");
                Verify.AreEqual(0, ReadStrokeCount(), "The erased stroke should be removed from the container.");

                // After the page removes its StrokeInput handlers, new strokes no longer reach them.
                Invoke("ModeInkingButton");
                Invoke("UnsubscribeStrokeInputButton");
                MouseDrag(canvas, -100, 50, 100, 50, PointerButtons.Primary);
                var afterUnsubscribe = WaitForCounters(c => c["collected"] == 2, "a second StrokesCollected");
                Verify.AreEqual(afterErase["started"], afterUnsubscribe["started"], "A removed StrokeStarted handler should not be called.");
                Verify.AreEqual(afterErase["continued"], afterUnsubscribe["continued"], "A removed StrokeContinued handler should not be called.");
                Verify.AreEqual(afterErase["ended"], afterUnsubscribe["ended"], "A removed StrokeEnded handler should not be called.");
                Verify.AreEqual(1, ReadStrokeCount(), "The new stroke should be in the container.");
            }
        }

        [TestMethod]
        // On Windows 10 1809 (RS5) the OS ink presenter raises no UnprocessedInput events for mouse movement without a
        // button pressed (CI: PointerEntered never arrived on RS5 but did on Windows 11), so this runs from 19H1 on.
        // PenHoverRaisesUnprocessedPointerEnteredHoveredAndExited covers the same routing with pen hover on RS5.
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion._19H1)]
        public void MouseHoverRaisesUnprocessedPointerEnteredHoveredAndExited()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");
                // A point above the canvas (outside it), relative to the canvas center.
                int outsideY = -(canvas.BoundingRectangle.Height / 2 + 40);

                // Moving the mouse onto the canvas and off it again raises UnprocessedInput.PointerEntered/PointerExited;
                // moving it over the canvas without a button pressed raises UnprocessedInput.PointerHovered.
                var start = ReadCounters();
                MoveMouse(canvas, 0, outsideY);
                MoveMouse(canvas, 0, 0);
                var afterEnter = WaitForCounters(c => c["entered"] > start["entered"], "UnprocessedInput.PointerEntered when the mouse moves onto the canvas");
                MoveMouse(canvas, 30, 10);
                MoveMouse(canvas, 60, 20);
                var afterHover = WaitForCounters(c => c["hovered"] > afterEnter["hovered"], "UnprocessedInput.PointerHovered when the mouse moves over the canvas");
                MoveMouse(canvas, 0, outsideY);
                var afterExit = WaitForCounters(c => c["exited"] > afterHover["exited"], "UnprocessedInput.PointerExited when the mouse leaves the canvas");
                Verify.AreEqual(0L, afterExit["collected"], "Moving the mouse without a button should not ink.");
                Verify.AreEqual(0L, afterExit["pressed"], "Moving the mouse without a button should not raise UnprocessedInput.PointerPressed.");

                // After the page removes its UnprocessedInput handlers, hovering over the canvas reaches no removed handler.
                // A left (inked) drag afterwards is the barrier: the presenter's events reach the UI thread in order, so once
                // its StrokesCollected has arrived, anything raised for the earlier hover has arrived too.
                Invoke("UnsubscribeUnprocessedInputButton");
                MoveMouse(canvas, 0, outsideY);
                MoveMouse(canvas, 0, 0);
                MoveMouse(canvas, 30, 10);
                MoveMouse(canvas, 60, 20);
                MoveMouse(canvas, 0, outsideY);
                MouseDrag(canvas, -100, 40, 100, 40, PointerButtons.Primary);
                var afterRemoved = WaitForCounters(c => c["collected"] == 1, "StrokesCollected for the left drag after removing the UnprocessedInput handlers");
                foreach (var name in new[] { "entered", "hovered", "exited" })
                {
                    Verify.AreEqual(afterExit[name], afterRemoved[name], "A removed UnprocessedInput handler (" + name + ") should not be called.");
                }
                Verify.AreEqual(1, ReadStrokeCount(), "Only the barrier stroke should be in the container.");
            }
        }

        [TestMethod]
        // Pen hover reaches the presenter as pointer input on every supported OS version (including RS5, where mouse
        // hover does not), so this covers the UnprocessedInput PointerEntered/PointerHovered/PointerExited routing there.
        public void PenHoverRaisesUnprocessedPointerEnteredHoveredAndExited()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");
                var center = canvas.GetClickablePoint();
                var outside = new Point(center.X, center.Y - (canvas.BoundingRectangle.Height / 2 + 40));

                // In Mode None the presenter processes no input, so all pen hover is unprocessed input.
                Invoke("ModeNoneButton");
                var start = ReadCounters();
                Dictionary<string, long> afterExit;
                using (var pen = new SyntheticPen())
                {
                    pen.Hover(outside);
                    pen.Hover(center);
                    var afterEnter = WaitForCounters(c => c["entered"] > start["entered"], "UnprocessedInput.PointerEntered when the pen hovers onto the canvas");
                    pen.Hover(new Point(center.X + 30, center.Y + 10));
                    pen.Hover(new Point(center.X + 60, center.Y + 20));
                    var afterHover = WaitForCounters(c => c["hovered"] > afterEnter["hovered"], "UnprocessedInput.PointerHovered when the pen hovers over the canvas");
                    pen.Hover(outside);
                    pen.LeaveRange();
                    afterExit = WaitForCounters(c => c["exited"] > afterHover["exited"], "UnprocessedInput.PointerExited when the pen hovers off the canvas");
                    Verify.AreEqual(0L, afterExit["collected"], "Pen hover should not ink.");
                    Verify.AreEqual(0L, afterExit["pressed"], "Pen hover should not raise UnprocessedInput.PointerPressed.");

                    // After the page removes its UnprocessedInput handlers, the same hover reaches no removed handler.
                    Invoke("UnsubscribeUnprocessedInputButton");
                    pen.Hover(outside);
                    pen.Hover(center);
                    pen.Hover(new Point(center.X + 30, center.Y + 10));
                    pen.Hover(outside);
                    pen.LeaveRange();
                }

                // An inked mouse stroke is the barrier: the presenter's events reach the UI thread in order, so once its
                // StrokesCollected has arrived, anything raised for the earlier hover has arrived too.
                Invoke("ModeInkingButton");
                MouseDrag(canvas, -100, 40, 100, 40, PointerButtons.Primary);
                var afterRemoved = WaitForCounters(c => c["collected"] == 1, "StrokesCollected for the barrier stroke after removing the UnprocessedInput handlers");
                foreach (var name in new[] { "entered", "hovered", "exited" })
                {
                    Verify.AreEqual(afterExit[name], afterRemoved[name], "A removed UnprocessedInput handler (" + name + ") should not be called.");
                }
                Verify.AreEqual(1, ReadStrokeCount(), "Only the barrier stroke should be in the container.");
            }
        }

        [TestMethod]
        public void ModeNoneAndRightDragRouteMouseInputToUnprocessedInput()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");
                var start = ReadCounters();

                // Inking mode with RightDragAction = LeaveUnprocessed: a right-button drag is not inked and reaches
                // UnprocessedInput instead. The value is set explicitly: until it is set, the OS presenter inks right
                // drags although the getter reports LeaveUnprocessed, and this test does not pin that default behavior.
                Invoke("LeaveRightDragButton");
                MouseDrag(canvas, -100, -40, 100, -40, PointerButtons.Secondary);
                var afterRightDrag = WaitForCounters(c => c["released"] > start["released"], "UnprocessedInput.PointerReleased for the right drag");
                Verify.IsGreaterThan(afterRightDrag["pressed"], start["pressed"], "A right drag should raise UnprocessedInput.PointerPressed.");
                Verify.IsGreaterThan(afterRightDrag["moved"], start["moved"], "A right drag should raise UnprocessedInput.PointerMoved.");
                Verify.AreEqual(0L, afterRightDrag["collected"], "A right drag with LeaveUnprocessed should not ink.");
                Verify.AreEqual(0, ReadStrokeCount(), "A right drag with LeaveUnprocessed should not add a stroke.");

                // Mode None: a left drag is not inked either.
                Invoke("ModeNoneButton");
                MouseDrag(canvas, -100, 40, 100, 40, PointerButtons.Primary);
                var afterNone = WaitForCounters(c => c["released"] > afterRightDrag["released"], "UnprocessedInput.PointerReleased for the left drag in Mode None");
                Verify.IsGreaterThan(afterNone["pressed"], afterRightDrag["pressed"], "A left drag in Mode None should raise UnprocessedInput.PointerPressed.");
                Verify.IsGreaterThan(afterNone["moved"], afterRightDrag["moved"], "A left drag in Mode None should raise UnprocessedInput.PointerMoved.");
                Verify.AreEqual(0L, afterNone["collected"], "A left drag in Mode None should not ink.");
                Verify.AreEqual(0, ReadStrokeCount(), "A left drag in Mode None should not add a stroke.");

                // Inking mode with RightDragAction = AllowProcessing: the right drag is inked and is not unprocessed.
                Invoke("ModeInkingButton");
                Invoke("AllowRightDragButton");
                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Secondary);
                var afterAllowed = WaitForCounters(c => c["collected"] == 1, "StrokesCollected for the right drag with AllowProcessing");
                Verify.AreEqual(1L, afterAllowed["collectedStrokes"], "The processed right drag should produce one stroke.");
                Verify.AreEqual(afterNone["pressed"], afterAllowed["pressed"], "A processed right drag should not raise UnprocessedInput.PointerPressed.");
                Verify.AreEqual(afterNone["released"], afterAllowed["released"], "A processed right drag should not raise UnprocessedInput.PointerReleased.");
                Verify.AreEqual(1, ReadStrokeCount(), "The processed right drag should add a stroke.");

                // Back to LeaveUnprocessed, and the page removes its UnprocessedInput handlers: a right drag reaches no
                // removed handler and adds no stroke. A left (inked) drag afterwards is the barrier: the presenter's events
                // reach the UI thread in order, so once its StrokesCollected has arrived, anything raised for the earlier
                // input has arrived too.
                Invoke("LeaveRightDragButton");
                Invoke("UnsubscribeUnprocessedInputButton");
                MouseDrag(canvas, -100, -40, 100, -40, PointerButtons.Secondary);
                MouseDrag(canvas, -100, 40, 100, 40, PointerButtons.Primary);
                var afterRemoved = WaitForCounters(c => c["collected"] == 2, "StrokesCollected for the left drag after removing the UnprocessedInput handlers");
                foreach (var name in new[] { "pressed", "moved", "released" })
                {
                    Verify.AreEqual(afterAllowed[name], afterRemoved[name], "A removed UnprocessedInput handler (" + name + ") should not be called.");
                }
                Verify.AreEqual(1L, afterRemoved["collectedStrokes"] - afterAllowed["collectedStrokes"], "Only the left drag should be inked after restoring LeaveUnprocessed.");
                Verify.AreEqual(2, ReadStrokeCount(), "The right drag after restoring LeaveUnprocessed should not add a stroke.");
            }
        }

        [TestMethod]
        public void IsInputEnabledFalseSuppressesMouseInking()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");

                // The disabled drag is vertical; the enabled drag below is horizontal, so the two strokes can be told apart
                // by shape whatever the display scale.
                Invoke("DisableInputButton");
                MouseDrag(canvas, 0, -60, 0, 60, PointerButtons.Primary);
                Verify.AreEqual(0, ReadStrokeCount(), "No stroke should be in the container after a drag while IsInputEnabled is false.");

                // Re-enabled, the next (horizontal) drag inks. Wait for the StrokesCollected of that stroke specifically
                // (identified by its shape). The presenter raises its events on the UI thread in the order they
                // occurred, so anything the earlier, disabled drag raised would already have been counted by then;
                // the exact totals below therefore also cover the disabled drag.
                Invoke("EnableInputButton");
                MouseDrag(canvas, -100, 40, 100, 40, PointerButtons.Primary);
                var enabled = WaitForCounters(c => c["collected"] >= 1 && c["lastCollectedWide"] == 1, "StrokesCollected for the horizontal stroke drawn after re-enabling input");
                Verify.AreEqual(1L, enabled["collected"], "Only the stroke drawn after re-enabling input should be collected.");
                Verify.AreEqual(1L, enabled["collectedStrokes"], "Only one stroke should be collected.");
                Verify.AreEqual(1L, enabled["started"], "StrokeStarted should be raised only for the stroke drawn after re-enabling input.");
                Verify.AreEqual(1, ReadStrokeCount(), "The container should hold only the stroke drawn after re-enabling input.");
            }
        }

        [TestMethod]
        public void DisablingInputDuringStrokeRaisesStrokeCanceled()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");

                // Setting IsInputEnabled to false while a mouse stroke is in progress cancels that stroke: it raises
                // StrokeInput.StrokeCanceled instead of StrokeEnded and is not collected.
                var canceled = DisableInputDuringDrag(canvas, -40, "started", c => c["canceled"] == 1, "StrokeInput.StrokeCanceled for the stroke in progress");
                Verify.AreEqual(1L, canceled["started"], "The canceled stroke should have started.");
                Verify.AreEqual(0L, canceled["ended"], "A canceled stroke should not raise StrokeEnded.");
                Verify.AreEqual(0L, canceled["collected"], "A canceled stroke should not be collected.");
                Verify.AreEqual(0, ReadStrokeCount(), "A canceled stroke should not be added to the container.");

                // Re-enabled, a stroke completes normally and does not raise StrokeCanceled.
                Invoke("EnableInputButton");
                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Primary);
                var completed = WaitForCounters(c => c["collected"] == 1, "StrokesCollected for the stroke drawn after re-enabling input");
                Verify.AreEqual(1L, completed["canceled"], "A completed stroke should not raise StrokeCanceled.");
                Verify.AreEqual(1L, completed["ended"], "The completed stroke should raise StrokeEnded.");

                // After the page removes its StrokeInput handlers, a canceled stroke no longer reaches StrokeCanceled. The
                // stroke drawn after re-enabling input is the barrier: the presenter's events reach the UI thread in order.
                // (StrokeStarted is no longer observed here, so the disable follows the stroke's moves after input idle.)
                Invoke("UnsubscribeStrokeInputButton");
                PressAndDisableInput(canvas, 40);
                Invoke("EnableInputButton");
                MouseDrag(canvas, -100, 80, 100, 80, PointerButtons.Primary);
                var afterRemoved = WaitForCounters(c => c["collected"] == 2, "StrokesCollected for the barrier stroke after removing the StrokeInput handlers");
                Verify.AreEqual(completed["canceled"], afterRemoved["canceled"], "A removed StrokeCanceled handler should not be called.");
                Verify.AreEqual(completed["started"], afterRemoved["started"], "A removed StrokeStarted handler should not be called.");
                Verify.AreEqual(2, ReadStrokeCount(), "Only the two completed strokes should be in the container.");
            }
        }

        [TestMethod]
        public void DisablingInputDuringUnprocessedDragRaisesPointerLost()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");

                // In Mode None a left drag is unprocessed input. Setting IsInputEnabled to false while it is in progress
                // makes the presenter lose the pointer: UnprocessedInput.PointerLost is raised instead of PointerReleased.
                Invoke("ModeNoneButton");
                var lost = DisableInputDuringDrag(canvas, -40, "pressed", c => c["lost"] == 1, "UnprocessedInput.PointerLost for the drag in progress");
                Verify.AreEqual(1L, lost["pressed"], "The lost drag should have been pressed.");
                Verify.AreEqual(0L, lost["released"], "A lost pointer should not raise PointerReleased.");
                Verify.AreEqual(0L, lost["collected"], "An unprocessed drag should not be collected.");

                // Re-enabled, a drag is released normally and does not raise PointerLost.
                Invoke("EnableInputButton");
                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Primary);
                var released = WaitForCounters(c => c["released"] == 1, "UnprocessedInput.PointerReleased for the drag after re-enabling input");
                Verify.AreEqual(1L, released["lost"], "A released drag should not raise PointerLost.");

                // After the page removes its UnprocessedInput handlers, a lost pointer no longer reaches PointerLost. An
                // inked stroke drawn afterwards is the barrier: the presenter's events reach the UI thread in order.
                // (PointerPressed is no longer observed here, so the disable follows the drag's moves after input idle.)
                Invoke("UnsubscribeUnprocessedInputButton");
                PressAndDisableInput(canvas, 40);
                Invoke("EnableInputButton");
                Invoke("ModeInkingButton");
                MouseDrag(canvas, -100, 80, 100, 80, PointerButtons.Primary);
                var afterRemoved = WaitForCounters(c => c["collected"] == 1, "StrokesCollected for the barrier stroke after removing the UnprocessedInput handlers");
                Verify.AreEqual(released["lost"], afterRemoved["lost"], "A removed PointerLost handler should not be called.");
                Verify.AreEqual(released["pressed"], afterRemoved["pressed"], "A removed PointerPressed handler should not be called.");
                Verify.AreEqual(1, ReadStrokeCount(), "Only the barrier stroke should be in the container.");
            }
        }

        [TestMethod]
        public void SimpleSinglePointerConfigurationKeepsMouseInking()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");

                // SimpleSinglePointer is the presenter's default single-pointer inking configuration: applying it keeps
                // the input device types and processing mode, so a mouse drag is still inked as one stroke.
                Invoke("SimpleSinglePointerButton");
                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Primary);
                var collected = WaitForCounters(c => c["collected"] == 1, "StrokesCollected after applying SimpleSinglePointer");
                Verify.AreEqual(1L, collected["collectedStrokes"], "The drag should be collected as one stroke.");
                Verify.AreEqual(1L, collected["ended"], "The stroke should end normally.");
                Verify.AreEqual(0L, collected["canceled"], "The stroke should not be canceled.");
                Verify.AreEqual(0L, collected["pressed"], "An inked drag should not be reported as unprocessed input.");
                Verify.AreEqual(1, ReadStrokeCount(), "The stroke should be in the container.");
            }
        }

        [TestMethod]
        public void CustomDryingBeginDryReturnsCollectedStrokes()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                Invoke("AddCustomDryCanvasButton");
                var customCanvas = FindElement.ByName("CustomDryInkCanvas");
                Verify.IsNotNull(customCanvas, "The custom-drying canvas should be added to the page.");

                var status = ReadKeyValues("CustomDryStatus");
                Verify.AreEqual("ok", status["activation"], "ActivateCustomDrying should succeed before the canvas is sized.");
                Verify.AreEqual("True", status["sameInstance"], "ActivateCustomDrying should return the same synchronizer twice.");
                Verify.AreEqual("0", status["collected"], "No stroke should be collected yet.");
                Verify.AreEqual("none", status["dryError"], "No dry error should be reported yet.");

                MouseDrag(customCanvas, -80, 0, 80, 0, PointerButtons.Primary);
                status = WaitForKeyValues("CustomDryStatus", s => s["collected"] != "0", "StrokesCollected on the custom-drying canvas");
                Verify.AreEqual("1", status["collected"], "One stroke should be collected.");
                Verify.AreEqual("none", status["dryError"], "BeginDry/EndDry should not fail.");
                Verify.AreEqual(status["collected"], status["dried"], "BeginDry should hand the app every collected stroke.");
                // The app owns dry ink: the presenter keeps no stroke container while custom drying is active.
                Verify.AreEqual("error=0x8000000E", status["container"], "StrokeContainer queries should fail with E_ILLEGAL_METHOD_CALL while custom drying is active.");
            }
        }

        [TestMethod]
        public void DefaultInputDeviceTypesIgnoreMouseUntilEnabled()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("DefaultDevicesInkCanvas");
                Verify.IsNotNull(canvas, "The default-devices InkCanvas should be on the page.");

                // The page never sets InputDeviceTypes on this canvas: the presenter default is pen only.
                var status = ReadKeyValues("DefaultDevicesStatus");
                Verify.AreEqual("2", status["deviceTypes"], "InputDeviceTypes should default to Pen (2).");
                Verify.AreEqual("0", status["strokes"], "The canvas should start with no strokes.");

                // A mouse drag is not ink input for the default device types (synchronous container count).
                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Primary);
                Invoke("RefreshDefaultDevicesButton");
                status = ReadKeyValues("DefaultDevicesStatus");
                Verify.AreEqual("0", status["strokes"], "A mouse drag should not add a stroke while InputDeviceTypes is Pen only.");

                // After the app opts in to mouse input, the next mouse drag inks. Its StrokesCollected is the barrier for the
                // first drag: the presenter raises its events on the UI thread in the order they occurred, so
                // exactly one collected stroke also shows that the first drag collected nothing.
                Invoke("EnableMouseOnDefaultDevicesButton");
                Verify.AreEqual("6", ReadKeyValues("DefaultDevicesStatus")["deviceTypes"], "InputDeviceTypes should read back Mouse | Pen (6).");
                MouseDrag(canvas, -100, 20, 100, 20, PointerButtons.Primary);
                status = WaitForKeyValues("DefaultDevicesStatus", s => s["collected"] != "0", "StrokesCollected after enabling mouse input");
                Verify.AreEqual("1", status["collected"], "Only the drag made after enabling mouse input should be collected.");
                Invoke("RefreshDefaultDevicesButton");
                Verify.AreEqual("1", ReadKeyValues("DefaultDevicesStatus")["strokes"], "The container should hold only the stroke drawn after enabling mouse input.");
            }
        }

        [TestMethod]
        public void PresenterQueriesFromWetStrokeHandlerReturnCurrentState()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                var canvas = FindElement.ByName("CoverageInkCanvas");
                Verify.IsNotNull(canvas, "The coverage InkCanvas should be on the page.");

                Invoke("QueryFromWetStrokeHandlerButton");
                Verify.AreEqual("listening", ReadText("WetStrokeQueryStatus"), "The page should listen for wet strokes.");

                MouseDrag(canvas, -100, 0, 100, 0, PointerButtons.Primary);
                WaitForCounters(c => c["collected"] == 1, "StrokesCollected for the first stroke");
                WaitForText("WetStrokeQueryStatus", t => t.StartsWith("ui=", StringComparison.Ordinal) || t.StartsWith("error=", StringComparison.Ordinal), "the first wet-stroke query");

                MouseDrag(canvas, -100, 50, 100, 50, PointerButtons.Primary);
                WaitForCounters(c => c["collected"] == 2, "StrokesCollected for the second stroke");
                var both = WaitForText("WetStrokeQueryStatus", t => t.Split('|').Length >= 2, "the second wet-stroke query");

                var entries = both.Split('|');
                Verify.AreEqual(2, entries.Length, "WetStrokeStarting should run once per stroke.");
                // The handler runs off the UI thread while the stroke is being drawn. Its synchronous presenter queries
                // return the defaults set on the UI thread and the strokes collected so far, and complete (no deadlock).
                Verify.AreEqual("ui=False,color=FF0A78C8,size=6x6,strokes=0", entries[0], "Query from the first stroke's WetStrokeStarting.");
                Verify.AreEqual("ui=False,color=FF0A78C8,size=6x6,strokes=1", entries[1], "Query from the second stroke's WetStrokeStarting.");
            }
        }

        private static void Invoke(string automationId)
        {
            new Button(FindElement.ById(automationId)).Invoke();
            Wait.ForIdle();
        }

        private static void MoveMouse(UIObject target, int offsetX, int offsetY)
        {
            var center = target.GetClickablePoint();
            PointerInput.Move(new Point(center.X + offsetX, center.Y + offsetY));
            Wait.ForIdle();
        }

        // Drags between two offsets from the element's center with the given mouse button and always releases it.
        private static void MouseDrag(UIObject target, int fromX, int fromY, int toX, int toY, PointerButtons button)
        {
            var center = target.GetClickablePoint();
            var start = new Point(center.X + fromX, center.Y + fromY);
            var end = new Point(center.X + toX, center.Y + toY);
            Log.Comment(string.Format(CultureInfo.InvariantCulture, "{0} drag on {1} from ({2},{3}) to ({4},{5}).", button, target.GetIdentifier(), start.X, start.Y, end.X, end.Y));

            PointerInput.Move(start);
            try
            {
                PointerInput.ClickDrag(end, button, 1000);
            }
            catch
            {
                PointerInput.Release(button);
                throw;
            }
            Wait.ForIdle();
        }

        // Presses the left button at (-100, offsetY) from the canvas center and moves right; once the given counter
        // (StrokeStarted or UnprocessedInput.PointerPressed) has been observed, disables input through the page while the
        // button is still down, moves on and releases (always).
        private static Dictionary<string, long> DisableInputDuringDrag(UIObject canvas, int offsetY, string progressCounter, Func<Dictionary<string, long>, bool> condition, string description)
        {
            var before = ReadCounters();
            var center = canvas.GetClickablePoint();
            PointerInput.Move(new Point(center.X - 100, center.Y + offsetY));
            PointerInput.Press(PointerButtons.Primary);
            try
            {
                PointerInput.Move(new Point(center.X - 60, center.Y + offsetY));
                PointerInput.Move(new Point(center.X - 20, center.Y + offsetY));
                WaitForCounters(c => c[progressCounter] > before[progressCounter], progressCounter + " for the drag in progress");
                Invoke("DisableInputButton");
                PointerInput.Move(new Point(center.X + 20, center.Y + offsetY));
            }
            finally
            {
                PointerInput.Release(PointerButtons.Primary);
            }
            return WaitForCounters(condition, description);
        }

        // Same input as DisableInputDuringDrag for when the progress counter is no longer observed: the disable follows
        // the moves after input idle.
        private static void PressAndDisableInput(UIObject canvas, int offsetY)
        {
            var center = canvas.GetClickablePoint();
            PointerInput.Move(new Point(center.X - 100, center.Y + offsetY));
            PointerInput.Press(PointerButtons.Primary);
            try
            {
                PointerInput.Move(new Point(center.X - 60, center.Y + offsetY));
                PointerInput.Move(new Point(center.X - 20, center.Y + offsetY));
                Wait.ForIdle();
                Invoke("DisableInputButton");
                PointerInput.Move(new Point(center.X + 20, center.Y + offsetY));
            }
            finally
            {
                PointerInput.Release(PointerButtons.Primary);
            }
            Wait.ForIdle();
        }

        private static int ReadStrokeCount()
        {
            Invoke("RefreshStrokeCountButton");
            var text = ReadText("StrokeCountText");
            Log.Comment("Stroke count: " + text);
            int count;
            Verify.IsTrue(int.TryParse(text, NumberStyles.Integer, CultureInfo.InvariantCulture, out count), "The stroke count should be a number, was '" + text + "'.");
            return count;
        }

        private static string ReadText(string automationId)
        {
            return new TextBlock(FindElement.ById(automationId)).DocumentText;
        }

        private static string ReadCountersText()
        {
            return ReadText("CountersText");
        }

        private static Dictionary<string, long> ReadCounters()
        {
            var counters = new Dictionary<string, long>();
            foreach (var pair in ReadKeyValues("CountersText"))
            {
                counters[pair.Key] = long.Parse(pair.Value, CultureInfo.InvariantCulture);
            }
            return counters;
        }

        private static Dictionary<string, string> ReadKeyValues(string automationId)
        {
            var values = new Dictionary<string, string>();
            foreach (var part in ReadText(automationId).Split(';'))
            {
                int separator = part.IndexOf('=');
                if (separator > 0)
                {
                    values[part.Substring(0, separator)] = part.Substring(separator + 1);
                }
            }
            return values;
        }

        // The presenter raises its events asynchronously on the UI thread, so poll the published state with a bound.
        private static Dictionary<string, long> WaitForCounters(Func<Dictionary<string, long>, bool> condition, string description)
        {
            Dictionary<string, long> counters = null;
            var deadline = DateTime.UtcNow + EventTimeout;
            do
            {
                Wait.ForIdle();
                counters = ReadCounters();
                if (condition(counters))
                {
                    Log.Comment("Counters: " + ReadCountersText());
                    return counters;
                }
                Wait.ForMilliseconds(100);
            }
            while (DateTime.UtcNow < deadline);

            Verify.Fail("Timed out waiting for " + description + ". Counters: " + ReadCountersText());
            return counters;
        }

        private static Dictionary<string, string> WaitForKeyValues(string automationId, Func<Dictionary<string, string>, bool> condition, string description)
        {
            Dictionary<string, string> values = null;
            var deadline = DateTime.UtcNow + EventTimeout;
            do
            {
                Wait.ForIdle();
                values = ReadKeyValues(automationId);
                if (condition(values))
                {
                    Log.Comment(automationId + ": " + ReadText(automationId));
                    return values;
                }
                Wait.ForMilliseconds(100);
            }
            while (DateTime.UtcNow < deadline);

            Verify.Fail("Timed out waiting for " + description + ". " + automationId + ": " + ReadText(automationId));
            return values;
        }

        private static string WaitForText(string automationId, Func<string, bool> condition, string description)
        {
            string text = null;
            var deadline = DateTime.UtcNow + EventTimeout;
            do
            {
                Wait.ForIdle();
                text = ReadText(automationId);
                if (condition(text))
                {
                    Log.Comment(automationId + ": " + text);
                    return text;
                }
                Wait.ForMilliseconds(100);
            }
            while (DateTime.UtcNow < deadline);

            Verify.Fail("Timed out waiting for " + description + ". " + automationId + ": " + text);
            return text;
        }
    }
}
