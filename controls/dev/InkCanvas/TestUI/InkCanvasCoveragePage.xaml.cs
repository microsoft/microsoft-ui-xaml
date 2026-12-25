// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

using CoreInputDeviceTypes = global::Windows.UI.Core.CoreInputDeviceTypes;

namespace MUXControlsTestApp
{
    // Hosts InkCanvas controls for the InkCanvas coverage interaction tests.
    //  * Up to two canvases that use custom drying (created in code, because custom drying has to be activated before a
    //    canvas is first sized). Their StrokesCollected handler brackets BeginDry/EndDry the way an app that renders its
    //    own dry ink does; EndDry is what makes the ink presenter ask its commit scheduler to commit the composition
    //    device. The page can then, once, stall the UI thread, request another dry or release the canvas at a chosen
    //    point of the frame that follows, so the tests can drive the scheduler's slow-frame, newer-request and teardown
    //    paths with real strokes.
    //  * One canvas that dries its own strokes, to ink and erase with the mouse.
    // All state is published as text so the tests read it through UIA.
    [TopLevelTestPage(Name = "InkCanvas Coverage")]
    public sealed partial class InkCanvasCoveragePage : TestPage
    {
        // How long the UI thread is held when the test asks for a stall. It has to exceed the commit scheduler's frame
        // timeout (250 ms) for the timeout to be the thing that ends a wait.
        private const int StallMilliseconds = 600;

        private enum AfterNextDry
        {
            None,
            // Hold the UI thread from a Rendered handler that runs after the scheduler's own, i.e. while the scheduler
            // waits for the compositor to complete its commit.
            StallInRendered,
            // Ask for another dry from a Rendering handler that runs after the scheduler's own.
            SecondDryInRendering,
            // Remove and release the canvas from a Rendered handler that runs after the scheduler's own.
            ReleaseInRendered,
            // Remove and release the canvas from the StrokesCollected handler itself, right after EndDry.
            ReleaseInHandler,
        }

        private sealed class CustomDryCanvas
        {
            public string Label;
            public Border Host;
            public InkCanvas Canvas;
            public InkPresenter Presenter;
            public InkSynchronizer Synchronizer;
            public TypedEventHandler<InkPresenter, InkStrokesCollectedEventArgs> Handler;
            public string Activation = "none";
            public string Error = "none";
            public long Collected;
            // StrokesCollected callbacks; a callback can report several strokes when ink collection is delayed.
            public long Batches;
            public long Dried;
            public long EndDryCalls;
            public long ExtraDryCalls;
        }

        private InkCanvas _inkCanvas;
        private InkPresenter _inkPresenter;
        private CustomDryCanvas _canvasA;
        private CustomDryCanvas _canvasB;
        private AfterNextDry _afterNextDry;
        private string _pageError;
        private long _stalled;
        private long _released;
        private long _inkCollected;
        private long _inkCollectedStrokes;
        private long _inkErased;
        private long _inkErasedStrokes;

        public InkCanvasCoveragePage()
        {
            this.InitializeComponent();

            Unloaded += OnPageUnloaded;
            PublishInkStatus();
            PublishReleasedStatus();
        }

        private void OnPageUnloaded(object sender, RoutedEventArgs e)
        {
            if (_inkPresenter != null)
            {
                _inkPresenter.StrokesCollected -= OnInkStrokesCollected;
                _inkPresenter.StrokesErased -= OnInkStrokesErased;
            }
            Detach(_canvasA);
            Detach(_canvasB);
            _canvasA = null;
            _canvasB = null;
            Unloaded -= OnPageUnloaded;
        }

