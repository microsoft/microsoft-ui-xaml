// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;

using Color = global::Windows.UI.Color;
using CoreInputDeviceTypes = global::Windows.UI.Core.CoreInputDeviceTypes;
using CoreWetStrokeUpdateEventArgs = global::Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs;
using InkDrawingAttributes = global::Windows.UI.Input.Inking.InkDrawingAttributes;
using InkPresenterPredefinedConfiguration = global::Windows.UI.Input.Inking.InkPresenterPredefinedConfiguration;
using PointerEventArgs = global::Windows.UI.Core.PointerEventArgs;

namespace MUXControlsTestApp
{
    // Drives InkCanvas.InkPresenter for the InkPresenter coverage interaction tests: switches the input
    // processing mode, right-drag action, IsInputEnabled and the predefined configuration, counts the presenter
    // events, queries the presenter from a wet-stroke handler, and hosts a canvas that uses custom drying and a
    // canvas that keeps the default input device types. All state is published as text so the tests read it
    // through UIA.
    [TopLevelTestPage(Name = "InkPresenter Coverage")]
    public sealed partial class InkPresenterCoveragePage : TestPage
    {
        private static readonly string[] CounterNames =
        {
            "collected", "collectedStrokes", "lastCollectedId", "lastCollectedWide", "erased", "erasedStrokes", "lastErasedId",
            "started", "continued", "ended", "canceled",
            "entered", "hovered", "exited", "pressed", "moved", "released", "lost",
        };

        private readonly Dictionary<string, long> _counters = new Dictionary<string, long>();
        private readonly DispatcherQueue _dispatcherQueue;
        private readonly InkPresenter _presenter;
        private readonly List<string> _wetStrokeQueryEntries = new List<string>();
        private readonly InkPresenter _defaultDevicesPresenter;
        private long _defaultDevicesCollected;
        private bool _strokeInputSubscribed;

        private CoreWetStrokeUpdateSource _wetStrokes;
        private InkPresenter _customDryPresenter;
        private InkSynchronizer _customDrySynchronizer;
        private string _customDryActivation = "none";
        private bool _customDrySameInstance;
        private long _customDryCollected;
        private long _customDryDried;
        private string _customDryError = "none";
        private bool _unprocessedInputSubscribed;
        private InkStrokeContainer _strokeContainer;

        public InkPresenterCoveragePage()
        {
            this.InitializeComponent();

            foreach (var name in CounterNames)
            {
                _counters[name] = 0;
            }

            _dispatcherQueue = DispatcherQueue.GetForCurrentThread();
            _presenter = CoverageInkCanvas.InkPresenter;

            // Mouse too, so the tests can ink and erase with injected mouse input.
            _presenter.InputDeviceTypes = CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen;

            _presenter.StrokesCollected += OnStrokesCollected;
            _presenter.StrokesErased += OnStrokesErased;
            SubscribeStrokeInput();

            SubscribeUnprocessedInput();

            // A second canvas whose InputDeviceTypes is never set by the page: it keeps the presenter default (pen only).
            _defaultDevicesPresenter = DefaultDevicesInkCanvas.InkPresenter;
            _defaultDevicesPresenter.StrokesCollected += OnDefaultDevicesStrokesCollected;
            PublishDefaultDevicesStatus();

            Unloaded += OnUnloaded;
            PublishCounters();
        }

        private void OnUnloaded(object sender, RoutedEventArgs e)
        {
            _presenter.StrokesCollected -= OnStrokesCollected;
            _presenter.StrokesErased -= OnStrokesErased;
            UnsubscribeStrokeInput();
            UnsubscribeUnprocessedInput();
            _defaultDevicesPresenter.StrokesCollected -= OnDefaultDevicesStrokesCollected;

            if (_wetStrokes != null)
            {
                _wetStrokes.WetStrokeStarting -= OnWetStrokeStartingQueryPresenter;
                _wetStrokes = null;
            }

            if (_customDryPresenter != null)
            {
                _customDryPresenter.StrokesCollected -= OnCustomDryStrokesCollected;
                _customDryPresenter = null;
            }

            Unloaded -= OnUnloaded;
        }

