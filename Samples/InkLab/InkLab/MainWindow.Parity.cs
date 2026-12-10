// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Windows.Storage.Streams;
using Inking = Windows.UI.Input.Inking;

namespace InkLab
{
    // Scenario 11: UWP API parity. INK_CONTAINER_PARITY gates P1-P7, INK_STENCIL_PARITY gates P8-P9 and P11-P13;
    // with a define off the check reports "SKIP: not available in this build".
    public sealed partial class MainWindow
    {
        // The checks run against these; the self-test points them at its own canvases and toolbar.
        private InkCanvas _pA = null!;
        private InkCanvas _pB = null!;
        private InkToolbar _pToolbar = null!;
        private InkToolbarRulerButton _pRulerButton = null!;

        private int _rulerButtonEvents;

        private void SetUpParityScenario()
        {
            UseParityTabTargets();
            ParityToolbar.TargetInkCanvas = ParityCanvasA;
            HookParityToolbar(ParityToolbar);
        }

        private void UseParityTabTargets()
        {
            _pA = ParityCanvasA;
            _pB = ParityCanvasB;
            _pToolbar = ParityToolbar;
            _pRulerButton = ParityRulerToggle;
        }

        private void HookParityToolbar(InkToolbar toolbar)
        {
#if INK_STENCIL_PARITY
            // Hooked in code (not XAML) so the same MainWindow.xaml compiles against main's API.
            toolbar.IsRulerButtonCheckedChanged += OnParityRulerButtonCheckedChanged;
#endif
        }

        private static Inking.InkStroke MakeStroke(InkPresenter presenter, double y)
        {
            var builder = new Inking.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(presenter.CopyDefaultDrawingAttributes());
            return builder.CreateStroke(new[] { new Point(20, y), new Point(160, y + 10) });
        }

        private async Task Guard(string id, Func<Task> body)
        {
            try { await body(); }
            catch (Exception ex) { Report(id, "FAIL", $"threw 0x{ex.HResult:X8} {ex.Message}"); }
        }

        private Task Guard(string id, Action body) => Guard(id, () => { body(); return Task.CompletedTask; });

        private async void OnRunAllParity(object sender, RoutedEventArgs e)
        {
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
            Log("Parity: all checks ran.");
        }

        private async void OnParitySaveProgress(object sender, RoutedEventArgs e) => await ParitySaveProgress();
        private async void OnParityLoadProgress(object sender, RoutedEventArgs e) => await ParityLoadProgress();
        private async void OnParityStandalone(object sender, RoutedEventArgs e) => await ParityStandalone();
        private async void OnParityRecognition(object sender, RoutedEventArgs e) => await ParityRecognition();
        private async void OnParityAssign(object sender, RoutedEventArgs e) => await ParityAssign();
        private async void OnParityShare(object sender, RoutedEventArgs e) => await ParityShare();
        private async void OnParityHaptics(object sender, RoutedEventArgs e) => await ParityHaptics();
        private async void OnParityRuler(object sender, RoutedEventArgs e) => await ParityRuler();
        private async void OnParityProtractor(object sender, RoutedEventArgs e) => await ParityProtractor();
        private async void OnParityStencilTypes(object sender, RoutedEventArgs e) => await ParityStencilTypes();
        private async void OnParityRulerButton(object sender, RoutedEventArgs e) => await ParityRulerButton();
        private async void OnParityStencilArgs(object sender, RoutedEventArgs e) => await ParityStencilArgs();
        private async void OnParityRetarget(object sender, RoutedEventArgs e) => await ParityRetarget();
        private async void OnParityHighContrast(object sender, RoutedEventArgs e) => await ParityHighContrast();

#if INK_CONTAINER_PARITY
        // P1: InkStrokeContainer.SaveAsync returns IAsyncOperationWithProgress<uint, uint> (bytes written).
        private Task ParitySaveProgress() => Guard("P1", async () =>
        {
            var container = _pA.InkPresenter.StrokeContainer;
            if (container.GetStrokes().Count == 0) { container.AddStroke(MakeStroke(_pA.InkPresenter, 30)); }
            var stream = new InMemoryRandomAccessStream();
            var operation = container.SaveAsync(stream);
            uint lastProgress = 0;
            operation.Progress = (_, p) => lastProgress = p;
            uint written = await operation;
            Verdict("P1", written > 0 && written == stream.Size, $"SaveAsync result={written} bytes, stream={stream.Size}, last progress={lastProgress}");
        });

