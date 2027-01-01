// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading.Tasks;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Windows.Storage.Streams;
using Windows.UI.Core;
using Inking = Windows.UI.Input.Inking;

namespace InkLab
{
    // --selftest: exercises the ink APIs on canvases and toolbars it creates itself, writes one PASS / FAIL / SKIP / INFO
    // line per check to the log (default %TEMP%\InkLab\<exe>-<engine>-selftest.log) and exits with the FAIL count.
    // Pointer input is not synthesized; Run-Smoke.ps1 -Draw covers real input.
    public sealed partial class MainWindow
    {
        private StreamWriter? _selfTestWriter;
        private bool _selfTestRunning;
        private int _pass, _fail, _skip;

        private void SelfTestRecord(string status, string line)
        {
            if (!_selfTestRunning) { return; }
            switch (status)
            {
                case "PASS": _pass++; break;
                case "FAIL": _fail++; break;
                case "SKIP": _skip++; break;
            }
            _selfTestWriter?.WriteLine(line);
            _selfTestWriter?.Flush();
        }

        private static string DefaultSelfTestLog()
        {
            var folder = Path.Combine(Path.GetTempPath(), "InkLab");
            Directory.CreateDirectory(folder);
            return Path.Combine(folder, $"{Process.GetCurrentProcess().ProcessName}-{EngineInUse}-selftest.log");
        }

        private async Task RunSelfTestAsync(bool exitWhenDone)
        {
            if (_selfTestRunning) { return; }
            var path = App.SelfTestLogPath ?? DefaultSelfTestLog();
            _pass = _fail = _skip = 0;
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
                _selfTestWriter = new StreamWriter(path, append: false);
            }
            catch (Exception ex)
            {
                Log($"Self-test: cannot write {path}: {ex.Message}");
            }
            _selfTestRunning = true;
            SelfTestButton.IsEnabled = false;
            SelfTestHost.Visibility = Visibility.Visible;
            try
            {
                await RunSelfTestChecksAsync();
            }
            catch (Exception ex)
            {
                Report("SELFTEST", "FAIL", $"aborted: 0x{ex.HResult:X8} {ex}");
            }
            finally
            {
                var summary = $"SUMMARY pass={_pass} fail={_fail} skip={_skip}";
                Log(summary);
                _selfTestWriter?.WriteLine(summary);
                _selfTestWriter?.Dispose();
                _selfTestWriter = null;
                _selfTestRunning = false;
                SelfTestHost.Visibility = Visibility.Collapsed;
                SelfTestToolbarHost.Children.Clear();
                SelfTestHostA.Child = null;
                SelfTestHostB.Child = null;
                UseParityTabTargets();
                SelfTestButton.IsEnabled = true;
                Log($"Self-test log: {path}");
            }
            if (exitWhenDone)
            {
                Environment.Exit(_fail);
            }
        }

        private async Task Check(string id, string name, Func<Task> body)
        {
            try { await body(); }
            catch (Exception ex) { Report(id, "FAIL", $"{name} threw 0x{ex.HResult:X8} {ex.GetType().Name}: {ex.Message}"); }
        }

        private Task Check(string id, string name, Action body) => Check(id, name, () => { body(); return Task.CompletedTask; });

        private static async Task WaitLoaded(FrameworkElement element, int settleMs = 150)
        {
            for (int i = 0; i < 100 && !element.IsLoaded; i++) { await Task.Delay(20); }
            await Task.Delay(settleMs);
        }

        private static Inking.InkStroke Line(InkPresenter presenter, double x0, double y0, double x1, double y1)
        {
            var builder = new Inking.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(presenter.CopyDefaultDrawingAttributes());
            return builder.CreateStroke(new[] { new Point(x0, y0), new Point((x0 + x1) / 2, (y0 + y1) / 2), new Point(x1, y1) });
        }

        private static string ModuleInfo(string name)
        {
            var module = Process.GetCurrentProcess().Modules.Cast<ProcessModule>()
                .FirstOrDefault(m => string.Equals(m.ModuleName, name, StringComparison.OrdinalIgnoreCase));
            return module is null ? $"{name} not loaded" : $"{module.FileName} ({module.FileVersionInfo.FileVersion}, {File.GetLastWriteTime(module.FileName):yyyy-MM-dd HH:mm})";
        }

        private InkToolbar NewSelfTestToolbar(InkToolbarInitialControls controls = InkToolbarInitialControls.All)
        {
            var toolbar = new InkToolbar { InitialControls = controls };
            SelfTestToolbarHost.Children.Add(toolbar);
            return toolbar;
        }