        private void SubscribeStrokeInput()
        {
            var strokeInput = _presenter.StrokeInput;
            strokeInput.StrokeStarted += OnStrokeStarted;
            strokeInput.StrokeContinued += OnStrokeContinued;
            strokeInput.StrokeEnded += OnStrokeEnded;
            strokeInput.StrokeCanceled += OnStrokeCanceled;
            _strokeInputSubscribed = true;
        }

        private void UnsubscribeStrokeInput()
        {
            if (!_strokeInputSubscribed)
            {
                return;
            }

            var strokeInput = _presenter.StrokeInput;
            strokeInput.StrokeStarted -= OnStrokeStarted;
            strokeInput.StrokeContinued -= OnStrokeContinued;
            strokeInput.StrokeEnded -= OnStrokeEnded;
            strokeInput.StrokeCanceled -= OnStrokeCanceled;
            _strokeInputSubscribed = false;
        }

        private void SubscribeUnprocessedInput()
        {
            var unprocessed = _presenter.UnprocessedInput;
            unprocessed.PointerEntered += OnPointerEntered;
            unprocessed.PointerHovered += OnPointerHovered;
            unprocessed.PointerExited += OnPointerExited;
            unprocessed.PointerPressed += OnPointerPressed;
            unprocessed.PointerMoved += OnPointerMoved;
            unprocessed.PointerReleased += OnPointerReleased;
            unprocessed.PointerLost += OnPointerLost;
            _unprocessedInputSubscribed = true;
        }

        private void UnsubscribeUnprocessedInput()
        {
            if (!_unprocessedInputSubscribed)
            {
                return;
            }

            var unprocessed = _presenter.UnprocessedInput;
            unprocessed.PointerEntered -= OnPointerEntered;
            unprocessed.PointerHovered -= OnPointerHovered;
            unprocessed.PointerExited -= OnPointerExited;
            unprocessed.PointerPressed -= OnPointerPressed;
            unprocessed.PointerMoved -= OnPointerMoved;
            unprocessed.PointerReleased -= OnPointerReleased;
            unprocessed.PointerLost -= OnPointerLost;
            _unprocessedInputSubscribed = false;
        }

        private void OnStrokesCollected(InkPresenter sender, InkStrokesCollectedEventArgs args)
        {
            var strokes = args.Strokes;
            _counters["collected"]++;
            _counters["collectedStrokes"] += strokes.Count;
            if (strokes.Count > 0)
            {
                var last = strokes[strokes.Count - 1];
                _counters["lastCollectedId"] = last.Id;
                // 1 when the last collected stroke is wider than it is tall, so tests can tell a horizontal stroke from
                // a vertical one independent of the presenter's coordinate scale.
                var bounds = last.BoundingRect;
                _counters["lastCollectedWide"] = bounds.Width > bounds.Height ? 1 : 0;
            }
            PublishCounters();
        }

        private void OnStrokesErased(InkPresenter sender, InkStrokesErasedEventArgs args)
        {
            var strokes = args.Strokes;
            _counters["erased"]++;
            _counters["erasedStrokes"] += strokes.Count;
            if (strokes.Count > 0)
            {
                _counters["lastErasedId"] = strokes[strokes.Count - 1].Id;
            }
            PublishCounters();
        }

        private void OnStrokeStarted(InkStrokeInput sender, PointerEventArgs args) => Count("started");
        private void OnStrokeContinued(InkStrokeInput sender, PointerEventArgs args) => Count("continued");
        private void OnStrokeEnded(InkStrokeInput sender, PointerEventArgs args) => Count("ended");
        private void OnStrokeCanceled(InkStrokeInput sender, PointerEventArgs args) => Count("canceled");

        private void OnPointerEntered(InkUnprocessedInput sender, PointerEventArgs args) => Count("entered");
        private void OnPointerHovered(InkUnprocessedInput sender, PointerEventArgs args) => Count("hovered");
        private void OnPointerExited(InkUnprocessedInput sender, PointerEventArgs args) => Count("exited");
        private void OnPointerPressed(InkUnprocessedInput sender, PointerEventArgs args) => Count("pressed");
        private void OnPointerMoved(InkUnprocessedInput sender, PointerEventArgs args) => Count("moved");
        private void OnPointerReleased(InkUnprocessedInput sender, PointerEventArgs args) => Count("released");
        private void OnPointerLost(InkUnprocessedInput sender, PointerEventArgs args) => Count("lost");

