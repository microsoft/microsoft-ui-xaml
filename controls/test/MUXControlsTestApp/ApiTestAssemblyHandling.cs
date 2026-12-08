// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;
using System.Threading;
using Common;
using System.Diagnostics;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using MUXControlsTestApp.Utilities;

namespace MUXControlsTestApp
{
    // This is marked as a test class to make sure our AssemblyInitialize and
    // AssemblyCleanup fixtures get executed.  It won't actually host any tests.
    [TestClass]
    public class ApiTestAssemblyHandling
    {
        private static Thread s_appThread;
        private static readonly ManualResetEvent s_appMainReturned = new ManualResetEvent(false);

        // How long AssemblyCleanup waits for the XAML app to exit before ending the process itself.
        private static readonly TimeSpan s_appExitTimeout = TimeSpan.FromSeconds(30);

#if CSWINRT3_0
        // TAEF's native CoreCLR host ignores runtimeconfig, and CsWinRT caches its feature switches on first use,
        // so match the app's CsWinRTEnableOpaqueRcwMarshalling and (temporary) CsWinRTSuppressCustomPropertyNotSupportedException
        // as soon as this assembly loads.
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void InitializeCsWinRTSwitches()
        {
            AppContext.SetSwitch("CSWINRT_ENABLE_OPAQUE_RCW_MARSHALLING", true);
            AppContext.SetSwitch("CSWINRT_SUPPRESS_CUSTOM_PROPERTY_NOT_SUPPORTED_EXCEPTION", true);
        }
#endif

        [AssemblyInitialize]
        [TestProperty("CoreClrProfile", "localDotNet")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")] //24049610
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion.RS4)]
        [TestProperty("HelixWorkItemCreation", "CreateWorkItemPerTestClass")]
        [TestProperty("IsolationLevel", "Class")]
        // The self-contained desktop app uses manifest-based activation; RunAs=UAP adds an
        // unnecessary package-removal operation that can hang on RS5 after the app has exited.
        [TestProperty("RunAs", "User")]
        public static void AssemblyInitialize(TestContext testContext)
        {
#if CSWINRT3_0
            // TAEF's native host has no managed entry assembly for TypeMap discovery.
            System.Reflection.Assembly.SetEntryAssembly(typeof(ApiTestAssemblyHandling).Assembly);
#endif
            if (testContext.Properties.Contains("WaitForDebugger") || testContext.Properties.Contains("WaitForAppDebugger"))
            {
                var processId = Windows.System.Diagnostics.ProcessDiagnosticInfo.GetForCurrentProcess().ProcessId;
                var waitEvent = new AutoResetEvent(false);

                while (!IsDebuggerPresent())
                {
                    Log.Comment(string.Format("Waiting for a debugger to attach (processId = {0})...", processId));
                    Windows.System.Threading.ThreadPoolTimer.CreateTimer((timer) => { waitEvent.Set(); }, TimeSpan.FromSeconds(1));
                    waitEvent.WaitOne();
                }

                DebugBreak();
            }

            ApiTestBase.EnableAllXamlOptionalChanges();

            // Preserve the MTA used by the existing TAEF harness instead of changing COM/UIA
            // marshaling to STA. Own the worker so cleanup can join it rather than reuse a pool thread.
            s_appMainReturned.Reset();
            s_appThread = new Thread(() =>
            {
                try { Program.Main(Array.Empty<string>()); }
                finally { s_appMainReturned.Set(); }
            })
            {
                IsBackground = true,
                Name = "MUXControls API test UI"
            };
            s_appThread.SetApartmentState(ApartmentState.MTA);
            s_appThread.Start();

            App.AppLaunchedEvent.WaitOne();
        }

        [DllImport("kernel32.dll")]
        private static extern bool IsDebuggerPresent();

        [DllImport("kernel32.dll")]
        private static extern void DebugBreak();

        [AssemblyCleanup]
        public static void AssemblyCleanup()
        {
            // Exit the XAML app and join its UI thread, then leave ending the host process to TAEF.
            // This used to kill the process from a thread-pool thread instead (TODO 27390753), which raced TAEF's own
            // shutdown of the host: the host died with exit code 0xFFFFFFFF partway through it, and on Windows 10 RS5
            // te.exe often never recovered, holding the pipeline job until its 300-minute timeout.
            var dispatcherQueue = IdleSynchronizer.DispatcherQueue;
            if (s_appThread != null)
            {
                dispatcherQueue?.TryEnqueue(() => Microsoft.UI.Xaml.Application.Current.Exit());
                if (s_appThread.Join(s_appExitTimeout))
                {
                    Log.Comment("The XAML app exited.");
                    return;
                }
            }

            // The app didn't exit in time, so fall back to ending the process ourselves.
            Log.Warning(string.Format("The XAML app didn't exit within {0} seconds (Main returned: {1}), so ending the test host process.", s_appExitTimeout.TotalSeconds, s_appMainReturned.WaitOne(0)));
#nullable enable
            _ = ThreadPool.QueueUserWorkItem((object? param) => Process.GetCurrentProcess().Kill());
#nullable restore
        }
    }
}
