// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Collections.Generic;
using System.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Windows.Foundation;
using Inking = Windows.UI.Input.Inking;

namespace InkLab
{
    // Scenarios 8-10: selection/clipboard/stress, two scroll/zoom surfaces with an overlaid toolbar, accessibility report.
    public sealed partial class MainWindow
    {
        private readonly Random _random = new(1);
        private readonly List<Point> _lassoPoints = new();
        private bool _lassoActive;
        private bool _fitToWindow;
        private InkSynchronizer? _synchronizerB;

        private void SetUpSelectionScenario()
        {
            SelCanvas.InkPresenter.StrokesCollected += (_, a) => SelStatus.Text = $"{SelCanvas.InkPresenter.StrokeContainer.GetStrokes().Count} stroke(s)";
            SelCanvas.InkPresenter.StrokesErased += (_, a) => SelStatus.Text = $"erased {a.Strokes.Count}";
            SelScroll.SizeChanged += (_, _) => { if (_fitToWindow) { FitCanvasToWindow(); } };
        }

        private InkStrokeContainer SelContainer => SelCanvas.InkPresenter.StrokeContainer;

        // The ink surface takes pointer input below the XAML layer, so the lasso overlay only sees a drag once
        // ink input is off. Lasso = Mode None + IsInputEnabled false + the overlay.
        private void OnLassoToggle(object sender, RoutedEventArgs e)
        {
            var lasso = LassoToggle.IsChecked == true;
            SelCanvas.InkPresenter.InputProcessingConfiguration.Mode = lasso ? InkInputProcessingMode.None : InkInputProcessingMode.Inking;
            SelCanvas.InkPresenter.IsInputEnabled = !lasso;
            LassoLayer.Visibility = lasso ? Visibility.Visible : Visibility.Collapsed;
            SelScroll.ZoomMode = lasso ? ZoomMode.Disabled : ZoomMode.Enabled;
            Log(lasso ? "Selection: lasso on - drag a loop around some ink (strokes must be wholly inside)." : "Selection: lasso off, inking.");
        }

        private void OnLassoPressed(object sender, PointerRoutedEventArgs e)
        {
            var p = e.GetCurrentPoint(SelHost).Position;
            _lassoPoints.Clear();
            LassoPath.Points.Clear();
            _lassoPoints.Add(p);
            LassoPath.Points.Add(p);
            LassoPath.Visibility = Visibility.Visible;
            _lassoActive = true;
            LassoLayer.CapturePointer(e.Pointer);
        }

        private void OnLassoMoved(object sender, PointerRoutedEventArgs e)
        {
            if (!_lassoActive) { return; }
            var p = e.GetCurrentPoint(SelHost).Position;
            _lassoPoints.Add(p);
            LassoPath.Points.Add(p);
        }

        private void OnLassoReleased(object sender, PointerRoutedEventArgs e)
        {
            if (!_lassoActive) { return; }
            _lassoActive = false;
            LassoLayer.ReleasePointerCaptures();
            LassoPath.Visibility = Visibility.Collapsed;
            if (_lassoPoints.Count < 3) { Log("Selection: lasso too short."); return; }
            var loop = new List<Point>(_lassoPoints) { _lassoPoints[0] };
            ShowSelection(SelContainer.SelectWithPolyLine(loop), "SelectWithPolyLine (lasso)");
        }

        private int SelectedCount()
        {
            int n = 0;
            foreach (var s in SelContainer.GetStrokes()) { if (s.Selected) { n++; } }
            return n;
        }

        private void ShowSelection(Rect rect, string what)
        {
            var count = SelectedCount();
            if (count == 0 || rect.Width <= 0 || rect.Height <= 0)
            {
                SelectionBox.Visibility = Visibility.Collapsed;
                Log($"Selection: {what}: nothing selected ({SelContainer.GetStrokes().Count} stroke(s) on the canvas).");
                return;
            }
            SelectionBox.Margin = new Thickness(rect.X, rect.Y, 0, 0);
            SelectionBox.Width = rect.Width;
            SelectionBox.Height = rect.Height;
            SelectionBox.Visibility = Visibility.Visible;
            Log($"Selection: {what}: {count} stroke(s), box {rect.Width:0}x{rect.Height:0} at ({rect.X:0},{rect.Y:0}). Selected ink renders with the selection look.");
        }