        // P2: LoadAsync returns IAsyncActionWithProgress<ulong> and replaces the strokes.
        private Task ParityLoadProgress() => Guard("P2", async () =>
        {
            var container = _pA.InkPresenter.StrokeContainer;
            container.Clear();
            container.AddStroke(MakeStroke(_pA.InkPresenter, 30));
            container.AddStroke(MakeStroke(_pA.InkPresenter, 60));
            var stream = new InMemoryRandomAccessStream();
            await container.SaveAsync(stream);
            container.AddStroke(MakeStroke(_pA.InkPresenter, 90));
            var operation = container.LoadAsync(stream.GetInputStreamAt(0));
            ulong lastProgress = 0;
            operation.Progress = (_, p) => lastProgress = p;
            await operation;
            var count = container.GetStrokes().Count;
            Verdict("P2", count == 2, $"LoadAsync (with progress) => {count} strokes (expected 2), last progress={lastProgress}");
        });

        // P3: new InkStrokeContainer() works stand-alone, before it is attached to any presenter.
        private Task ParityStandalone() => Guard("P3", async () =>
        {
            var container = new InkStrokeContainer();
            container.AddStroke(MakeStroke(_pA.InkPresenter, 30));
            container.AddStroke(MakeStroke(_pA.InkPresenter, 60));
            var stream = new InMemoryRandomAccessStream();
            uint written = await container.SaveAsync(stream);
            var bounds = container.BoundingRect;
            Verdict("P3", container.GetStrokes().Count == 2 && written > 0, $"stand-alone: {container.GetStrokes().Count} strokes, saved {written} bytes, bounds {bounds.Width:0}x{bounds.Height:0}");
        });

        // P4: GetRecognitionResults / UpdateRecognitionResults are present (UWP returns null until recognition runs).
        private Task ParityRecognition() => Guard("P4", () =>
        {
            var container = _pA.InkPresenter.StrokeContainer;
            var results = container.GetRecognitionResults();
            container.UpdateRecognitionResults(results ?? new List<Inking.InkRecognitionResult>());
            var after = container.GetRecognitionResults();
            Verdict("P4", true, $"GetRecognitionResults => {(results is null ? "null" : results.Count.ToString())}; UpdateRecognitionResults accepted; now {(after is null ? "null" : after.Count.ToString())}");
        });

        // P5: InkPresenter.StrokeContainer is settable; assigning a stand-alone container replaces the strokes.
        private Task ParityAssign() => Guard("P5", () =>
        {
            var presenter = _pA.InkPresenter;
            var replacement = new InkStrokeContainer();
            for (int i = 0; i < 3; i++) { replacement.AddStroke(MakeStroke(presenter, 30 + 30 * i)); }
            presenter.StrokeContainer = replacement;
            var same = ReferenceEquals(presenter.StrokeContainer, replacement);
            var count = presenter.StrokeContainer.GetStrokes().Count;
            presenter.StrokeContainer.AddStroke(MakeStroke(presenter, 150));
            var viaOriginal = replacement.GetStrokes().Count;
            Verdict("P5", same && count == 3 && viaOriginal == 4, $"getter returns assigned object={same}, strokes={count} (expected 3), add via presenter seen by container={viaOriginal} (expected 4)");
        });

        // P6: assigning one presenter's container to another shares the strokes (same ink thread).
        private Task ParityShare() => Guard("P6", () =>
        {
            var a = _pA.InkPresenter;
            var b = _pB.InkPresenter;
            b.StrokeContainer = a.StrokeContainer;
            var before = b.StrokeContainer.GetStrokes().Count;
            a.StrokeContainer.AddStroke(MakeStroke(a, 180));
            var afterB = b.StrokeContainer.GetStrokes().Count;
            Verdict("P6", afterB == before + 1, $"B shares A's container: stroke added on A is visible on B ({before} -> {afterB}); both canvases should render it");
            b.StrokeContainer = new InkStrokeContainer();
        });

        // P7: InkInputConfiguration.IsPenHapticFeedbackEnabled round-trips (OS no-op before IInkInputConfiguration2).
        private Task ParityHaptics() => Guard("P7", () =>
        {
            var config = _pA.InkPresenter.InputConfiguration;
            var initial = config.IsPenHapticFeedbackEnabled;
            config.IsPenHapticFeedbackEnabled = !initial;
            var flipped = config.IsPenHapticFeedbackEnabled;
            config.IsPenHapticFeedbackEnabled = initial;
            Verdict("P7", initial && flipped == !initial && config.IsPenHapticFeedbackEnabled == initial, $"default={initial} (UWP default true), toggled={flipped}, restored={config.IsPenHapticFeedbackEnabled}. Feel the pen with a haptic pen.");
        });

#else
        // Main API: SaveAsync is IAsyncAction - no byte count and no progress.
        private Task ParitySaveProgress() => Guard("P1", async () =>
        {
            var container = _pA.InkPresenter.StrokeContainer;
            if (container.GetStrokes().Count == 0) { container.AddStroke(MakeStroke(_pA.InkPresenter, 30)); }
            var stream = new InMemoryRandomAccessStream();
            await container.SaveAsync(stream);
            NotAvailable("P1", $"SaveAsync returns IAsyncAction: no result and no progress (UWP: IAsyncOperationWithProgress<uint,uint>). stream={stream.Size} bytes");
        });

