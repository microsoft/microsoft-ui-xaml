// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading.Tasks;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Windows.Foundation;
using Windows.Storage;
using Windows.Storage.Streams;
using Inking = Windows.UI.Input.Inking;

namespace InkLab
{
    // Scenarios 1-4: DPI, custom drying, save/load, lifetime.
    public sealed partial class MainWindow
    {
        private InkSynchronizer? _synchronizer;
        private readonly List<(Polyline Line, Rect Bounds)> _dryLines = new();
        private byte[]? _saved;
        private int _savedCount;
        private bool _saveInProgress;
        private DispatcherQueueTimer? _saveTimer;
        private InkCanvas? _lifetimeCanvas;
        private Window? _secondWindow;
        private readonly List<Window> _inkWindows = new();

        // ---- 1. DPI and coordinates -------------------------------------------------------------

        private void SetUpDpiScenario()
        {
            DpiCanvas.SizeChanged += (_, _) => UpdateScaleText();
            DpiCanvas.InkPresenter.StrokeInput.StrokeStarted += (_, args) =>
            {
                var p = args.CurrentPoint.Position;
                Log($"DPI: pen down at ({p.X:0.#}, {p.Y:0.#}) [ink input space, expect DIPs]");
            };
            DpiCanvas.InkPresenter.StrokesCollected += (_, args) =>
            {
                var cursor = CursorInDpiCanvas();
                foreach (var stroke in args.Strokes)
                {
                    var r = stroke.BoundingRect;
                    var inside = r.Right <= DpiCanvas.ActualWidth + 2 && r.Bottom <= DpiCanvas.ActualHeight + 2;
                    Log($"DPI: stroke bounds ({r.X:0},{r.Y:0}) {r.Width:0}x{r.Height:0}; canvas {DpiCanvas.ActualWidth:0}x{DpiCanvas.ActualHeight:0} => {(inside ? "OK (DIPs)" : "OUTSIDE canvas: strokes are not in DIPs")}");

                    // The stroke's last point must be where the pointer was released (in canvas DIPs). A ratio
                    // other than 1 means ink input is not in DIPs (for example the ink root is scaled twice).
                    var points = stroke.GetInkPoints();
                    if (points.Count > 0)
                    {
                        var last = points[points.Count - 1].Position;
                        var match = Math.Abs(last.X - cursor.X) <= 4 && Math.Abs(last.Y - cursor.Y) <= 4;
                        Log($"DPI: stroke ends at ({last.X:0},{last.Y:0}), pointer released at ({cursor.X:0},{cursor.Y:0}) DIPs => " +
                            (match ? "OK (ink input is in DIPs)" : $"MISMATCH x{(cursor.X != 0 ? last.X / cursor.X : 0):0.00}: ink input is not in DIPs"));
                    }
                }
            };
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct NativePoint { public int X; public int Y; }

        [DllImport("user32.dll")] private static extern bool GetCursorPos(out NativePoint point);
        [DllImport("user32.dll")] private static extern IntPtr WindowFromPoint(NativePoint point);
        [DllImport("user32.dll")] private static extern IntPtr GetAncestor(IntPtr hwnd, uint flags);
        [DllImport("user32.dll")] private static extern bool ScreenToClient(IntPtr hwnd, ref NativePoint point);

        private Point CursorInDpiCanvas()
        {
            GetCursorPos(out var pt);
            var top = GetAncestor(WindowFromPoint(pt), 2 /* GA_ROOT */);
            ScreenToClient(top, ref pt);
            var scale = DpiCanvas.XamlRoot.RasterizationScale;
            var origin = DpiCanvas.TransformToVisual(null).TransformPoint(new Point(0, 0));
            return new Point(pt.X / scale - origin.X, pt.Y / scale - origin.Y);
        }

        private void OnAddReferenceStroke(object sender, RoutedEventArgs e)
        {
            var builder = new Inking.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(DpiCanvas.InkPresenter.CopyDefaultDrawingAttributes());
            var w = DpiCanvas.ActualWidth;
            var h = DpiCanvas.ActualHeight;
            var stroke = builder.CreateStroke(new[] { new Point(4, 4), new Point(w / 2, h / 2), new Point(w - 4, h - 4) });
            DpiCanvas.InkPresenter.StrokeContainer.AddStroke(stroke);
            Log($"DPI: added a diagonal from (4,4) to ({w - 4:0},{h - 4:0}) DIPs; it must end at the bottom-right corner.");
        }

        private void OnClearDpi(object sender, RoutedEventArgs e) => DpiCanvas.InkPresenter.StrokeContainer.Clear();

        // ---- 2. Custom drying -------------------------------------------------------------------

        private void SetUpCustomDryScenario()
        {
            var presenter = DryCanvas.InkPresenter;
            _synchronizer = presenter.ActivateCustomDrying();
            presenter.StrokesCollected += OnDryStrokesCollected;

            // With the toolbar eraser the presenter runs in Mode=None, so erasing is the app's job (as in UWP).
            presenter.UnprocessedInput.PointerPressed += (_, args) => EraseAt(args.CurrentPoint.Position);
            presenter.UnprocessedInput.PointerMoved += (_, args) =>
            {
                if (args.CurrentPoint.IsInContact)
                {
                    EraseAt(args.CurrentPoint.Position);
                }
            };
            Log("Custom dry: ActivateCustomDrying() succeeded.");
        }

        private async void OnDryStrokesCollected(InkPresenter sender, InkStrokesCollectedEventArgs args)
        {
            var strokes = _synchronizer!.BeginDry();
            foreach (var stroke in strokes)
            {
                var attributes = stroke.DrawingAttributes;
                var line = new Polyline
                {
                    Stroke = new SolidColorBrush(attributes.Color),
                    StrokeThickness = Math.Max(1, attributes.Size.Width),
                    StrokeLineJoin = PenLineJoin.Round,
                    StrokeStartLineCap = PenLineCap.Round,
                    StrokeEndLineCap = PenLineCap.Round,
                    Opacity = attributes.DrawAsHighlighter ? 0.5 : 1.0,
                };
                foreach (var point in stroke.GetInkPoints())
                {
                    line.Points.Add(point.Position);
                }
                DryLayer.Children.Add(line);
                _dryLines.Add((line, stroke.BoundingRect));
            }

            // The delay widens the window between "app content ready" and EndDry. The wet ink must stay
            // visible until the app content is on screen: no blank frame either way.
            if (DelayEndDry.IsOn)
            {
                await Task.Delay(100);
            }
            _synchronizer.EndDry();
            Log($"Custom dry: dried {strokes.Count} stroke(s) into XAML ({_dryLines.Count} total).");
        }

        private void EraseAt(Point point)
        {
            for (int i = _dryLines.Count - 1; i >= 0; i--)
            {
                var r = _dryLines[i].Bounds;
                if (point.X >= r.Left && point.X <= r.Right && point.Y >= r.Top && point.Y <= r.Bottom)
                {
                    DryLayer.Children.Remove(_dryLines[i].Line);
                    _dryLines.RemoveAt(i);
                    Log("Custom dry: app erased a stroke via UnprocessedInput.");
                }
            }
        }

        private void OnDryToolChanged(InkToolbar sender, object args)
        {
            var mode = DryCanvas.InkPresenter.InputProcessingConfiguration.Mode;
            var tool = sender.ActiveTool?.GetType().Name ?? "(none)";
            var verdict = tool.Contains("Eraser") ? (mode == InkInputProcessingMode.None ? "OK (None, app erases)" : "BUG (expected None)") : "";
            Log($"Custom dry: tool {tool} => Mode={mode} {verdict}");
        }

        private void OnClearDry(object sender, RoutedEventArgs e)
        {
            DryLayer.Children.Clear();
            _dryLines.Clear();
        }

        // ---- 3. Save / Load ---------------------------------------------------------------------

        private void OnAddSaveStroke(object sender, RoutedEventArgs e)
        {
            var container = SaveCanvas.InkPresenter.StrokeContainer;
            var builder = new Inking.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(SaveCanvas.InkPresenter.CopyDefaultDrawingAttributes());
            var y = 20 + 15 * (container.GetStrokes().Count % 10);
            container.AddStroke(builder.CreateStroke(new[] { new Point(20, y), new Point(200, y) }));
            Log($"Save: added a stroke; canvas now has {container.GetStrokes().Count}.");
        }

        private async void OnSave(object sender, RoutedEventArgs e) => await SaveAsync(gif: false);

        private async void OnSaveGif(object sender, RoutedEventArgs e) => await SaveAsync(gif: true);

        // %TEMP%\InkLab\<exe>-<engine>.isf|.gif, overwritten by each save (including auto-save).
        private static string SaveFilePath(bool gif)
        {
            var folder = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "InkLab");
            System.IO.Directory.CreateDirectory(folder);
            var engine = EngineInUse;
            var exe = System.Diagnostics.Process.GetCurrentProcess().ProcessName;
            return System.IO.Path.Combine(folder, $"{exe}-{engine}.{(gif ? "gif" : "isf")}");
        }

