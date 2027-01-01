// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;
using Windows.UI;
using Windows.UI.Core;
using Inking = Windows.UI.Input.Inking;
using WetSource = Microsoft.UI.Xaml.Controls.CoreWetStrokeUpdateSource;
using WetArgs = Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs;

namespace InkLab
{
    // Scenarios 6 and 7: input configuration and events, CoreWetStrokeUpdateSource, drawing attributes.
    public sealed partial class MainWindow
    {
        private WetSource? _wetSource;
        private int _strokeContinued;
        private int _unprocessedMoves;
        // Written on the ink thread by the wet-stroke handlers, read on the UI thread.
        private int _wetEvents;
        private float _wetY;

        private void SetUpInputScenario()
        {
            var presenter = InputCanvas.InkPresenter;
            presenter.StrokeInput.StrokeStarted += (s, a) => { _strokeContinued = 0; LogInput($"StrokeInput.StrokeStarted at {Pos(a)} ({a.CurrentPoint.PointerDevice.PointerDeviceType}), back-pointer ok={ReferenceEquals(s.InkPresenter, presenter)}"); };
            presenter.StrokeInput.StrokeContinued += (_, _) => _strokeContinued++;
            presenter.StrokeInput.StrokeEnded += (_, a) => LogInput($"StrokeInput.StrokeEnded at {Pos(a)} after {_strokeContinued} StrokeContinued");
            presenter.StrokeInput.StrokeCanceled += (_, a) => LogInput($"StrokeInput.StrokeCanceled at {Pos(a)}");

            var unprocessed = presenter.UnprocessedInput;
            unprocessed.PointerEntered += (_, a) => LogInput($"UnprocessedInput.PointerEntered at {Pos(a)}");
            unprocessed.PointerHovered += (_, _) => _unprocessedMoves++;
            unprocessed.PointerExited += (_, a) => LogInput($"UnprocessedInput.PointerExited at {Pos(a)} ({_unprocessedMoves} hover/move events)");
            unprocessed.PointerPressed += (_, a) => { _unprocessedMoves = 0; LogInput($"UnprocessedInput.PointerPressed at {Pos(a)} (right button={a.CurrentPoint.Properties.IsRightButtonPressed}, barrel={a.CurrentPoint.Properties.IsBarrelButtonPressed}, eraser={a.CurrentPoint.Properties.IsEraser})"); };
            unprocessed.PointerMoved += (_, _) => _unprocessedMoves++;
            unprocessed.PointerReleased += (_, a) => LogInput($"UnprocessedInput.PointerReleased at {Pos(a)} after {_unprocessedMoves} moves");
            unprocessed.PointerLost += (_, a) => LogInput($"UnprocessedInput.PointerLost at {Pos(a)}");

            presenter.StrokesCollected += (_, a) => LogInput($"StrokesCollected: {a.Strokes.Count} stroke(s)");
            presenter.StrokesErased += (_, a) => LogInput($"StrokesErased: {a.Strokes.Count} stroke(s)");
        }

        private static string Pos(PointerEventArgs a) => $"({a.CurrentPoint.Position.X:0},{a.CurrentPoint.Position.Y:0})";

        private void LogInput(string message)
        {
            if (LogInputEvents.IsChecked == true) { Log($"Input: {message}"); }
        }

        private void OnInputDevicesChanged(object sender, RoutedEventArgs e)
        {
            var types = CoreInputDeviceTypes.None;
            if (PenInput.IsChecked == true) { types |= CoreInputDeviceTypes.Pen; }
            if (MouseInput.IsChecked == true) { types |= CoreInputDeviceTypes.Mouse; }
            if (TouchInput.IsChecked == true) { types |= CoreInputDeviceTypes.Touch; }
            InputCanvas.InkPresenter.InputDeviceTypes = types;
            Log($"Input: InputDeviceTypes={InputCanvas.InkPresenter.InputDeviceTypes}. Excluded devices must not ink (touch then scrolls/pans).");
        }