        // Main API: LoadAsync is IAsyncAction - no progress; stroke replacement is still checked.
        private Task ParityLoadProgress() => Guard("P2", async () =>
        {
            var container = _pA.InkPresenter.StrokeContainer;
            container.Clear();
            container.AddStroke(MakeStroke(_pA.InkPresenter, 30));
            container.AddStroke(MakeStroke(_pA.InkPresenter, 60));
            var stream = new InMemoryRandomAccessStream();
            await container.SaveAsync(stream);
            container.AddStroke(MakeStroke(_pA.InkPresenter, 90));
            await container.LoadAsync(stream.GetInputStreamAt(0));
            var count = container.GetStrokes().Count;
            if (count != 2)
            {
                Verdict("P2", false, $"LoadAsync appended instead of replacing: {count} strokes (expected 2)");
            }
            else
            {
                NotAvailable("P2", "LoadAsync returns IAsyncAction: no progress (UWP: IAsyncActionWithProgress<ulong>). Load replaced the strokes correctly (2).");
            }
        });

        private Task ParityStandalone() => Guard("P3", () => NotAvailable("P3", "InkStrokeContainer has no public constructor; 'new InkStrokeContainer()' does not compile."));
        private Task ParityRecognition() => Guard("P4", () => NotAvailable("P4", "InkStrokeContainer.GetRecognitionResults / UpdateRecognitionResults do not exist."));
        private Task ParityAssign() => Guard("P5", () => NotAvailable("P5", "InkPresenter.StrokeContainer is read-only; a container cannot be assigned."));
        private Task ParityShare() => Guard("P6", () => NotAvailable("P6", "InkPresenter.StrokeContainer is read-only; two presenters cannot share strokes."));
        private Task ParityHaptics() => Guard("P7", () => NotAvailable("P7", "InkInputConfiguration.IsPenHapticFeedbackEnabled does not exist."));
#endif

#if INK_STENCIL_PARITY
        // P8: new InkPresenterRuler(presenter) with UWP properties; Kind comes from IInkPresenterStencil.
        private Task ParityRuler() => Guard("P8", () =>
        {
            var ruler = new InkPresenterRuler(_pB.InkPresenter)
            {
                Length = 400,
                Width = 140, // OS minimum is 120 (UWP throws E_INVALIDARG below it)
                AreTickMarksVisible = true,
                IsCompassVisible = false,
                ForegroundColor = Microsoft.UI.Colors.DarkBlue,
                Transform = System.Numerics.Matrix3x2.CreateTranslation(20, 40),
                IsVisible = true,
            };
            IInkPresenterStencil stencil = ruler;
            Verdict("P8", stencil.Kind == Inking.InkPresenterStencilKind.Ruler && ruler.IsVisible && Math.Abs(ruler.Length - 400) < 0.5,
                $"Kind={stencil.Kind}, IsVisible={ruler.IsVisible}, Length={ruler.Length:0}, Width={ruler.Width:0}, Transform.M31={ruler.Transform.M31:0}. A ruler should be visible on canvas B.");
        });

        // P9: new InkPresenterProtractor(presenter).
        private Task ParityProtractor() => Guard("P9", () =>
        {
            var protractor = new InkPresenterProtractor(_pB.InkPresenter)
            {
                Radius = 120,
                AreRaysVisible = true,
                IsAngleReadoutVisible = true,
                AccentColor = Microsoft.UI.Colors.OrangeRed,
                IsVisible = true,
            };
            var ok = protractor.Kind == Inking.InkPresenterStencilKind.Protractor && Math.Abs(protractor.Radius - 120) < 0.5;
            Verdict("P9", ok, $"Kind={protractor.Kind}, Radius={protractor.Radius:0}, IsVisible={protractor.IsVisible}. Protractor should be visible on canvas B.");
            protractor.IsVisible = false;
            new InkPresenterRuler(_pB.InkPresenter).IsVisible = false;
        });
#else
        private Task ParityRuler() => Guard("P8", () => NotAvailable("P8", "No InkPresenterRuler(InkPresenter) constructor: the app cannot create/show a ruler (the OS type needs a Windows.UI.Input.Inking.InkPresenter, which WinUI does not expose)."));
        private Task ParityProtractor() => Guard("P9", () => NotAvailable("P9", "No InkPresenterProtractor(InkPresenter) constructor: the app cannot create/show a protractor."));
#endif

