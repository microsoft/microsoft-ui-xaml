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
    // Drives real InkCanvas controls with injected mouse input on the "InkCanvas Coverage" test page.
    //  * Custom-drying canvases: each stroke ends with the app's BeginDry/EndDry, which makes the ink presenter ask the
    //    canvas's commit scheduler to commit the composition device once XAML's frame (and the compositor) has caught
    //    up. The tests check that every stroke is dried exactly once and that the canvases stay usable across bursts,
    //    a stalled UI thread, several canvases sharing the thread's scheduler and a canvas released while a commit is
    //    pending.
    //  * A default-drying canvas: erasing a stroke with the mouse.
    [TestClass]
    public class InkCanvasCoverageInteractionTests
    {
        private const string PageName = "InkCanvas Coverage Tests";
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
        public void CustomDryStrokesAreDriedOnceEachAcrossBursts()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                Invoke("AddCanvasAButton");
                var canvas = WaitForCanvas("CustomDryInkCanvasA");
                Verify.AreEqual("ok", WaitForKeyValues("StatusA", v => v.ContainsKey("activation"), "canvas A published")["activation"], "ActivateCustomDrying should succeed before the canvas is sized.");

                // One stroke: collected, dried by the app between BeginDry and EndDry, and the canvas stays usable.
                MouseDrag(canvas, -100, 0, 100, 0, 600);
                var first = WaitForKeyValues("StatusA", v => v["collected"] == "1" && v["endDry"] == "1", "the first stroke dried");
                Verify.AreEqual("1", first["dried"], "BeginDry should return the one stroke that was collected.");
                Verify.AreEqual("none", first["error"], "BeginDry/EndDry should not fail.");

                // A burst of quick strokes follows each other while earlier commits may still be waiting for a frame. If ink
                // collection is delayed, one StrokesCollected can report several strokes, so EndDry runs once per batch.
                for (int i = 0; i < 4; i++)
                {
                    MouseDrag(canvas, -100, -30 + (i * 20), 100, -30 + (i * 20), 150);
                }
                var burst = WaitForEveryBatchDried("StatusA", 5, "all five strokes dried");
                Verify.AreEqual("5", burst["dried"], "Every stroke should be dried exactly once; BeginDry must not return earlier strokes again.");
                Verify.AreEqual("none", burst["error"], "BeginDry/EndDry should not fail during the burst.");

                // The canvas still dries after everything has settled.
                MouseDrag(canvas, -100, 40, 100, 40, 600);
                var last = WaitForEveryBatchDried("StatusA", 6, "the sixth stroke dried");
                Verify.AreEqual("6", last["dried"], "A stroke after the burst should be dried as well.");
                Verify.AreEqual("none", last["error"], "BeginDry/EndDry should not fail after the burst.");
                VerifyNoPageError();
            }
        }

        [TestMethod]
        public void CanvasesOnOneThreadDryTheirOwnStrokes()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                Invoke("AddCanvasAButton");
                Invoke("AddCanvasBButton");
                var canvasA = WaitForCanvas("CustomDryInkCanvasA");
                var canvasB = WaitForCanvas("CustomDryInkCanvasB");

                // Both canvases are committed through the one scheduler of their thread, with requests interleaved.
                for (int i = 0; i < 2; i++)
                {
                    MouseDrag(canvasA, -100, -20 + (i * 40), 100, -20 + (i * 40), 150);
                    MouseDrag(canvasB, -100, -20 + (i * 40), 100, -20 + (i * 40), 150);
                }
                MouseDrag(canvasA, -100, 0, 100, 0, 600);

                var a = WaitForEveryBatchDried("StatusA", 3, "canvas A to dry three strokes");
                var b = WaitForEveryBatchDried("StatusB", 2, "canvas B to dry two strokes");
                Verify.AreEqual("3", a["dried"], "Canvas A should dry exactly its own three strokes.");
                Verify.AreEqual("2", b["dried"], "Canvas B should dry exactly its own two strokes.");
                Verify.AreEqual("none", a["error"], "Canvas A BeginDry/EndDry should not fail.");
                Verify.AreEqual("none", b["error"], "Canvas B BeginDry/EndDry should not fail.");

                // Releasing canvas A leaves B (and the shared scheduler) working.
                Invoke("ReleaseCanvasAButton");
                MouseDrag(canvasB, -100, 40, 100, 40, 600);
                var bAfter = WaitForEveryBatchDried("StatusB", 3, "canvas B to dry after A was released");
                Verify.AreEqual("3", bAfter["dried"], "Canvas B should keep drying after canvas A was released.");
                VerifyNoPageError();
            }
        }

        [TestMethod]
        public void CanvasReleasedWhileDryCommitIsPendingLeavesNewCanvasWorking()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                // The page removes and releases the canvas (the only one on the thread) and forces a collection right
                // after the stroke's EndDry has asked for a commit: first inside the StrokesCollected handler, before the
                // queued request ran, then, with a fresh canvas, once XAML has rendered the frame and the compositor
                // commit is pending.
                string[] timings = { "ReleaseInHandlerButton", "ReleaseInRenderedButton" };
                for (int i = 0; i < timings.Length; i++)
                {
                    Invoke("AddCanvasAButton");
                    var canvas = WaitForCanvas("CustomDryInkCanvasA");

                    Invoke(timings[i]);
                    MouseDrag(canvas, -100, 0, 100, 0, 600);
                    WaitForKeyValues("StatusReleased", v => v["released"] == (i + 1).ToString(CultureInfo.InvariantCulture), "the canvas to be released (" + timings[i] + ")");
                    var released = WaitForKeyValues("StatusA", v => v.ContainsKey("released"), "canvas A to report its release");
                    Verify.AreEqual("1", released["collected"], "The released canvas should have collected its stroke (" + timings[i] + ").");
                    Verify.AreEqual("1", released["dried"], "The released canvas should have dried its stroke (" + timings[i] + ").");
                    Verify.AreEqual("none", released["error"], "BeginDry/EndDry should not fail on the released canvas (" + timings[i] + ").");
                }

                // A new canvas on the same thread (with new shared state, as the last one went away) still dries strokes.
                Invoke("AddCanvasAButton");
                var next = WaitForCanvas("CustomDryInkCanvasA");
                MouseDrag(next, -100, 0, 100, 0, 600);
                var after = WaitForKeyValues("StatusA", v => v["label"] == "A" && v.ContainsKey("collected") && v["collected"] == "1" && v["endDry"] == "1", "the new canvas to dry a stroke");
                Verify.AreEqual("1", after["dried"], "The new canvas should dry its own stroke.");
                Verify.AreEqual("none", after["error"], "BeginDry/EndDry should not fail on the new canvas.");
                VerifyNoPageError();
            }
        }

        [TestMethod]
        public void StrokeDriedWhileCompositorCommitStallsPastFrameTimeoutStillCompletes()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                Invoke("AddCanvasAButton");
                var canvas = WaitForCanvas("CustomDryInkCanvasA");

                // After XAML rendered the stroke's frame, the page holds the UI thread for longer than the commit
                // scheduler's frame timeout, so the timeout (not the compositor's completion) ends the wait.
                Invoke("StallInRenderedButton");
                MouseDrag(canvas, -100, 0, 100, 0, 600);
                var stalled = WaitForKeyValues("StatusA", v => v["stalled"] == "1", "the UI thread stall to finish");
                Verify.AreEqual("1", stalled["collected"], "The stalled stroke should have been collected.");
                Verify.AreEqual("1", stalled["dried"], "The stalled stroke should have been dried.");
                Verify.AreEqual("none", stalled["error"], "BeginDry/EndDry should not fail around a stall.");

                // The canvas keeps drying normally afterwards, so the stalled wait did not leave the scheduler stuck.
                MouseDrag(canvas, -100, 30, 100, 30, 600);
                var after = WaitForKeyValues("StatusA", v => v["collected"] == "2" && v["endDry"] == "2", "the stroke after the stall dried");
                Verify.AreEqual("2", after["dried"], "A stroke after the stall should be dried.");
                Verify.AreEqual("1", after["stalled"], "Only the armed stroke should stall the UI thread.");
                Verify.AreEqual("none", after["error"], "BeginDry/EndDry should not fail after a stall.");
                VerifyNoPageError();
            }
        }

        // An extra dry request is raised from a Rendering handler once the frame carrying the first request has started
        // (the case of a request arriving after a frame wait began, which the scheduler must carry over to a later frame).
        // The test asserts that nothing fails, no stroke is dried twice (BeginDry returns the one stroke once) and the
        // next real stroke dries. Which internal branch handles the extra request is not observable through public API.
        [TestMethod]
        public void ExtraDryRequestedAfterFrameStartedRaisesNoErrorAndNextStrokeDries()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                Invoke("AddCanvasAButton");
                var canvas = WaitForCanvas("CustomDryInkCanvasA");

                // After the stroke's EndDry, a later frame's Rendering handler calls BeginDry/EndDry again.
                Invoke("SecondDryInRenderingButton");
                MouseDrag(canvas, -100, 0, 100, 0, 600);
                var result = WaitForKeyValues("StatusA", v => v["extraDry"] == "1", "the second dry request");
                Verify.AreEqual("1", result["collected"], "The stroke should have been collected once.");
                Verify.AreEqual("1", result["dried"], "Only the one stroke should have been dried.");
                Verify.AreEqual("1", result["endDry"], "The stroke's EndDry should have completed.");
                Verify.AreEqual("none", result["error"], "BeginDry/EndDry should not fail.");

                MouseDrag(canvas, -100, 30, 100, 30, 600);
                var after = WaitForKeyValues("StatusA", v => v["collected"] == "2" && v["endDry"] == "2", "the stroke after the extra dry");
                Verify.AreEqual("2", after["dried"], "A stroke after the extra dry should be dried.");
                VerifyNoPageError();
            }
        }

        [TestMethod]
        public void ErasingStrokeWithMouseReportsStrokesErasedForCanvas()
        {
            using (var setup = new TestSetupHelper(PageName))
            {
                Invoke("AddInkCanvasButton");
                var canvas = WaitForCanvas("CoverageInkCanvas");

                MouseDrag(canvas, -100, 0, 100, 0, 1000);
                var inked = WaitForKeyValues("StatusInk", v => v["collected"] == "1", "one StrokesCollected");
                Verify.AreEqual("1", inked["collectedStrokes"], "StrokesCollected should report one stroke.");
                Verify.AreEqual("0", inked["erased"], "Inking should not raise StrokesErased.");
                Verify.AreEqual(1, ReadStrokeCount(), "The container should hold the inked stroke.");

                // Erase it with a drag along the stroke (a quick drag across the thin stroke misses it).
                Invoke("ModeErasingButton");
                MouseDrag(canvas, -80, 0, 80, 0, 1000);
                var erased = WaitForKeyValues("StatusInk", v => v["erased"] == "1", "one StrokesErased");
                Verify.AreEqual("1", erased["erasedStrokes"], "StrokesErased should report the one erased stroke.");
                Verify.AreEqual("1", erased["collected"], "Erasing should not raise StrokesCollected.");
                Verify.AreEqual(0, ReadStrokeCount(), "The erased stroke should be removed from the container.");

                // Inking works again afterwards.
                Invoke("ModeInkingButton");
                MouseDrag(canvas, -100, 40, 100, 40, 1000);
                var again = WaitForKeyValues("StatusInk", v => v["collected"] == "2", "a second StrokesCollected");
                Verify.AreEqual("1", again["erased"], "Inking should not raise another StrokesErased.");
                Verify.AreEqual(1, ReadStrokeCount(), "The new stroke should be in the container.");
                VerifyNoPageError();
            }
        }

        private static void Invoke(string automationId)
        {
            new Button(FindElement.ById(automationId)).Invoke();
            Wait.ForIdle();
        }

        // The canvases are added by the page on request, so the element appears after the button was invoked, and an
        // earlier canvas of the same name may still be in the element cache. Flushes the cache and waits (bounded)
        // until the UIA element is present with a real on-screen rectangle.
        private static UIObject WaitForCanvas(string name)
        {
            var deadline = DateTime.UtcNow + EventTimeout;
            do
            {
                Wait.ForIdle();
                ElementCache.Clear();
                var element = FindElement.ByName(name);
                if (element != null)
                {
                    var bounds = element.BoundingRectangle;
                    if (bounds.Width > 0 && bounds.Height > 0)
                    {
                        return element;
                    }
                }
                Wait.ForMilliseconds(100);
            }
            while (DateTime.UtcNow < deadline);

            Verify.Fail("Timed out waiting for the canvas '" + name + "' to be on the page.");
            return null;
        }

        // Drags between two offsets from the element's center with the left button and always releases it.
        private static void MouseDrag(UIObject target, int fromX, int fromY, int toX, int toY, uint durationMilliseconds)
        {
            var center = target.GetClickablePoint();
            var start = new Point(center.X + fromX, center.Y + fromY);
            var end = new Point(center.X + toX, center.Y + toY);
            Log.Comment(string.Format(CultureInfo.InvariantCulture, "Drag on {0} from ({1},{2}) to ({3},{4}).", target.GetIdentifier(), start.X, start.Y, end.X, end.Y));

            PointerInput.Move(start);
            try
            {
                PointerInput.ClickDrag(end, PointerButtons.Primary, durationMilliseconds);
            }
            catch
            {
                PointerInput.Release(PointerButtons.Primary);
                throw;
            }
            Wait.ForIdle();
        }

        private static void VerifyNoPageError()
        {
            Verify.AreEqual("none", ReadText("StatusError"), "The page should not have recorded a failure in a product-raised callback.");
        }

        private static int ReadStrokeCount()
        {
            Invoke("CountStrokesButton");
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

        // Waits until the canvas collected the given number of strokes and EndDry completed for every StrokesCollected batch.
        private static Dictionary<string, string> WaitForEveryBatchDried(string automationId, int collected, string description)
        {
            string expected = collected.ToString(CultureInfo.InvariantCulture);
            return WaitForKeyValues(automationId, v => v["collected"] == expected && v["endDry"] == v["batches"], description);
        }

        // The ink events reach the page asynchronously on its UI thread, so poll the published state with a bound.
        // The condition may index keys that the status text does not have yet; those polls just try again.
        private static Dictionary<string, string> WaitForKeyValues(string automationId, Func<Dictionary<string, string>, bool> condition, string description)
        {
            Dictionary<string, string> values = null;
            var deadline = DateTime.UtcNow + EventTimeout;
            do
            {
                Wait.ForIdle();
                values = ReadKeyValues(automationId);
                bool satisfied;
                try
                {
                    satisfied = condition(values);
                }
                catch (KeyNotFoundException)
                {
                    satisfied = false;
                }
                if (satisfied)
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
    }
}