        private async Task SaveAsync(bool gif)
        {
            if (_saveInProgress)
            {
                return;
            }
            _saveInProgress = true;
            try
            {
                var container = SaveCanvas.InkPresenter.StrokeContainer;
                var count = container.GetStrokes().Count;
                var stream = new InMemoryRandomAccessStream();
                if (gif)
                {
                    await container.SaveAsync(stream, Inking.InkPersistenceFormat.GifWithEmbeddedIsf);
                }
                else
                {
                    await container.SaveAsync(stream, Inking.InkPersistenceFormat.Isf);
                }
                var bytes = new byte[stream.Size];
                await stream.GetInputStreamAt(0).ReadAsync(bytes.AsBuffer(), (uint)bytes.Length, InputStreamOptions.None);
                _saved = bytes;
                _savedCount = count;
                var file = SaveFilePath(gif);
                System.IO.File.WriteAllBytes(file, bytes);
                Log($"Save: {count} stroke(s), {bytes.Length} bytes ({(gif ? "GIF+ISF" : "ISF")}) -> {file}");
            }
            catch (Exception ex)
            {
                Log($"Save FAILED 0x{ex.HResult:X8} {ex.Message}");
            }
            finally
            {
                _saveInProgress = false;
            }
        }

        private async void OnLoad(object sender, RoutedEventArgs e)
        {
            if (_saved is null)
            {
                Log("Load: save something first.");
                return;
            }
            try
            {
                var container = SaveCanvas.InkPresenter.StrokeContainer;
                var before = container.GetStrokes().Count;
                var stream = new InMemoryRandomAccessStream();
                await stream.WriteAsync(_saved.AsBuffer());
                await container.LoadAsync(stream.GetInputStreamAt(0));
                var after = container.GetStrokes().Count;
                Log($"Load: {before} before, {after} after, {_savedCount} saved => {(after == _savedCount ? "OK (replaced)" : "BUG (appended)")}");
            }
            catch (Exception ex)
            {
                Log($"Load FAILED 0x{ex.HResult:X8} {ex.Message}");
            }
        }