        private void Count(string name)
        {
            _counters[name]++;
            PublishCounters();
        }

        private void PublishCounters()
        {
            var parts = new List<string>();
            foreach (var name in CounterNames)
            {
                parts.Add(name + "=" + _counters[name].ToString(CultureInfo.InvariantCulture));
            }
            CountersText.Text = string.Join(";", parts);
        }

        private void OnModeInkingClick(object sender, RoutedEventArgs e) => _presenter.InputProcessingConfiguration.Mode = InkInputProcessingMode.Inking;
        private void OnModeErasingClick(object sender, RoutedEventArgs e) => _presenter.InputProcessingConfiguration.Mode = InkInputProcessingMode.Erasing;
        private void OnModeNoneClick(object sender, RoutedEventArgs e) => _presenter.InputProcessingConfiguration.Mode = InkInputProcessingMode.None;
        private void OnAllowRightDragClick(object sender, RoutedEventArgs e) => _presenter.InputProcessingConfiguration.RightDragAction = InkInputRightDragAction.AllowProcessing;
        private void OnLeaveRightDragClick(object sender, RoutedEventArgs e) => _presenter.InputProcessingConfiguration.RightDragAction = InkInputRightDragAction.LeaveUnprocessed;
        private void OnUnsubscribeUnprocessedInputClick(object sender, RoutedEventArgs e) => UnsubscribeUnprocessedInput();
        private void OnDisableInputClick(object sender, RoutedEventArgs e) => _presenter.IsInputEnabled = false;
        private void OnEnableInputClick(object sender, RoutedEventArgs e) => _presenter.IsInputEnabled = true;
        private void OnUnsubscribeStrokeInputClick(object sender, RoutedEventArgs e) => UnsubscribeStrokeInput();
        private void OnSimpleSinglePointerClick(object sender, RoutedEventArgs e) => _presenter.SetPredefinedConfiguration(InkPresenterPredefinedConfiguration.SimpleSinglePointer);

        private void OnRefreshStrokeCountClick(object sender, RoutedEventArgs e)
        {
            try
            {
                StrokeCountText.Text = _presenter.StrokeContainer.GetStrokes().Count.ToString(CultureInfo.InvariantCulture);
            }
            catch (Exception ex)
            {
                StrokeCountText.Text = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }
        }

        // App code in a CoreWetStrokeUpdateSource handler runs on an ink input thread (not the UI thread) while a
        // stroke is being drawn. Synchronous presenter queries made there are marshaled to the ink host's work-item
        // thread and waited for; they must return the current state without deadlocking.
        private void OnQueryFromWetStrokeHandlerClick(object sender, RoutedEventArgs e)
        {
            _presenter.UpdateDefaultDrawingAttributes(new InkDrawingAttributes
            {
                Color = Color.FromArgb(255, 10, 120, 200),
                Size = new Size(6, 6),
            });

            // Create the stroke container proxy here on the UI thread, not first inside the wet-stroke handler.
            _strokeContainer = _presenter.StrokeContainer;

            if (_wetStrokes == null)
            {
                _wetStrokes = CoreWetStrokeUpdateSource.Create(_presenter);
                _wetStrokes.WetStrokeStarting += OnWetStrokeStartingQueryPresenter;
            }
            WetStrokeQueryStatus.Text = "listening";
        }

        private void OnWetStrokeStartingQueryPresenter(CoreWetStrokeUpdateSource sender, CoreWetStrokeUpdateEventArgs args)
        {
            string entry;
            try
            {
                bool onUiThread = _dispatcherQueue.HasThreadAccess;
                var attributes = _presenter.CopyDefaultDrawingAttributes();
                int strokes = _strokeContainer.GetStrokes().Count;
                var color = attributes.Color;
                entry = string.Format(
                    CultureInfo.InvariantCulture,
                    "ui={0},color={1:X2}{2:X2}{3:X2}{4:X2},size={5}x{6},strokes={7}",
                    onUiThread, color.A, color.R, color.G, color.B, attributes.Size.Width, attributes.Size.Height, strokes);
            }
            catch (Exception ex)
            {
                entry = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }

            string text;
            lock (_wetStrokeQueryEntries)
            {
                _wetStrokeQueryEntries.Add(entry);
                text = string.Join("|", _wetStrokeQueryEntries);
            }
            _dispatcherQueue.TryEnqueue(() => WetStrokeQueryStatus.Text = text);
        }

