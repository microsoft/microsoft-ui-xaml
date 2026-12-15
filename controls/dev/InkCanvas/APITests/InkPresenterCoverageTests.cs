// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Numerics;
using System.Threading.Tasks;
using Common;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using System.Runtime.InteropServices;
using Windows.Foundation;
using Windows.Storage.Streams;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Color = global::Windows.UI.Color;
using InkPresenter = global::Microsoft.UI.Xaml.Controls.InkPresenter;
using InkStrokeContainer = global::Microsoft.UI.Xaml.Controls.InkStrokeContainer;
using InkSynchronizer = global::Microsoft.UI.Xaml.Controls.InkSynchronizer;
using InkInputProcessingMode = global::Microsoft.UI.Xaml.Controls.InkInputProcessingMode;
using InkInputRightDragAction = global::Microsoft.UI.Xaml.Controls.InkInputRightDragAction;
using InkHighContrastAdjustment = global::Microsoft.UI.Xaml.Controls.InkHighContrastAdjustment;
using WinInk = global::Windows.UI.Input.Inking;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Covers the ink-thread marshaling proxies behind InkCanvas.InkPresenter (InkPresenter.cpp): the
    // stroke container, the input configuration objects, default drawing attributes, custom drying and
    // the automation peer's clipping branches. InkCanvas.InkPresenter queues creation of the OS presenter
    // on the ink thread first and that queue is FIFO, so every call below runs against a created OS
    // presenter even on a canvas that is not in the tree.
    [TestClass]
    public class InkPresenterCoverageTests : ApiTestBase
    {
        // E_ILLEGAL_METHOD_CALL: thrown by the proxy when the OS stroke container is unavailable (custom
        // drying) and by the OS presenter when custom drying is activated after the canvas was sized.
        private const int E_ILLEGAL_METHOD_CALL = unchecked((int)0x8000000E);

        // E_UNEXPECTED: reported by the OS synchronizer for BeginDry when there is nothing to dry.
        private const int E_UNEXPECTED = unchecked((int)0x8000FFFF);

        private static readonly TimeSpan AsyncTimeout = TimeSpan.FromSeconds(30);

        private static readonly Color StrokeColor = Color.FromArgb(255, 200, 30, 40);

        [TestMethod]
        public void InkPresenterChildObjectsAreStableAndOwnedByPresenter()
        {
            RunOnUIThread.Execute(() =>
            {
                var firstCanvas = new InkCanvas();
                var secondCanvas = new InkCanvas();

                InkPresenter first = firstCanvas.InkPresenter;
                InkPresenter second = secondCanvas.InkPresenter;
                Verify.IsNotNull(first, "InkCanvas.InkPresenter should not be null.");
                Verify.AreSame(first, firstCanvas.InkPresenter, "InkCanvas.InkPresenter should return the same presenter every time.");
                Verify.AreNotSame(first, second, "Each InkCanvas should own its own presenter.");

                var container = first.StrokeContainer;
                var inputConfiguration = first.InputConfiguration;
                var processingConfiguration = first.InputProcessingConfiguration;
                var strokeInput = first.StrokeInput;
                var unprocessedInput = first.UnprocessedInput;

                Verify.IsNotNull(container, "StrokeContainer should not be null.");
                Verify.IsNotNull(inputConfiguration, "InputConfiguration should not be null.");
                Verify.IsNotNull(processingConfiguration, "InputProcessingConfiguration should not be null.");
                Verify.IsNotNull(strokeInput, "StrokeInput should not be null.");
                Verify.IsNotNull(unprocessedInput, "UnprocessedInput should not be null.");

                // The child objects are created once and cached by the presenter.
                Verify.AreSame(container, first.StrokeContainer, "StrokeContainer should be the same instance on every get.");
                Verify.AreSame(inputConfiguration, first.InputConfiguration, "InputConfiguration should be the same instance on every get.");
                Verify.AreSame(processingConfiguration, first.InputProcessingConfiguration, "InputProcessingConfiguration should be the same instance on every get.");
                Verify.AreSame(strokeInput, first.StrokeInput, "StrokeInput should be the same instance on every get.");
                Verify.AreSame(unprocessedInput, first.UnprocessedInput, "UnprocessedInput should be the same instance on every get.");

                // ... and are never shared between presenters.
                Verify.AreNotSame(container, second.StrokeContainer, "Presenters should not share a StrokeContainer.");
                Verify.AreNotSame(inputConfiguration, second.InputConfiguration, "Presenters should not share an InputConfiguration.");
                Verify.AreNotSame(processingConfiguration, second.InputProcessingConfiguration, "Presenters should not share an InputProcessingConfiguration.");
                Verify.AreNotSame(strokeInput, second.StrokeInput, "Presenters should not share a StrokeInput.");
                Verify.AreNotSame(unprocessedInput, second.UnprocessedInput, "Presenters should not share an UnprocessedInput.");

                // UWP parity: the input mirrors point back at their own presenter.
                Verify.AreSame(first, strokeInput.InkPresenter, "StrokeInput.InkPresenter should be the owning presenter.");
                Verify.AreSame(first, unprocessedInput.InkPresenter, "UnprocessedInput.InkPresenter should be the owning presenter.");
                Verify.AreSame(second, second.StrokeInput.InkPresenter, "The second StrokeInput should point at the second presenter.");
                Verify.AreSame(second, second.UnprocessedInput.InkPresenter, "The second UnprocessedInput should point at the second presenter.");
                GC.KeepAlive(firstCanvas);
                GC.KeepAlive(secondCanvas);
            });
        }

        [TestMethod]
        public void InkPresenterConfigurationValuesRoundTripAndSurviveLoading()
        {
            InkCanvas canvas = null;
            InkPresenter presenter = null;

            RunOnUIThread.Execute(() =>
            {
                canvas = new InkCanvas { Width = 400, Height = 300 };
                presenter = canvas.InkPresenter;

                // IsInputEnabled.
                Verify.IsTrue(presenter.IsInputEnabled, "IsInputEnabled should default to true.");
                presenter.IsInputEnabled = false;
                Verify.IsFalse(presenter.IsInputEnabled, "IsInputEnabled should read back false.");
                presenter.IsInputEnabled = true;
                Verify.IsTrue(presenter.IsInputEnabled, "IsInputEnabled should read back true.");

                // HighContrastAdjustment: every value round-trips.
                Verify.AreEqual(InkHighContrastAdjustment.UseSystemColorsWhenNecessary, presenter.HighContrastAdjustment, "HighContrastAdjustment should default to UseSystemColorsWhenNecessary.");
                foreach (var value in new[] { InkHighContrastAdjustment.UseSystemColors, InkHighContrastAdjustment.UseOriginalColors, InkHighContrastAdjustment.UseSystemColorsWhenNecessary })
                {
                    presenter.HighContrastAdjustment = value;
                    Verify.AreEqual(value, presenter.HighContrastAdjustment, "HighContrastAdjustment should read back " + value + ".");
                }

                // InputConfiguration: the two flags are independent.
                var inputConfiguration = presenter.InputConfiguration;
                Verify.IsTrue(inputConfiguration.IsPrimaryBarrelButtonInputEnabled, "IsPrimaryBarrelButtonInputEnabled should default to true.");
                Verify.IsTrue(inputConfiguration.IsEraserInputEnabled, "IsEraserInputEnabled should default to true.");
                inputConfiguration.IsPrimaryBarrelButtonInputEnabled = false;
                VerifyInputConfiguration(inputConfiguration, false, true, "after disabling the barrel button");
                inputConfiguration.IsEraserInputEnabled = false;
                VerifyInputConfiguration(inputConfiguration, false, false, "after disabling the eraser");
                inputConfiguration.IsPrimaryBarrelButtonInputEnabled = true;
                VerifyInputConfiguration(inputConfiguration, true, false, "after re-enabling the barrel button");
                inputConfiguration.IsEraserInputEnabled = true;
                VerifyInputConfiguration(inputConfiguration, true, true, "after re-enabling the eraser");

                // InputProcessingConfiguration: RightDragAction and Mode are independent.
                var processing = presenter.InputProcessingConfiguration;
                Verify.AreEqual(InkInputProcessingMode.Inking, processing.Mode, "Mode should default to Inking.");
                Verify.AreEqual(InkInputRightDragAction.LeaveUnprocessed, processing.RightDragAction, "RightDragAction should default to LeaveUnprocessed.");
                processing.RightDragAction = InkInputRightDragAction.AllowProcessing;
                Verify.AreEqual(InkInputRightDragAction.AllowProcessing, processing.RightDragAction, "RightDragAction should read back AllowProcessing.");
                Verify.AreEqual(InkInputProcessingMode.Inking, processing.Mode, "Setting RightDragAction should not change Mode.");
                processing.Mode = InkInputProcessingMode.Erasing;
                Verify.AreEqual(InkInputRightDragAction.AllowProcessing, processing.RightDragAction, "Setting Mode should not change RightDragAction.");
                processing.RightDragAction = InkInputRightDragAction.LeaveUnprocessed;
                Verify.AreEqual(InkInputRightDragAction.LeaveUnprocessed, processing.RightDragAction, "RightDragAction should read back LeaveUnprocessed.");
                Verify.AreEqual(InkInputProcessingMode.Erasing, processing.Mode, "Setting RightDragAction should not change Mode.");
                processing.Mode = InkInputProcessingMode.Inking;

                // Configure the presenter and give its OS presenter state that can be read back from it (default
                // drawing attributes and a stroke), then load the canvas, which sizes and binds the OS presenter.
                presenter.IsInputEnabled = false;
                presenter.HighContrastAdjustment = InkHighContrastAdjustment.UseOriginalColors;
                inputConfiguration.IsEraserInputEnabled = false;
                processing.RightDragAction = InkInputRightDragAction.AllowProcessing;
                presenter.UpdateDefaultDrawingAttributes(new WinInk.InkDrawingAttributes { Color = Color.FromArgb(255, 30, 160, 90), Size = new Size(5, 9) });
                presenter.StrokeContainer.AddStroke(CreateStroke(50, 50, 150, 50));

                Content = canvas;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Loading keeps the presenter and the OS presenter behind it: the OS presenter still reports the state
                // given to it before loading.
                Verify.AreSame(presenter, canvas.InkPresenter, "Loading should keep the same InkPresenter.");
                var attributes = presenter.CopyDefaultDrawingAttributes();
                Verify.AreEqual(Color.FromArgb(255, 30, 160, 90), attributes.Color, "The OS presenter should keep the default color set before loading.");
                Verify.AreEqual(new Size(5, 9), attributes.Size, "The OS presenter should keep the default size set before loading.");
                Verify.AreEqual(1, presenter.StrokeContainer.GetStrokes().Count, "A stroke added before loading should still be in the OS stroke container.");

                // The presenter still reports the configuration set before loading. (These getters return the values
                // the presenter keeps; their effect on input is verified by the interaction tests.)
                Verify.IsFalse(presenter.IsInputEnabled, "IsInputEnabled set before loading should still be reported.");
                Verify.AreEqual(InkHighContrastAdjustment.UseOriginalColors, presenter.HighContrastAdjustment, "HighContrastAdjustment set before loading should still be reported.");
                VerifyInputConfiguration(presenter.InputConfiguration, true, false, "set before loading");
                Verify.AreEqual(InkInputRightDragAction.AllowProcessing, presenter.InputProcessingConfiguration.RightDragAction, "RightDragAction set before loading should still be reported.");

                presenter.IsInputEnabled = true;
                Verify.IsTrue(presenter.IsInputEnabled, "IsInputEnabled should be settable on a loaded canvas.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }
        [TestMethod]
        public void CopyDefaultDrawingAttributesReturnsIndependentCopyOfUpdatedDefaults()
        {
            RunOnUIThread.Execute(() =>
            {
                var canvas = new InkCanvas();
                var untouchedCanvas = new InkCanvas();
                var presenter = canvas.InkPresenter;
                var untouched = untouchedCanvas.InkPresenter;

                // The OS presenter's defaults: black, 2x2 circle, fitted to curve, pressure honored.
                var defaults = presenter.CopyDefaultDrawingAttributes();
                Verify.IsNotNull(defaults, "CopyDefaultDrawingAttributes should return attributes.");
                Verify.AreEqual(Color.FromArgb(255, 0, 0, 0), defaults.Color, "The default color should be black.");
                Verify.AreEqual(new Size(2, 2), defaults.Size, "The default size should be 2x2.");
                Verify.AreEqual(WinInk.PenTipShape.Circle, defaults.PenTip, "The default pen tip should be a circle.");
                Verify.IsTrue(defaults.FitToCurve, "FitToCurve should default to true.");
                Verify.IsFalse(defaults.IgnorePressure, "IgnorePressure should default to false.");
                Verify.IsFalse(defaults.DrawAsHighlighter, "DrawAsHighlighter should default to false.");
                Verify.IsTrue(defaults.PenTipTransform.IsIdentity, "PenTipTransform should default to identity.");
                Verify.AreEqual(WinInk.InkDrawingAttributesKind.Default, defaults.Kind, "The default attributes should be of the Default kind.");

                // Every settable field differs from the default, so a field that is not copied is detected.
                var custom = new WinInk.InkDrawingAttributes
                {
                    Color = Color.FromArgb(255, 10, 120, 200),
                    Size = new Size(7, 11),
                    PenTip = WinInk.PenTipShape.Rectangle,
                    IgnorePressure = true,
                    FitToCurve = false,
                    PenTipTransform = Matrix3x2.CreateRotation(0.5f),
                    DrawAsHighlighter = true,
                };
                presenter.UpdateDefaultDrawingAttributes(custom);

                var copy = presenter.CopyDefaultDrawingAttributes();
                Verify.IsNotNull(copy, "CopyDefaultDrawingAttributes should return attributes after an update.");
                Verify.AreNotSame(custom, copy, "CopyDefaultDrawingAttributes should return a copy, not the object passed to UpdateDefaultDrawingAttributes.");
                VerifyDrawingAttributes(custom, copy, "the copy after UpdateDefaultDrawingAttributes");

                // Changing the returned copy must not change the presenter's defaults.
                copy.Color = Color.FromArgb(255, 0, 255, 0);
                copy.Size = new Size(30, 30);
                copy.PenTip = WinInk.PenTipShape.Circle;
                var secondCopy = presenter.CopyDefaultDrawingAttributes();
                Verify.AreNotSame(copy, secondCopy, "Each call should return a new copy.");
                VerifyDrawingAttributes(custom, secondCopy, "a second copy after mutating the first one");

                // The copy is of the presenter's whole current defaults, not only the basic fields: pencil attributes keep
                // their kind, pencil opacity and IgnoreTilt.
                var pencil = WinInk.InkDrawingAttributes.CreateForPencil();
                pencil.Color = Color.FromArgb(255, 90, 40, 160);
                pencil.Size = new Size(5, 5);
                pencil.PencilProperties.Opacity = 0.5;
                pencil.IgnoreTilt = true;
                presenter.UpdateDefaultDrawingAttributes(pencil);

                var pencilCopy = presenter.CopyDefaultDrawingAttributes();
                Verify.IsNotNull(pencilCopy, "CopyDefaultDrawingAttributes should return attributes after a pencil update.");
                Verify.AreEqual(WinInk.InkDrawingAttributesKind.Pencil, pencilCopy.Kind, "The copy of pencil defaults should be a pencil.");
                Verify.IsNotNull(pencilCopy.PencilProperties, "The copy of pencil defaults should have pencil properties.");
                VerifyClose(0.5, pencilCopy.PencilProperties.Opacity, 0.001, "The copy should keep the pencil opacity.");
                Verify.IsTrue(pencilCopy.IgnoreTilt, "The copy should keep IgnoreTilt.");
                Verify.AreEqual(Color.FromArgb(255, 90, 40, 160), pencilCopy.Color, "The copy should keep the pencil color.");
                Verify.AreEqual(new Size(5, 5), pencilCopy.Size, "The copy should keep the pencil size.");

                // Another presenter keeps the OS defaults.
                var otherDefaults = untouched.CopyDefaultDrawingAttributes();
                Verify.AreEqual(Color.FromArgb(255, 0, 0, 0), otherDefaults.Color, "Another presenter should keep the default color.");
                Verify.AreEqual(new Size(2, 2), otherDefaults.Size, "Another presenter should keep the default size.");
                Verify.AreEqual(WinInk.PenTipShape.Circle, otherDefaults.PenTip, "Another presenter should keep the default pen tip.");
                GC.KeepAlive(canvas);
                GC.KeepAlive(untouchedCanvas);
            });
        }

        [TestMethod]
        public void StrokeContainerAddGetAndClearStrokes()
        {
            RunOnUIThread.Execute(() =>
            {
                // The container holds only a weak reference to its presenter, so keep the canvas (and its presenter)
                // alive until the last container call.
                var canvas = new InkCanvas { Width = 400, Height = 300 };
                var container = canvas.InkPresenter.StrokeContainer;

                Verify.AreEqual(0, container.GetStrokes().Count, "A new container should have no strokes.");
                VerifyEmptyRect(container.BoundingRect, "BoundingRect of an empty container");

                var first = CreateStroke(50, 50, 150, 50);
                container.AddStroke(first);

                var afterOne = container.GetStrokes();
                Verify.AreEqual(1, afterOne.Count, "AddStroke should add one stroke.");
                Verify.AreEqual(first.Id, afterOne[0].Id, "GetStrokes should return the added stroke.");
                VerifyRect(first.BoundingRect, container.BoundingRect, 0.01, "BoundingRect with one stroke");

                var byId = container.GetStrokeById(first.Id);
                Verify.IsNotNull(byId, "GetStrokeById should find the added stroke.");
                Verify.AreEqual(first.Id, byId.Id, "GetStrokeById should return the stroke with that id.");
                VerifyRect(first.BoundingRect, byId.BoundingRect, 0.01, "Bounds of the stroke found by id");

                var second = CreateStroke(50, 150, 150, 150);
                var third = CreateStroke(250, 50, 250, 250);
                container.AddStrokes(new List<WinInk.InkStroke> { second, third });

                var afterThree = container.GetStrokes();
                Verify.AreEqual(3, afterThree.Count, "AddStrokes should add both strokes.");
                var ids = afterThree.Select(s => s.Id).OrderBy(id => id).ToArray();
                var expectedIds = new[] { first.Id, second.Id, third.Id }.OrderBy(id => id).ToArray();
                Verify.AreEqual(string.Join(",", expectedIds), string.Join(",", ids), "GetStrokes should return exactly the added strokes.");
                Verify.AreEqual(1, afterOne.Count, "A view returned earlier by GetStrokes should be a snapshot.");
                VerifyRect(Union(first.BoundingRect, second.BoundingRect, third.BoundingRect), container.BoundingRect, 0.01, "BoundingRect with three strokes");

                // An empty collection and a null collection add nothing.
                container.AddStrokes(new List<WinInk.InkStroke>());
                Verify.AreEqual(3, container.GetStrokes().Count, "AddStrokes with an empty collection should add nothing.");
                container.AddStrokes(null);
                Verify.AreEqual(3, container.GetStrokes().Count, "AddStrokes(null) should add nothing.");

                // An id that is not in the container is not an error: the lookup returns null.
                uint unknownId = expectedIds.Max() + 1000;
                WinInk.InkStroke unknown = null;
                Verify.AreEqual(0, CaptureHResult(() => unknown = container.GetStrokeById(unknownId)), "GetStrokeById for an unknown id should not fail.");
                Verify.IsNull(unknown, "GetStrokeById for an id that is not in the container should return null.");
                Verify.AreEqual(3, container.GetStrokes().Count, "A lookup of an unknown id should not change the container.");

                container.Clear();
                Verify.AreEqual(0, container.GetStrokes().Count, "Clear should remove every stroke.");
                VerifyEmptyRect(container.BoundingRect, "BoundingRect after Clear");
                Verify.AreEqual(3, afterThree.Count, "A view returned earlier by GetStrokes should not change on Clear.");

                container.Clear();
                Verify.AreEqual(0, container.GetStrokes().Count, "Clear on an empty container should leave it empty.");
                GC.KeepAlive(canvas);
            });
        }

        [TestMethod]
        public void StrokeContainerSelectMoveAndDeleteStrokes()
        {
            RunOnUIThread.Execute(() =>
            {
                // The container holds only a weak reference to its presenter, so keep the canvas (and its presenter)
                // alive until the last container call.
                var canvas = new InkCanvas { Width = 400, Height = 300 };
                var container = canvas.InkPresenter.StrokeContainer;
                var top = CreateStroke(50, 50, 150, 50);
                var bottom = CreateStroke(50, 200, 150, 200);
                container.AddStrokes(new List<WinInk.InkStroke> { top, bottom });

                var strokes = container.GetStrokes();
                var a = strokes.Single(s => s.Id == top.Id);
                var b = strokes.Single(s => s.Id == bottom.Id);
                var aRect = a.BoundingRect;
                var bRect = b.BoundingRect;
                Verify.IsFalse(a.Selected || b.Selected, "No stroke should be selected initially.");

                // A line that crosses nothing selects nothing.
                var miss = container.SelectWithLine(new Point(300, 0), new Point(300, 290));
                VerifyEmptyRect(miss, "SelectWithLine rect for a line that crosses no stroke");
                Verify.IsFalse(a.Selected || b.Selected, "A line that crosses no stroke should select nothing.");

                // A line that crosses only the top stroke selects exactly that stroke.
                var selected = container.SelectWithLine(new Point(100, 0), new Point(100, 100));
                VerifyRect(aRect, selected, 0.01, "SelectWithLine rect");
                Verify.IsTrue(a.Selected, "The crossed stroke should be selected.");
                Verify.IsFalse(b.Selected, "A stroke the line does not cross should not be selected.");

                // Moving the selection translates exactly the selected stroke.
                var moved = container.MoveSelected(new Point(30, 70));
                Log.Comment("MoveSelected returned " + RectToString(moved));
                VerifyClose(aRect.Width, moved.Width, 0.01, "MoveSelected should report the selection's width.");
                VerifyClose(aRect.Height, moved.Height, 0.01, "MoveSelected should report the selection's height.");
                var movedRect = new Rect((float)(aRect.X + 30), (float)(aRect.Y + 70), (float)aRect.Width, (float)aRect.Height);
                VerifyRect(movedRect, a.BoundingRect, 0.01, "Bounds of the moved stroke");
                VerifyRect(bRect, b.BoundingRect, 0.01, "Bounds of the stroke that was not selected");
                VerifyRect(Union(movedRect, bRect), container.BoundingRect, 0.01, "BoundingRect after MoveSelected");

                // Deleting the selection removes only the selected stroke.
                var deleted = container.DeleteSelected();
                VerifyRect(movedRect, deleted, 0.01, "DeleteSelected rect");
                var remaining = container.GetStrokes();
                Verify.AreEqual(1, remaining.Count, "DeleteSelected should remove only the selected stroke.");
                Verify.AreEqual(b.Id, remaining[0].Id, "The unselected stroke should remain.");
                VerifyRect(bRect, container.BoundingRect, 0.01, "BoundingRect after DeleteSelected");

                var nothingDeleted = container.DeleteSelected();
                VerifyEmptyRect(nothingDeleted, "DeleteSelected rect with nothing selected");
                Verify.AreEqual(1, container.GetStrokes().Count, "DeleteSelected with nothing selected should not remove strokes.");

                // A lasso around an empty area selects nothing.
                var lassoMiss = container.SelectWithPolyLine(new List<Point> { new Point(250, 150), new Point(380, 150), new Point(380, 280), new Point(250, 280) });
                VerifyEmptyRect(lassoMiss, "SelectWithPolyLine rect around an empty area");
                Verify.IsFalse(b.Selected, "A lasso around an empty area should not select the stroke.");

                // A lasso around the remaining stroke selects it.
                var lasso = container.SelectWithPolyLine(new List<Point>
                {
                    new Point((float)(bRect.Left - 10), (float)(bRect.Top - 10)),
                    new Point((float)(bRect.Right + 10), (float)(bRect.Top - 10)),
                    new Point((float)(bRect.Right + 10), (float)(bRect.Bottom + 10)),
                    new Point((float)(bRect.Left - 10), (float)(bRect.Bottom + 10)),
                });
                VerifyRect(bRect, lasso, 0.01, "SelectWithPolyLine rect around the stroke");
                Verify.IsTrue(b.Selected, "A lasso around the stroke should select it.");
                GC.KeepAlive(canvas);
            });
        }

        [TestMethod]
        public void StrokeContainerSaveAndLoadRoundTripsStrokes()
        {
            InkStrokeContainer source = null;
            InkStrokeContainer target = null;
            InkCanvas sourceCanvas = null;
            InkCanvas targetCanvas = null;
            Rect sourceRect = new Rect();
            var defaultStream = new InMemoryRandomAccessStream();
            var isfStream = new InMemoryRandomAccessStream();
            var gifStream = new InMemoryRandomAccessStream();
            IAsyncAction saveDefault = null;
            IAsyncAction saveIsf = null;
            IAsyncAction saveGif = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    sourceCanvas = new InkCanvas();
                    targetCanvas = new InkCanvas();
                    source = sourceCanvas.InkPresenter.StrokeContainer;
                    target = targetCanvas.InkPresenter.StrokeContainer;
                    source.AddStrokes(new List<WinInk.InkStroke> { CreateStroke(40, 60, 200, 60), CreateStroke(80, 100, 80, 220) });
                    Verify.AreEqual(2, source.GetStrokes().Count, "The source container should hold two strokes.");
                    sourceRect = source.BoundingRect;

                    saveDefault = source.SaveAsync(defaultStream);
                    saveIsf = source.SaveAsync(isfStream, WinInk.InkPersistenceFormat.Isf);
                    saveGif = source.SaveAsync(gifStream, WinInk.InkPersistenceFormat.GifWithEmbeddedIsf);
                });

                // The saves complete off the UI thread; wait for them here, not on the UI thread.
                WaitForAction(saveDefault, "SaveAsync(stream)");
                WaitForAction(saveIsf, "SaveAsync(stream, Isf)");
                WaitForAction(saveGif, "SaveAsync(stream, GifWithEmbeddedIsf)");

                var defaultBytes = ReadAllBytes(defaultStream);
                var isfBytes = ReadAllBytes(isfStream);
                var gifBytes = ReadAllBytes(gifStream);
                Log.Comment(string.Format(CultureInfo.InvariantCulture, "Saved sizes: default {0}, isf {1}, gif {2}", defaultBytes.Length, isfBytes.Length, gifBytes.Length));

                Verify.IsTrue(HasGifHeader(defaultBytes), "SaveAsync(stream) should write GIF with embedded ISF (the default format).");
                Verify.IsTrue(HasGifHeader(gifBytes), "SaveAsync(stream, GifWithEmbeddedIsf) should write a GIF.");
                Verify.IsGreaterThan(isfBytes.Length, 0, "SaveAsync(stream, Isf) should write data.");
                Verify.IsFalse(HasGifHeader(isfBytes), "SaveAsync(stream, Isf) should write raw ISF, not a GIF.");
                Verify.IsLessThan(isfBytes.Length, gifBytes.Length, "Raw ISF should be smaller than the same ink embedded in a GIF.");

                IAsyncAction load = null;
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, target.GetStrokes().Count, "The target container should start empty.");
                    load = target.LoadAsync(isfStream.GetInputStreamAt(0));
                });
                WaitForAction(load, "LoadAsync(isf)");

                RunOnUIThread.Execute(() =>
                {
                    var loaded = target.GetStrokes();
                    Verify.AreEqual(2, loaded.Count, "LoadAsync should load both saved strokes.");
                    VerifyRect(sourceRect, target.BoundingRect, 1.0, "BoundingRect of the loaded strokes");
                    foreach (var stroke in loaded)
                    {
                        Verify.AreEqual(StrokeColor, stroke.DrawingAttributes.Color, "A loaded stroke should keep its color.");
                    }
                    Verify.AreEqual(2, source.GetStrokes().Count, "Saving should not change the source container.");
                });

                // The containers hold only weak references to their presenters; the canvases own them.
                GC.KeepAlive(sourceCanvas);
                GC.KeepAlive(targetCanvas);
            }
            finally
            {
                defaultStream.Dispose();
                isfStream.Dispose();
                gifStream.Dispose();
            }
        }

        [TestMethod]
        public void StrokeContainerCopiesAndPastesSelectionThroughClipboard()
        {
            RunOnUIThread.Execute(() =>
            {
                // The container holds only a weak reference to its presenter, so keep the canvas (and its presenter)
                // alive until the last container call.
                var canvas = new InkCanvas { Width = 400, Height = 300 };
                var container = canvas.InkPresenter.StrokeContainer;
                var original = CreateStroke(50, 50, 150, 50);
                container.AddStroke(original);
                var originalRect = container.GetStrokes()[0].BoundingRect;

                try
                {
                    // An empty clipboard holds no ink, so nothing can be pasted. (The Win32 clipboard is used because the
                    // WinRT Clipboard needs an OLE-initialized calling thread, which this test host's UI thread is not:
                    // Clipboard.SetContent fails with CO_E_NOTINITIALIZED here.)
                    Verify.IsTrue(TryEmptyClipboardWithRetry(), "The clipboard should be emptied before the test.");
                    Verify.IsFalse(RetryWhileClipboardBusy(() => container.CanPasteFromClipboard()), "CanPasteFromClipboard should be false when the clipboard is empty.");

                    var selected = container.SelectWithLine(new Point(100, 0), new Point(100, 100));
                    VerifyRect(originalRect, selected, 0.01, "Selection before copying");
                    RetryWhileClipboardBusy(() => { container.CopySelectedToClipboard(); return true; });
                    Verify.IsTrue(RetryWhileClipboardBusy(() => container.CanPasteFromClipboard()), "CanPasteFromClipboard should be true after CopySelectedToClipboard.");
                    Verify.AreEqual(1, container.GetStrokes().Count, "Copying should not change the container.");

                    var position = new Point(200, 180);
                    var pasted = RetryWhileClipboardBusy(() => container.PasteFromClipboard(position));
                    Log.Comment("PasteFromClipboard returned " + RectToString(pasted));

                    var strokes = container.GetStrokes();
                    Verify.AreEqual(2, strokes.Count, "PasteFromClipboard should add the copied stroke.");
                    var pastedStroke = strokes.Single(s => s.Id != original.Id);
                    var pastedRect = pastedStroke.BoundingRect;
                    Log.Comment("Pasted stroke bounds " + RectToString(pastedRect));
                    VerifyClose(originalRect.Width, pastedRect.Width, 1.0, "The pasted stroke should have the copied stroke's width.");
                    VerifyClose(originalRect.Height, pastedRect.Height, 1.0, "The pasted stroke should have the copied stroke's height.");
                    VerifyClose(position.X, pastedRect.X, 3.0, "The pasted stroke should start at the paste position (x).");
                    VerifyClose(position.Y, pastedRect.Y, 3.0, "The pasted stroke should start at the paste position (y).");
                    Verify.IsTrue(Contains(pasted, pastedRect, 1.0), "The rect returned by PasteFromClipboard should cover the pasted stroke.");
                    VerifyRect(originalRect, strokes.Single(s => s.Id == original.Id).BoundingRect, 0.01, "Bounds of the original stroke after pasting");
                }
                finally
                {
                    // Cleanup only: a failure here is logged, never turned into an exception that hides the test result.
                    if (!TryEmptyClipboardWithRetry())
                    {
                        Log.Warning("The clipboard could not be emptied after the test.");
                    }
                }

                GC.KeepAlive(canvas);
            });
        }

        [TestMethod]
        public void ActivateCustomDryingReturnsSingleSynchronizerAndDisablesStrokeContainer()
        {
            InkCanvas canvas = null;
            InkPresenter presenter = null;
            InkStrokeContainer container = null;
            IAsyncAction save = null;
            var stream = new InMemoryRandomAccessStream();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    // Not in the tree: the OS presenter exists but has never been sized, so custom drying is allowed.
                    // The canvas and presenter are kept outside the lambda: the container only holds a weak reference to
                    // the presenter, and SaveAsync below completes after this lambda returns.
                    canvas = new InkCanvas { Width = 400, Height = 300 };
                    presenter = canvas.InkPresenter;
                    InkSynchronizer synchronizer = null;
                    Verify.AreEqual(0, CaptureHResult(() => synchronizer = presenter.ActivateCustomDrying()), "ActivateCustomDrying should succeed before the canvas is sized.");
                    Verify.IsNotNull(synchronizer, "ActivateCustomDrying should return a synchronizer.");
                    Verify.AreSame(synchronizer, presenter.ActivateCustomDrying(), "ActivateCustomDrying should return the same synchronizer on every call.");

                    // With nothing collected there is nothing to dry: the OS synchronizer rejects BeginDry (E_UNEXPECTED,
                    // observed on the VM), and EndDry without a successful BeginDry (E_ILLEGAL_METHOD_CALL). The proxy
                    // rethrows the ink-thread error at the caller instead of returning an empty result.
                    Verify.AreEqual(E_UNEXPECTED, CaptureHResult(() => synchronizer.BeginDry()), "BeginDry with nothing collected should fail with E_UNEXPECTED.");
                    Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => synchronizer.EndDry()), "EndDry without a successful BeginDry should fail with E_ILLEGAL_METHOD_CALL.");

                    // While custom drying is active the app owns dry ink and the OS has no stroke container:
                    // synchronous container calls report E_ILLEGAL_METHOD_CALL ...
                    container = presenter.StrokeContainer;
                    Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => container.GetStrokes()), "GetStrokes should fail while custom drying is active.");
                    Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => { var r = container.BoundingRect; }), "BoundingRect should fail while custom drying is active.");
                    Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => container.SelectWithLine(new Point(0, 0), new Point(100, 100))), "SelectWithLine should fail while custom drying is active.");
                    Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => container.GetStrokeById(1)), "GetStrokeById should fail while custom drying is active.");
                    Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => container.CanPasteFromClipboard()), "CanPasteFromClipboard should fail while custom drying is active.");

                    // (Fire-and-forget Clear/AddStroke are not called here: their ink-thread failure is not returned to the
                    // caller but reported as an unhandled error, which terminates the app.)

                    // The failed synchronous calls do not stop the ink thread: later calls are still served.
                    Verify.IsNotNull(presenter.CopyDefaultDrawingAttributes(), "The presenter should keep serving calls after failed synchronous calls.");
                    Verify.AreSame(synchronizer, presenter.ActivateCustomDrying(), "The synchronizer should stay the same after failed calls.");

                    // A presenter without custom drying keeps a working container.
                    var normalCanvas = new InkCanvas();
                    var normal = normalCanvas.InkPresenter.StrokeContainer;
                    Verify.AreEqual(0, normal.GetStrokes().Count, "A presenter without custom drying should keep a working StrokeContainer.");
                    GC.KeepAlive(normalCanvas);

                    save = container.SaveAsync(stream);
                });

                int saveHr = 0;
                try
                {
                    Verify.IsTrue(save.AsTask().Wait(AsyncTimeout), "SaveAsync should complete.");
                }
                catch (AggregateException e)
                {
                    saveHr = e.InnerException.HResult;
                }
                Verify.AreEqual(E_ILLEGAL_METHOD_CALL, saveHr, "SaveAsync should fail with E_ILLEGAL_METHOD_CALL while custom drying is active.");
                GC.KeepAlive(presenter);
                GC.KeepAlive(canvas);
            }
            finally
            {
                stream.Dispose();
            }
        }

        [TestMethod]
        public void ActivateCustomDryingAfterCanvasIsSizedThrowsIllegalMethodCall()
        {
            InkCanvas canvas = null;
            RunOnUIThread.Execute(() =>
            {
                canvas = new InkCanvas { Width = 400, Height = 300 };
                Content = canvas;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var presenter = canvas.InkPresenter;
                Verify.IsGreaterThan(canvas.ActualWidth, 0.0, "The canvas should have been sized.");

                // Loading sized the OS presenter (queued before this call), so the OS rejects custom drying.
                InkSynchronizer synchronizer = null;
                Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => synchronizer = presenter.ActivateCustomDrying()), "ActivateCustomDrying should fail once the canvas was sized.");
                Verify.IsNull(synchronizer, "A failed ActivateCustomDrying should not return a synchronizer.");

                // The failure is not cached as a synchronizer: a retry reaches the OS again and fails again.
                Verify.AreEqual(E_ILLEGAL_METHOD_CALL, CaptureHResult(() => synchronizer = presenter.ActivateCustomDrying()), "A second ActivateCustomDrying should fail the same way.");
                Verify.IsNull(synchronizer, "A failed retry should not return a synchronizer.");

                // Normal (presenter-owned) drying is still in effect.
                var container = presenter.StrokeContainer;
                container.AddStroke(CreateStroke(50, 50, 150, 50));
                Verify.AreEqual(1, container.GetStrokes().Count, "The stroke container should keep working after a rejected ActivateCustomDrying.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void InkCanvasAutomationPeerAppliesClipTransform()
        {
            RunOnUIThread.Execute(() =>
            {
                var unclipped = new InkCanvas { Width = 400, Height = 300 };
                Content = unclipped;
                Content.UpdateLayout();
                var full = FrameworkElementAutomationPeer.CreatePeerForElement(unclipped).GetBoundingRectangle();
                Verify.IsGreaterThan((double)full.Width, 0.0, "The unclipped canvas should report bounds.");

                // Physical pixels per DIP, so the expectations do not depend on the display scale.
                double scale = full.Width / 400.0;
                Log.Comment("Unclipped bounds " + RectToString(full) + ", scale " + scale.ToString(CultureInfo.InvariantCulture));

                // The clip's own transform is applied before intersecting: a translated clip moves the bounds.
                var translated = new InkCanvas
                {
                    Width = 400,
                    Height = 300,
                    Clip = new RectangleGeometry
                    {
                        Rect = new Rect(0, 0, 200, 150),
                        Transform = new TranslateTransform { X = 100, Y = 50 },
                    },
                };
                Content = translated;
                Content.UpdateLayout();
                var translatedPeer = FrameworkElementAutomationPeer.CreatePeerForElement(translated);
                var translatedBounds = translatedPeer.GetBoundingRectangle();
                Log.Comment("Translated clip bounds " + RectToString(translatedBounds));
                VerifyRect(new Rect((float)(full.X + 100 * scale), (float)(full.Y + 50 * scale), (float)(200 * scale), (float)(150 * scale)), translatedBounds, 1.5, "Bounds with a translated clip");
                Verify.IsFalse(translatedPeer.IsOffscreen(), "A canvas with a partial clip should not be offscreen.");

                // A scaled clip shrinks the bounds around the clip origin.
                var scaled = new InkCanvas
                {
                    Width = 400,
                    Height = 300,
                    Clip = new RectangleGeometry
                    {
                        Rect = new Rect(0, 0, 200, 150),
                        Transform = new ScaleTransform { ScaleX = 0.5, ScaleY = 0.5 },
                    },
                };
                Content = scaled;
                Content.UpdateLayout();
                var scaledBounds = FrameworkElementAutomationPeer.CreatePeerForElement(scaled).GetBoundingRectangle();
                Log.Comment("Scaled clip bounds " + RectToString(scaledBounds));
                VerifyRect(new Rect((float)full.X, (float)full.Y, (float)(100 * scale), (float)(75 * scale)), scaledBounds, 1.5, "Bounds with a scaled clip");

                // A transform that moves the whole clip away from the canvas leaves nothing visible.
                var movedAway = new InkCanvas
                {
                    Width = 400,
                    Height = 300,
                    Clip = new RectangleGeometry
                    {
                        Rect = new Rect(0, 0, 200, 150),
                        Transform = new TranslateTransform { X = 500, Y = 0 },
                    },
                };
                Content = movedAway;
                Content.UpdateLayout();
                var movedAwayPeer = FrameworkElementAutomationPeer.CreatePeerForElement(movedAway);
                VerifyZeroRect(movedAwayPeer.GetBoundingRectangle(), "Bounds with a clip translated off the canvas");
                Verify.IsTrue(movedAwayPeer.IsOffscreen(), "A canvas whose clip was translated off it should be offscreen.");

                Content = null;
            });
        }

        [TestMethod]
        public void InkCanvasAutomationPeerReportsEmptyBoundsForZeroSizeAndCollapsedAncestor()
        {
            RunOnUIThread.Execute(() =>
            {
                // Visible, but no width or no height.
                foreach (var size in new[] { new Size(0, 300), new Size(400, 0) })
                {
                    var empty = new InkCanvas { Width = size.Width, Height = size.Height };
                    Content = empty;
                    Content.UpdateLayout();
                    var emptyPeer = FrameworkElementAutomationPeer.CreatePeerForElement(empty);
                    Verify.IsNotNull(emptyPeer, "InkCanvas should create an automation peer.");
                    VerifyZeroRect(emptyPeer.GetBoundingRectangle(), "Bounds of a " + size.Width + "x" + size.Height + " canvas");
                    Verify.IsTrue(emptyPeer.IsOffscreen(), "A " + size.Width + "x" + size.Height + " canvas should be offscreen.");
                }

                // The canvas stays Visible but an ancestor is collapsed.
                var canvas = new InkCanvas { Width = 400, Height = 300 };
                var host = new Grid();
                host.Children.Add(canvas);
                Content = host;
                Content.UpdateLayout();

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(canvas);
                Verify.IsNotNull(peer, "InkCanvas should create an automation peer.");
                var visibleBounds = peer.GetBoundingRectangle();
                Verify.IsGreaterThan((double)visibleBounds.Width, 0.0, "The canvas should report bounds while its ancestor is visible.");
                Verify.IsFalse(peer.IsOffscreen(), "The canvas should not be offscreen while its ancestor is visible.");

                host.Visibility = Visibility.Collapsed;
                Content.UpdateLayout();
                Log.Comment("Canvas ActualWidth with collapsed ancestor: " + canvas.ActualWidth.ToString(CultureInfo.InvariantCulture));
                Verify.AreEqual(Visibility.Visible, canvas.Visibility, "The canvas itself should still be Visible.");
                VerifyZeroRect(peer.GetBoundingRectangle(), "Bounds with a collapsed ancestor");
                Verify.IsTrue(peer.IsOffscreen(), "A canvas under a collapsed ancestor should be offscreen.");

                host.Visibility = Visibility.Visible;
                Content.UpdateLayout();
                VerifyRect(visibleBounds, peer.GetBoundingRectangle(), 0.5, "Bounds after the ancestor is visible again");
                Verify.IsFalse(peer.IsOffscreen(), "The canvas should not be offscreen once its ancestor is visible again.");

                Content = null;
            });
        }

        // Unlike InkCanvasTests.InkCanvasAutomationPeerReportsOffscreen (a canvas pushed out of a clipping content
        // host), a popup has no clipping or scrolling ancestor, so only the XamlRoot bounds can exclude the canvas.
        // The same canvas is first checked inside the root (non-zero bounds, on screen) and then outside it (a zero
        // rect and offscreen), so the result is attributable to the root intersection alone.
        [TestMethod]
        public void InkCanvasAutomationPeerReportsOffscreenForPopupOutsideRoot()
        {
            RunOnUIThread.Execute(() =>
            {
                var canvas = new InkCanvas { Width = 400, Height = 300 };
                var popup = new Popup { Child = canvas };
                Content = popup;
                Content.UpdateLayout();

                try
                {
                    popup.IsOpen = true;
                    Content.UpdateLayout();

                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(canvas);
                    Verify.IsNotNull(peer, "InkCanvas should create an automation peer.");
                    var inside = peer.GetBoundingRectangle();
                    Log.Comment("Popup canvas bounds inside the root " + RectToString(inside));
                    Verify.IsGreaterThan((double)inside.Width, 0.0, "A canvas in an open popup inside the root should report bounds.");
                    Verify.IsFalse(peer.IsOffscreen(), "A canvas in an open popup inside the root should not be offscreen.");

                    // A popup has no clipping ancestor, so only the XamlRoot bounds exclude it.
                    popup.HorizontalOffset = 20000;
                    popup.VerticalOffset = 20000;
                    Content.UpdateLayout();
                    VerifyZeroRect(peer.GetBoundingRectangle(), "Bounds of a canvas in a popup outside the root");
                    Verify.IsTrue(peer.IsOffscreen(), "A canvas in a popup outside the root should be offscreen.");
                }
                finally
                {
                    popup.IsOpen = false;
                    Content = null;
                }
            });
        }

        private static WinInk.InkStroke CreateStroke(double x1, double y1, double x2, double y2)
        {
            var builder = new WinInk.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(new WinInk.InkDrawingAttributes
            {
                Color = StrokeColor,
                Size = new Size(4, 4),
                FitToCurve = false,
                IgnorePressure = true,
            });

            var points = new List<Point>();
            for (int i = 0; i <= 10; i++)
            {
                points.Add(new Point((float)(x1 + (x2 - x1) * i / 10), (float)(y1 + (y2 - y1) * i / 10)));
            }
            return builder.CreateStroke(points);
        }

        // CLIPBRD_E_CANT_OPEN: another process holds the machine-wide clipboard open.
        private const int CLIPBRD_E_CANT_OPEN = unchecked((int)0x800401D0);
        private const int ClipboardAttempts = 10;

        [DllImport("user32.dll", SetLastError = true)]
        private static extern bool OpenClipboard(IntPtr newOwner);

        [DllImport("user32.dll", SetLastError = true)]
        private static extern bool EmptyClipboard();

        [DllImport("user32.dll", SetLastError = true)]
        private static extern bool CloseClipboard();

        // The clipboard is shared by every process on the machine, so another process can hold it open for a moment.
        // Retry a bounded number of times rather than failing on that contention. Returns whether the clipboard was
        // emptied; never throws, so it is safe in cleanup.
        private static bool TryEmptyClipboardWithRetry()
        {
            for (int attempt = 1; attempt <= ClipboardAttempts; attempt++)
            {
                if (OpenClipboard(IntPtr.Zero))
                {
                    try
                    {
                        if (EmptyClipboard())
                        {
                            return true;
                        }
                        Log.Comment("EmptyClipboard failed (Win32 error " + Marshal.GetLastWin32Error().ToString(CultureInfo.InvariantCulture) + ").");
                        return false;
                    }
                    finally
                    {
                        CloseClipboard();
                    }
                }
                Log.Comment("OpenClipboard failed (Win32 error " + Marshal.GetLastWin32Error().ToString(CultureInfo.InvariantCulture) + "), attempt " + attempt.ToString(CultureInfo.InvariantCulture));
                Task.Delay(100).Wait();
            }
            Log.Comment("The clipboard could not be opened after " + ClipboardAttempts.ToString(CultureInfo.InvariantCulture) + " attempts.");
            return false;
        }

        private static T RetryWhileClipboardBusy<T>(Func<T> clipboardCall)
        {
            for (int attempt = 1; ; attempt++)
            {
                try
                {
                    return clipboardCall();
                }
                catch (Exception e) when (e.HResult == CLIPBRD_E_CANT_OPEN && attempt < ClipboardAttempts)
                {
                    Log.Comment("The clipboard is busy (CLIPBRD_E_CANT_OPEN), attempt " + attempt.ToString(CultureInfo.InvariantCulture));
                    Task.Delay(100).Wait();
                }
            }
        }

        private static int CaptureHResult(Action action)
        {
            try
            {
                action();
                return 0;
            }
            catch (Exception e)
            {
                Log.Comment("Caught " + e.GetType().Name + " (0x" + e.HResult.ToString("X8", CultureInfo.InvariantCulture) + "): " + e.Message);
                return e.HResult;
            }
        }

        private static void WaitForAction(IAsyncAction action, string what)
        {
            Verify.IsNotNull(action, what + " should have started.");
            Verify.IsTrue(action.AsTask().Wait(AsyncTimeout), what + " should complete within the timeout.");
        }

        private static byte[] ReadAllBytes(InMemoryRandomAccessStream stream)
        {
            uint size = (uint)stream.Size;
            var bytes = new byte[size];
            using (var input = stream.GetInputStreamAt(0))
            using (var reader = new DataReader(input))
            {
                Verify.IsTrue(reader.LoadAsync(size).AsTask().Wait(AsyncTimeout), "Reading the saved stream should complete.");
                reader.ReadBytes(bytes);
            }
            return bytes;
        }

        private static bool HasGifHeader(byte[] bytes)
        {
            return bytes.Length >= 4 && bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == '8';
        }

        private static void VerifyInputConfiguration(InkInputConfiguration configuration, bool barrel, bool eraser, string when)
        {
            Verify.AreEqual(barrel, configuration.IsPrimaryBarrelButtonInputEnabled, "IsPrimaryBarrelButtonInputEnabled " + when + ".");
            Verify.AreEqual(eraser, configuration.IsEraserInputEnabled, "IsEraserInputEnabled " + when + ".");
        }

        private static void VerifyDrawingAttributes(WinInk.InkDrawingAttributes expected, WinInk.InkDrawingAttributes actual, string what)
        {
            Verify.AreEqual(expected.Color, actual.Color, "Color of " + what + ".");
            Verify.AreEqual(expected.Size, actual.Size, "Size of " + what + ".");
            Verify.AreEqual(expected.PenTip, actual.PenTip, "PenTip of " + what + ".");
            Verify.AreEqual(expected.IgnorePressure, actual.IgnorePressure, "IgnorePressure of " + what + ".");
            Verify.AreEqual(expected.FitToCurve, actual.FitToCurve, "FitToCurve of " + what + ".");
            Verify.AreEqual(expected.DrawAsHighlighter, actual.DrawAsHighlighter, "DrawAsHighlighter of " + what + ".");
            var e = expected.PenTipTransform;
            var a = actual.PenTipTransform;
            Verify.IsTrue(
                Math.Abs(e.M11 - a.M11) < 1e-4f && Math.Abs(e.M12 - a.M12) < 1e-4f &&
                Math.Abs(e.M21 - a.M21) < 1e-4f && Math.Abs(e.M22 - a.M22) < 1e-4f &&
                Math.Abs(e.M31 - a.M31) < 1e-4f && Math.Abs(e.M32 - a.M32) < 1e-4f,
                "PenTipTransform of " + what + " should be " + e + " but was " + a + ".");
        }

        private static Rect Union(params Rect[] rects)
        {
            double left = rects.Min(r => r.Left);
            double top = rects.Min(r => r.Top);
            double right = rects.Max(r => r.Right);
            double bottom = rects.Max(r => r.Bottom);
            return new Rect((float)left, (float)top, (float)(right - left), (float)(bottom - top));
        }

        private static bool Contains(Rect outer, Rect inner, double tolerance)
        {
            return outer.Left <= inner.Left + tolerance && outer.Top <= inner.Top + tolerance &&
                outer.Right >= inner.Right - tolerance && outer.Bottom >= inner.Bottom - tolerance;
        }

        private static string RectToString(Rect r)
        {
            return string.Format(CultureInfo.InvariantCulture, "({0},{1} {2}x{3})", r.X, r.Y, r.Width, r.Height);
        }

        private static void VerifyClose(double expected, double actual, double tolerance, string what)
        {
            Verify.IsTrue(Math.Abs(expected - actual) <= tolerance, what + " Expected " + expected.ToString(CultureInfo.InvariantCulture) + ", actual " + actual.ToString(CultureInfo.InvariantCulture) + ".");
        }

        private static void VerifyRect(Rect expected, Rect actual, double tolerance, string what)
        {
            Verify.IsTrue(
                Math.Abs(expected.X - actual.X) <= tolerance && Math.Abs(expected.Y - actual.Y) <= tolerance &&
                Math.Abs(expected.Width - actual.Width) <= tolerance && Math.Abs(expected.Height - actual.Height) <= tolerance,
                what + " should be " + RectToString(expected) + " but was " + RectToString(actual) + ".");
        }

        // Empty means no area: either Rect.Empty or a zero-sized rect.
        private static void VerifyEmptyRect(Rect actual, string what)
        {
            Verify.IsTrue(actual.IsEmpty || !(actual.Width > 0) || !(actual.Height > 0), what + " should be empty but was " + RectToString(actual) + ".");
        }

        private static void VerifyZeroRect(Rect actual, string what)
        {
            Verify.AreEqual(0.0, actual.X, what + ": X.");
            Verify.AreEqual(0.0, actual.Y, what + ": Y.");
            Verify.AreEqual(0.0, actual.Width, what + ": Width.");
            Verify.AreEqual(0.0, actual.Height, what + ": Height.");
        }
    }
}
