// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using System.Diagnostics;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace InkLab
{
    // Core: header (compositor, scale, API gating), relaunch, logging. Each scenario lives in its own
    // MainWindow.*.cs partial; the self-test is in SelfTest.cs.
    public sealed partial class MainWindow : Window
    {
        private const int RO_E_CLOSED = unchecked((int)0x80000013);
        private const Windows.UI.Core.CoreInputDeviceTypes AllDevices =
            Windows.UI.Core.CoreInputDeviceTypes.Pen | Windows.UI.Core.CoreInputDeviceTypes.Mouse | Windows.UI.Core.CoreInputDeviceTypes.Touch;

#if INK_CONTAINER_PARITY
        public const bool ContainerParity = true;
#else
        public const bool ContainerParity = false;
#endif
#if INK_STENCIL_PARITY
        public const bool StencilParity = true;
#else
        public const bool StencilParity = false;
#endif

        // "system" or "lifted": the engine the root visual is actually on (TrySetProcessEngine can be refused).
        public static string EngineInUse { get; private set; } = "lifted";

        private bool _ready;

        public MainWindow()
        {
            InitializeComponent();
            Title = $"InkLab (C#) [{(App.SystemRequested ? "system?" : "lifted")}]";
        }

        private void OnRootLoaded(object sender, RoutedEventArgs e)
        {
            string probe;
            try
            {
                var compositor = Microsoft.UI.Xaml.Hosting.ElementCompositionPreview.GetElementVisual(RootGrid).Compositor;
                EngineInUse = CompositionEngineInterop.IsOnSystemEngine(compositor) ? "system" : "lifted";
                probe = EngineInUse;
            }
            catch (Exception ex)
            {
                EngineInUse = "lifted";
                probe = $"lifted (probe 0x{ex.HResult:X8})";
            }
            Title = $"InkLab (C#) [{EngineInUse}]";
            CompositorText.Text = $"Compositor: {App.CompositorStatus}; in use: {probe}. Switch with --compositor=system|lifted or INKLAB_COMPOSITOR.";
            RelaunchButton.Content = EngineInUse == "system" ? "Relaunch with Lifted" : "Relaunch with System";
            ApiText.Text = $"INK_CONTAINER_PARITY={(ContainerParity ? "on" : "off")}  INK_STENCIL_PARITY={(StencilParity ? "on" : "off")}";
            UpdateScaleText();
            RootGrid.XamlRoot.Changed += (_, _) => UpdateScaleText();

            foreach (var canvas in new[] { DpiCanvas, DryCanvas, SaveCanvas, ToolCanvasA, ToolCanvasB, InputCanvas, AttrCanvas, SelCanvas, SurfaceA, SurfaceB, ParityCanvasA, ParityCanvasB })
            {
                canvas.InkPresenter.InputDeviceTypes = AllDevices;
            }
            DpiToolbar.TargetInkCanvas = DpiCanvas;
            DryToolbar.TargetInkCanvas = DryCanvas;
            SaveToolbar.TargetInkCanvas = SaveCanvas;
            InputToolbar.TargetInkCanvas = InputCanvas;
            SelToolbar.TargetInkCanvas = SelCanvas;
            SurfaceToolbarA.TargetInkCanvas = SurfaceA;
            SurfaceToolbarB.TargetInkCanvas = SurfaceB;
            DryToolbar.ActiveToolChanged += OnDryToolChanged;

            SetUpDpiScenario();
            SetUpCustomDryScenario();
            SetUpToolbarScenario();
            SetUpInputScenario();
            SetUpSelectionScenario();
            SetUpSurfacesScenario();
            SetUpParityScenario();
            _ready = true;
            Log($"Ready on the {EngineInUse} compositor. Each tab states the expected behaviour.");

            if (App.SelfTestRequested)
            {
                _ = RunSelfTestAsync(exitWhenDone: true);
            }
        }

        private void UpdateScaleText()
        {
            var scale = RootGrid.XamlRoot?.RasterizationScale ?? 0;
            ScaleText.Text = $"RasterizationScale: {scale:0.##}  |  DPI canvas: {DpiCanvas.ActualWidth:0}x{DpiCanvas.ActualHeight:0} DIPs";
        }

        // The engine is process-wide and fixed once a compositor exists, so switching needs a new process.
        private void OnRelaunch(object sender, RoutedEventArgs e)
        {
            var target = EngineInUse == "system" ? "lifted" : "system";
            try
            {
                var start = new ProcessStartInfo(Environment.ProcessPath!, $"--compositor={target}") { UseShellExecute = false };
                start.Environment["INKLAB_COMPOSITOR"] = target;
                Process.Start(start);
                Application.Current.Exit();
            }
            catch (Exception ex)
            {
                Log($"Relaunch FAILED 0x{ex.HResult:X8} {ex.Message}");
            }
        }

        private async void OnRunSelfTest(object sender, RoutedEventArgs e) => await RunSelfTestAsync(exitWhenDone: false);

        // PASS / FAIL / SKIP / INFO lines; during the self-test they are also counted and written to its log.
        private void Report(string id, string status, string detail)
        {
            var line = $"{status} {id}: {detail}";
            Log(line);
            SelfTestRecord(status, line);
        }

        private void Verdict(string id, bool ok, string detail) => Report(id, ok ? "PASS" : "FAIL", detail);

        private void NotAvailable(string id, string detail) => Report(id, "SKIP", $"not available in this build: {detail}");

        private void Log(string message)
        {
            LogList.Items.Insert(0, $"{DateTime.Now:HH:mm:ss.fff}  {message}");
            if (LogList.Items.Count > 300)
            {
                LogList.Items.RemoveAt(LogList.Items.Count - 1);
            }
        }

        private static InkCanvas NewCanvas()
        {
            var canvas = new InkCanvas();
            canvas.InkPresenter.InputDeviceTypes = AllDevices;
            return canvas;
        }
    }
}
