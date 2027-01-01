// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using Microsoft.UI.Xaml;

namespace InkLab
{
    public partial class App : Application
    {
        // What was asked for and what TrySetProcessEngine said. MainWindow probes the engine actually in use.
        public static string CompositorStatus { get; private set; } = "lifted (default)";
        public static bool SystemRequested { get; private set; }
        public static bool SelfTestRequested { get; private set; }
        public static string? SelfTestLogPath { get; private set; }

        public App()
        {
            // --compositor=system|lifted overrides INKLAB_COMPOSITOR. The compositor engine is process-wide and
            // must be chosen before any compositor exists, so switching means relaunching the process.
            string? requested = Environment.GetEnvironmentVariable("INKLAB_COMPOSITOR");
            foreach (var arg in Environment.GetCommandLineArgs())
            {
                if (arg.StartsWith("--compositor=", StringComparison.OrdinalIgnoreCase))
                {
                    requested = arg.Substring("--compositor=".Length);
                }
                else if (arg.Equals("--selftest", StringComparison.OrdinalIgnoreCase))
                {
                    SelfTestRequested = true;
                }
                else if (arg.StartsWith("--selftest-log=", StringComparison.OrdinalIgnoreCase))
                {
                    SelfTestRequested = true;
                    SelfTestLogPath = arg.Substring("--selftest-log=".Length).Trim('"');
                }
            }

            if (string.Equals(requested, "system", StringComparison.OrdinalIgnoreCase))
            {
                SystemRequested = true;
                try
                {
                    var engaged = CompositionEngineInterop.TrySetProcessEngineSystem();
                    CompositorStatus = $"system requested, TrySetProcessEngine => {engaged}";
                }
                catch (Exception ex)
                {
                    CompositorStatus = $"system requested, TrySetProcessEngine THREW 0x{ex.HResult:X8} {ex.GetType().Name}";
                }
            }

            InitializeComponent();
            UnhandledException += (_, e) =>
                System.IO.File.AppendAllText(
                    System.IO.Path.Combine(AppContext.BaseDirectory, "InkLab.crash.txt"),
                    $"{DateTime.Now:O} 0x{e.Exception.HResult:X8} {e.Message}\n{e.Exception}\n\n");
        }

        protected override void OnLaunched(LaunchActivatedEventArgs args)
        {
            var window = new MainWindow();
            window.Activate();
        }
    }
}
