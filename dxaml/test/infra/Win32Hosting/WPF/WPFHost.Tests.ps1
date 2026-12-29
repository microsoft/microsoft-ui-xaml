# Copyright (c) Microsoft Corporation. All rights reserved.
# Licensed under the MIT License. See LICENSE in the project root for license information.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'WPFHost UI-thread Dispatcher shutdown and resource cleanup' {
    $dotnet = Get-Command dotnet -ErrorAction Stop
    $wpfRoot = $PSScriptRoot
    $harnessDir = Join-Path $TestDrive 'WpfHostTests'
    New-Item -ItemType Directory -Path $harnessDir -Force | Out-Null

    $csprojPath = Join-Path $harnessDir 'WpfHostTests.csproj'
    $stubsPath = Join-Path $harnessDir 'WpfHostTestStubs.cs'

    $wpfHostCs = Join-Path $wpfRoot 'winmd\WPFHost.cs'
    $wpfTestWindowCs = Join-Path $wpfRoot 'winmd\WPFTestWindow.cs'
    $dispatcherExtCs = Join-Path $wpfRoot 'winmd\Extensions\DispatcherExtensions.cs'
    $taskExtCs = Join-Path $wpfRoot 'winmd\Extensions\TaskExtensions.cs'
    $appDomainHandlerCs = Join-Path (Split-Path $wpfRoot -Parent) 'winmd\AppDomainExceptionHandler.cs'

    @"
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net8.0-windows</TargetFramework>
    <UseWPF>true</UseWPF>
    <PlatformTarget>x86</PlatformTarget>
    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>
  </PropertyGroup>
  <ItemGroup>
    <Compile Include="$wpfHostCs" />
    <Compile Include="$wpfTestWindowCs" />
    <Compile Include="$dispatcherExtCs" />
    <Compile Include="$taskExtCs" />
    <Compile Include="$appDomainHandlerCs" />
    <Compile Include="$stubsPath" />
  </ItemGroup>
</Project>
"@ | Set-Content -LiteralPath $csprojPath -Encoding UTF8

    @'
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Threading;

namespace Windows.Foundation
{
    public interface IAsyncOperation<TResult> { }

    internal static class AsyncOperationStubExtensions
    {
        public static IAsyncOperation<T> AsAsyncOperation<T>(this Task<T> task) => null;
    }
}

namespace Windows.UI.Core
{
    internal static class StubMarker { }
}

namespace Microsoft.UI.Dispatching
{
    public sealed class DispatcherQueue
    {
        public static DispatcherQueue GetForCurrentThread() => new DispatcherQueue();
    }

    public sealed class DispatcherQueueController
    {
        public static int CreateCount;
        public static int ShutdownCount;

        public static DispatcherQueueController CreateOnCurrentThread()
        {
            Interlocked.Increment(ref CreateCount);
            return new DispatcherQueueController();
        }

        public void ShutdownQueue()
        {
            Interlocked.Increment(ref ShutdownCount);
        }
    }
}

namespace Microsoft.UI.Xaml
{
    public class UIElement { }

    public class FrameworkElement : UIElement
    {
        public bool IsLoaded => true;
    }
}

namespace Microsoft.UI.Xaml.Hosting
{
    public sealed class WindowsXamlManager : IDisposable
    {
        public static bool ThrowOnInitialize;
        public static int DisposeCount;

        public static WindowsXamlManager InitializeForCurrentThread()
        {
            if (ThrowOnInitialize)
            {
                throw new InvalidOperationException("Simulated WindowsXamlManager initialization failure.");
            }
            return new WindowsXamlManager();
        }

        public void Dispose()
        {
            Interlocked.Increment(ref DisposeCount);
        }
    }
}