        private void OnSaveLoopToggled(object sender, RoutedEventArgs e)
        {
            if (SaveLoop.IsOn)
            {
                _saveTimer ??= DispatcherQueue.CreateTimer();
                _saveTimer.Interval = TimeSpan.FromMilliseconds(250);
                _saveTimer.Tick += OnSaveTick;
                _saveTimer.Start();
            }
            else if (_saveTimer is not null)
            {
                _saveTimer.Stop();
                _saveTimer.Tick -= OnSaveTick;
            }
        }

        private async void OnSaveTick(DispatcherQueueTimer sender, object args) => await SaveAsync(gif: false);

        // ---- 4. Lifetime / re-parent ------------------------------------------------------------

        private void OnCreateCanvas(object sender, RoutedEventArgs e)
        {
            if (_lifetimeCanvas is not null)
            {
                Log("Lifetime: a canvas already exists.");
                return;
            }
            _lifetimeCanvas = NewCanvas();
            _lifetimeCanvas.InkPresenter.StrokesCollected += (_, args) => Log($"Lifetime: stroke collected on {DescribeHost()}.");
            HostLeft.Child = _lifetimeCanvas;
            Log("Lifetime: canvas created in the left host. Draw on it, then move it.");
        }

        private string DescribeHost()
        {
            if (_lifetimeCanvas is null) { return "(none)"; }
            if (ReferenceEquals(HostLeft.Child, _lifetimeCanvas)) { return "left host"; }
            if (ReferenceEquals(HostRight.Child, _lifetimeCanvas)) { return "right host"; }
            return "second window";
        }