        private static List<Point> RectLoop(Rect b, double pad) => new()
        {
            new Point(b.Left - pad, b.Top - pad), new Point(b.Right + pad, b.Top - pad),
            new Point(b.Right + pad, b.Bottom + pad), new Point(b.Left - pad, b.Bottom + pad), new Point(b.Left - pad, b.Top - pad),
        };

        private void OnSelectAll(object sender, RoutedEventArgs e)
        {
            var b = SelContainer.BoundingRect;
            if (b.Width <= 0) { Log("Selection: nothing to select."); return; }
            ShowSelection(SelContainer.SelectWithPolyLine(RectLoop(b, 8)), "select all");
        }

        private void OnSelectWithLine(object sender, RoutedEventArgs e)
        {
            var b = SelContainer.BoundingRect;
            if (b.Width <= 0) { Log("Selection: nothing to select."); return; }
            var y = b.Top + b.Height / 2;
            ShowSelection(SelContainer.SelectWithLine(new Point(b.Left - 10, y), new Point(b.Right + 10, y)), "SelectWithLine across the middle");
        }

        private void OnMoveSelected(object sender, RoutedEventArgs e)
        {
            if (SelectedCount() == 0) { Log("Selection: nothing selected."); return; }
            ShowSelection(SelContainer.MoveSelected(new Point(20, 20)), "MoveSelected(20,20)");
        }

        private void OnDeleteSelected(object sender, RoutedEventArgs e)
        {
            if (SelectedCount() == 0) { Log("Selection: nothing selected."); return; }
            var rect = SelContainer.DeleteSelected();
            SelectionBox.Visibility = Visibility.Collapsed;
            Log($"Selection: DeleteSelected removed {rect.Width:0}x{rect.Height:0}; {SelContainer.GetStrokes().Count} stroke(s) left.");
        }

        private void OnCopy(object sender, RoutedEventArgs e)
        {
            SelContainer.CopySelectedToClipboard();
            Log($"Selection: CopySelectedToClipboard; CanPasteFromClipboard={SelContainer.CanPasteFromClipboard()}.");
        }

        private void OnPaste(object sender, RoutedEventArgs e)
        {
            if (!SelContainer.CanPasteFromClipboard()) { Log("Selection: the clipboard has no ink."); return; }
            var rect = SelContainer.PasteFromClipboard(new Point(100, 100));
            Log($"Selection: PasteFromClipboard at (100,100) => {rect.Width:0}x{rect.Height:0}; {SelContainer.GetStrokes().Count} stroke(s).");
        }

        private Inking.InkStroke BuildWave(double x, double y, int points)
        {
            var builder = new Inking.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(SelCanvas.InkPresenter.CopyDefaultDrawingAttributes());
            var list = new List<Point>();
            for (int p = 0; p < points; p++) { list.Add(new Point(x + p * 4, y + Math.Sin(p * 0.5) * 20)); }
            return builder.CreateStroke(list);
        }

        private void OnAddOne(object sender, RoutedEventArgs e)
        {
            SelContainer.AddStroke(BuildWave(_random.NextDouble() * 1400 + 50, _random.NextDouble() * 1000 + 50, 40));
            SelStatus.Text = $"{SelContainer.GetStrokes().Count} stroke(s)";
        }

        private void OnStress500(object sender, RoutedEventArgs e)
        {
            var watch = System.Diagnostics.Stopwatch.StartNew();
            var strokes = new List<Inking.InkStroke>();
            for (int i = 0; i < 500; i++)
            {
                strokes.Add(BuildWave(_random.NextDouble() * 1400 + 50, _random.NextDouble() * 1000 + 50, 24));
            }
            SelContainer.AddStrokes(strokes);
            Log($"Selection: AddStrokes(500) in {watch.ElapsedMilliseconds} ms; {SelContainer.GetStrokes().Count} stroke(s). Pan/zoom must stay smooth.");
        }