        private void OnAddInkCanvasClick(object sender, RoutedEventArgs e)
        {
            if (_inkCanvas != null)
            {
                return;
            }

            // The host border has a 1 px frame, so a 400x140 canvas fills it exactly.
            _inkCanvas = new InkCanvas { Width = 400, Height = 140 };
            AutomationProperties.SetName(_inkCanvas, "CoverageInkCanvas");
            _inkPresenter = _inkCanvas.InkPresenter;

            // Mouse too, so the tests can ink and erase with injected mouse input.
            _inkPresenter.InputDeviceTypes = CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen;
            _inkPresenter.StrokesCollected += OnInkStrokesCollected;
            _inkPresenter.StrokesErased += OnInkStrokesErased;
            InkHost.Child = _inkCanvas;
        }

        private void OnAddCanvasAClick(object sender, RoutedEventArgs e)
        {
            if (_canvasA == null)
            {
                _canvasA = AddCustomDryCanvas("A", HostA);
                Publish(_canvasA);
            }
        }

        private void OnAddCanvasBClick(object sender, RoutedEventArgs e)
        {
            if (_canvasB == null)
            {
                _canvasB = AddCustomDryCanvas("B", HostB);
                Publish(_canvasB);
            }
        }

        // Removes canvas A from the tree and drops every reference the page holds to it.
        private void OnReleaseCanvasAClick(object sender, RoutedEventArgs e)
        {
            var dry = _canvasA;
            _canvasA = null;
            if (dry != null)
            {
                Detach(dry);
                StatusA.Text = "label=A;released=true";
            }
        }

        private void OnStallInRenderedClick(object sender, RoutedEventArgs e) => _afterNextDry = AfterNextDry.StallInRendered;

        private void OnSecondDryInRenderingClick(object sender, RoutedEventArgs e) => _afterNextDry = AfterNextDry.SecondDryInRendering;

        private void OnReleaseInRenderedClick(object sender, RoutedEventArgs e) => _afterNextDry = AfterNextDry.ReleaseInRendered;

        private void OnReleaseInHandlerClick(object sender, RoutedEventArgs e) => _afterNextDry = AfterNextDry.ReleaseInHandler;

        private void OnModeInkingClick(object sender, RoutedEventArgs e) => SetInkMode(InkInputProcessingMode.Inking);

        private void OnModeErasingClick(object sender, RoutedEventArgs e) => SetInkMode(InkInputProcessingMode.Erasing);

        // The ink canvas is added on request; a mode change before that is a test error that is published, not thrown.
        private void SetInkMode(InkInputProcessingMode mode)
        {
            if (_inkPresenter == null)
            {
                RecordError("SetInkMode", "the ink canvas was not added");
                return;
            }

            try
            {
                _inkPresenter.InputProcessingConfiguration.Mode = mode;
            }
            catch (Exception ex)
            {
                RecordError("SetInkMode", ex);
            }
        }

        private void OnCountStrokesClick(object sender, RoutedEventArgs e)
        {
            if (_inkPresenter == null)
            {
                StrokeCountText.Text = "error=no ink canvas";
                RecordError("CountStrokes", "the ink canvas was not added");
                return;
            }

            try
            {
                StrokeCountText.Text = _inkPresenter.StrokeContainer.GetStrokes().Count.ToString(CultureInfo.InvariantCulture);
            }
            catch (Exception ex)
            {
                StrokeCountText.Text = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }
        }