        private void DetachLifetimeCanvas()
        {
            if (ReferenceEquals(HostLeft.Child, _lifetimeCanvas)) { HostLeft.Child = null; }
            if (ReferenceEquals(HostRight.Child, _lifetimeCanvas)) { HostRight.Child = null; }
            if (_secondWindow?.Content is Border b && ReferenceEquals(b.Child, _lifetimeCanvas)) { b.Child = null; }
        }

        private void OnMoveCanvas(object sender, RoutedEventArgs e)
        {
            if (_lifetimeCanvas is null) { Log("Lifetime: create a canvas first."); return; }
            var toRight = !ReferenceEquals(HostRight.Child, _lifetimeCanvas);
            DetachLifetimeCanvas();
            (toRight ? HostRight : HostLeft).Child = _lifetimeCanvas;
            Log($"Lifetime: moved to {DescribeHost()}; strokes={_lifetimeCanvas.InkPresenter.StrokeContainer.GetStrokes().Count}. Ink must still render and accept input.");
        }

        private void OnMoveToSecondWindow(object sender, RoutedEventArgs e)
        {
            if (_lifetimeCanvas is null) { Log("Lifetime: create a canvas first."); return; }
            if (_secondWindow is null)
            {
                _secondWindow = new Window { Title = "InkLab - second XamlRoot", Content = new Border { Background = new SolidColorBrush(Microsoft.UI.Colors.White) } };
                _secondWindow.Closed += (_, _) =>
                {
                    if (_secondWindow?.Content is Border border && ReferenceEquals(border.Child, _lifetimeCanvas))
                    {
                        border.Child = null;
                        _lifetimeCanvas = null;
                        Log("Lifetime: second window closed with the canvas in it (canvas released).");
                    }
                    _secondWindow = null;
                };
                _secondWindow.Activate();
            }
            DetachLifetimeCanvas();
            try
            {
                ((Border)_secondWindow.Content).Child = _lifetimeCanvas;
                Log("Lifetime: moved to a second window (new XamlRoot and HWND). Draw there; move back with 'Move left/right'.");
            }
            catch (Exception ex)
            {
                Log($"Lifetime: move to second window failed 0x{ex.HResult:X8} {ex.Message}");
            }
        }

        private void OnRemoveCanvas(object sender, RoutedEventArgs e)
        {
            DetachLifetimeCanvas();
            _lifetimeCanvas = null;
            GC.Collect();
            GC.WaitForPendingFinalizers();
            Log("Lifetime: canvas removed and released.");
        }

        private async void OnStress(object sender, RoutedEventArgs e)
        {
            var button = (Button)sender;
            button.IsEnabled = false;
            try
            {
                for (int i = 0; i < 50; i++)
                {
                    var canvas = NewCanvas();
                    var host = i % 2 == 0 ? HostLeft : HostRight;
                    host.Child = canvas;
                    await Task.Delay(i % 5 == 0 ? 60 : 16);
                    if (i % 3 == 0)
                    {
                        // Re-parent before destroying to exercise detach/re-attach ordering on the ink queue.
                        host.Child = null;
                        (host == HostLeft ? HostRight : HostLeft).Child = canvas;
                        await Task.Delay(16);
                        (host == HostLeft ? HostRight : HostLeft).Child = null;
                    }
                    else
                    {
                        host.Child = null;
                    }
                    if (i % 10 == 9)
                    {
                        GC.Collect();
                        GC.WaitForPendingFinalizers();
                    }
                }
                Log("Lifetime: 50 add/re-parent/remove cycles completed without a crash.");
            }
            catch (Exception ex)
            {
                Log($"Lifetime: stress FAILED 0x{ex.HResult:X8} {ex.Message}");
            }
            finally
            {
                button.IsEnabled = true;
            }
        }