        private void OnGetById(object sender, RoutedEventArgs e)
        {
            var strokes = SelContainer.GetStrokes();
            if (strokes.Count == 0) { Log("Selection: no strokes."); return; }
            var id = strokes[strokes.Count - 1].Id;
            var found = SelContainer.GetStrokeById(id);
            Log($"Selection: GetStrokeById({id}) => {(found is null ? "null (BUG)" : "found")}");
        }

        private void OnClearSel(object sender, RoutedEventArgs e)
        {
            SelContainer.Clear();
            SelectionBox.Visibility = Visibility.Collapsed;
            SelStatus.Text = "cleared";
        }

        private void OnCanvasSizeChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready) { return; }
            switch (SizeBox.SelectedIndex)
            {
                // InkCanvas has no intrinsic size, so NaN would collapse it to 0x0; size it to the viewport instead.
                case 0: _fitToWindow = true; FitCanvasToWindow(); break;
                case 2: _fitToWindow = false; SelCanvas.Width = 4000; SelCanvas.Height = 3000; break;
                default: _fitToWindow = false; SelCanvas.Width = 1600; SelCanvas.Height = 1200; break;
            }
            Log($"Selection: canvas {SelCanvas.Width:0}x{SelCanvas.Height:0}. Ink must stay under the pen when scrolled and zoomed.");
        }

        private void FitCanvasToWindow()
        {
            if (SelScroll.ViewportWidth > 0) { SelCanvas.Width = SelScroll.ViewportWidth; }
            if (SelScroll.ViewportHeight > 0) { SelCanvas.Height = SelScroll.ViewportHeight; }
        }

        // ---- 9. Two surfaces --------------------------------------------------------------------

        private void SetUpSurfacesScenario()
        {
            ScrollA.ViewChanged += (_, e) => { if (!e.IsIntermediate) { Log($"Surfaces: A zoom {ScrollA.ZoomFactor:0.##}x, offset ({ScrollA.HorizontalOffset:0},{ScrollA.VerticalOffset:0})"); } };
            ScrollB.ViewChanged += (_, e) => { if (!e.IsIntermediate) { Log($"Surfaces: B zoom {ScrollB.ZoomFactor:0.##}x, offset ({ScrollB.HorizontalOffset:0},{ScrollB.VerticalOffset:0})"); } };
        }

        private void OnOverlayChanged(object sender, RoutedEventArgs e) =>
            SurfaceToolbarB.Visibility = OverlayToolbar.IsChecked == true ? Visibility.Visible : Visibility.Collapsed;

        // ActivateCustomDrying is one-way and must happen before the presenter gets input.
        private void OnCustomDryBChanged(object sender, RoutedEventArgs e)
        {
            if (_synchronizerB is not null)
            {
                CustomDryB.IsChecked = true;
                Log("Surfaces: custom drying on B cannot be turned off; restart the app.");
                return;
            }
            try
            {
                _synchronizerB = SurfaceB.InkPresenter.ActivateCustomDrying();
                SurfaceB.InkPresenter.StrokesCollected += (_, _) =>
                {
                    foreach (var stroke in _synchronizerB.BeginDry())
                    {
                        var line = new Polyline { Stroke = new SolidColorBrush(stroke.DrawingAttributes.Color), StrokeThickness = stroke.DrawingAttributes.Size.Width, StrokeLineJoin = PenLineJoin.Round };
                        foreach (var p in stroke.GetInkPoints()) { line.Points.Add(p.Position); }
                        DryLayerB.Children.Add(line);
                    }
                    _synchronizerB.EndDry();
                };
                Log("Surfaces: custom drying on B; dry ink is now XAML under the scroll/zoom transform.");
            }
            catch (Exception ex)
            {
                CustomDryB.IsChecked = false;
                Log($"Surfaces: ActivateCustomDrying on B threw 0x{ex.HResult:X8} {ex.Message} (expected once B has taken input).");
            }
        }

        private void OnClearSurfaces(object sender, RoutedEventArgs e)
        {
            SurfaceA.InkPresenter.StrokeContainer.Clear();
            if (_synchronizerB is null) { SurfaceB.InkPresenter.StrokeContainer.Clear(); }
            DryLayerB.Children.Clear();
        }

        // ---- 10. Accessibility report ----------------------------------------------------------

        private IEnumerable<FrameworkElement> A11yElements()
        {
            if (_toolbar is not null) { yield return _toolbar; }
            yield return ToolCanvasA;
            yield return ToolCanvasB;
            yield return SurfaceToolbarA;
            yield return SurfaceA;
            yield return ScrollA;
            yield return SurfaceToolbarB;
            yield return SurfaceB;
            yield return ScrollB;
            yield return OverlayToolbar;
            yield return CustomDryB;
            yield return DryCanvas;
            yield return InputCanvas;
            yield return AttrCanvas;
            yield return SelCanvas;
            yield return RunReportButton;
            yield return A11yStatus;
        }

        private (string Report, int Problems, int Peers) BuildA11yReport()
        {
            var report = new StringBuilder();
            report.AppendLine($"InkLab accessibility report ({EngineInUse} compositor)");
            report.AppendLine("element                    type        name                                 rect                      offscreen  focusable  patterns");
            report.AppendLine(new string('-', 150));
            int problems = 0, peers = 0;
            foreach (var element in A11yElements())
            {
                var id = AutomationProperties.GetAutomationId(element);
                if (string.IsNullOrEmpty(id)) { id = string.IsNullOrEmpty(element.Name) ? element.GetType().Name : element.Name; }
                if (!element.IsLoaded)
                {
                    report.AppendLine($"{id,-26} (not loaded; open its tab and run the report again)");
                    continue;
                }
                var peer = FrameworkElementAutomationPeer.FromElement(element) ?? FrameworkElementAutomationPeer.CreatePeerForElement(element);
                if (peer is null)
                {
                    report.AppendLine($"{id,-26} (no peer)");
                    problems++;
                    continue;
                }
                peers++;
                var rect = peer.GetBoundingRectangle();
                bool emptyRect = rect.Width <= 0 || rect.Height <= 0 || double.IsInfinity(rect.Width) || double.IsInfinity(rect.Height);
                bool offscreen = peer.IsOffscreen();
                var rectText = emptyRect ? "EMPTY" : $"{(int)rect.X},{(int)rect.Y} {(int)rect.Width}x{(int)rect.Height}";
                report.AppendLine($"{id,-26} {peer.GetAutomationControlType(),-11} {Trim(peer.GetName(), 36),-36} {rectText,-25} {offscreen,-10} {peer.IsKeyboardFocusable(),-10} {Patterns(peer)}");
                if (element.Visibility == Visibility.Visible && element.IsLoaded && (emptyRect || offscreen)) { problems++; }
            }
            if (_toolbar is not null)
            {
                foreach (var child in _toolbar.Children)
                {
                    if (child is FrameworkElement fe && FrameworkElementAutomationPeer.CreatePeerForElement(fe) is { } peer && string.IsNullOrEmpty(peer.GetName()))
                    {
                        report.AppendLine($"  toolbar child {fe.GetType().Name} has no accessible name");
                        problems++;
                    }
                }
            }
            report.AppendLine();
            report.AppendLine(problems == 0 ? "No loaded, visible element reported a problem." : $"{problems} problem(s): unnamed, empty rectangle or offscreen while visible.");
            return (report.ToString(), problems, peers);
        }

        private void OnRunA11yReport(object sender, RoutedEventArgs e)
        {
            var (report, problems, _) = BuildA11yReport();
            ReportText.Text = report;
            var path = System.IO.Path.Combine(AppContext.BaseDirectory, "a11y-report.txt");
            try { System.IO.File.WriteAllText(path, report); }
            catch (Exception) { path = "(could not write file)"; }
            // A11yStatus is a polite live region, so Narrator announces this.
            A11yStatus.Text = $"Accessibility report complete. {problems} problem(s) found. Saved to {path}";
        }

        private static string Patterns(AutomationPeer peer)
        {
            var found = new List<string>();
            foreach (PatternInterface pattern in Enum.GetValues(typeof(PatternInterface)))
            {
                try { if (peer.GetPattern(pattern) is not null) { found.Add(pattern.ToString()); } }
                catch (Exception) { }
            }
            return found.Count == 0 ? "(none)" : string.Join(",", found);
        }

        private static string Trim(string value, int max) =>
            string.IsNullOrEmpty(value) ? "(unnamed)" : value.Length <= max ? value : value.Substring(0, max - 1) + "\u2026";
    }
}
