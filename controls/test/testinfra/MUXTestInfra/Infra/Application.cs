// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Windows.Management.Deployment;
using Common;
using System.Linq;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using Windows.Foundation;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra
{
    using Window = Microsoft.Windows.Apps.Test.Foundation.Controls.Window;

    public class Application
    {
        private readonly bool _installFromDirectory;
        private readonly string _appWindowTitle;
        private readonly string _appName;
        private readonly bool _isUWPApp;
        private readonly bool _isPackaged;

        // Properties to set if _installFromDirectory = false
        private readonly string _packageName;
        private readonly string _packageFamilyName;
        private readonly string _appProcessName;
        private readonly string _appInstallerName;
        private readonly string _certSerialNumber;
        private readonly string _baseAppxDir;
        private readonly string _unpackagedExePath;
        
        // Properties to set if _installFromDirectory = true
        private readonly string _pathToTestAppDirectory;

        private readonly UICondition _windowCondition = null;
        private readonly UICondition _appFrameWindowCondition = null;

        internal static readonly TimeSpan AppWatcherTimeout = TimeSpan.FromMinutes(15);

        private AutoResetEvent _processExitedEvent;
        private AutoResetEvent _appWatcherThreadStarted;

        private static readonly UICondition _desktopWindowCondition =
                UICondition.CreateFromClassName("Window") // WPF class name
                .OrWith(UICondition.CreateFromClassName("WinUIDesktopWin32WindowClass")); // Win32 class name

        public Application(string packageFamilyName, string appName, string testAppMainWindowTitle, bool isUWPApp, string pathToTestAppDirectory)
            : this(packageName: string.Empty, packageFamilyName, appName, testAppMainWindowTitle, testAppProcessName: string.Empty, testAppInstallerName: string.Empty, certSerialNumber: string.Empty, baseAppxDir: string.Empty, isUWPApp, unpackagedExePath: string.Empty, isPackaged: true, pathToTestAppDirectory)
        {
            _installFromDirectory = true;
        }

        public Application(string packageName, string packageFamilyName, string appName, string testAppMainWindowTitle, string testAppProcessName, string testAppInstallerName, string certSerialNumber, string baseAppxDir, bool isUWPApp, string unpackagedExePath, bool isPackaged)
            : this(packageName, packageFamilyName, appName, testAppMainWindowTitle, testAppProcessName, testAppInstallerName, certSerialNumber, baseAppxDir, isUWPApp, unpackagedExePath, isPackaged, pathToTestAppDirectory: string.Empty)
        {
            _installFromDirectory = false;
        }

        private Application(string packageName, string packageFamilyName, string appName, string testAppMainWindowTitle, string testAppProcessName, string testAppInstallerName, string certSerialNumber, string baseAppxDir, bool isUWPApp, string unpackagedExePath, bool isPackaged, string pathToTestAppDirectory)
        {
            _packageName = packageName;
            _packageFamilyName = packageFamilyName;
            _appName = appName;
            _isUWPApp = isUWPApp;
            _isPackaged = isPackaged;
            _unpackagedExePath = unpackagedExePath;
            _certSerialNumber = certSerialNumber;
            _baseAppxDir = baseAppxDir;

            _appWindowTitle = testAppMainWindowTitle;
            _appProcessName = testAppProcessName;
            _appInstallerName = testAppInstallerName;
            _pathToTestAppDirectory = pathToTestAppDirectory;

            _appWindowTitle = testAppMainWindowTitle;
            _appProcessName = testAppProcessName;
            _appInstallerName = testAppInstallerName;

            if (_isUWPApp && _isPackaged)
            {
                _windowCondition = UICondition.Create("@ClassName='Windows.UI.Core.CoreWindow' AND @Name={0}", _appWindowTitle);
                _appFrameWindowCondition = UICondition.Create("@ClassName='ApplicationFrameWindow' AND @Name={0}", _appWindowTitle);
            }
            else
            {
                UICondition windowCondition = _desktopWindowCondition.AndWith(UICondition.CreateFromName(_appWindowTitle));
                _windowCondition = windowCondition;
                _appFrameWindowCondition = windowCondition;
            }
        }

        #region Properties
        public UIObject CoreWindow { get; private set; }
        public UIObject ApplicationFrameWindow { get; private set; }
        public Process Process { get; private set; }        

        public IntPtr Hwnd
        {
            get
            {
                return CoreWindow.NativeWindowHandle;
            }
        }
        #endregion

        #region Methods
        internal bool Initialize(bool doLaunch = false, string deploymentDir = null, bool shouldMaximize = true)
        {
            var topWindowCondition = _windowCondition.OrWith(_appFrameWindowCondition);

            UIObject topWindowObj = null;
            bool didFindWindow = UIObject.Root.Children.TryFind(topWindowCondition, out topWindowObj);

            // Only try to launch the app if we couldn't find the window.
            if (doLaunch && !didFindWindow)
            {
                CoreWindow = Launch(deploymentDir);
                
                if (CoreWindow == null)
                {
                    return false;
                }

                foreach (UIObject obj in CoreWindow.Ancestors)
                {
                    if (obj.Matches(_appFrameWindowCondition))
                    {
                        ApplicationFrameWindow = CoreWindow.Parent;
                        break;
                    }
                }
            }
            else if (didFindWindow)
            {
                // topWindowObj should match either _windowCondition or _appFrameWindowCondition

                if (topWindowObj.Matches(_windowCondition))
                {
                    // If the top level window is CoreWindow, then there is no AppFrame window:
                    CoreWindow = topWindowObj;
                    ApplicationFrameWindow = null;
                }
                else // _appFrameWindowCondition
                {
                    Verify.IsTrue(topWindowObj.Matches(_appFrameWindowCondition));
                    ApplicationFrameWindow = topWindowObj;

                    Log.Comment("Looking for CoreWindow...");
                    for (int retries = 0; retries < 5; ++retries)
                    {
                        if (topWindowObj.Children.TryFind(_windowCondition, out var coreWindowObject))
                        {
                            CoreWindow = coreWindowObject;
                            Log.Comment("Found CoreWindow.");
                            break;
                        }

                        Log.Comment("CoreWindow not found. Sleep for 500 ms and retry");
                        Thread.Sleep(500);
                    }
                }
            }

            if (CoreWindow == null)
            {
                // We expect to have a window by this point.
                LogDumpTree();
                throw new UIObjectNotFoundException("Could not find application window.");
            }

            if (shouldMaximize)
            {
                // If this is running on desktop (it has an app frame window) then try to
                // maximize the window.

                if (ApplicationFrameWindow != null)
                {
                    MaximizeWindow(ApplicationFrameWindow);
                }
                else if (!_isUWPApp && CoreWindow != null)
                {
                    // If we're not a UWP app, then the CoreWindow object we got is a Window that can be maximized.
                    MaximizeWindow(CoreWindow);
                }
            }

            Process = Process.GetProcessById(CoreWindow.ProcessId);

            _processExitedEvent = new AutoResetEvent(false /*signaled*/);
            _appWatcherThreadStarted = new AutoResetEvent(false /*signaled*/);
            ThreadPool.QueueUserWorkItem(AppWatcherThread, this);

            if (!_appWatcherThreadStarted.WaitOne(5000))
            {
                throw new Exception("Failed to start AppWatcherThread.");
            }

            Wait.InitializeWaitHelper();

            if (TestEnvironment.TestContext.Properties.Contains("WaitForAppDebugger"))
            {
                Wait.ForAppDebugger();
            }

            TestCleanupHelper.TestSetupHelperPendingDisposals = 0;
            return true;
        }

        public void SetNewApplicationFrameWindow(UIObject window)
        {
            ApplicationFrameWindow = window;

            ElementCache.Refresh();

            Wait.ResetIdleHelper();
            Wait.InitializeWaitHelper();
        }

        // This function runs on a thread pool thread, and waits on the the app's process so that we know right away if
        // it crashed (or exited unexpectedly).
        static void AppWatcherThread(Object state) 
        {
            Application app = (Application)state;
            Process process = app.Process;
            AutoResetEvent processExitedEvent = app._processExitedEvent;
            IntPtr processHandle = NativeMethods.OpenProcess(
                NativeMethods.ProcessAccessFlags.PROCESS_QUERY_INFORMATION, false /*inheritHandle*/, (uint)process.Id);
            if (processHandle == IntPtr.Zero)
            {
                throw new Exception("AppWatcherThread: OpenProcess failed.");
            }

            try
            {
                app._appWatcherThreadStarted.Set();
                bool waitForExitResult = process.WaitForExit((int)AppWatcherTimeout.TotalMilliseconds);
                if (!waitForExitResult)
                {
                    throw new Exception("AppWatcherThread: Test app process ran for an unexpectedly long time.");
                }

                uint exitCode = 0;
                if (!NativeMethods.GetExitCodeProcess(processHandle, out exitCode))
                {
                    throw new Exception("AppWatcherThread: GetExitCodeProcess failed.");
                }

                if (exitCode == 0)
                {
                    // Process exited sucessfully.
                }
                else if (exitCode == 0xffffffff)
                {
                    Log.Comment("AppWatcherThread: Test app process returned 0xffffffff, it was probably forcibly killed.");
                }
                else
                {
                    Verify.Fail(string.Format("AppWatcherThread: Test app process appears to have crashed, returned exit code 0x{0:X}.", exitCode));
                }
            }
            finally
            {
                NativeMethods.CloseHandle(processHandle);
                processExitedEvent.Set();
            }
        }

        public void KillAndWaitForExit()
        {
            KillProcessAndWaitForExit(Process);
        }

        public void WaitForExit()
        {            
            bool result = _processExitedEvent.WaitOne(20 * 1000);
            if (!result)
            {
                Verify.Fail("Test app process did not exit when expected.");
            }
        }

        private UIObject Launch(string deploymentDir)
        {
            UIObject coreWindow = null;
            bool packageInstalled = false;

            if (_isPackaged)
            {
                if (_installFromDirectory)
                {
                    packageInstalled = TestAppInstallHelper.InstallTestAppFromDirectoryIfNeeded(Path.Combine(deploymentDir, _pathToTestAppDirectory), _packageFamilyName);
                }
                else
                {
                    packageInstalled = TestAppInstallHelper.InstallTestAppFromPackageIfNeeded(deploymentDir, _packageName, _packageFamilyName, _appInstallerName, _appProcessName);
                }
            }

            if (_isPackaged && !packageInstalled)
            {
                return null;
            }

            Log.Comment("Launching app {0}", _appName);

            coreWindow = LaunchApp();

            Verify.IsNotNull(coreWindow, "coreWindow");

            Log.Comment("Waiting for the close-app invoker to be found to signal that the app has launched successfully...");

            var exceptionReportingCondition = UICondition.Create("@AutomationId='__UnhandledExceptionReportingTextBox'");

            for (int retries = 0; retries < 5; ++retries)
            {
                // The launch waiter returns the element that came with the window-opened event, while the app is still loading.
                // That element can become unavailable although the window itself is fine, so always search under a new one.
                if (UIObject.Root.Children.TryFind(_windowCondition, out UIObject currentWindow))
                {
                    coreWindow = currentWindow;
                }

                if (coreWindow.Descendants.TryFind(UICondition.Create("@AutomationId='__CloseAppInvoker'"), out _) &&
                    coreWindow.Descendants.TryFind(exceptionReportingCondition, out _))
                {
                    Log.Comment("Invoker found!");
                    break;
                }

                Log.Comment("Invoker not found. Sleeping for 500 ms before trying again...");
                Thread.Sleep(500);
            }

            var unhandledExceptionReportingTextBox = new Edit(coreWindow.Descendants.Find(exceptionReportingCondition));
            var valueChangedSource = new PropertyChangedEventSource(unhandledExceptionReportingTextBox, Scope.Element, UIProperty.Get("Value.Value"));
            valueChangedSource.Start(new TestAppCrashDetector());

            Log.Comment("15056441 tracing, device family:" + global::Windows.System.Profile.AnalyticsInfo.VersionInfo.DeviceFamily);

            return coreWindow;
        }

        private UIObject LaunchApp()
        {
            UIObject coreWindow = null;

            // Launch sometimes times out but the app is just slow to launch and Launch has what appears to be
            // a 5-second timeout built in. 5 seconds isn't always enough in VM scenarios. If we try again, 
            // Launch will see that a UWP app is already running and move on.
            const int MaxLaunchRetries = 5;
            for (int retries = 1; retries <= MaxLaunchRetries; ++retries)
            {
                try
                {
                    Log.Comment("Attempting launch, try #{0}...", retries);
                    coreWindow = LaunchOnce(retries, StartApp, FindDesktopAppWindow, IsDesktopAppRunning);
                    Log.Comment("Launch successful!");
                    break;
                }
                catch (Exception ex)
                {
                    Log.Comment("Failed to launch app. Exception: " + ex.ToString());

                    if (retries < MaxLaunchRetries)
                    {
                        Log.Comment("UAPApp.Launch might not have waited long enough, trying again {0}", retries);
                        Thread.Sleep(TimeSpan.FromSeconds(10)); // Give a healthy wait time.
                    }
                    else
                    {
                        Log.Comment("Dumping UIA tree...");
                        LogDumpTree();
                        Log.Error("Could not launch app {0} with top-level window condition '{1}'!", _appName, CreateTopLevelWindowCondition().ToString());
                        throw;
                    }
                }
            }

            return coreWindow;
        }

        internal T LaunchOnce<T>(int attempt, Func<T> start, Func<T> findWindow, Func<bool> isRunning)
            where T : class
        {
            // A desktop app that is started again runs twice. So look for a late window first, and give an app that is still
            // running two more tries to show it.
            if (attempt > 1 && !_isUWPApp)
            {
                T window = findWindow();
                if (window != null)
                {
                    return window;
                }

                if (attempt < 4 && isRunning())
                {
                    throw new UIObjectNotFoundException("The app is running but does not show its window yet.");
                }
            }

            return start();
        }

        private UIObject StartApp()
        {
            if (_isPackaged)
            {
                return _isUWPApp ? LaunchUWPApp() : LaunchNonUWPApp();
            }

            using (AppLaunchWaiter launchWaiter = new AppLaunchWaiter(_windowCondition))
            {
                string unpackagedExeFullPath = Path.Combine(Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), "UnpackagedApps", _unpackagedExePath);

                if (!File.Exists(unpackagedExeFullPath))
                {
                    Verify.Fail($"Executable not found at {unpackagedExeFullPath}!");
                    return null;
                }

                //Instead of launching the process directly it is invoked through explorer.exe, resulting in the process starting unelevated.
                ProcessStartInfo unelevatedProcessStartInfo = new ProcessStartInfo();
                unelevatedProcessStartInfo.FileName = "C:\\Windows\\explorer.exe";
                unelevatedProcessStartInfo.Arguments = unpackagedExeFullPath;

                Process.Start(unelevatedProcessStartInfo);

                launchWaiter.Wait();
                return launchWaiter.Source;
            }
        }

        private UIObject FindDesktopAppWindow()
        {
            if (!UIObject.Root.Children.TryFind(_windowCondition, out UIObject window))
            {
                return null;
            }

            NativeMethods.SetForegroundWindow(window.NativeWindowHandle);
            return window;
        }

        private bool IsDesktopAppRunning()
        {
            string processName = Path.GetFileNameWithoutExtension(_isPackaged ? _appProcessName : _unpackagedExePath);

            // For an empty name, GetProcessesByName returns every process on the machine.
            return !string.IsNullOrEmpty(processName) && Process.GetProcessesByName(processName).Length > 0;
        }

        private UIObject LaunchUWPApp()
        {
            Debug.Assert(_isUWPApp);
            var nameCondition = UICondition.CreateFromName(_appWindowTitle);
            var topLevelWindowCondition = CreateTopLevelWindowCondition().AndWith(nameCondition);
            return UAPApp.Launch(_appName, topLevelWindowCondition);
        }

        private UIObject LaunchNonUWPApp()
        {
            Debug.Assert(!_isUWPApp);
            var nameCondition = UICondition.CreateFromName(_appWindowTitle);
            var topLevelWindowCondition = _desktopWindowCondition.AndWith(nameCondition);

            UIObject window;

            using (AppLaunchWaiter waiter = new AppLaunchWaiter(topLevelWindowCondition))
            {
                // We need the app itself to be launched as a non-elevated process, as referencing the activatable WinRT types
                // specified in AppxManifest.xml is not currently supported in an elevated process.
                // Calling CoCreateInstance with CLSCTX_LOCAL_SERVER gets us an instance that will not launch an elevated app.
                // This is essentially what UAPApp.Launch does, except for this step - using UAPApp.Launch here would result in
                // the app being elevated.
                ActivateApplication(_appName, null, NativeMethods.ActivateOptions.None);
                
                waiter.Wait();
                window = waiter.Source;
            }

            NativeMethods.SetForegroundWindow(window.NativeWindowHandle);
            return window;
        }

        public static uint ActivateApplication(string appUserModelId, string arguments)
        {
            return ActivateApplication(
                appUserModelId,
                arguments,
                NativeMethods.ActivateOptions.NoErrorUI | NativeMethods.ActivateOptions.NoSplashScreen);
        }

        private static uint ActivateApplication(
            string appUserModelId,
            string arguments,
            NativeMethods.ActivateOptions options)
        {
            if (NativeMethods.CoCreateInstance(
                NativeMethods.CLSID_ApplicationActivationManager,
                IntPtr.Zero,
                NativeMethods.CLSCTX.CLSCTX_LOCAL_SERVER,
                NativeMethods.CLSID_IApplicationActivationManager,
                out object applicationActivationManagerAsObject) != 0)
            {
                throw new Exception("Failed to create ApplicationActivationManager!");
            }

            var applicationActivationManager =
                (NativeMethods.IApplicationActivationManager)applicationActivationManagerAsObject;
            int result = applicationActivationManager.ActivateApplication(
                appUserModelId,
                arguments,
                options,
                out uint processId);
            Marshal.ThrowExceptionForHR(result);
            return processId;
        }

        public void Close()
        {
            int appWindowsProcessId = GetProcessIdFromAppWindow(out bool isApplicationFrameHost);
            Close(appWindowsProcessId, isApplicationFrameHost, CloseAppWindowWithCloseButton);
        }

        internal void Close(int appWindowsProcessId, bool isApplicationFrameHost, Func<bool> closeAppWindow)
        {
            if (appWindowsProcessId == -1)
            {
                Log.Comment("App window not found, process may have already exited.");
                if (Process != null && TryGetProcessId(Process, out int trackedPid) && !HasProcessExited(Process))
                {
                    if (!WaitForProcessExit(Process, 2000 /*milliseconds*/) && !KillProcessAndWaitForExit(Process))
                    {
                        throw new Exception($"Unable to kill process {trackedPid}");
                    }
                }
            }
            else
            {
                bool windowProcessExited = false;
                if (closeAppWindow())
                {
                    if (isApplicationFrameHost)
                    {
                        if (Process != null && TryGetProcessId(Process, out _))
                        {
                            windowProcessExited = WaitForProcessExit(Process, 20 * 1000 /*milliseconds*/);
                            if (!windowProcessExited)
                            {
                                Log.Comment("Invoked the close button, but the process has not exited as expected.");
                            }
                        }
                    }
                    else
                    {
                        try
                        {
                            using (var windowProcess = Process.GetProcessById(appWindowsProcessId))
                            {
                                Process processToWait = IsApplicationFrameHost(windowProcess) ? Process : windowProcess;
                                if (processToWait != null && TryGetProcessId(processToWait, out _))
                                {
                                    windowProcessExited = WaitForProcessExit(processToWait, 20 * 1000 /*milliseconds*/);
                                    if (!windowProcessExited)
                                    {
                                        Log.Comment("Invoked the close button, but the process has not exited as expected.");
                                    }
                                }
                            }
                        }
                        catch (ArgumentException)
                        {
                            windowProcessExited = true;
                        }
                        catch (InvalidOperationException)
                        {
                            // Process handle no longer associated with a running process.
                            windowProcessExited = true;
                        }
                        catch (System.ComponentModel.Win32Exception ex) when (ex.NativeErrorCode == 5 /* ERROR_ACCESS_DENIED */)
                        {
                            Log.Comment("Waiting on window process {0} returned Access Denied (process may be terminating): {1}", appWindowsProcessId, ex.Message);
                        }
                    }
                }
                else
                {
                    Log.Comment("Failed to close application window. We will fall back to terminating the app process.");
                }

                EnsureApplicationProcessHasExited(
                    appWindowsProcessId,
                    sweepByProcessName: !windowProcessExited,
                    isApplicationFrameHost: isApplicationFrameHost);
            }

            if (Process != null)
            {
                Process.Dispose();
                Process = null;
            }
        }

        private static bool WaitForProcessExit(Process process, int timeoutMs)
        {
            try
            {
                return process.WaitForExit(timeoutMs);
            }
            catch (InvalidOperationException)
            {
                return true;
            }
            catch (System.ComponentModel.Win32Exception ex) when (ex.NativeErrorCode == 5 /* ERROR_ACCESS_DENIED */)
            {
                return TryGetProcessId(process, out int processId) && WaitForProcessIdToDisappear(processId, timeoutMs);
            }
        }

        internal void SetTrackedProcessForTesting(Process process)
        {
            Process = process;
        }

        internal class ProcessComparer : IEqualityComparer<Process>
        {
            public bool Equals(Process x, Process y)
            {
                if (ReferenceEquals(x, y))
                {
                    return true;
                }

                if (x == null || y == null)
                {
                    return false;
                }

                return TryGetProcessId(x, out int xId) && TryGetProcessId(y, out int yId) && xId == yId;
            }

            public int GetHashCode(Process obj)
            {
                return (obj != null && TryGetProcessId(obj, out int id)) ? id.GetHashCode() : 0;
            }
        }

        private static bool TryGetProcessId(Process process, out int processId)
        {
            try
            {
                processId = process.Id;
                return true;
            }
            catch (InvalidOperationException)
            {
                processId = -1;
                return false;
            }
        }

        internal void EnsureApplicationProcessHasExited(int appWindowsProcessId, bool sweepByProcessName = true, bool isApplicationFrameHost = false)
        {
            // Ensure that the application process has exited. 
            // Terminate the process and wait if necessary.

            // To ensure that we don't end up in an unexpected state, we use multiple ways to 
            // find application processes:
            // 1. Use the Process obj we found when this Application object was initialized.
            // 2. Use the proc id from the app window UIA object.
            // 3. Fall back to finding processes by app name when exit is unconfirmed and no direct target was found.
            // This is just a sanity check. Under normal circumstances, there should only be 
            // one app process. 

            var appProcesses = new List<Process>();
            var ownedProcesses = new List<Process>();
            bool knownWindowProcessAlreadyExited = false;

            try
            {
                if (Process != null && TryGetProcessId(Process, out _))
                {
                    appProcesses.Add(Process);
                }

                if (appWindowsProcessId != -1)
                {
                    if (isApplicationFrameHost)
                    {
                        Log.Comment("Skipping termination of ApplicationFrameHost process {0}.", appWindowsProcessId);
                    }
                    else
                    {
                        try
                        {
                            var windowProcess = Process.GetProcessById(appWindowsProcessId);
                            ownedProcesses.Add(windowProcess);
                            if (!IsApplicationFrameHost(windowProcess))
                            {
                                appProcesses.Add(windowProcess);
                            }
                            else
                            {
                                Log.Comment("Skipping termination of ApplicationFrameHost process {0}.", appWindowsProcessId);
                            }
                        }
                        catch (ArgumentException)
                        {
                            knownWindowProcessAlreadyExited = true;
                        }
                    }
                }

                // Only sweep by process name when target exit is unconfirmed and we have no direct app PID
                // (for example, a UWP ApplicationFrameWindow whose CoreWindow already closed in AssemblyCleanup).
                if (sweepByProcessName && !knownWindowProcessAlreadyExited && appProcesses.Count == 0)
                {
                    // On .NET 8+, Process.GetProcessesByName(string.Empty) enumerates every process on the machine
                    // starting with PID 0 (Idle), whose HasExited throws Win32Exception (5: Access is denied).
                    string processNameFilter = string.IsNullOrWhiteSpace(_appProcessName)
                        ? string.Empty
                        : Path.GetFileNameWithoutExtension(_appProcessName);
                    if (!string.IsNullOrEmpty(processNameFilter))
                    {
                        var byName = Process.GetProcessesByName(processNameFilter);
                        ownedProcesses.AddRange(byName);
                        appProcesses.AddRange(byName);
                    }
                }

                foreach (var proc in appProcesses.Distinct(new ProcessComparer()))
                {
                    if (!TryGetProcessId(proc, out int procId))
                    {
                        continue;
                    }

                    if (IsApplicationFrameHost(proc))
                    {
                        Log.Comment("Skipping termination of ApplicationFrameHost process {0}.", procId);
                        continue;
                    }

                    if (!HasProcessExited(proc) && !KillProcessAndWaitForExit(proc))
                    {
                        throw new Exception($"Unable to kill process {procId}");
                    }
                }
            }
            finally
            {
                foreach (var owned in ownedProcesses)
                {
                    owned.Dispose();
                }
            }
        }

        private static bool IsApplicationFrameHost(Process process)
        {
            try
            {
                return string.Equals(process.ProcessName, "ApplicationFrameHost", StringComparison.OrdinalIgnoreCase);
            }
            catch (InvalidOperationException)
            {
                return false;
            }
            catch (System.ComponentModel.Win32Exception)
            {
                return false;
            }
        }

        private static bool HasProcessExited(Process process)
        {
            if (process == null)
            {
                return true;
            }

            try
            {
                return process.HasExited;
            }
            catch (InvalidOperationException)
            {
                return true;
            }
            catch (System.ComponentModel.Win32Exception ex) when (ex.NativeErrorCode == 5 /* ERROR_ACCESS_DENIED */)
            {
                // On Windows, OpenProcess returns ERROR_ACCESS_DENIED (5) for a process already in kernel teardown
                // (STATUS_PROCESS_IS_TERMINATING). Wait briefly for the PID to vanish before failing.
                if (TryGetProcessId(process, out int processId) && WaitForProcessIdToDisappear(processId, 10000 /*milliseconds*/))
                {
                    Log.Comment("Process {0} exited after returning Access Denied during teardown.", processId);
                    return true;
                }

                throw;
            }
        }

        private static bool WaitForProcessIdToDisappear(int processId, int timeoutMs)
        {
            var stopwatch = Stopwatch.StartNew();
            while (stopwatch.ElapsedMilliseconds < timeoutMs)
            {
                try
                {
                    using (Process.GetProcessById(processId))
                    {
                    }
                }
                catch (ArgumentException)
                {
                    return true;
                }

                Thread.Sleep(100);
            }

            return false;
        }

        public int GetProcessIdFromAppWindow()
        {
            return GetProcessIdFromAppWindow(out _);
        }

        private int GetProcessIdFromAppWindow(out bool isApplicationFrameHost)
        {
            isApplicationFrameHost = false;
            var topWindowCondition = _windowCondition.OrWith(_appFrameWindowCondition);

            if (UIObject.Root.Children.TryFind(topWindowCondition, out UIObject topWindowObj))
            {
                if (_isUWPApp && _isPackaged && topWindowObj.Matches(_appFrameWindowCondition))
                {
                    if (topWindowObj.Children.TryFind(_windowCondition, out UIObject coreWindowObj))
                    {
                        return coreWindowObj.ProcessId;
                    }

                    isApplicationFrameHost = true;
                }

                return topWindowObj.ProcessId;
            }
            else
            {
                return -1;
            }
        }

        private bool CloseAppWindowWithCloseButton()
        {
            try
            {
                var topWindowCondition = _windowCondition.OrWith(_appFrameWindowCondition);

                bool didFindWindow = UIObject.Root.Children.TryFind(topWindowCondition, out UIObject topWindowObj);
                if(!didFindWindow)
                {
                    Log.Comment("Application.CloseAppWindowWithCloseButton: Could not find app window.");
                    return false;
                }

                Log.Comment("Closing application: {0}", topWindowObj);
                if (!topWindowObj.Descendants.TryFind(UICondition.Create("@AutomationId='__CloseAppInvoker'"), out UIObject closeAppInvoker))
                {
                    Log.Comment("Application.CloseAppWindowWithCloseButton: Failed to find close app invoker");
                    return false;
                }

                Log.Comment("Invoking CloseAppInvoker {0}", closeAppInvoker);
                (new Button(closeAppInvoker)).Invoke();

                bool didWindowClose = WaitForWindowToClose(topWindowCondition);
                if (!didWindowClose)
                {
                    Log.Comment("Application.CloseAppWindowWithCloseButton: Window did not close");
                    return false;
                }
            }
            catch (COMException e)
            {
                Log.Comment("Failed to close due to exception: " + e.ToString());
                return false;
            }

            return true;
        }

        private static bool KillProcessAndWaitForExit(Process process)
        {
            if (process == null || !TryGetProcessId(process, out int processId))
            {
                return true;
            }

            Log.Comment($"Killing process {processId}");
            if (HasProcessExited(process))
            {
                return true;
            }

            try
            {
                process.Kill();
                return process.WaitForExit(10000 /*milliseconds*/);
            }
            catch (InvalidOperationException)
            {
                return true;
            }
            catch (System.ComponentModel.Win32Exception ex) when (ex.NativeErrorCode == 5 /* ERROR_ACCESS_DENIED */)
            {
                if (WaitForProcessIdToDisappear(processId, 10000 /*milliseconds*/))
                {
                    Log.Comment("Process {0} exited after Kill() returned Access Denied during teardown.", processId);
                    return true;
                }

                throw;
            }
        }

        private static bool WaitForWindowToClose(UICondition topWindowCondition)
        {
            // We'll wait until the window closes.  For some reason, ProcessClosedWaiter
            // doesn't seem to actually work, so we'll instead just check for the window
            // until the check fails.
            int triesLeft = 20;

            bool didFindWindow;
            do
            {
                if (triesLeft == 0)
                {
                    return false;
                }

                Wait.ForMilliseconds(100);
                didFindWindow = UIObject.Root.Children.TryFind(topWindowCondition, out UIObject topWindowObj);
                triesLeft--;
            } while (didFindWindow);

            return true;
        }

        public void GoBack()
        {
            Log.Comment("Going to the previous page...");

            // The System Back button sometimes cannot be found at the first attempt,
            // or invoking it sometimes fails. Retry a few times.
            for (int retries = 0; ; retries++)
            {
                try
                {
                    // If the process has closed prematurely, then there's no back button to press,
                    // so we'll just no-op.
                    if (Process.HasExited)
                    {
                        Log.Comment("Process already exited");
                        return;
                    }

                    Log.Comment("Invoking the back button...");
                    FindElement.ById<Button>("__GoBackInvoker").InvokeAndWait(TimeSpan.FromSeconds(10));
                    Log.Comment("Invoke successful.");

                    // We're now exiting the page we were previously on, so everything has changed.  As such, we should clear our
                    // element cache, in order to ensure that we don't accidentally retrieve any stale UI objects.
                    ElementCache.Clear();

                    // Successfully found and invoked the Back button. Exit the retry loop.
                    break;
                }
                catch (Exception e)
                {
                    string log = "Failed to find and invoke Back button. Error: " + e.ToString();

                    if (retries == 10)
                    {
                        Log.Error(log);
                        DumpHelper.DumpFullContext();
                        throw;
                    }
                    else
                    {
                        Log.Warning(log);
                        if (retries % 2 == 0)
                        {
                            Log.Comment("Clearing element cache which may be stale.");
                            ElementCache.Clear();
                        }
                        Log.Comment("Back button was not found. Trying again ({0}).", retries);
                        Thread.Sleep(150);
                    }
                }
            }
        }

        private UICondition CreateTopLevelWindowCondition()
        {
            string deviceFamily = global::Windows.System.Profile.AnalyticsInfo.VersionInfo.DeviceFamily;
            if (deviceFamily.Equals("Windows.Desktop", StringComparison.OrdinalIgnoreCase)
                || deviceFamily.Equals("Windows.Server", StringComparison.OrdinalIgnoreCase)
                || deviceFamily.Equals("Windows.Team", StringComparison.OrdinalIgnoreCase))
            {
                return UICondition.CreateFromClassName("ApplicationFrameWindow");
            }
            else
            {
                return UICondition.CreateFromClassName("Windows.UI.Core.CoreWindow");
            }
        }

        public bool SupportsBackButton { get { return _isUWPApp; }}
        public bool SupportsExtendViewIntoTitleBar { get { return _isUWPApp; }}
        
        private void MaximizeWindow(UIObject windowObject)
        {
            var window = new Window(windowObject);
            if (window.CanMaximize)
            {
                window.SetWindowVisualState(WindowVisualState.Maximized);
            }
        }

        #endregion

        private void LogDumpTree()
        {
            try
            {
                TestEnvironment.LogDumpTree(UIObject.Root);
            }
            catch(Exception e)
            {
                Log.Comment(e.Message);
            }
        }

        // UIObjects expose a ToString method to give a human-readable representation of the object.
        // But the string includes '{' and '}' which the test logger does not handle well.
        private string UIObjectToLoggableString(UIObject obj)
        {
            if(obj == null)
            {
                return "Null";
            }
            else
            {
                return obj.ToString().Replace('{', '[').Replace('}', ']');
            }
        }
    
        private static class NativeMethods
        {
            public enum ActivateOptions
            {
                None = 0x00000000,  // No flags set
                DesignMode = 0x00000001,  // The application is being activated for design mode, and thus will not be able to
                                          // to create an immersive window. Window creation must be done by design tools which
                                          // load the necessary components by communicating with a designer-specified service on
                                          // the site chain established on the activation manager.  The splash screen normally
                                          // shown when an application is activated will also not appear.  Most activations
                                          // will not use this flag.
                NoErrorUI = 0x00000002,  // Do not show an error dialog if the app fails to activate.                                
                NoSplashScreen = 0x00000004,  // Do not show the splash screen when activating the app.
            }

            public const string CLSID_ApplicationActivationManager_String = "45ba127d-10a8-46ea-8ab7-56ea9078943c";
            public const string CLSID_IApplicationActivationManager_String = "2e941141-7f97-4756-ba1d-9decde894a3d";

            public static readonly Guid CLSID_ApplicationActivationManager = new Guid(CLSID_ApplicationActivationManager_String);
            public static readonly Guid CLSID_IApplicationActivationManager = new Guid(CLSID_IApplicationActivationManager_String);

            [ComImport, Guid(CLSID_IApplicationActivationManager_String), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
            public interface IApplicationActivationManager
            {
                // Activates the specified immersive application for the "Launch" contract, passing the provided arguments
                // string into the application.  Callers can obtain the process Id of the application instance fulfilling this contract.
                [PreserveSig]
                int ActivateApplication([In] String appUserModelId, [In] String arguments, [In] ActivateOptions options, [Out] out UInt32 processId);
                IntPtr ActivateForFile([In] String appUserModelId, [In] IntPtr /*IShellItemArray* */ itemArray, [In] String verb, [Out] out UInt32 processId);
                IntPtr ActivateForProtocol([In] String appUserModelId, [In] IntPtr /* IShellItemArray* */itemArray, [Out] out UInt32 processId);
            }

            [DllImport("api-ms-win-ntuser-ie-window-l1-1-0.dll", SetLastError = true)]
            public static extern bool SetForegroundWindow(IntPtr hWnd);

            [DllImport("ole32.dll", CharSet = CharSet.Unicode, ExactSpelling = true, PreserveSig = false)]
            public static extern UInt32 CoCreateInstance(
                [In, MarshalAs(UnmanagedType.LPStruct)] Guid rclsid,
                IntPtr pUnkOuter,
                CLSCTX dwClsContext,
                [In, MarshalAs(UnmanagedType.LPStruct)] Guid riid,
                [MarshalAs(UnmanagedType.IUnknown)] out object rReturnedComObject);

            [Flags]
            public enum CLSCTX : uint
            {
                CLSCTX_INPROC_SERVER = 0x1,
                CLSCTX_INPROC_HANDLER = 0x2,
                CLSCTX_LOCAL_SERVER = 0x4,
                CLSCTX_INPROC_SERVER16 = 0x8,
                CLSCTX_REMOTE_SERVER = 0x10,
                CLSCTX_INPROC_HANDLER16 = 0x20,
                CLSCTX_RESERVED1 = 0x40,
                CLSCTX_RESERVED2 = 0x80,
                CLSCTX_RESERVED3 = 0x100,
                CLSCTX_RESERVED4 = 0x200,
                CLSCTX_NO_CODE_DOWNLOAD = 0x400,
                CLSCTX_RESERVED5 = 0x800,
                CLSCTX_NO_CUSTOM_MARSHAL = 0x1000,
                CLSCTX_ENABLE_CODE_DOWNLOAD = 0x2000,
                CLSCTX_NO_FAILURE_LOG = 0x4000,
                CLSCTX_DISABLE_AAA = 0x8000,
                CLSCTX_ENABLE_AAA = 0x10000,
                CLSCTX_FROM_DEFAULT_CONTEXT = 0x20000,
                CLSCTX_ACTIVATE_32_BIT_SERVER = 0x40000,
                CLSCTX_ACTIVATE_64_BIT_SERVER = 0x80000,
                CLSCTX_INPROC = CLSCTX_INPROC_SERVER | CLSCTX_INPROC_HANDLER,
                CLSCTX_SERVER = CLSCTX_INPROC_SERVER | CLSCTX_LOCAL_SERVER | CLSCTX_REMOTE_SERVER,
                CLSCTX_ALL = CLSCTX_SERVER | CLSCTX_INPROC_HANDLER
            }

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern IntPtr OpenProcess(
                ProcessAccessFlags dwDesiredAccess,
                bool bInheritHandle,
                uint dwProcessId);

            [Flags]
            public enum ProcessAccessFlags : uint
            {
                PROCESS_TERMINATE = 0x0001,
                PROCESS_CREATE_THREAD = 0x0002,
                PROCESS_SET_SESSIONID = 0x0004,
                PROCESS_VM_OPERATION = 0x0008,
                PROCESS_VM_READ = 0x0010,
                PROCESS_VM_WRITE = 0x0020,
                PROCESS_DUP_HANDLE = 0x0040,
                PROCESS_CREATE_PROCESS = 0x0080,
                PROCESS_SET_QUOTA = 0x0100,
                PROCESS_SET_INFORMATION = 0x0200,
                PROCESS_QUERY_INFORMATION = 0x0400,
                PROCESS_SUSPEND_RESUME = 0x0800,
                PROCESS_QUERY_LIMITED_INFORMATION = 0x1000,
                SYNCHRONIZE = 0x00100000,
                PROCESS_ALL_ACCESS = 0x1F0FFF
            }

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern bool GetExitCodeProcess(
                IntPtr hProcess,
                out uint lpExitCode);

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern bool CloseHandle(IntPtr hObject);
        }
    }
}