        private void OnDefaultDevicesStrokesCollected(InkPresenter sender, InkStrokesCollectedEventArgs args)
        {
            _defaultDevicesCollected += args.Strokes.Count;
            PublishDefaultDevicesStatus();
        }

        private void OnEnableMouseOnDefaultDevicesClick(object sender, RoutedEventArgs e)
        {
            _defaultDevicesPresenter.InputDeviceTypes = CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen;
            PublishDefaultDevicesStatus();
        }

        private void OnRefreshDefaultDevicesClick(object sender, RoutedEventArgs e) => PublishDefaultDevicesStatus();

        // deviceTypes is the CoreInputDeviceTypes value the presenter reports (Pen = 2, Mouse | Pen = 6); strokes is a
        // synchronous count of the presenter's stroke container.
        private void PublishDefaultDevicesStatus()
        {
            string strokes;
            try
            {
                strokes = _defaultDevicesPresenter.StrokeContainer.GetStrokes().Count.ToString(CultureInfo.InvariantCulture);
            }
            catch (Exception ex)
            {
                strokes = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }

            DefaultDevicesStatus.Text = string.Format(
                CultureInfo.InvariantCulture,
                "deviceTypes={0};collected={1};strokes={2}",
                (int)_defaultDevicesPresenter.InputDeviceTypes, _defaultDevicesCollected, strokes);
        }

        // Custom drying has to be activated before the canvas is first sized, so the canvas is created and its
        // presenter switched to custom drying before it enters the tree.
        private void OnAddCustomDryCanvasClick(object sender, RoutedEventArgs e)
        {
            if (_customDryPresenter != null)
            {
                return;
            }

            var canvas = new InkCanvas { Width = 300, Height = 240 };
            AutomationProperties.SetName(canvas, "CustomDryInkCanvas");
            var presenter = canvas.InkPresenter;
            presenter.InputDeviceTypes = CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen;

            try
            {
                _customDrySynchronizer = presenter.ActivateCustomDrying();
                _customDrySameInstance = ReferenceEquals(_customDrySynchronizer, presenter.ActivateCustomDrying());
                _customDryActivation = "ok";
            }
            catch (Exception ex)
            {
                _customDryActivation = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }

            _customDryPresenter = presenter;
            presenter.StrokesCollected += OnCustomDryStrokesCollected;
            CustomDryHost.Child = canvas;
            PublishCustomDryStatus();
        }

        private void OnCustomDryStrokesCollected(InkPresenter sender, InkStrokesCollectedEventArgs args)
        {
            _customDryCollected += args.Strokes.Count;
            if (_customDrySynchronizer != null)
            {
                // The app renders the committed strokes itself between BeginDry and EndDry. A failure is published
                // for the test instead of escaping this product-raised callback; EndDry runs only after BeginDry
                // returned.
                bool began = false;
                try
                {
                    var dry = _customDrySynchronizer.BeginDry();
                    began = true;
                    _customDryDried += dry.Count;
                }
                catch (Exception ex)
                {
                    _customDryError = "BeginDry 0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
                }
                finally
                {
                    if (began)
                    {
                        try
                        {
                            _customDrySynchronizer.EndDry();
                        }
                        catch (Exception ex)
                        {
                            _customDryError = "EndDry 0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
                        }
                    }
                }
            }
            PublishCustomDryStatus();
        }

        private void PublishCustomDryStatus()
        {
            string containerResult;
            try
            {
                containerResult = "strokes=" + _customDryPresenter.StrokeContainer.GetStrokes().Count.ToString(CultureInfo.InvariantCulture);
            }
            catch (Exception ex)
            {
                containerResult = "error=0x" + ex.HResult.ToString("X8", CultureInfo.InvariantCulture);
            }

            CustomDryStatus.Text = string.Format(
                CultureInfo.InvariantCulture,
                "activation={0};sameInstance={1};collected={2};dried={3};dryError={4};container={5}",
                _customDryActivation, _customDrySameInstance, _customDryCollected, _customDryDried, _customDryError, containerResult);
        }
    }
}