namespace Microsoft.Toolkit.Wpf.UI.XamlHost
{
    internal sealed class WindowsXamlHost : HwndHost
    {
        [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        private static extern IntPtr CreateWindowEx(
            int exStyle, string className, string windowName, int style,
            int x, int y, int width, int height,
            IntPtr parent, IntPtr menu, IntPtr instance, IntPtr param);

        [DllImport("user32.dll", SetLastError = true)]
        private static extern bool DestroyWindow(IntPtr hwnd);

        [DllImport("user32.dll")]
        private static extern bool IsWindow(IntPtr hwnd);

        [DllImport("user32.dll")]
        private static extern IntPtr GetParent(IntPtr hwnd);

        public static int BuildCount;
        public static int UnexpectedReparentCount;

        private IntPtr _originalParent;
        private bool _closed;

        public Microsoft.UI.Xaml.UIElement Child { get; set; }
        public void SetFocus() { }
        public Task AwaitLoaded() => Task.CompletedTask;
        public Task AwaitUnloaded() => Task.CompletedTask;

        protected override HandleRef BuildWindowCore(HandleRef hwndParent)
        {
            BuildCount++;
            if (_closed)
            {
                throw new COMException(
                    "Cannot attach to a window when the DesktopWindowXamlSource instance has been closed",
                    unchecked((int)0x8000FFFF));
            }

            _originalParent = hwndParent.Handle;
            const int WS_CHILD = 0x40000000;
            const int WS_VISIBLE = 0x10000000;
            IntPtr hwnd = CreateWindowEx(0, "STATIC", "", WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, hwndParent.Handle, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
            return new HandleRef(this, hwnd);
        }

        protected override void DestroyWindowCore(HandleRef hwnd)
        {
            _closed = true;
            if (hwnd.Handle != IntPtr.Zero && IsWindow(hwnd.Handle))
            {
                DestroyWindow(hwnd.Handle);
            }
        }

        protected override IntPtr WndProc(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
        {
            const int WM_WINDOWPOSCHANGED = 0x0047;
            if (msg == WM_WINDOWPOSCHANGED && !_closed && _originalParent != IntPtr.Zero && GetParent(hwnd) != _originalParent)
            {
                // DesktopChildSiteBridge closes itself and destroys its HWND if reparented away from its host window.
                UnexpectedReparentCount++;
                _closed = true;
                DestroyWindow(hwnd);
            }

            return base.WndProc(hwnd, msg, wParam, lParam, ref handled);
        }
    }
}

namespace Private.Infrastructure.Hosting
{
    public delegate void ExceptionHandler(string exceptionString);

    public enum DpiAwarenessContext
    {
        DpiAwarenessContext_PerMonitorAwareV2 = -4
    }

    public interface IWin32Host
    {
        ulong MainWindowHandle { get; }
        object Content { get; set; }
        void SetWindowSizeOverride(double width, double height);
        Windows.Foundation.IAsyncOperation<object> GetDispatcherQueue();
        void Reset();
        void GCCollect();
        void DoEvents();
    }

    internal static class SystemCompositionEngineTestSupport
    {
        public static void Configure(string token) { }
        public static void Verify() { }
        public static void VerifyXaml() { }
    }
}

namespace Private.Infrastructure.Hosting.WPF
{
    internal static class Interop
    {
        public static bool SetForegroundWindow(IntPtr hwnd) => true;
    }

    internal static class WPFHostTestHarness
    {
        private delegate bool EnumThreadWndProc(IntPtr hwnd, IntPtr lParam);

        [DllImport("user32.dll")]
        private static extern int GetGuiResources(IntPtr hProcess, int uiFlags);

        [DllImport("user32.dll")]
        private static extern bool EnumThreadWindows(uint threadId, EnumThreadWndProc callback, IntPtr lParam);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int maxCount);

        [DllImport("user32.dll")]
        private static extern IntPtr SendMessage(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam);

        [DllImport("kernel32.dll")]
        private static extern uint GetCurrentThreadId();

        private static void Main(string[] args)
        {
            string scenario = args.Length > 0 ? args[0] : string.Empty;
            int exitCode;
            switch (scenario)
            {
                case "dispose-shuts-down-dispatcher":
                    exitCode = RunDisposeShutsDownDispatcher();
                    break;
                case "reset-preserves-dispatcher-until-dispose":
                    exitCode = RunResetPreservesDispatcherUntilDispose();
                    break;
                case "exception-still-shuts-down-dispatcher-and-dqc":
                    exitCode = RunExceptionStillShutsDown();
                    break;
                case "repeated-cycles-no-leak":
                    exitCode = RunRepeatedCyclesNoLeak();
                    break;
                case "theme-change-does-not-reparent-hwndhost":
                    exitCode = RunThemeChangeDoesNotReparentHwndHost();
                    break;
                default:
                    Console.Error.WriteLine($"Unknown scenario: {scenario}");
                    exitCode = 2;
                    break;
            }

            // WPFHost creates a foreground UI thread; exit explicitly so any failure path
            // terminates promptly instead of blocking the test runner indefinitely.
            Environment.Exit(exitCode);
        }

        private static WPFHost CreateStartedHost(bool initXamlManager = true)
        {
            var host = new WPFHost(
                DpiAwarenessContext.DpiAwarenessContext_PerMonitorAwareV2,
                initXamlManager,
                useSystemCompositionEngine: false,
                compositionEngineLafToken: null);
            host.EnsureWindow().GetAwaiter().GetResult();
            return host;
        }

        private static int RunDisposeShutsDownDispatcher()
        {
            Microsoft.UI.Dispatching.DispatcherQueueController.CreateCount = 0;
            Microsoft.UI.Dispatching.DispatcherQueueController.ShutdownCount = 0;

            var host = CreateStartedHost();
            var dispatcher = host.HostDispatcher;
            if (dispatcher.HasShutdownStarted)
            {
                Console.Error.WriteLine("Expected live dispatcher before Dispose.");
                return 1;
            }

            host.Dispose();

            if (!dispatcher.HasShutdownFinished)
            {
                Console.Error.WriteLine("Expected WPFHost.Dispose to shut down its UI-thread WPF Dispatcher.");
                return 1;
            }

            if (Microsoft.UI.Dispatching.DispatcherQueueController.ShutdownCount != 1)
            {
                Console.Error.WriteLine($"Expected ShutdownQueue count 1, got {Microsoft.UI.Dispatching.DispatcherQueueController.ShutdownCount}.");
                return 1;
            }

            return 0;
        }

        private static int RunResetPreservesDispatcherUntilDispose()
        {
            var host = CreateStartedHost();
            var dispatcher = host.HostDispatcher;
            var windowBefore = host.MainWindow;

            host.Reset();

            if (dispatcher.HasShutdownStarted)
            {
                Console.Error.WriteLine("Expected WPFHost.Reset to keep the UI-thread Dispatcher alive.");
                return 1;
            }

            if (ReferenceEquals(windowBefore, host.MainWindow))
            {
                Console.Error.WriteLine("Expected WPFHost.Reset to create a fresh WPFTestWindow.");
                return 1;
            }

            host.Dispose();

            if (!dispatcher.HasShutdownFinished)
            {
                Console.Error.WriteLine("Expected WPFHost.Dispose after Reset to shut down its UI-thread WPF Dispatcher.");
                return 1;
            }

            return 0;
        }

        private static int RunExceptionStillShutsDown()
        {
            Microsoft.UI.Dispatching.DispatcherQueueController.CreateCount = 0;
            Microsoft.UI.Dispatching.DispatcherQueueController.ShutdownCount = 0;
            Microsoft.UI.Xaml.Hosting.WindowsXamlManager.ThrowOnInitialize = true;

            try
            {
                var host = new WPFHost(
                    DpiAwarenessContext.DpiAwarenessContext_PerMonitorAwareV2,
                    initializeXamlManager: true,
                    useSystemCompositionEngine: false,
                    compositionEngineLafToken: null);

                bool faulted = false;
                try
                {
                    host.EnsureWindow().GetAwaiter().GetResult();
                }
                catch (InvalidOperationException)
                {
                    faulted = true;
                }

                if (!faulted)
                {
                    Console.Error.WriteLine("Expected EnsureWindow to observe the initialization exception.");
                    return 1;
                }

                // Wait briefly for UIThreadProc's finally block to finish exiting.
                var uiThreadField = typeof(WPFHost).GetField("uiThread", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
                var uiThread = (Thread)uiThreadField.GetValue(host);
                if (!uiThread.Join(TimeSpan.FromSeconds(5)))
                {
                    Console.Error.WriteLine("Expected UIThreadProc to exit after exception.");
                    return 1;
                }

                var dispatcher = host.HostDispatcher;
                if (Microsoft.UI.Dispatching.DispatcherQueueController.ShutdownCount != 1)
                {
                    Console.Error.WriteLine($"Expected ShutdownQueue to run in finally on exception, got {Microsoft.UI.Dispatching.DispatcherQueueController.ShutdownCount}.");
                    return 1;
                }

                if (!dispatcher.HasShutdownFinished)
                {
                    Console.Error.WriteLine("Expected UI-thread WPF Dispatcher to be shut down in finally on exception.");
                    return 1;
                }

                return 0;
            }
            finally
            {
                Microsoft.UI.Xaml.Hosting.WindowsXamlManager.ThrowOnInitialize = false;
            }
        }

        private static int RunRepeatedCyclesNoLeak()
        {
            // Warm up WPF/wpfgfx once before sampling baseline.
            for (int w = 0; w < 2; w++)
            {
                using var warmup = CreateStartedHost();
            }

            GC.Collect(2, GCCollectionMode.Forced, true);
            GC.WaitForPendingFinalizers();
            GC.Collect(2, GCCollectionMode.Forced, true);

            long baselinePrivBytes;
            int baselineGdi;
            using (var p = Process.GetCurrentProcess())
            {
                p.Refresh();
                baselinePrivBytes = p.PrivateMemorySize64;
                baselineGdi = GetGuiResources(p.Handle, 0);
            }

            const int cycles = 32;
            int shutdownCount = 0;
            for (int i = 0; i < cycles; i++)
            {
                var host = CreateStartedHost();
                var dispatcher = host.HostDispatcher;
                host.Dispose();
                if (dispatcher.HasShutdownFinished)
                {
                    shutdownCount++;
                }
            }

            GC.Collect(2, GCCollectionMode.Forced, true);
            GC.WaitForPendingFinalizers();
            GC.Collect(2, GCCollectionMode.Forced, true);

            long afterPrivBytes;
            int afterGdi;
            using (var p = Process.GetCurrentProcess())
            {
                p.Refresh();
                afterPrivBytes = p.PrivateMemorySize64;
                afterGdi = GetGuiResources(p.Handle, 0);
            }

            double deltaPrivMB = (afterPrivBytes - baselinePrivBytes) / (1024.0 * 1024.0);
            int deltaGdi = afterGdi - baselineGdi;
            Console.WriteLine($"Cycles={cycles} ShutdownFinished={shutdownCount}/{cycles} DeltaPrivMB={deltaPrivMB:F1} DeltaGDI={deltaGdi}");

            if (shutdownCount != cycles)
            {
                Console.Error.WriteLine($"Expected all {cycles} dispatchers shut down, got {shutdownCount}.");
                return 1;
            }

            if (deltaPrivMB > 100.0)
            {
                Console.Error.WriteLine($"Private memory grew by {deltaPrivMB:F1} MB across {cycles} WPFHost cycles (threshold: 100 MB).");
                return 1;
            }

            if (deltaGdi > 30)
            {
                Console.Error.WriteLine($"GDI handles grew by {deltaGdi} across {cycles} WPFHost cycles (threshold: 30).");
                return 1;
            }

            return 0;
        }

        private static int RunThemeChangeDoesNotReparentHwndHost()
        {
            Microsoft.Toolkit.Wpf.UI.XamlHost.WindowsXamlHost.BuildCount = 0;
            Microsoft.Toolkit.Wpf.UI.XamlHost.WindowsXamlHost.UnexpectedReparentCount = 0;

            int unhandledExceptionCount = 0;
            string firstException = null;
            AppDomainExceptionHandler.SetExceptionHandler(ex =>
            {
                if (Interlocked.Increment(ref unhandledExceptionCount) == 1)
                {
                    firstException = ex;
                }
            });

            try
            {
                using var host = CreateStartedHost();
                int sentThemeChangedCount = 0;

                host.ExecuteOnUIThread(() =>
                {
                    // Ensure WPF's per-thread SystemResourceNotifyWindow is created before sending WM_THEMECHANGED.
                    _ = SystemParameters.WindowGlassBrush;

                    host.Content = new Microsoft.UI.Xaml.UIElement();
                    Dispatcher.CurrentDispatcher.DoEvents();

                    const int WM_THEMECHANGED = 0x031A;
                    uint uiThreadId = GetCurrentThreadId();
                    EnumThreadWindows(uiThreadId, (hwnd, _) =>
                    {
                        var title = new StringBuilder(64);
                        GetWindowText(hwnd, title, title.Capacity);
                        if (title.ToString() == "SystemResourceNotifyWindow")
                        {
                            SendMessage(hwnd, WM_THEMECHANGED, IntPtr.Zero, IntPtr.Zero);
                            sentThemeChangedCount++;
                        }
                        return true;
                    }, IntPtr.Zero);

                    Dispatcher.CurrentDispatcher.DoEvents();
                });

                if (sentThemeChangedCount == 0)
                {
                    Console.Error.WriteLine("Expected to find and signal SystemResourceNotifyWindow on the WPFHost UI thread.");
                    return 1;
                }

                if (Microsoft.Toolkit.Wpf.UI.XamlHost.WindowsXamlHost.UnexpectedReparentCount != 0)
                {
                    Console.Error.WriteLine($"Expected 0 unexpected HwndHost reparents on WM_THEMECHANGED, got {Microsoft.Toolkit.Wpf.UI.XamlHost.WindowsXamlHost.UnexpectedReparentCount}.");
                    return 1;
                }

                if (Microsoft.Toolkit.Wpf.UI.XamlHost.WindowsXamlHost.BuildCount != 1)
                {
                    Console.Error.WriteLine($"Expected BuildWindowCore count 1, got {Microsoft.Toolkit.Wpf.UI.XamlHost.WindowsXamlHost.BuildCount}.");
                    return 1;
                }

                if (unhandledExceptionCount != 0)
                {
                    Console.Error.WriteLine($"Expected 0 unhandled dispatcher exceptions on WM_THEMECHANGED, got {unhandledExceptionCount}: {firstException}");
                    return 1;
                }

                host.ExecuteOnUIThread(() => { host.Content = null; });
                return 0;
            }
            finally
            {
                AppDomainExceptionHandler.SetExceptionHandler(null);
            }
        }
    }
}
'@ | Set-Content -LiteralPath $stubsPath -Encoding UTF8

    & $dotnet.Source build $csprojPath -c Release -v q --nologo
    if ($LASTEXITCODE -ne 0) { throw 'Compiling WPFHost test harness failed.' }

    $testExe = Join-Path $harnessDir 'bin\Release\net8.0-windows\WpfHostTests.exe'

    It 'shuts down the UI-thread WPF Dispatcher and DispatcherQueueController on Dispose' {
        & $testExe 'dispose-shuts-down-dispatcher'
        $LASTEXITCODE | Should Be 0
    }

    It 'keeps the UI-thread WPF Dispatcher alive across Reset until Dispose' {
        & $testExe 'reset-preserves-dispatcher-until-dispose'
        $LASTEXITCODE | Should Be 0
    }

    It 'still shuts down DispatcherQueueController and WPF Dispatcher when UIThreadProc throws' {
        & $testExe 'exception-still-shuts-down-dispatcher-and-dqc'
        $LASTEXITCODE | Should Be 0
    }

    It 'does not leak Private Bytes or GDI handles across 32 x86 WPFHost create/dispose cycles' {
        & $testExe 'repeated-cycles-no-leak'
        $LASTEXITCODE | Should Be 0
    }

    It 'does not detach or reparent WindowsXamlHost when WM_THEMECHANGED arrives' {
        & $testExe 'theme-change-does-not-reparent-hwndhost'
        $LASTEXITCODE | Should Be 0
    }
}