        private async Task RunSelfTestChecksAsync()
        {
            Report("ENV", "INFO", $"InkLab (C#) {Environment.ProcessPath}; compositor {App.CompositorStatus}, in use {EngineInUse}; INK_CONTAINER_PARITY={ContainerParity}, INK_STENCIL_PARITY={StencilParity}");
            Report("ENV", "INFO", ModuleInfo("Microsoft.UI.Xaml.dll"));
            Report("ENV", "INFO", ModuleInfo("Microsoft.UI.Xaml.Controls.dll"));

            var a = NewCanvas();
            var b = NewCanvas();
            SelfTestHostA.Child = a;
            SelfTestHostB.Child = b;
            await WaitLoaded(a);
            await WaitLoaded(b);
            var pa = a.InkPresenter;
            var container = pa.StrokeContainer;

            await Check("S01", "compositor", () =>
            {
                if (!App.SystemRequested) { Verdict("S01", EngineInUse == "lifted", $"lifted requested, in use {EngineInUse}"); }
                else if (EngineInUse == "system") { Verdict("S01", true, "system requested and in use"); }
                else if (App.CompositorStatus.Contains("=> True")) { Verdict("S01", false, $"system engaged ({App.CompositorStatus}) but the root visual is on the lifted compositor"); }
                else { Report("S01", "SKIP", $"system compositor refused ({App.CompositorStatus}); it needs the LAF token or the RenderingEngine\\Switcher registry override"); }
            });

            await Check("S02", "InputDeviceTypes", () =>
            {
                pa.InputDeviceTypes = CoreInputDeviceTypes.Pen;
                var pen = pa.InputDeviceTypes;
                pa.InputDeviceTypes = AllDevices;
                Verdict("S02", pen == CoreInputDeviceTypes.Pen && pa.InputDeviceTypes == AllDevices, $"Pen => {pen}; all => {pa.InputDeviceTypes}");
            });

            await Check("S03", "IsInputEnabled", () =>
            {
                pa.IsInputEnabled = false;
                var off = pa.IsInputEnabled;
                pa.IsInputEnabled = true;
                Verdict("S03", !off && pa.IsInputEnabled, $"false => {off}; true => {pa.IsInputEnabled}");
            });

            await Check("S04", "InputProcessingConfiguration", () =>
            {
                var config = pa.InputProcessingConfiguration;
                var seen = new List<string>();
                foreach (var mode in new[] { InkInputProcessingMode.None, InkInputProcessingMode.Erasing, InkInputProcessingMode.Inking })
                {
                    config.Mode = mode;
                    seen.Add($"{mode}=>{config.Mode}");
                }
                config.RightDragAction = InkInputRightDragAction.AllowProcessing;
                var allow = config.RightDragAction;
                config.RightDragAction = InkInputRightDragAction.LeaveUnprocessed;
                var ok = seen.All(s => s.Split("=>")[0] == s.Split("=>")[1]) && allow == InkInputRightDragAction.AllowProcessing && config.RightDragAction == InkInputRightDragAction.LeaveUnprocessed;
                Verdict("S04", ok, $"Mode {string.Join(", ", seen)}; RightDragAction AllowProcessing=>{allow}, LeaveUnprocessed=>{config.RightDragAction}");
            });

            await Check("S05", "InputConfiguration", () =>
            {
                var config = pa.InputConfiguration;
                var barrel = config.IsPrimaryBarrelButtonInputEnabled;
                var eraser = config.IsEraserInputEnabled;
                config.IsPrimaryBarrelButtonInputEnabled = !barrel;
                config.IsEraserInputEnabled = !eraser;
                var ok = config.IsPrimaryBarrelButtonInputEnabled == !barrel && config.IsEraserInputEnabled == !eraser;
                config.IsPrimaryBarrelButtonInputEnabled = barrel;
                config.IsEraserInputEnabled = eraser;
                Verdict("S05", ok, $"defaults barrel={barrel} eraser={eraser}; both toggled and restored");
            });

            await Check("S06", "HighContrastAdjustment", () =>
            {
                var seen = new List<string>();
                var ok = true;
                foreach (InkHighContrastAdjustment value in Enum.GetValues(typeof(InkHighContrastAdjustment)))
                {
                    pa.HighContrastAdjustment = value;
                    ok &= pa.HighContrastAdjustment == value;
                    seen.Add($"{value}=>{pa.HighContrastAdjustment}");
                }
                pa.HighContrastAdjustment = InkHighContrastAdjustment.UseSystemColorsWhenNecessary;
                Verdict("S06", ok, string.Join(", ", seen));
            });

            await Check("S07", "drawing attributes", () =>
            {
                var pen = new Inking.InkDrawingAttributes
                {
                    Color = Microsoft.UI.Colors.Red, Size = new Size(7, 7), FitToCurve = false, IgnorePressure = true, IgnoreTilt = true,
                    PenTip = Inking.PenTipShape.Rectangle,
                };
                pa.UpdateDefaultDrawingAttributes(pen);
                var p = pa.CopyDefaultDrawingAttributes();
                var penOk = p.Color == Microsoft.UI.Colors.Red && Math.Abs(p.Size.Width - 7) < 0.01 && !p.FitToCurve && p.IgnorePressure && p.IgnoreTilt && p.PenTip == Inking.PenTipShape.Rectangle;

                var pencil = Inking.InkDrawingAttributes.CreateForPencil();
                pencil.PencilProperties.Opacity = 0.5;
                pa.UpdateDefaultDrawingAttributes(pencil);
                var c = pa.CopyDefaultDrawingAttributes();
                var pencilOk = c.Kind == Inking.InkDrawingAttributesKind.Pencil && Math.Abs(c.PencilProperties.Opacity - 0.5) < 0.01;

                pa.UpdateDefaultDrawingAttributes(new Inking.InkDrawingAttributes { DrawAsHighlighter = true, Color = Microsoft.UI.Colors.Yellow, Size = new Size(10, 10) });
                var h = pa.CopyDefaultDrawingAttributes();
                var highlighterOk = h.DrawAsHighlighter && h.Color == Microsoft.UI.Colors.Yellow;

                var copy = pa.CopyDefaultDrawingAttributes();
                copy.Color = Microsoft.UI.Colors.Blue;
                var isCopy = pa.CopyDefaultDrawingAttributes().Color == Microsoft.UI.Colors.Yellow;
                pa.UpdateDefaultDrawingAttributes(new Inking.InkDrawingAttributes());
                Verdict("S07", penOk && pencilOk && highlighterOk && isCopy, $"pen={penOk}, pencil={pencilOk}, highlighter={highlighterOk}, CopyDefaultDrawingAttributes returns a copy={isCopy}");
            });

            await Check("S08", "SetPredefinedConfiguration", () =>
            {
                pa.SetPredefinedConfiguration(Inking.InkPresenterPredefinedConfiguration.SimpleMultiplePointer);
                pa.SetPredefinedConfiguration(Inking.InkPresenterPredefinedConfiguration.SimpleSinglePointer);
                Verdict("S08", true, "SimpleMultiplePointer and SimpleSinglePointer accepted");
            });

            await Check("S09", "stroke container", () =>
            {
                container.Clear();
                container.AddStroke(Line(pa, 20, 20, 200, 20));
                container.AddStrokes(new[] { Line(pa, 20, 60, 200, 60), Line(pa, 20, 100, 200, 100), Line(pa, 20, 140, 200, 140) });
                var strokes = container.GetStrokes();
                var byId = container.GetStrokeById(strokes[2].Id);
                var bounds = container.BoundingRect;
                Verdict("S09", strokes.Count == 4 && byId?.Id == strokes[2].Id && bounds.Width > 150 && bounds.Height > 100,
                    $"AddStroke+AddStrokes => {strokes.Count} (expected 4), GetStrokeById found={byId is not null}, BoundingRect {bounds.Width:0}x{bounds.Height:0}");
            });

            await Check("S10", "selection", () =>
            {
                var b0 = container.BoundingRect;
                var all = container.SelectWithPolyLine(RectLoop(b0, 10));
                var selected = container.GetStrokes().Count(s => s.Selected);
                var moved = container.MoveSelected(new Point(10, 10));
                foreach (var s in container.GetStrokes()) { s.Selected = false; }
                var line = container.SelectWithLine(new Point(0, 70), new Point(400, 70));
                var lineSelected = container.GetStrokes().Count(s => s.Selected);
                container.DeleteSelected();
                var left = container.GetStrokes().Count;
                Verdict("S10", selected == 4 && Math.Abs(moved.X - all.X - 10) < 1 && lineSelected == 1 && left == 3,
                    $"SelectWithPolyLine selected {selected}/4, MoveSelected x {all.X:0}->{moved.X:0}, SelectWithLine selected {lineSelected} (expected 1), DeleteSelected left {left} (expected 3)");
            });

            await Check("S11", "clipboard", async () =>
            {
                container.GetStrokes()[0].Selected = true;
                container.CopySelectedToClipboard();
                await Task.Delay(100);
                var can = container.CanPasteFromClipboard();
                var before = container.GetStrokes().Count;
                var rect = can ? container.PasteFromClipboard(new Point(250, 250)) : default;
                var after = container.GetStrokes().Count;
                Verdict("S11", can && after == before + 1 && rect.Width > 0, $"CanPasteFromClipboard={can}, paste {before}->{after}, rect {rect.Width:0}x{rect.Height:0}");
            });

            await Check("S12", "save/load", async () =>
            {
                var saved = container.GetStrokes().Count;
                var isf = new InMemoryRandomAccessStream();
                await container.SaveAsync(isf);
                var gif = new InMemoryRandomAccessStream();
                await container.SaveAsync(gif, Inking.InkPersistenceFormat.GifWithEmbeddedIsf);
                var header = new byte[3];
                await gif.GetInputStreamAt(0).ReadAsync(header.AsBuffer(), 3, InputStreamOptions.None);
                var isGif = System.Text.Encoding.ASCII.GetString(header) == "GIF";
                container.AddStroke(Line(pa, 20, 300, 200, 300));
                await container.LoadAsync(isf.GetInputStreamAt(0));
                var afterIsf = container.GetStrokes().Count;
                container.Clear();
                await container.LoadAsync(gif.GetInputStreamAt(0));
                var afterGif = container.GetStrokes().Count;
                Verdict("S12", isf.Size > 0 && isGif && afterIsf == saved && afterGif == saved,
                    $"ISF {isf.Size} bytes, GIF {gif.Size} bytes (GIF header={isGif}); LoadAsync(ISF) => {afterIsf}, LoadAsync(GIF) => {afterGif} (expected {saved}, replace not append)");
            });

            await Check("S13", "events and back-pointers", () =>
            {
                TypedEventHandler<InkPresenter, InkStrokesCollectedEventArgs> collected = (_, _) => { };
                TypedEventHandler<InkPresenter, InkStrokesErasedEventArgs> erased = (_, _) => { };
                TypedEventHandler<InkStrokeInput, PointerEventArgs> stroke = (_, _) => { };
                TypedEventHandler<InkUnprocessedInput, PointerEventArgs> raw = (_, _) => { };
                pa.StrokesCollected += collected; pa.StrokesErased += erased;
                pa.StrokeInput.StrokeStarted += stroke; pa.StrokeInput.StrokeContinued += stroke; pa.StrokeInput.StrokeEnded += stroke; pa.StrokeInput.StrokeCanceled += stroke;
                var u = pa.UnprocessedInput;
                u.PointerEntered += raw; u.PointerHovered += raw; u.PointerExited += raw; u.PointerPressed += raw; u.PointerMoved += raw; u.PointerReleased += raw; u.PointerLost += raw;
                pa.StrokesCollected -= collected; pa.StrokesErased -= erased;
                pa.StrokeInput.StrokeStarted -= stroke; pa.StrokeInput.StrokeContinued -= stroke; pa.StrokeInput.StrokeEnded -= stroke; pa.StrokeInput.StrokeCanceled -= stroke;
                u.PointerEntered -= raw; u.PointerHovered -= raw; u.PointerExited -= raw; u.PointerPressed -= raw; u.PointerMoved -= raw; u.PointerReleased -= raw; u.PointerLost -= raw;
                var ok = ReferenceEquals(pa.StrokeInput.InkPresenter, pa) && ReferenceEquals(pa.UnprocessedInput.InkPresenter, pa) && ReferenceEquals(pa.StrokeInput, pa.StrokeInput);
                Verdict("S13", ok, "StrokesCollected/Erased, StrokeInput (4) and UnprocessedInput (7) events add/remove; StrokeInput.InkPresenter and UnprocessedInput.InkPresenter return the presenter");
            });

            await Check("S14", "CoreWetStrokeUpdateSource", () =>
            {
                var source = CoreWetStrokeUpdateSource.Create(pa);
                var again = CoreWetStrokeUpdateSource.Create(pa);
                TypedEventHandler<CoreWetStrokeUpdateSource, Inking.Core.CoreWetStrokeUpdateEventArgs> handler = (_, _) => { };
                source.WetStrokeStarting += handler; source.WetStrokeContinuing += handler; source.WetStrokeStopping += handler; source.WetStrokeCompleted += handler; source.WetStrokeCanceled += handler;
                source.WetStrokeStarting -= handler; source.WetStrokeContinuing -= handler; source.WetStrokeStopping -= handler; source.WetStrokeCompleted -= handler; source.WetStrokeCanceled -= handler;
                Verdict("S14", ReferenceEquals(source, again) && ReferenceEquals(source.InkPresenter, pa), $"Create returns the same instance={ReferenceEquals(source, again)}, InkPresenter back-pointer={ReferenceEquals(source.InkPresenter, pa)}; 5 events add/remove");
            });

            await Check("S15", "ActivateCustomDrying", async () =>
            {
                var dry = NewCanvas();
                var sync = dry.InkPresenter.ActivateCustomDrying();
                SelfTestHostB.Child = dry;
                await WaitLoaded(dry);
                var strokes = sync.BeginDry();
                sync.EndDry();
                SelfTestHostB.Child = b;
                await WaitLoaded(b);
                Verdict("S15", sync is not null && strokes is not null, $"ActivateCustomDrying before load returned a synchronizer; BeginDry with nothing collected => {strokes?.Count} stroke(s); EndDry ok");
            });

            await RunToolbarSelfTestsAsync(a, b);
            await RunLifetimeSelfTestsAsync();
            SelfTestHostA.Child = a;
            SelfTestHostB.Child = b;
            await WaitLoaded(a);
            await WaitLoaded(b);

            await Check("S30", "500-stroke stress", () =>
            {
                var watch = Stopwatch.StartNew();
                container.Clear();
                var strokes = new List<Inking.InkStroke>();
                for (int i = 0; i < 500; i++) { strokes.Add(Line(pa, 10 + i % 50 * 6, 10 + i / 50 * 20, 40 + i % 50 * 6, 20 + i / 50 * 20)); }
                container.AddStrokes(strokes);
                var count = container.GetStrokes().Count;
                container.Clear();
                Verdict("S30", count == 500, $"AddStrokes(500) => {count}, {watch.ElapsedMilliseconds} ms including Clear");
            });

            await Check("S31", "accessibility peers", () =>
            {
                var canvasPeer = FrameworkElementAutomationPeer.CreatePeerForElement(a);
                var toolbar = (InkToolbar)SelfTestToolbarHost.Children[0];
                // Only buttons the toolbar actually hosts: like UWP (RS2+), it does not show an InkToolbarRulerButton.
                var unnamedTypes = toolbar.Children.OfType<FrameworkElement>()
                    .Where(fe => fe.IsLoaded)
                    .Where(fe => FrameworkElementAutomationPeer.CreatePeerForElement(fe) is not { } p || string.IsNullOrEmpty(p.GetName()))
                    .Select(fe => fe.GetType().Name).ToList();
                var unnamed = unnamedTypes.Count;
                var toolbarPeer = FrameworkElementAutomationPeer.CreatePeerForElement(toolbar);
                var (_, problems, peers) = BuildA11yReport();
                Verdict("S31", canvasPeer is not null && toolbarPeer is not null && unnamed == 0,
                    $"InkCanvas peer={canvasPeer?.GetAutomationControlType().ToString() ?? "null"}, InkToolbar peer={toolbarPeer?.GetAutomationControlType().ToString() ?? "null"}, toolbar children without a name={unnamed} [{string.Join(",", unnamedTypes)}]; main-window report: {peers} loaded peers, {problems} problem(s)");
            });

            await Check("S32", "DPI", () =>
            {
                var scale = a.XamlRoot.RasterizationScale;
                container.Clear();
                container.AddStroke(Line(pa, 4, 4, a.ActualWidth - 4, a.ActualHeight - 4));
                var r = container.BoundingRect;
                container.Clear();
                var inside = r.Right <= a.ActualWidth + 4 && r.Bottom <= a.ActualHeight + 4;
                Verdict("S32", scale > 0 && inside, $"RasterizationScale={scale:0.##}; DIP diagonal bounds right/bottom {r.Right:0}/{r.Bottom:0} within canvas {a.ActualWidth:0}x{a.ActualHeight:0}");
            });

            // P1-P14 on the self-test canvases and a fresh toolbar with a ruler button.
            SelfTestToolbarHost.Children.Clear();
            var parityToolbar = NewSelfTestToolbar();
            var rulerButton = new InkToolbarRulerButton();
            parityToolbar.Children.Add(rulerButton);
            parityToolbar.TargetInkCanvas = a;
            _pA = a;
            _pB = b;
            _pToolbar = parityToolbar;
            _pRulerButton = rulerButton;
            HookParityToolbar(parityToolbar);
            await WaitLoaded(parityToolbar, 300);
            a.InkPresenter.StrokeContainer.Clear();
            await ParitySaveProgress();
            await ParityLoadProgress();
            await ParityStandalone();
            await ParityRecognition();
            await ParityAssign();
            await ParityShare();
            await ParityHaptics();
            await ParityRuler();
            await ParityProtractor();
            await ParityStencilTypes();
            await ParityRulerButton();
            await ParityStencilArgs();
            await ParityRetarget();
            await ParityHighContrast();
        }