        private void OnClearSave(object sender, RoutedEventArgs e) => SaveCanvas.InkPresenter.StrokeContainer.Clear();

        private async void OnUseOrphanPresenter(object sender, RoutedEventArgs e)
        {
            var canvas = NewCanvas();
            HostRight.Child = canvas;
            await Task.Delay(100);
            var presenter = canvas.InkPresenter;
            HostRight.Child = null;
            canvas = null;
            for (int i = 0; i < 3; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                await Task.Delay(50);
            }
            try
            {
                var count = presenter.StrokeContainer.GetStrokes().Count;
                Log($"Lifetime: orphan presenter still answered ({count} strokes); the canvas is still alive (the proxy may be keeping it).");
            }
            catch (Exception ex) when (ex.HResult == RO_E_CLOSED)
            {
                Log("Lifetime: orphan presenter threw RO_E_CLOSED => OK (presenter shut down with its canvas).");
            }
            catch (Exception ex)
            {
                Log($"Lifetime: orphan presenter threw 0x{ex.HResult:X8} {ex.Message}");
            }
        }

        // Unpackaged app: the pickers need the window handle before they can be shown.
        private T InitPicker<T>(T picker)
        {
            WinRT.Interop.InitializeWithWindow.Initialize(picker!, WinRT.Interop.WindowNative.GetWindowHandle(this));
            return picker;
        }

        private async void OnSaveFile(object sender, RoutedEventArgs e) => await SaveToFileAsync(gif: false);

        private async void OnSaveFileGif(object sender, RoutedEventArgs e) => await SaveToFileAsync(gif: true);

        private async Task SaveToFileAsync(bool gif)
        {
            try
            {
                var container = SaveCanvas.InkPresenter.StrokeContainer;
                if (container.GetStrokes().Count == 0) { Log("Save to file: nothing to save - draw something first."); return; }
                var picker = InitPicker(new Windows.Storage.Pickers.FileSavePicker
                {
                    SuggestedStartLocation = Windows.Storage.Pickers.PickerLocationId.Desktop,
                    SuggestedFileName = "ink",
                });
                picker.FileTypeChoices.Add(gif ? "GIF with embedded ink" : "Ink Serialized Format", new List<string> { gif ? ".gif" : ".isf" });
                var file = await picker.PickSaveFileAsync();
                if (file is null) { Log("Save to file: cancelled."); return; }
                using (var stream = await file.OpenAsync(FileAccessMode.ReadWrite))
                {
                    stream.Size = 0;
                    if (gif)
                    {
                        // Projected as a SaveAsync overload via [overload("SaveAsync")] in the IDL.
                        await container.SaveAsync(stream.GetOutputStreamAt(0), Inking.InkPersistenceFormat.GifWithEmbeddedIsf);
                    }
                    else
                    {
                        await container.SaveAsync(stream.GetOutputStreamAt(0));
                    }
                }
                LastFileText.Text = $"Last saved: {file.Path}";
                Log($"Save to file: {container.GetStrokes().Count} stroke(s) -> {file.Path}");
            }
            catch (Exception ex)
            {
                Log($"Save to file FAILED 0x{ex.HResult:X8} {ex.Message}");
            }
        }