        private void OnInputEnabledChanged(object sender, RoutedEventArgs e)
        {
            InputCanvas.InkPresenter.IsInputEnabled = InputEnabled.IsChecked == true;
            Log($"Input: IsInputEnabled={InputCanvas.InkPresenter.IsInputEnabled}. When off, no device inks and input passes to the app.");
        }

        private void OnInputConfigChanged(object sender, RoutedEventArgs e)
        {
            var config = InputCanvas.InkPresenter.InputConfiguration;
            config.IsPrimaryBarrelButtonInputEnabled = BarrelButton.IsChecked == true;
            config.IsEraserInputEnabled = EraserTip.IsChecked == true;
            Log($"Input: IsPrimaryBarrelButtonInputEnabled={config.IsPrimaryBarrelButtonInputEnabled}, IsEraserInputEnabled={config.IsEraserInputEnabled}. Barrel-button drag inks only when on; the eraser tip erases only when on.");
        }

        private void OnModeChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready) { return; }
            var mode = (InkInputProcessingMode)ModeBox.SelectedIndex;
            InputCanvas.InkPresenter.InputProcessingConfiguration.Mode = mode;
            Log($"Input: Mode={InputCanvas.InkPresenter.InputProcessingConfiguration.Mode}. None: input goes to UnprocessedInput; Erasing: every device erases.");
        }

        private void OnRightDragChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready) { return; }
            InputCanvas.InkPresenter.InputProcessingConfiguration.RightDragAction =
                RightDragBox.SelectedIndex == 1 ? InkInputRightDragAction.AllowProcessing : InkInputRightDragAction.LeaveUnprocessed;
            Log($"Input: RightDragAction={InputCanvas.InkPresenter.InputProcessingConfiguration.RightDragAction}. LeaveUnprocessed: right-drag / barrel-drag goes to UnprocessedInput.");
        }

        private void OnHighContrastChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready) { return; }
            InputCanvas.InkPresenter.HighContrastAdjustment = (InkHighContrastAdjustment)HcBox.SelectedIndex;
            Log($"Input: HighContrastAdjustment={InputCanvas.InkPresenter.HighContrastAdjustment}. Turn on Windows high contrast to see the ink colour follow it.");
        }

        private void OnSetPredefinedConfiguration(object sender, RoutedEventArgs e)
        {
            InputCanvas.InkPresenter.SetPredefinedConfiguration(Inking.InkPresenterPredefinedConfiguration.SimpleMultiplePointer);
            Log("Input: SetPredefinedConfiguration(SimpleMultiplePointer). Several fingers / pens must now ink at once.");
        }

        private void OnClearInput(object sender, RoutedEventArgs e) => InputCanvas.InkPresenter.StrokeContainer.Clear();

        // CoreWetStrokeUpdateSource handlers run on the ink thread and may rewrite the wet points in place.
        private void OnFlattenWetChanged(object sender, RoutedEventArgs e)
        {
            _wetSource ??= WetSource.Create(InputCanvas.InkPresenter);
            if (FlattenWet.IsChecked == true)
            {
                _wetSource.WetStrokeStarting += OnWetStarting;
                _wetSource.WetStrokeContinuing += OnWetContinuing;
                _wetSource.WetStrokeStopping += OnWetContinuing;
                _wetSource.WetStrokeCompleted += OnWetCompleted;
                _wetSource.WetStrokeCanceled += OnWetCompleted;
                Log($"Input: CoreWetStrokeUpdateSource attached (same instance on re-Create={ReferenceEquals(_wetSource, WetSource.Create(InputCanvas.InkPresenter))}). Strokes must come out horizontal at the pen-down height.");
            }
            else
            {
                _wetSource.WetStrokeStarting -= OnWetStarting;
                _wetSource.WetStrokeContinuing -= OnWetContinuing;
                _wetSource.WetStrokeStopping -= OnWetContinuing;
                _wetSource.WetStrokeCompleted -= OnWetCompleted;
                _wetSource.WetStrokeCanceled -= OnWetCompleted;
                Log("Input: CoreWetStrokeUpdateSource detached.");
            }
        }

        private void OnWetStarting(WetSource sender, WetArgs args)
        {
            Interlocked.Increment(ref _wetEvents);
            if (args.NewInkPoints.Count > 0)
            {
                _wetY = (float)args.NewInkPoints[0].Position.Y;
            }
            Flatten(args);
        }

        private void OnWetContinuing(WetSource sender, WetArgs args)
        {
            Interlocked.Increment(ref _wetEvents);
            Flatten(args);
        }

        private void OnWetCompleted(WetSource sender, WetArgs args)
        {
            var count = Interlocked.Exchange(ref _wetEvents, 0);
            DispatcherQueue.TryEnqueue(() => Log($"Input: wet stroke done after {count} CoreWetStrokeUpdateSource event(s), pointer {args.PointerId}."));
        }

        private void Flatten(WetArgs args)
        {
            var points = args.NewInkPoints;
            for (int i = 0; i < points.Count; i++)
            {
                var p = points[i];
                points[i] = new Inking.InkPoint(new Point(p.Position.X, _wetY), p.Pressure, p.TiltX, p.TiltY, p.Timestamp);
            }
        }

        // ---- 7. Drawing attributes -------------------------------------------------------------

        private static readonly Color[] AttrColors = { Microsoft.UI.Colors.Black, Microsoft.UI.Colors.Red, Microsoft.UI.Colors.Blue, Microsoft.UI.Colors.Yellow };

        private Inking.InkDrawingAttributes BuildAttributes()
        {
            var attributes = AttrKindBox.SelectedIndex switch
            {
                1 => Inking.InkDrawingAttributes.CreateForPencil(),
                _ => new Inking.InkDrawingAttributes(),
            };
            attributes.Color = AttrColors[Math.Max(0, AttrColorBox.SelectedIndex)];
            attributes.Size = new Size(AttrSize.Value, AttrSize.Value);
            attributes.IgnorePressure = AttrIgnorePressure.IsChecked == true;
            attributes.IgnoreTilt = AttrIgnoreTilt.IsChecked == true;
            attributes.FitToCurve = AttrFitToCurve.IsChecked == true;
            if (AttrKindBox.SelectedIndex == 1)
            {
                attributes.PencilProperties.Opacity = AttrOpacity.Value;
            }
            else
            {
                attributes.PenTip = AttrTipBox.SelectedIndex == 1 ? Inking.PenTipShape.Rectangle : Inking.PenTipShape.Circle;
                attributes.DrawAsHighlighter = AttrKindBox.SelectedIndex == 2;
            }
            return attributes;
        }

        private static string Describe(Inking.InkDrawingAttributes a) =>
            $"Kind={a.Kind}, Color={a.Color}, Size={a.Size.Width:0.#}x{a.Size.Height:0.#}, PenTip={a.PenTip}, Highlighter={a.DrawAsHighlighter}, " +
            $"FitToCurve={a.FitToCurve}, IgnorePressure={a.IgnorePressure}, IgnoreTilt={a.IgnoreTilt}" +
            (a.Kind == Inking.InkDrawingAttributesKind.Pencil ? $", PencilOpacity={a.PencilProperties?.Opacity:0.##}" : "");

        private void OnApplyAttributes(object sender, RoutedEventArgs e)
        {
            var attributes = BuildAttributes();
            AttrCanvas.InkPresenter.UpdateDefaultDrawingAttributes(attributes);
            Log($"Attributes: UpdateDefaultDrawingAttributes({Describe(attributes)}). New strokes must use these.");
        }

        private void OnReadAttributes(object sender, RoutedEventArgs e) =>
            Log($"Attributes: CopyDefaultDrawingAttributes => {Describe(AttrCanvas.InkPresenter.CopyDefaultDrawingAttributes())}");

        private void OnClearAttr(object sender, RoutedEventArgs e) => AttrCanvas.InkPresenter.StrokeContainer.Clear();
    }
}