        private async Task RunToolbarSelfTestsAsync(InkCanvas a, InkCanvas b)
        {
            await Check("S16", "InitialControls", async () =>
            {
                var results = new List<string>();
                var ok = true;
                foreach (var (controls, pens, eraser) in new[]
                {
                    (InkToolbarInitialControls.All, true, true),
                    (InkToolbarInitialControls.None, false, false),
                    (InkToolbarInitialControls.PensOnly, true, false),
                    (InkToolbarInitialControls.AllExceptPens, false, true),
                })
                {
                    SelfTestToolbarHost.Children.Clear();
                    var toolbar = NewSelfTestToolbar(controls);
                    toolbar.TargetInkCanvas = a;
                    await WaitLoaded(toolbar);
                    var hasPen = toolbar.GetToolButton(InkToolbarTool.BallpointPen) is not null;
                    var hasEraser = toolbar.GetToolButton(InkToolbarTool.Eraser) is not null;
                    ok &= hasPen == pens && hasEraser == eraser;
                    results.Add($"{controls}: pen={hasPen} eraser={hasEraser}");
                }
                Verdict("S16", ok, string.Join("; ", results));
            });

            SelfTestToolbarHost.Children.Clear();
            var tb = NewSelfTestToolbar();
            tb.TargetInkCanvas = a;
            await WaitLoaded(tb, 300);
            int toolChanged = 0, attrsChanged = 0, stencilChanged = 0;
            tb.ActiveToolChanged += (_, _) => toolChanged++;
            tb.InkDrawingAttributesChanged += (_, _) => attrsChanged++;
            tb.IsStencilButtonCheckedChanged += (_, _) => stencilChanged++;
            tb.EraseAllClicked += (_, _) => { };

            await Check("S17", "placement and orientation", () =>
            {
                var ok = true;
                foreach (InkToolbarButtonFlyoutPlacement p in Enum.GetValues(typeof(InkToolbarButtonFlyoutPlacement)))
                {
                    tb.ButtonFlyoutPlacement = p;
                    ok &= tb.ButtonFlyoutPlacement == p;
                }
                tb.Orientation = Orientation.Vertical;
                var vertical = tb.Orientation;
                tb.Orientation = Orientation.Horizontal;
                tb.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Auto;
                Verdict("S17", ok && vertical == Orientation.Vertical, $"all 5 ButtonFlyoutPlacement values round-trip={ok}; Orientation Vertical=>{vertical}");
            });

            await Check("S18", "ActiveTool", async () =>
            {
                var before = toolChanged;
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.Pencil);
                await Task.Delay(100);
                var pencil = a.InkPresenter.CopyDefaultDrawingAttributes().Kind == Inking.InkDrawingAttributesKind.Pencil;
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.Highlighter);
                await Task.Delay(100);
                var highlighter = a.InkPresenter.CopyDefaultDrawingAttributes().DrawAsHighlighter;
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.Eraser);
                await Task.Delay(100);
                var erasing = a.InkPresenter.InputProcessingConfiguration.Mode == InkInputProcessingMode.Erasing;
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.BallpointPen);
                await Task.Delay(100);
                var inking = a.InkPresenter.InputProcessingConfiguration.Mode == InkInputProcessingMode.Inking;
                var events = toolChanged - before;
                Verdict("S18", pencil && highlighter && erasing && inking && events >= 4,
                    $"pencil kind={pencil}, highlighter={highlighter}, eraser => Erasing={erasing}, ballpoint => Inking={inking}, ActiveToolChanged x{events}");
            });

            await Check("S19", "pen button", async () =>
            {
                var pen = (InkToolbarPenButton)tb.GetToolButton(InkToolbarTool.BallpointPen);
                var before = attrsChanged;
                pen.SelectedBrushIndex = pen.Palette.Count > 3 ? 3 : 1;
                pen.SelectedStrokeWidth = 12;
                await Task.Delay(150);
                var attrs = a.InkPresenter.CopyDefaultDrawingAttributes();
                var brush = (pen.SelectedBrush as SolidColorBrush)?.Color;
                var ok = attrs.Color == brush && Math.Abs(attrs.Size.Width - 12) < 0.5 && attrsChanged > before;
                Verdict("S19", ok, $"palette {pen.Palette.Count} brushes, width {pen.MinStrokeWidth:0}-{pen.MaxStrokeWidth:0}; after index {pen.SelectedBrushIndex} + width 12: target color {attrs.Color} (brush {brush}), size {attrs.Size.Width:0.#}, InkDrawingAttributesChanged x{attrsChanged - before}");
            });

            await Check("S20", "eraser clear-all", () =>
            {
                var eraser = (InkToolbarEraserButton)tb.GetToolButton(InkToolbarTool.Eraser);
                var initial = eraser.IsClearAllVisible;
                eraser.IsClearAllVisible = false;
                var off = eraser.IsClearAllVisible;
                eraser.IsClearAllVisible = true;
                Verdict("S20", initial && !off && eraser.IsClearAllVisible, $"IsClearAllVisible default={initial}, false=>{off}; EraseAllClicked subscribed (clicking it is manual)");
            });

            await Check("S21", "custom buttons", async () =>
            {
                var calligraphy = new CalligraphyPen();
                var penButton = new InkToolbarCustomPenButton
                {
                    CustomPen = calligraphy,
                    Palette = new List<Brush> { new SolidColorBrush(Microsoft.UI.Colors.DarkRed) },
                    ConfigurationContent = new InkToolbarPenConfigurationControl(),
                };
                var toolButton = new InkToolbarCustomToolButton { ConfigurationContent = new TextBlock { Text = "tool" } };
                var toggle = new InkToolbarCustomToggleButton();
                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(penButton, "Calligraphy pen");
                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(toolButton, "Custom tool");
                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(toggle, "Custom toggle");
                tb.Children.Add(penButton);
                tb.Children.Add(toolButton);
                tb.Children.Add(toggle);
                await Task.Delay(200);
                tb.ActiveTool = penButton;
                await Task.Delay(150);
                var attrs = a.InkPresenter.CopyDefaultDrawingAttributes();
                var customPenOk = calligraphy.CreateCount > 0 && attrs.PenTip == Inking.PenTipShape.Rectangle && attrs.IgnorePressure;
                tb.ActiveTool = toolButton;
                await Task.Delay(150);
                var mode = a.InkPresenter.InputProcessingConfiguration.Mode;
                var foundToggle = tb.GetToggleButton(InkToolbarToggle.Custom);
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.BallpointPen);
                await Task.Delay(100);
                Verdict("S21", customPenOk && mode == InkInputProcessingMode.None,
                    $"CustomPen override CreateInkDrawingAttributesCore called x{calligraphy.CreateCount} (expected >0), tip {attrs.PenTip} (expected Rectangle), IgnorePressure={attrs.IgnorePressure}; custom tool => Mode {mode} (expected None); GetToggleButton(Custom)={(foundToggle is null ? "null" : "found")} (UWP returns null for Custom)");
            });

            await Check("S22", "target switching", async () =>
            {
                tb.TargetInkCanvas = a;
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.Pencil);
                await Task.Delay(100);
                tb.TargetInkCanvas = b;
                await Task.Delay(100);
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.Highlighter);
                await Task.Delay(100);
                var aKind = a.InkPresenter.CopyDefaultDrawingAttributes().Kind;
                var bHighlighter = b.InkPresenter.CopyDefaultDrawingAttributes().DrawAsHighlighter;
                tb.TargetInkCanvas = null;
                tb.TargetInkPresenter = a.InkPresenter;
                await Task.Delay(100);
                var presenterTarget = ReferenceEquals(tb.TargetInkPresenter, a.InkPresenter);
                tb.ActiveTool = tb.GetToolButton(InkToolbarTool.BallpointPen);
                await Task.Delay(100);
                var aBack = a.InkPresenter.CopyDefaultDrawingAttributes().Kind;
                tb.TargetInkPresenter = null;
                tb.TargetInkCanvas = a;
                Verdict("S22", aKind == Inking.InkDrawingAttributesKind.Pencil && bHighlighter && presenterTarget && aBack == Inking.InkDrawingAttributesKind.Default,
                    $"A kept pencil after retarget={aKind}, B highlighter={bHighlighter}, TargetInkPresenter round-trip={presenterTarget}, ballpoint via TargetInkPresenter => A {aBack}");
            });

            await Check("S23", "stencil button", async () =>
            {
                var stencil = (InkToolbarStencilButton)tb.GetMenuButton(InkToolbarMenuKind.Stencil);
                var before = stencilChanged;
                stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                tb.IsStencilButtonChecked = true;
                await Task.Delay(200);
                var ruler = stencil.Ruler?.IsVisible ?? false;
                // As in UWP, changing SelectedStencil hides the old stencil and unchecks the button.
                stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                await Task.Delay(100);
                var rulerHiddenBySwitch = !(stencil.Ruler?.IsVisible ?? false);
                // UWP unchecks only the toggle, so IsStencilButtonChecked is still true; reset it so true is a change.
                tb.IsStencilButtonChecked = false;
                tb.IsStencilButtonChecked = true;
                await Task.Delay(200);
                var protractor = stencil.Protractor?.IsVisible ?? false;
                tb.IsStencilButtonChecked = false;
                await Task.Delay(200);
                var hidden = !(stencil.Ruler?.IsVisible ?? false) && !(stencil.Protractor?.IsVisible ?? false);
                // Main has no MUX protractor type, so StencilButton.Protractor stays null there.
                var protractorOk = protractor || (!StencilParity && stencil.Protractor is null);
                Verdict("S23", ruler && rulerHiddenBySwitch && protractorOk && hidden && stencilChanged > before,
                    $"ruler shown={ruler}, ruler hidden by switching SelectedStencil={rulerHiddenBySwitch}, protractor shown={protractor} (Protractor {(stencil.Protractor is null ? "null" : "exists")}), both hidden after uncheck={hidden}, IsStencilButtonCheckedChanged x{stencilChanged - before}; IsRulerItemVisible={stencil.IsRulerItemVisible}, IsProtractorItemVisible={stencil.IsProtractorItemVisible}");
            });

            await Check("S24", "ruler toggle", async () =>
            {
                var rulerButton = new InkToolbarRulerButton();
                tb.Children.Add(rulerButton);
                await Task.Delay(200);
                var stencil = (InkToolbarStencilButton)tb.GetMenuButton(InkToolbarMenuKind.Stencil);
                tb.IsRulerButtonChecked = true;
                await Task.Delay(150);
                var found = tb.GetToggleButton(InkToolbarToggle.Ruler);
                var shown = stencil.Ruler?.IsVisible ?? false;
                var buttonChecked = found?.IsChecked == true;
                tb.IsRulerButtonChecked = false;
                await Task.Delay(150);
                var hidden = !(stencil.Ruler?.IsVisible ?? false);
                Verdict("S24", found is not null && shown && hidden, $"GetToggleButton(Ruler)={(found is null ? "null" : "found")}, IsRulerButtonChecked=true shows the ruler={shown} (toggle IsChecked={buttonChecked}), false hides it={hidden}");
            });

            await Check("S25", "no target", async () =>
            {
                var orphan = NewSelfTestToolbar();
                await WaitLoaded(orphan);
                orphan.ActiveTool = orphan.GetToolButton(InkToolbarTool.Pencil);
                orphan.IsStencilButtonChecked = true;
                orphan.IsStencilButtonChecked = false;
                SelfTestToolbarHost.Children.Remove(orphan);
                Verdict("S25", true, "a toolbar without TargetInkCanvas/TargetInkPresenter accepts tool and stencil changes");
            });
        }

        private async Task RunLifetimeSelfTestsAsync()
        {
            await Check("S26", "unload/reload", async () =>
            {
                var canvas = NewCanvas();
                int loaded = 0, unloaded = 0;
                canvas.Loaded += (_, _) => loaded++;
                canvas.Unloaded += (_, _) => unloaded++;
                var host = SelfTestHostB;
                var previous = host.Child;
                host.Child = canvas;
                await WaitLoaded(canvas);
                canvas.InkPresenter.StrokeContainer.AddStroke(Line(canvas.InkPresenter, 10, 10, 100, 100));
                host.Child = null;
                await Task.Delay(150);
                SelfTestHostA.Child = null;
                SelfTestHostA.Child = canvas;
                await WaitLoaded(canvas);
                var count = canvas.InkPresenter.StrokeContainer.GetStrokes().Count;
                canvas.InkPresenter.StrokeContainer.AddStroke(Line(canvas.InkPresenter, 10, 50, 100, 150));
                var after = canvas.InkPresenter.StrokeContainer.GetStrokes().Count;
                canvas.Visibility = Visibility.Collapsed;
                await Task.Delay(50);
                canvas.Visibility = Visibility.Visible;
                SelfTestHostA.Child = null;
                host.Child = previous;
                Verdict("S26", count == 1 && after == 2 && loaded >= 2 && unloaded >= 1, $"Loaded x{loaded}, Unloaded x{unloaded}; strokes kept across remove/re-add into another parent={count} (expected 1), still editable={after}");
            });

            await Check("S27", "add/remove stress", async () =>
            {
                for (int i = 0; i < 30; i++)
                {
                    var canvas = NewCanvas();
                    SelfTestHostA.Child = canvas;
                    await Task.Delay(i % 5 == 0 ? 40 : 10);
                    canvas.InkPresenter.StrokeContainer.AddStroke(Line(canvas.InkPresenter, 0, 0, 50, 50));
                    SelfTestHostA.Child = null;
                    if (i % 3 == 0) { SelfTestHostA.Child = canvas; await Task.Delay(10); SelfTestHostA.Child = null; }
                    if (i % 10 == 9) { GC.Collect(); GC.WaitForPendingFinalizers(); }
                }
                Verdict("S27", true, "30 create/add-stroke/remove/re-add cycles without an exception");
            });

            await Check("S28", "orphan presenter", async () =>
            {
                InkCanvas? canvas = NewCanvas();
                SelfTestHostA.Child = canvas;
                await WaitLoaded(canvas);
                var presenter = canvas.InkPresenter;
                SelfTestHostA.Child = null;
                canvas = null;
                for (int i = 0; i < 3; i++) { GC.Collect(); GC.WaitForPendingFinalizers(); await Task.Delay(50); }
                try
                {
                    var n = presenter.StrokeContainer.GetStrokes().Count;
                    Report("S28", "PASS", $"presenter still answers after its canvas was released ({n} strokes; the canvas may still be alive)");
                }
                catch (Exception ex) when (ex.HResult == RO_E_CLOSED)
                {
                    Report("S28", "PASS", "presenter throws RO_E_CLOSED after its canvas shut down");
                }
            });

            await Check("S29", "multiple windows", async () =>
            {
                var w1 = OpenInkWindow();
                var w2 = OpenInkWindow();
                await Task.Delay(400);
                var ok = true;
                foreach (var w in new[] { w1, w2 })
                {
                    var canvas = ((Grid)w.Content).Children.OfType<InkCanvas>().First();
                    canvas.InkPresenter.StrokeContainer.AddStroke(Line(canvas.InkPresenter, 10, 10, 200, 200));
                    ok &= canvas.InkPresenter.StrokeContainer.GetStrokes().Count == 1 && !ReferenceEquals(canvas.XamlRoot, RootGrid.XamlRoot);
                }
                // Move one canvas between XamlRoots and back.
                var moving = NewCanvas();
                SelfTestHostA.Child = moving;
                await WaitLoaded(moving);
                moving.InkPresenter.StrokeContainer.AddStroke(Line(moving.InkPresenter, 10, 10, 60, 60));
                SelfTestHostA.Child = null;
                var other = (Grid)w1.Content;
                Grid.SetRow(moving, 1);
                other.Children.Add(moving);
                await WaitLoaded(moving);
                var inOther = ReferenceEquals(moving.XamlRoot, other.XamlRoot);
                other.Children.Remove(moving);
                SelfTestHostA.Child = moving;
                await WaitLoaded(moving);
                var kept = moving.InkPresenter.StrokeContainer.GetStrokes().Count;
                SelfTestHostA.Child = null;
                w1.Close();
                w2.Close();
                await Task.Delay(200);
                Verdict("S29", ok && inOther && kept == 1, $"two extra windows ink independently={ok}; canvas moved to another window's XamlRoot={inOther} and back with strokes={kept}");
            });
        }
    }
}