        private async void OnOpenFile(object sender, RoutedEventArgs e)
        {
            try
            {
                var picker = InitPicker(new Windows.Storage.Pickers.FileOpenPicker { SuggestedStartLocation = Windows.Storage.Pickers.PickerLocationId.Desktop });
                picker.FileTypeFilter.Add(".isf");
                picker.FileTypeFilter.Add(".gif");
                var file = await picker.PickSingleFileAsync();
                if (file is null) { Log("Open file: cancelled."); return; }
                using (var stream = await file.OpenAsync(FileAccessMode.Read))
                {
                    await SaveCanvas.InkPresenter.StrokeContainer.LoadAsync(stream);
                }
                LastFileText.Text = $"Last opened: {file.Path}";
                Log($"Open file: {SaveCanvas.InkPresenter.StrokeContainer.GetStrokes().Count} stroke(s) from {file.Path}");
            }
            catch (Exception ex)
            {
                Log($"Open file FAILED 0x{ex.HResult:X8} {ex.Message}");
            }
        }

        // Unloaded then Loaded again in the same parent: the presenter must survive with its strokes.
        private async void OnReloadCanvas(object sender, RoutedEventArgs e)
        {
            if (_lifetimeCanvas is null) { Log("Lifetime: create a canvas first."); return; }
            var host = ReferenceEquals(HostRight.Child, _lifetimeCanvas) ? HostRight : HostLeft;
            if (!ReferenceEquals(host.Child, _lifetimeCanvas)) { Log("Lifetime: the canvas is not in this window."); return; }
            int unloaded = 0, loaded = 0;
            RoutedEventHandler onUnloaded = (_, _) => unloaded++;
            RoutedEventHandler onLoaded = (_, _) => loaded++;
            _lifetimeCanvas.Unloaded += onUnloaded;
            _lifetimeCanvas.Loaded += onLoaded;
            var before = _lifetimeCanvas.InkPresenter.StrokeContainer.GetStrokes().Count;
            host.Child = null;
            await Task.Delay(100);
            host.Child = _lifetimeCanvas;
            await Task.Delay(100);
            _lifetimeCanvas.Unloaded -= onUnloaded;
            _lifetimeCanvas.Loaded -= onLoaded;
            var after = _lifetimeCanvas.InkPresenter.StrokeContainer.GetStrokes().Count;
            Log($"Lifetime: Unloaded x{unloaded}, Loaded x{loaded}; strokes {before} -> {after} => {(after == before ? "OK" : "BUG (strokes lost)")}. Draw again: input must still work.");
        }

        private void OnCollapseCanvas(object sender, RoutedEventArgs e)
        {
            if (_lifetimeCanvas is null) { Log("Lifetime: create a canvas first."); return; }
            _lifetimeCanvas.Visibility = _lifetimeCanvas.Visibility == Visibility.Visible ? Visibility.Collapsed : Visibility.Visible;
            Log($"Lifetime: canvas Visibility={_lifetimeCanvas.Visibility}. Collapsed ink must not render or take input; Visible restores both.");
        }

        // A separate window with its own toolbar and canvas; any number can be open at once.
        private void OnNewInkWindow(object sender, RoutedEventArgs e) => OpenInkWindow();

        private Window OpenInkWindow()
        {
            var canvas = NewCanvas();
            var toolbar = new InkToolbar { TargetInkCanvas = canvas };
            var grid = new Grid { Background = new SolidColorBrush(Microsoft.UI.Colors.White) };
            grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            grid.RowDefinitions.Add(new RowDefinition());
            Grid.SetRow(canvas, 1);
            grid.Children.Add(toolbar);
            grid.Children.Add(canvas);
            var window = new Window { Title = $"InkLab - ink window {_inkWindows.Count + 1} [{EngineInUse}]", Content = grid };
            _inkWindows.Add(window);
            window.Closed += (_, _) => _inkWindows.Remove(window);
            canvas.InkPresenter.StrokesCollected += (_, args) => Log($"Lifetime: {args.Strokes.Count} stroke(s) collected in '{window.Title}'.");
            window.Activate();
            Log($"Lifetime: opened '{window.Title}'. Ink in each window must work independently; close them in any order.");
            return window;
        }
    }
}