        // P10: InkToolbarStencilButton.Ruler/Protractor are the WinUI mirror types and track the shown stencil.
        private Task ParityStencilTypes() => Guard("P10", async () =>
        {
            var stencilButton = (InkToolbarStencilButton)_pToolbar.GetMenuButton(InkToolbarMenuKind.Stencil);
            stencilButton.SelectedStencil = InkToolbarStencilKind.Ruler;
            _pToolbar.IsStencilButtonChecked = true;
            await Task.Delay(200);
            var ruler = stencilButton.Ruler;
            var visible = ruler?.IsVisible ?? false;
            _pToolbar.IsStencilButtonChecked = false;
            await Task.Delay(200);
            Verdict("P10", ruler is not null && visible, $"StencilButton.Ruler type={ruler?.GetType().FullName ?? "null"}, IsVisible while checked={visible}");
        });

#if INK_STENCIL_PARITY
        private void OnParityRulerButtonCheckedChanged(InkToolbar sender, object args)
        {
            _rulerButtonEvents++;
            Log($"P11: IsRulerButtonCheckedChanged fired (IsRulerButtonChecked={sender.IsRulerButtonChecked}).");
        }

        // P11: InkToolbar.IsRulerButtonCheckedChanged fires and InkToolbarRulerButton.Ruler is populated.
        private Task ParityRulerButton() => Guard("P11", async () =>
        {
            var before = _rulerButtonEvents;
            _pToolbar.IsRulerButtonChecked = true;
            await Task.Delay(200);
            var ruler = _pRulerButton.Ruler;
            var visible = ruler?.IsVisible ?? false;
            _pToolbar.IsRulerButtonChecked = false;
            await Task.Delay(200);
            var events = _rulerButtonEvents - before;
            Verdict("P11", events == 2 && ruler is not null && visible, $"events={events} (expected 2), RulerButton.Ruler={(ruler is null ? "null" : "set")}, IsVisible while checked={visible}");
        });

        // P12: InkToolbarIsStencilButtonCheckedChangedEventArgs is constructible (UWP has a public ctor).
        private Task ParityStencilArgs() => Guard("P12", () =>
        {
            var args = new InkToolbarIsStencilButtonCheckedChangedEventArgs();
            Verdict("P12", args.StencilButton is null, $"constructed: StencilButton={(args.StencilButton is null ? "null" : "set")}, StencilKind={args.StencilKind}");
        });

        // P13: a stencil the app shows on a presenter is reflected by the toolbar when it is (re)targeted.
        private Task ParityRetarget() => Guard("P13", async () =>
        {
            var ruler = new InkPresenterRuler(_pB.InkPresenter) { IsVisible = true };
            _pToolbar.TargetInkCanvas = _pB;
            await Task.Delay(200);
            var checkedOnB = _pToolbar.IsStencilButtonChecked;
            ruler.IsVisible = false;
            _pToolbar.TargetInkCanvas = _pA;
            await Task.Delay(200);
            var checkedOnA = _pToolbar.IsStencilButtonChecked;
            Verdict("P13", checkedOnB && !checkedOnA, $"stencil button checked on B (ruler shown by app)={checkedOnB} (expected true), on A={checkedOnA} (expected false)");
        });
#else
        // Main API: no IsRulerButtonCheckedChanged event and no InkToolbarRulerButton.Ruler.
        private Task ParityRulerButton() => Guard("P11", async () =>
        {
            _pToolbar.IsRulerButtonChecked = true;
            await Task.Delay(200);
            var isChecked = _pToolbar.IsRulerButtonChecked;
            _pToolbar.IsRulerButtonChecked = false;
            await Task.Delay(200);
            NotAvailable("P11", $"InkToolbar.IsRulerButtonCheckedChanged and InkToolbarRulerButton.Ruler do not exist (IsRulerButtonChecked toggles: {isChecked}); the app cannot observe or reach the ruler.");
        });

        private Task ParityStencilArgs() => Guard("P12", () => NotAvailable("P12", "InkToolbarIsStencilButtonCheckedChangedEventArgs has no public constructor."));
        private Task ParityRetarget() => Guard("P13", () => NotAvailable("P13", "The app cannot show a stencil on a presenter (no InkPresenterRuler ctor), so toolbar retarget sync cannot be exercised."));
#endif

        // P14: the toolbar re-palettes its pens when Windows high contrast changes (manual).
        private Task ParityHighContrast() => Guard("P14", () =>
        {
            var hc = new Windows.UI.ViewManagement.AccessibilitySettings().HighContrast;
            var pen = _pToolbar.GetToolButton(InkToolbarTool.BallpointPen) as InkToolbarPenButton;
            var color = pen?.SelectedBrush is SolidColorBrush b ? b.Color.ToString() : "(none)";
            Report("P14", "INFO", $"manual: HighContrast={hc}; ballpoint brush={color}. Toggle Windows high contrast (Left Alt+Left Shift+PrtScn) and press P14 again: the palette and brush must change without re-creating the toolbar.");
        });
    }
}