        // Failures inside callbacks raised by the product (or run from its events) must not escape them. They are
        // published in StatusError (first failure wins) for the tests to assert on.
        private void RecordError(string where, Exception ex) => RecordError(where, "0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture) + " " + ex.GetType().Name);

        private void RecordError(string where, string detail)
        {
            if (_pageError == null)
            {
                _pageError = where + ": " + detail;
                StatusError.Text = _pageError;
            }
        }

        private CustomDryCanvas AddCustomDryCanvas(string label, Border host)
        {
            var dry = new CustomDryCanvas { Label = label, Host = host };

            // The host border has a 1 px frame, so a 340x120 canvas fills it exactly.
            var canvas = new InkCanvas { Width = 340, Height = 120 };
            AutomationProperties.SetName(canvas, "CustomDryInkCanvas" + label);
            var presenter = canvas.InkPresenter;
            presenter.InputDeviceTypes = CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen;

            try
            {
                dry.Synchronizer = presenter.ActivateCustomDrying();
                dry.Activation = "ok";
            }
            catch (Exception ex)
            {
                dry.Activation = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }

            dry.Canvas = canvas;
            dry.Presenter = presenter;
            dry.Handler = (sender, args) => OnCustomDryStrokesCollected(dry, args);
            presenter.StrokesCollected += dry.Handler;
            host.Child = canvas;
            return dry;
        }

        // The app's own dry rendering would happen between BeginDry and EndDry. A failure is published for the test
        // instead of escaping this product-raised callback; EndDry runs only after BeginDry returned.
        private void OnCustomDryStrokesCollected(CustomDryCanvas dry, InkStrokesCollectedEventArgs args)
        {
            RunGuarded("StrokesCollected handler of canvas " + dry.Label, () => HandleCustomDryStrokesCollected(dry, args));
        }

        private void HandleCustomDryStrokesCollected(CustomDryCanvas dry, InkStrokesCollectedEventArgs args)
        {
            dry.Collected += args.Strokes.Count;
            dry.Batches++;
            dry.Dried += BeginAndEndDry(dry, extra: false);

            var armed = AfterNextDryFor(dry);
            switch (armed)
            {
                case AfterNextDry.StallInRendered:
                    // EndDry has asked the scheduler to commit, so its request is already queued on this dispatcher;
                    // this item runs after it, and its Rendered handler after the scheduler's.
                    DispatcherQueue.TryEnqueue(() => OnceOnRendered(() =>
                    {
                        Stall();
                        Publish(dry);
                    }));
                    break;

                case AfterNextDry.SecondDryInRendering:
                    DispatcherQueue.TryEnqueue(() => OnceOnRendering(() =>
                    {
                        dry.Dried += BeginAndEndDry(dry, extra: true);
                        Publish(dry);
                    }));
                    break;

                case AfterNextDry.ReleaseInRendered:
                    // Drop the canvas while the commit EndDry asked for is still pending, then let the garbage
                    // collector destroy it (and, as the thread's last canvas, the shared commit scheduler).
                    DispatcherQueue.TryEnqueue(() => OnceOnRendered(() =>
                    {
                        ReleaseCanvasA(dry);
                        DispatcherQueue.TryEnqueue(CollectGarbage);
                    }));
                    return;

                case AfterNextDry.ReleaseInHandler:
                    // The request EndDry made is still queued on this dispatcher when the canvas goes away.
                    ReleaseCanvasA(dry);
                    CollectGarbage();
                    return;
            }

            Publish(dry);
        }

        private void ReleaseCanvasA(CustomDryCanvas dry)
        {
            _canvasA = null;
            Detach(dry);
            if (dry.Error != "none")
            {
                RecordError("Dry of released canvas " + dry.Label, dry.Error);
            }
            StatusA.Text = "label=A;released=true;collected=" + dry.Collected.ToString(CultureInfo.InvariantCulture)
                + ";dried=" + dry.Dried.ToString(CultureInfo.InvariantCulture) + ";error=" + dry.Error;
        }

        // Lets layout deliver Unloaded for the removed canvas, then collects so that its native object is destroyed.
        private void CollectGarbage()
        {
            try
            {
                UpdateLayout();
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
            }
            catch (Exception ex)
            {
                RecordError("CollectGarbage", ex);
            }
            finally
            {
                _released++;
                PublishReleasedStatus();
            }
        }

        // Takes the armed action for canvas A's dry, once.
        private AfterNextDry AfterNextDryFor(CustomDryCanvas dry)
        {
            if (!ReferenceEquals(dry, _canvasA))
            {
                return AfterNextDry.None;
            }

            var armed = _afterNextDry;
            _afterNextDry = AfterNextDry.None;
            return armed;
        }

        // BeginDry/EndDry as an app that renders its own dry ink calls them. Returns the number of strokes BeginDry returned.
        private static int BeginAndEndDry(CustomDryCanvas dry, bool extra)
        {
            int dried = 0;
            bool began = false;
            try
            {
                dried = dry.Synchronizer.BeginDry().Count;
                began = true;
            }
            catch (Exception ex)
            {
                dry.Error = "BeginDry 0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }
            finally
            {
                if (began)
                {
                    try
                    {
                        dry.Synchronizer.EndDry();
                        if (extra)
                        {
                            dry.ExtraDryCalls++;
                        }
                        else
                        {
                            dry.EndDryCalls++;
                        }
                    }
                    catch (Exception ex)
                    {
                        dry.Error = "EndDry 0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
                    }
                }
            }
            return dried;
        }

        private void Stall()
        {
            using (var never = new ManualResetEventSlim(false))
            {
                never.Wait(StallMilliseconds);
            }
            _stalled++;
        }

        // Runs an action from a product-raised event; a failure is recorded for the test instead of escaping.
        private void RunGuarded(string where, Action action)
        {
            try
            {
                action();
            }
            catch (Exception ex)
            {
                RecordError(where, ex);
            }
        }

        // Runs the action from the next Rendering/Rendered event, then unsubscribes. The scheduler subscribes when it
        // starts waiting for a frame, and the event raises its handlers in subscription order, so a handler added from
        // a work item queued after EndDry runs after the scheduler's own for the same frame.
        private void OnceOnRendering(Action action)
        {
            EventHandler<object> handler = null;
            handler = (sender, args) =>
            {
                CompositionTarget.Rendering -= handler;
                RunGuarded("Rendering action", action);
            };
            CompositionTarget.Rendering += handler;
        }

        private void OnceOnRendered(Action action)
        {
            EventHandler<RenderedEventArgs> handler = null;
            handler = (sender, args) =>
            {
                CompositionTarget.Rendered -= handler;
                RunGuarded("Rendered action", action);
            };
            CompositionTarget.Rendered += handler;
        }

        // Unsubscribes the page from the canvas and removes it from the tree. The canvas and its presenter then have
        // no managed owner, so the garbage collector can release them.
        private static void Detach(CustomDryCanvas dry)
        {
            if (dry == null || dry.Canvas == null)
            {
                return;
            }

            dry.Presenter.StrokesCollected -= dry.Handler;
            dry.Host.Child = null;
            dry.Handler = null;
            dry.Synchronizer = null;
            dry.Presenter = null;
            dry.Canvas = null;
        }

        private void Publish(CustomDryCanvas dry)
        {
            var text = string.Format(
                CultureInfo.InvariantCulture,
                "label={0};activation={1};collected={2};dried={3};endDry={4};extraDry={5};error={6};stalled={7};batches={8}",
                dry.Label, dry.Activation, dry.Collected, dry.Dried, dry.EndDryCalls, dry.ExtraDryCalls, dry.Error, _stalled, dry.Batches);
            (dry.Label == "A" ? StatusA : StatusB).Text = text;
        }

        private void PublishReleasedStatus()
        {
            StatusReleased.Text = "released=" + _released.ToString(CultureInfo.InvariantCulture);
        }

        private void OnInkStrokesCollected(InkPresenter sender, InkStrokesCollectedEventArgs args)
        {
            _inkCollected++;
            _inkCollectedStrokes += args.Strokes.Count;
            PublishInkStatus();
        }

        private void OnInkStrokesErased(InkPresenter sender, InkStrokesErasedEventArgs args)
        {
            _inkErased++;
            _inkErasedStrokes += args.Strokes.Count;
            PublishInkStatus();
        }

        private void PublishInkStatus()
        {
            StatusInk.Text = string.Format(
                CultureInfo.InvariantCulture,
                "collected={0};collectedStrokes={1};erased={2};erasedStrokes={3}",
                _inkCollected, _inkCollectedStrokes, _inkErased, _inkErasedStrokes);
        }
    }
}
