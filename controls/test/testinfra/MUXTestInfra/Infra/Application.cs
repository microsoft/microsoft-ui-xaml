// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Diagnostics;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Microsoft.Win32.SafeHandles;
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

            if (didFindWindow)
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
                    CoreWindow = null;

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

                // A prior failed launch can leave behind an orphaned app window whose UIA tree
                // never connected. Open and validate the process handle before probing so the
                // same handle is retained across polling, diagnostics, and termination. When a
                // UWP frame exists without a CoreWindow, resolve a single matching app process
                // by identity (never ApplicationFrameHost) so teardown can terminate it.
                if (doLaunch)
                {
                    IntPtr unhealthyHwnd = TryGetNativeWindowHandle(ApplicationFrameWindow);
                    if (unhealthyHwnd == IntPtr.Zero)
                    {
                        unhealthyHwnd = TryGetNativeWindowHandle(CoreWindow);
                    }

                    TrackedWindowProcess existingProcess = TrackedWindowProcess.TryOpen(CoreWindow);
                    if (existingProcess == null && CoreWindow == null)
                    {
                        if (TryFindSingleMatchingProcess(
                            GetExpectedPackageFamilyName(),
                            GetExpectedProcessName(),
                            out TrackedWindowProcess resolvedProcess) == ProcessLookupStatus.Found)
                        {
                            existingProcess = resolvedProcess;
                        }
                    }

                    using (existingProcess)
                    {
                        if (CoreWindow == null || !TryWaitForAutomationHelpers(CoreWindow, maxRetries: 3, existingProcess, out _, out _))
                        {
                            Log.Warning("Pre-existing application window is missing required automation helpers; terminating and relaunching.");
                            ElementCache.Clear();
                            Wait.ResetIdleHelper();

                            CoreWindow = null;
                            ApplicationFrameWindow = null;

                            if (!TryTerminateWindow(existingProcess, unhealthyHwnd))
                            {
                                throw new InvalidOperationException("Pre-existing application window is missing required automation helpers and could not be terminated before relaunch.");
                            }

                            didFindWindow = false;
                        }
                    }
                }
            }

            // Only try to launch the app if we couldn't find a healthy window.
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

            const int AutomationHelperPollRetries = 10;

            coreWindow = LaunchApp(out TrackedWindowProcess activatedProcess, out HashSet<uint> launchPreExistingPids);

            using (TrackedWindowProcess launchedProcess = activatedProcess ?? TrackedWindowProcess.TryOpen(coreWindow))
            {
                Verify.IsNotNull(coreWindow, "coreWindow");
                bool launchSucceeded = false;

                try
                {
                    Log.Comment("Waiting for the close-app invoker to be found to signal that the app has launched successfully...");

                    if (!TryWaitForAutomationHelpers(coreWindow, AutomationHelperPollRetries, launchedProcess, out UIObject unhandledExceptionTextBox, out bool processExited))
                    {
                        LogDumpWindowTree(coreWindow);
                        string detail = processExited && launchedProcess != null && launchedProcess.TryGetExitCode(out uint exitCode)
                            ? string.Format("Application process {0} exited with code 0x{1:X} before required automation helpers became available.", launchedProcess.ProcessId, exitCode)
                            : processExited
                                ? "Application process exited before required automation helpers became available."
                                : "Unable to find required automation helpers after launching application.";
                        throw new UIObjectNotFoundException(detail);
                    }

                    var unhandledExceptionReportingTextBox = new Edit(unhandledExceptionTextBox);
                    var valueChangedSource = new PropertyChangedEventSource(unhandledExceptionReportingTextBox, Scope.Element, UIProperty.Get("Value.Value"));
                    valueChangedSource.Start(new TestAppCrashDetector());

                    Log.Comment("15056441 tracing, device family:" + global::Windows.System.Profile.AnalyticsInfo.VersionInfo.DeviceFamily);

                    launchSucceeded = true;
                    return coreWindow;
                }
                finally
                {
                    if (!launchSucceeded)
                    {
                        try
                        {
                            if (!TryTerminateWindow(launchedProcess, TryGetNativeWindowHandle(coreWindow), launchPreExistingPids))
                            {
                                Log.Warning("Failed to terminate application cleanly after launch failure.");
                            }
                        }
                        catch (Exception ex)
                        {
                            Log.Warning("Failed to clean up application after launch failure: {0}", ex.Message);
                        }
                    }
                }
            }
        }

        private const string CloseAppInvokerAutomationId = "__CloseAppInvoker";
        private const string UnhandledExceptionReportingTextBoxAutomationId = "__UnhandledExceptionReportingTextBox";

        private static readonly string[] RequiredAutomationHelperIds =
        {
            CloseAppInvokerAutomationId,
            "__WaitForIdleInvoker",
            "__IdleStateEnteredCheckBox",
            "__ErrorReportingTextBox",
            "__LogReportingTextBox",
            UnhandledExceptionReportingTextBoxAutomationId,
        };

        internal sealed class TrackedWindowProcess : IDisposable
        {
            internal enum PackageQueryStatus
            {
                Packaged,
                NotPackaged,
                Failed,
            }

            private readonly SafeProcessHandle _handle;

            private TrackedWindowProcess(
                SafeProcessHandle handle,
                uint processId,
                string processPath,
                bool hasVerifiedProcessPath,
                string processName,
                string packageFamilyName,
                PackageQueryStatus packageStatus)
            {
                _handle = handle;
                ProcessId = processId;
                ProcessPath = processPath;
                HasVerifiedProcessPath = hasVerifiedProcessPath;
                ProcessName = processName;
                PackageFamilyName = packageFamilyName;
                PackageStatus = packageStatus;
            }

            public uint ProcessId { get; }
            public string ProcessPath { get; }
            public bool HasVerifiedProcessPath { get; }
            public string ProcessName { get; }
            public string PackageFamilyName { get; }
            public PackageQueryStatus PackageStatus { get; }

            public bool IsApplicationFrameHost =>
                string.Equals(ProcessName, "ApplicationFrameHost", StringComparison.OrdinalIgnoreCase);

            public bool HasExited
            {
                get
                {
                    if (_handle.IsInvalid || _handle.IsClosed)
                    {
                        return false;
                    }

                    return NativeMethods.WaitForSingleObject(_handle, 0) == NativeMethods.WAIT_OBJECT_0;
                }
            }

            public static TrackedWindowProcess TryOpen(UIObject coreWindow)
            {
                if (coreWindow == null)
                {
                    return null;
                }

                IntPtr hwnd;
                try
                {
                    hwnd = coreWindow.NativeWindowHandle;
                }
                catch (Exception ex)
                {
                    Log.Comment("TrackedWindowProcess.TryOpen: Unable to read NativeWindowHandle: {0}", ex.Message);
                    return null;
                }

                if (hwnd == IntPtr.Zero)
                {
                    return null;
                }

                if (NativeMethods.GetWindowThreadProcessId(hwnd, out uint processId) == 0 || processId == 0)
                {
                    Log.Comment("TrackedWindowProcess.TryOpen: Window handle 0x{0:X} has no owning process.", hwnd.ToInt64());
                    return null;
                }

                IntPtr rawHandle = NativeMethods.OpenProcess(
                    NativeMethods.ProcessAccessFlags.PROCESS_QUERY_LIMITED_INFORMATION |
                    NativeMethods.ProcessAccessFlags.PROCESS_TERMINATE |
                    NativeMethods.ProcessAccessFlags.SYNCHRONIZE,
                    false /*bInheritHandle*/,
                    processId);

                if (rawHandle == IntPtr.Zero)
                {
                    Log.Comment("TrackedWindowProcess.TryOpen: OpenProcess({0}) failed with Win32 error {1}.", processId, Marshal.GetLastWin32Error());
                    return null;
                }

                var safeHandle = new SafeProcessHandle(rawHandle, ownsHandle: true);
                if (safeHandle.IsInvalid)
                {
                    safeHandle.Dispose();
                    return null;
                }

                // Re-verify HWND ownership while holding the open handle so PID reuse before OpenProcess cannot slip through.
                if (NativeMethods.GetWindowThreadProcessId(hwnd, out uint confirmedProcessId) == 0 || confirmedProcessId != processId)
                {
                    Log.Comment("TrackedWindowProcess.TryOpen: Window handle 0x{0:X} changed owner from {1} to {2}; discarding handle.", hwnd.ToInt64(), processId, confirmedProcessId);
                    safeHandle.Dispose();
                    return null;
                }

                bool hasPath = TryQueryProcessPath(safeHandle, out string processPath);
                string processName = NormalizeProcessName(processPath);
                PackageQueryStatus packageStatus = TryQueryPackageFamilyName(safeHandle, out string packageFamilyName);
                return new TrackedWindowProcess(safeHandle, processId, processPath, hasPath, processName, packageFamilyName, packageStatus);
            }

            public static PackageQueryStatus TryQueryPackageFamilyNameByPid(uint processId, out string packageFamilyName, out bool openDenied)
            {
                packageFamilyName = string.Empty;
                openDenied = false;
                if (processId == 0)
                {
                    return PackageQueryStatus.Failed;
                }

                IntPtr rawHandle = NativeMethods.OpenProcess(
                    NativeMethods.ProcessAccessFlags.PROCESS_QUERY_LIMITED_INFORMATION,
                    false /*bInheritHandle*/,
                    processId);
                if (rawHandle == IntPtr.Zero)
                {
                    openDenied = Marshal.GetLastWin32Error() == NativeMethods.ERROR_ACCESS_DENIED;
                    return PackageQueryStatus.Failed;
                }

                using (var safeHandle = new SafeProcessHandle(rawHandle, ownsHandle: true))
                {
                    return safeHandle.IsInvalid
                        ? PackageQueryStatus.Failed
                        : TryQueryPackageFamilyName(safeHandle, out packageFamilyName);
                }
            }

            public static bool IsProcessAliveByPid(uint processId)
            {
                if (processId == 0)
                {
                    return false;
                }

                IntPtr rawHandle = NativeMethods.OpenProcess(
                    NativeMethods.ProcessAccessFlags.SYNCHRONIZE,
                    false /*bInheritHandle*/,
                    processId);
                if (rawHandle != IntPtr.Zero)
                {
                    using (var safeHandle = new SafeProcessHandle(rawHandle, ownsHandle: true))
                    {
                        return !safeHandle.IsInvalid && NativeMethods.WaitForSingleObject(safeHandle, 0) != NativeMethods.WAIT_OBJECT_0;
                    }
                }

                int error = Marshal.GetLastWin32Error();
                if (error == NativeMethods.ERROR_ACCESS_DENIED)
                {
                    return true;
                }

                try
                {
                    using (Process proc = Process.GetProcessById((int)processId))
                    {
                        return !proc.HasExited;
                    }
                }
                catch (ArgumentException)
                {
                    return false;
                }
                catch (InvalidOperationException)
                {
                    return false;
                }
                catch (System.ComponentModel.Win32Exception)
                {
                    return true;
                }
            }

            public static TrackedWindowProcess TryOpenByPid(uint processId)
            {
                if (processId == 0)
                {
                    return null;
                }

                IntPtr rawHandle = NativeMethods.OpenProcess(
                    NativeMethods.ProcessAccessFlags.PROCESS_QUERY_LIMITED_INFORMATION |
                    NativeMethods.ProcessAccessFlags.PROCESS_TERMINATE |
                    NativeMethods.ProcessAccessFlags.SYNCHRONIZE,
                    false /*bInheritHandle*/,
                    processId);

                if (rawHandle == IntPtr.Zero)
                {
                    Log.Comment("TrackedWindowProcess.TryOpenByPid: OpenProcess({0}) failed with Win32 error {1}.", processId, Marshal.GetLastWin32Error());
                    return null;
                }

                var safeHandle = new SafeProcessHandle(rawHandle, ownsHandle: true);
                if (safeHandle.IsInvalid)
                {
                    safeHandle.Dispose();
                    return null;
                }

                bool hasPath = TryQueryProcessPath(safeHandle, out string processPath);
                string processName = NormalizeProcessName(processPath);
                PackageQueryStatus packageStatus = TryQueryPackageFamilyName(safeHandle, out string packageFamilyName);
                return new TrackedWindowProcess(safeHandle, processId, processPath, hasPath, processName, packageFamilyName, packageStatus);
            }

            public bool MatchesIdentity(string expectedPackageFamilyName = null, string expectedProcessName = null, string expectedProcessPath = null)
            {
                if (string.IsNullOrEmpty(ProcessName))
                {
                    Log.Warning("TrackedWindowProcess: Refusing to match process {0} because its image name could not be verified.", ProcessId);
                    return false;
                }

                if (IsApplicationFrameHost)
                {
                    Log.Warning("TrackedWindowProcess: Refusing to match ApplicationFrameHost ({0}).", ProcessId);
                    return false;
                }

                bool hasExpectedIdentity =
                    !string.IsNullOrEmpty(expectedPackageFamilyName) ||
                    !string.IsNullOrEmpty(expectedProcessName) ||
                    !string.IsNullOrEmpty(expectedProcessPath);
                if (!hasExpectedIdentity)
                {
                    Log.Warning("TrackedWindowProcess: Refusing to match process {0} ({1}) because no expected package or executable identity is configured.", ProcessId, ProcessName);
                    return false;
                }

                if (!string.IsNullOrEmpty(expectedPackageFamilyName) &&
                    !string.Equals(PackageFamilyName, expectedPackageFamilyName, StringComparison.OrdinalIgnoreCase))
                {
                    Log.Warning(
                        "TrackedWindowProcess: Process {0} ({1}, package '{2}') does not match expected package '{3}'.",
                        ProcessId,
                        ProcessName,
                        string.IsNullOrEmpty(PackageFamilyName) ? "<unpackaged>" : PackageFamilyName,
                        expectedPackageFamilyName);
                    return false;
                }

                if (!string.IsNullOrEmpty(expectedProcessName) &&
                    !string.Equals(ProcessName, expectedProcessName, StringComparison.OrdinalIgnoreCase))
                {
                    Log.Warning(
                        "TrackedWindowProcess: Process {0} ({1}) does not match expected process '{2}'.",
                        ProcessId,
                        ProcessName,
                        expectedProcessName);
                    return false;
                }

                if (!string.IsNullOrEmpty(expectedProcessPath))
                {
                    string normalizedExpectedPath = NormalizeFullPath(expectedProcessPath);
                    string normalizedActualPath = NormalizeFullPath(ProcessPath);
                    if (string.IsNullOrEmpty(normalizedActualPath) ||
                        !string.Equals(normalizedActualPath, normalizedExpectedPath, StringComparison.OrdinalIgnoreCase))
                    {
                        Log.Warning(
                            "TrackedWindowProcess: Process {0} ('{1}') does not match expected executable path '{2}'.",
                            ProcessId,
                            ProcessPath ?? string.Empty,
                            normalizedExpectedPath);
                        return false;
                    }
                }

                return true;
            }

            public bool TryGetExitCode(out uint exitCode)
            {
                exitCode = 0;
                if (_handle.IsInvalid || _handle.IsClosed)
                {
                    return false;
                }

                return NativeMethods.GetExitCodeProcess(_handle, out exitCode) && exitCode != NativeMethods.STILL_ACTIVE;
            }

            public bool TryTerminate(string expectedPackageFamilyName = null, string expectedProcessName = null, uint waitTimeoutMs = 10000, string expectedProcessPath = null)
            {
                if (_handle.IsInvalid || _handle.IsClosed)
                {
                    return false;
                }

                if (HasExited)
                {
                    return true;
                }

                if (!MatchesIdentity(expectedPackageFamilyName, expectedProcessName, expectedProcessPath))
                {
                    return false;
                }

                Log.Comment("Killing process {0} ({1})", ProcessId, ProcessName);
                if (!NativeMethods.TerminateProcess(_handle, 0xffffffff))
                {
                    int error = Marshal.GetLastWin32Error();
                    if (error == NativeMethods.ERROR_ACCESS_DENIED)
                    {
                        Log.Comment("TrackedWindowProcess.TryTerminate: TerminateProcess({0}) returned ERROR_ACCESS_DENIED (5); waiting on handle in case process is already terminating.", ProcessId);
                    }
                    else if (!HasExited)
                    {
                        Log.Warning("TrackedWindowProcess.TryTerminate: TerminateProcess({0}) failed with Win32 error {1}.", ProcessId, error);
                        return false;
                    }
                }

                return NativeMethods.WaitForSingleObject(_handle, waitTimeoutMs) == NativeMethods.WAIT_OBJECT_0;
            }

            public void Dispose()
            {
                _handle.Dispose();
            }

            private static string NormalizeFullPath(string path)
            {
                if (string.IsNullOrWhiteSpace(path))
                {
                    return string.Empty;
                }

                try
                {
                    return Path.GetFullPath(path.Trim());
                }
                catch (Exception)
                {
                    return path.Trim();
                }
            }

            private static bool TryQueryProcessPath(SafeProcessHandle handle, out string processPath)
            {
                int capacity = 1024;
                for (int attempt = 0; attempt < 2; ++attempt)
                {
                    var buffer = new StringBuilder(capacity);
                    uint length = (uint)buffer.Capacity;
                    if (NativeMethods.QueryFullProcessImageName(handle, 0, buffer, ref length) && length > 0)
                    {
                        processPath = buffer.ToString(0, (int)length);
                        return true;
                    }

                    if (Marshal.GetLastWin32Error() != NativeMethods.ERROR_INSUFFICIENT_BUFFER)
                    {
                        break;
                    }

                    capacity = 32768;
                }

                processPath = string.Empty;
                return false;
            }

            private static PackageQueryStatus TryQueryPackageFamilyName(SafeProcessHandle handle, out string packageFamilyName)
            {
                packageFamilyName = string.Empty;
                uint length = 0;
                int result = NativeMethods.GetPackageFamilyName(handle, ref length, null);
                if (result == NativeMethods.APPMODEL_ERROR_NO_PACKAGE)
                {
                    return PackageQueryStatus.NotPackaged;
                }

                if (result != NativeMethods.ERROR_INSUFFICIENT_BUFFER || length == 0)
                {
                    return PackageQueryStatus.Failed;
                }

                var buffer = new StringBuilder((int)length);
                result = NativeMethods.GetPackageFamilyName(handle, ref length, buffer);
                if (result == NativeMethods.ERROR_SUCCESS)
                {
                    packageFamilyName = buffer.ToString();
                    return PackageQueryStatus.Packaged;
                }

                return result == NativeMethods.APPMODEL_ERROR_NO_PACKAGE
                    ? PackageQueryStatus.NotPackaged
                    : PackageQueryStatus.Failed;
            }
        }

        private static bool TryWaitForAutomationHelpers(
            UIObject coreWindow,
            int maxRetries,
            TrackedWindowProcess trackedProcess,
            out UIObject unhandledExceptionTextBox,
            out bool processExited)
        {
            unhandledExceptionTextBox = null;
            processExited = false;

            if (coreWindow == null)
            {
                return false;
            }

            bool foundCloseAppInvoker = false;

            for (int retries = 0; retries < maxRetries; ++retries)
            {
                if (trackedProcess != null && trackedProcess.HasExited)
                {
                    LogProcessExit("Application process exited while waiting for automation helpers", trackedProcess);
                    processExited = true;
                    return false;
                }

                bool allHelpersFound = true;
                unhandledExceptionTextBox = null;

                foreach (string automationId in RequiredAutomationHelperIds)
                {
                    bool found;
                    UIObject helper;
                    try
                    {
                        found = coreWindow.Descendants.TryFind(UICondition.CreateFromId(automationId), out helper);
                    }
                    catch (Exception ex) when (ex is ElementNotAvailableException || ex is COMException || ex is TimeoutException)
                    {
                        Log.Comment("Automation helper probe for '{0}' threw {1}: {2}", automationId, ex.GetType().Name, ex.Message);
                        if (trackedProcess != null && trackedProcess.HasExited)
                        {
                            LogProcessExit("Application process exited while waiting for automation helpers", trackedProcess);
                            processExited = true;
                            return false;
                        }

                        allHelpersFound = false;
                        break;
                    }

                    if (!found)
                    {
                        allHelpersFound = false;
                        break;
                    }

                    if (automationId == CloseAppInvokerAutomationId && !foundCloseAppInvoker)
                    {
                        Log.Comment("Invoker found!");
                        foundCloseAppInvoker = true;
                    }
                    else if (automationId == UnhandledExceptionReportingTextBoxAutomationId)
                    {
                        unhandledExceptionTextBox = helper;
                    }
                }

                if (allHelpersFound && unhandledExceptionTextBox != null)
                {
                    return true;
                }

                if (retries + 1 < maxRetries)
                {
                    Log.Comment(
                        foundCloseAppInvoker
                            ? "Automation helpers not fully available yet. Sleeping for 500 ms before trying again..."
                            : "Invoker not found. Sleeping for 500 ms before trying again...");
                    Thread.Sleep(500);
                }
            }

            if (trackedProcess != null && trackedProcess.HasExited)
            {
                LogProcessExit("Application process exited while waiting for automation helpers", trackedProcess);
                processExited = true;
            }

            return false;
        }

        private static void LogProcessExit(string message, TrackedWindowProcess trackedProcess)
        {
            if (trackedProcess.TryGetExitCode(out uint exitCode))
            {
                Log.Warning("{0} (PID {1}, exit code 0x{2:X}).", message, trackedProcess.ProcessId, exitCode);
            }
            else
            {
                Log.Warning("{0} (PID {1}).", message, trackedProcess.ProcessId);
            }
        }

        private static string NormalizeProcessName(string pathOrName)
        {
            if (string.IsNullOrWhiteSpace(pathOrName))
            {
                return string.Empty;
            }

            string fileName = Path.GetFileName(pathOrName.Trim());
            if (string.IsNullOrWhiteSpace(fileName))
            {
                return string.Empty;
            }

            fileName = fileName.Trim();
            if (fileName.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
            {
                fileName = fileName.Substring(0, fileName.Length - 4).TrimEnd();
            }

            return fileName;
        }

        private string GetExpectedPackageFamilyName()
        {
            return _isPackaged && !string.IsNullOrEmpty(_packageFamilyName)
                ? _packageFamilyName
                : null;
        }

        private string GetExpectedProcessName()
        {
            string rawName = !string.IsNullOrEmpty(_appProcessName)
                ? _appProcessName
                : _unpackagedExePath;
            string normalized = NormalizeProcessName(rawName);
            return string.IsNullOrEmpty(normalized) ? null : normalized;
        }

        private string GetExpectedUnpackagedProcessPath()
        {
            if (_isPackaged || string.IsNullOrEmpty(_unpackagedExePath))
            {
                return null;
            }

            string unpackagedExeFullPath = Path.Combine(
                Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location),
                "UnpackagedApps",
                _unpackagedExePath);
            return Path.GetFullPath(unpackagedExeFullPath);
        }

        private static readonly TimeSpan SlowLaunchGraceTimeout = TimeSpan.FromSeconds(20);
        private static readonly TimeSpan SlowLaunchPollInterval = TimeSpan.FromMilliseconds(500);

        internal enum ProcessLookupStatus
        {
            Found,
            NotFound,
            Ambiguous,
            LookupFailed,
        }

        internal static HashSet<uint> CaptureExistingProcessIds(string expectedProcessName, string expectedPackageFamilyName = null)
        {
            if (string.IsNullOrEmpty(expectedProcessName) && string.IsNullOrEmpty(expectedPackageFamilyName))
            {
                return null;
            }

            Process[] existing = null;
            try
            {
                // Directory-installed packaged apps leave _appProcessName empty; snapshot all PIDs so
                // newly activated processes can still be distinguished while MatchesIdentity verifies package family.
                existing = !string.IsNullOrEmpty(expectedProcessName)
                    ? Process.GetProcessesByName(expectedProcessName)
                    : Process.GetProcesses();
                var pids = new HashSet<uint>();
                foreach (var proc in existing)
                {
                    if (proc == null)
                    {
                        continue;
                    }

                    try
                    {
                        pids.Add((uint)proc.Id);
                    }
                    catch (InvalidOperationException)
                    {
                    }
                }

                return pids;
            }
            catch (Exception ex) when (ex is InvalidOperationException || ex is System.ComponentModel.Win32Exception)
            {
                Log.Comment("CaptureExistingProcessIds('{0}', '{1}') failed: {2}", expectedProcessName ?? string.Empty, expectedPackageFamilyName ?? string.Empty, ex.Message);
                return null;
            }
            finally
            {
                if (existing != null)
                {
                    foreach (var proc in existing)
                    {
                        proc?.Dispose();
                    }
                }
            }
        }

        internal static ProcessLookupStatus TryFindSingleMatchingProcess(
            string expectedPackageFamilyName,
            string expectedProcessName,
            out TrackedWindowProcess matchedProcess,
            HashSet<uint> excludedProcessIds = null,
            Func<string, Process[]> findProcesses = null,
            string expectedProcessPath = null)
        {
            matchedProcess = null;
            if (string.IsNullOrEmpty(expectedPackageFamilyName) &&
                string.IsNullOrEmpty(expectedProcessName) &&
                string.IsNullOrEmpty(expectedProcessPath))
            {
                return ProcessLookupStatus.LookupFailed;
            }

            bool filteredByName = !string.IsNullOrEmpty(expectedProcessName);
            Process[] candidates = null;
            TrackedWindowProcess firstMatch = null;
            try
            {
                candidates = findProcesses != null
                    ? findProcesses(expectedProcessName)
                    : (filteredByName ? Process.GetProcessesByName(expectedProcessName) : Process.GetProcesses());
                if (candidates == null)
                {
                    return ProcessLookupStatus.LookupFailed;
                }

                foreach (var proc in candidates)
                {
                    if (proc == null)
                    {
                        continue;
                    }

                    uint pid;
                    try
                    {
                        pid = (uint)proc.Id;
                    }
                    catch (InvalidOperationException)
                    {
                        continue;
                    }

                    if (excludedProcessIds != null && excludedProcessIds.Contains(pid))
                    {
                        continue;
                    }

                    TrackedWindowProcess tracked = TrackedWindowProcess.TryOpenByPid(pid);
                    if (tracked == null)
                    {
                        bool potentialLiveMatch = false;
                        if (filteredByName)
                        {
                            // Process already matched expectedProcessName. Treat an inaccessible live process as
                            // LookupFailed so cleanup fails closed instead of falsely assuming no process exists.
                            try
                            {
                                potentialLiveMatch = !proc.HasExited;
                            }
                            catch (InvalidOperationException)
                            {
                                potentialLiveMatch = false;
                            }
                            catch (System.ComponentModel.Win32Exception)
                            {
                                potentialLiveMatch = true;
                            }
                        }
                        else if (!string.IsNullOrEmpty(expectedPackageFamilyName))
                        {
                            // Separate read-only package inspection from termination access so protected OS services
                            // (where OpenProcess returns ERROR_ACCESS_DENIED) do not trip LookupFailed, while an
                            // accessible live process whose package matches or cannot be queried fails closed.
                            TrackedWindowProcess.PackageQueryStatus pkgStatus =
                                TrackedWindowProcess.TryQueryPackageFamilyNameByPid(pid, out string packageFamily, out bool openDenied);
                            if ((pkgStatus == TrackedWindowProcess.PackageQueryStatus.Packaged &&
                                 string.Equals(packageFamily, expectedPackageFamilyName, StringComparison.OrdinalIgnoreCase)) ||
                                (pkgStatus == TrackedWindowProcess.PackageQueryStatus.Failed && !openDenied))
                            {
                                if (TrackedWindowProcess.IsProcessAliveByPid(pid))
                                {
                                    potentialLiveMatch = true;
                                }
                            }
                        }

                        if (potentialLiveMatch)
                        {
                            Log.Warning("TryFindSingleMatchingProcess: Unable to open terminate handle for live matching process {0} (package='{1}', process='{2}').", pid, expectedPackageFamilyName ?? string.Empty, expectedProcessName ?? string.Empty);
                            firstMatch?.Dispose();
                            return ProcessLookupStatus.LookupFailed;
                        }

                        continue;
                    }

                    if (tracked.HasExited)
                    {
                        tracked.Dispose();
                        continue;
                    }

                    bool pathQueryFailed =
                        (!string.IsNullOrEmpty(expectedProcessName) || !string.IsNullOrEmpty(expectedProcessPath)) &&
                        !tracked.HasVerifiedProcessPath;
                    bool packageQueryFailed =
                        !string.IsNullOrEmpty(expectedPackageFamilyName) &&
                        tracked.PackageStatus == TrackedWindowProcess.PackageQueryStatus.Failed;
                    if (pathQueryFailed || packageQueryFailed)
                    {
                        Log.Warning(
                            "TryFindSingleMatchingProcess: Unable to verify identity of live process {0} (hasPath={1}, packageStatus={2}); failing closed.",
                            tracked.ProcessId,
                            tracked.HasVerifiedProcessPath,
                            tracked.PackageStatus);
                        tracked.Dispose();
                        firstMatch?.Dispose();
                        return ProcessLookupStatus.LookupFailed;
                    }

                    if (!tracked.MatchesIdentity(expectedPackageFamilyName, expectedProcessName, expectedProcessPath))
                    {
                        tracked.Dispose();
                        continue;
                    }

                    if (firstMatch != null)
                    {
                        Log.Warning(
                            "TryFindSingleMatchingProcess: Found multiple live matching processes ({0} and {1}) for package='{2}', process='{3}'; refusing ambiguous selection.",
                            firstMatch.ProcessId,
                            tracked.ProcessId,
                            expectedPackageFamilyName ?? string.Empty,
                            expectedProcessName ?? string.Empty);
                        tracked.Dispose();
                        firstMatch.Dispose();
                        return ProcessLookupStatus.Ambiguous;
                    }

                    firstMatch = tracked;
                }

                if (firstMatch != null)
                {
                    matchedProcess = firstMatch;
                    return ProcessLookupStatus.Found;
                }

                return ProcessLookupStatus.NotFound;
            }
            catch (Exception ex) when (ex is InvalidOperationException || ex is System.ComponentModel.Win32Exception)
            {
                firstMatch?.Dispose();
                Log.Warning("TryFindSingleMatchingProcess('{0}', '{1}') failed: {2}", expectedPackageFamilyName ?? string.Empty, expectedProcessName ?? string.Empty, ex.Message);
                return ProcessLookupStatus.LookupFailed;
            }
            finally
            {
                if (candidates != null)
                {
                    foreach (var proc in candidates)
                    {
                        proc?.Dispose();
                    }
                }
            }
        }

        internal static T WaitForWindowOrProcessExit<T>(
            Func<T> tryFindWindow,
            Func<bool> hasProcessExited,
            TimeSpan timeout,
            TimeSpan pollInterval)
            where T : class
        {
            Stopwatch sw = Stopwatch.StartNew();
            while (true)
            {
                T window = tryFindWindow();
                if (window != null)
                {
                    return window;
                }

                if (hasProcessExited != null && hasProcessExited())
                {
                    return null;
                }

                TimeSpan remaining = timeout - sw.Elapsed;
                if (remaining <= TimeSpan.Zero)
                {
                    return null;
                }

                TimeSpan sleep = remaining < pollInterval ? remaining : pollInterval;
                if (sleep > TimeSpan.Zero)
                {
                    Thread.Sleep(sleep);
                }
            }
        }

        private static IntPtr TryGetNativeWindowHandle(UIObject window)
        {
            if (window == null)
            {
                return IntPtr.Zero;
            }

            try
            {
                return window.NativeWindowHandle;
            }
            catch (Exception ex)
            {
                Log.Comment("TryGetNativeWindowHandle: Unable to read NativeWindowHandle: {0}", ex.Message);
                return IntPtr.Zero;
            }
        }

        private static bool WaitForHwndToClose(IntPtr hwnd)
        {
            if (hwnd == IntPtr.Zero)
            {
                return false;
            }

            for (int attempt = 0; attempt < 20; ++attempt)
            {
                if (!NativeMethods.IsWindow(hwnd))
                {
                    return true;
                }

                Wait.ForMilliseconds(100);
            }

            return !NativeMethods.IsWindow(hwnd);
        }

        private static bool WindowBelongsToProcess(UIObject window, uint expectedProcessId)
        {
            if (window == null || expectedProcessId == 0)
            {
                return false;
            }

            try
            {
                IntPtr hwnd = window.NativeWindowHandle;
                if (hwnd == IntPtr.Zero)
                {
                    return false;
                }

                return NativeMethods.GetWindowThreadProcessId(hwnd, out uint actualPid) != 0 && actualPid == expectedProcessId;
            }
            catch (Exception ex)
            {
                Log.Comment("WindowBelongsToProcess: Unable to query window process ID: {0}", ex.Message);
                return false;
            }
        }

        private static UIObject TryFindRootWindow(UICondition condition)
        {
            try
            {
                return UIObject.Root.Children.TryFind(condition, out UIObject found) ? found : null;
            }
            catch (Exception ex) when (ex is COMException || ex is ElementNotAvailableException || ex is TimeoutException)
            {
                Log.Comment("TryFindRootWindow: Transient UIA error while querying top-level window: {0}", ex.Message);
                return null;
            }
        }

        private bool TryTerminateWindow(TrackedWindowProcess trackedProcess, IntPtr targetHwnd = default, HashSet<uint> excludedProcessIds = null)
        {
            Func<bool> waitForClose = targetHwnd != IntPtr.Zero
                ? (Func<bool>)(() => WaitForHwndToClose(targetHwnd))
                : () => WaitForWindowToClose(_windowCondition.OrWith(_appFrameWindowCondition));
            return TryTerminateUnhealthyWindow(trackedProcess, waitForClose, excludedProcessIds: excludedProcessIds);
        }

        internal bool TryTerminateUnhealthyWindow(
            TrackedWindowProcess trackedProcess,
            Func<bool> waitForWindowClose,
            Func<string, Process[]> findProcesses = null,
            HashSet<uint> excludedProcessIds = null)
        {
            string expectedPackageFamilyName = GetExpectedPackageFamilyName();
            string expectedProcessName = GetExpectedProcessName();
            string expectedProcessPath = GetExpectedUnpackagedProcessPath();

            bool processTerminated;
            if (trackedProcess != null)
            {
                if (excludedProcessIds != null && excludedProcessIds.Contains(trackedProcess.ProcessId))
                {
                    Log.Warning(
                        "TryTerminateUnhealthyWindow: Refusing to terminate pre-existing excluded process {0} ({1}).",
                        trackedProcess.ProcessId,
                        trackedProcess.ProcessName);
                    processTerminated = false;
                }
                else
                {
                    processTerminated = trackedProcess.TryTerminate(expectedPackageFamilyName, expectedProcessName, expectedProcessPath: expectedProcessPath);
                }
            }
            else if (string.IsNullOrEmpty(expectedPackageFamilyName) && string.IsNullOrEmpty(expectedProcessName))
            {
                Log.Warning("TryTerminateUnhealthyWindow: Cannot confirm process exit without a tracked process handle or configured app identity.");
                processTerminated = false;
            }
            else
            {
                // When TryOpen could not acquire a handle (for example, a UWP frame whose CoreWindow is
                // absent from UIA, or a process that already exited), fail closed if lookup fails or
                // matches multiple live instances; terminate only when a single matching instance exists.
                ProcessLookupStatus status = TryFindSingleMatchingProcess(
                    expectedPackageFamilyName,
                    expectedProcessName,
                    out TrackedWindowProcess fallbackProcess,
                    excludedProcessIds: excludedProcessIds,
                    findProcesses: findProcesses,
                    expectedProcessPath: expectedProcessPath);
                using (fallbackProcess)
                {
                    if (status == ProcessLookupStatus.Found)
                    {
                        processTerminated = fallbackProcess.TryTerminate(expectedPackageFamilyName, expectedProcessName, expectedProcessPath: expectedProcessPath);
                    }
                    else if (status == ProcessLookupStatus.NotFound)
                    {
                        processTerminated = true;
                    }
                    else
                    {
                        Log.Warning("TryTerminateUnhealthyWindow: Unable to confirm unambiguous process exit (lookup status: {0}).", status);
                        processTerminated = false;
                    }
                }
            }

            if (!processTerminated)
            {
                return false;
            }

            return waitForWindowClose();
        }

        private static void LogDumpWindowTree(UIObject window)
        {
            try
            {
                TestEnvironment.LogDumpTree(window);
            }
            catch (Exception ex)
            {
                Log.Comment(ex.Message);
            }
        }

        private sealed class LaunchCleanupException : InvalidOperationException
        {
            public LaunchCleanupException(string message) : base(message)
            {
            }
        }

        private UIObject LaunchApp(out TrackedWindowProcess launchedProcess, out HashSet<uint> launchPreExistingPids)
        {
            UIObject coreWindow = null;
            launchedProcess = null;
            launchPreExistingPids = null;

            // Launch sometimes times out on busy VMs. Each helper preserves a bounded wait on its
            // activation and cleans up any newly started hung process before returning so retries
            // never accumulate orphaned processes.
            const int MaxLaunchRetries = 5;
            for (int retries = 1; retries <= MaxLaunchRetries; ++retries)
            {
                try
                {
                    Log.Comment("Attempting launch, try #{0}...", retries);
                    if (_isPackaged)
                    {
                        coreWindow = _isUWPApp
                            ? LaunchUWPApp(out launchedProcess, out launchPreExistingPids)
                            : LaunchNonUWPApp(out launchedProcess, out launchPreExistingPids);
                    }
                    else
                    {
                        coreWindow = LaunchUnpackagedApp(out launchedProcess, out launchPreExistingPids);
                    }
                    Log.Comment("Launch successful!");
                    break;
                }
                catch (LaunchCleanupException)
                {
                    launchedProcess?.Dispose();
                    launchedProcess = null;
                    launchPreExistingPids = null;
                    throw;
                }
                catch (Exception ex)
                {
                    launchedProcess?.Dispose();
                    launchedProcess = null;
                    launchPreExistingPids = null;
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

        private UIObject LaunchUnpackagedApp(out TrackedWindowProcess launchedProcess, out HashSet<uint> launchPreExistingPids)
        {
            launchedProcess = null;
            launchPreExistingPids = null;
            string unpackagedExeFullPath = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), "UnpackagedApps", _unpackagedExePath));

            if (!File.Exists(unpackagedExeFullPath))
            {
                Verify.Fail($"Executable not found at {unpackagedExeFullPath}!");
                return null;
            }

            string expectedProcessName = GetExpectedProcessName();
            HashSet<uint> preExistingPids = CaptureExistingProcessIds(expectedProcessName, expectedPackageFamilyName: null);
            if (preExistingPids == null)
            {
                throw new LaunchCleanupException(
                    $"Unable to capture pre-launch process snapshot for unpackaged application '{expectedProcessName}'.");
            }

            TrackedWindowProcess newAppProcess = null;
            bool succeeded = false;

            try
            {
                UIObject window = null;

                using (AppLaunchWaiter launchWaiter = new AppLaunchWaiter(_windowCondition))
                {
                    // Instead of launching the process directly it is invoked through explorer.exe, resulting in the process starting unelevated.
                    ProcessStartInfo unelevatedProcessStartInfo = new ProcessStartInfo();
                    unelevatedProcessStartInfo.FileName = "C:\\Windows\\explorer.exe";
                    unelevatedProcessStartInfo.Arguments = unpackagedExeFullPath;

                    using (Process.Start(unelevatedProcessStartInfo))
                    {
                    }

                    Stopwatch sw = Stopwatch.StartNew();
                    while (sw.Elapsed < SlowLaunchGraceTimeout)
                    {
                        if (newAppProcess == null)
                        {
                            ProcessLookupStatus discoveryStatus = TryFindSingleMatchingProcess(
                                null,
                                expectedProcessName,
                                out newAppProcess,
                                preExistingPids,
                                expectedProcessPath: unpackagedExeFullPath);
                            if (discoveryStatus == ProcessLookupStatus.Ambiguous || discoveryStatus == ProcessLookupStatus.LookupFailed)
                            {
                                break;
                            }
                        }

                        if (launchWaiter.TryWait(SlowLaunchPollInterval))
                        {
                            UIObject candidate = launchWaiter.Source;
                            if (newAppProcess == null)
                            {
                                ProcessLookupStatus discoveryStatus = TryFindSingleMatchingProcess(
                                    null,
                                    expectedProcessName,
                                    out newAppProcess,
                                    preExistingPids,
                                    expectedProcessPath: unpackagedExeFullPath);
                                if (discoveryStatus == ProcessLookupStatus.Ambiguous || discoveryStatus == ProcessLookupStatus.LookupFailed)
                                {
                                    break;
                                }
                            }

                            if (newAppProcess != null && WindowBelongsToProcess(candidate, newAppProcess.ProcessId))
                            {
                                window = candidate;
                                break;
                            }

                            // Reset after rejecting a window belonging to another or not-yet-verified process so
                            // subsequent TryWait calls preserve their 500 ms pacing instead of spinning.
                            launchWaiter.Reset();
                        }

                        if (newAppProcess != null)
                        {
                            UICondition processWindowCondition = _windowCondition.AndWith(
                                UICondition.Create(UIProperty.Get("ProcessId"), (int)newAppProcess.ProcessId));
                            UIObject found = TryFindRootWindow(processWindowCondition);
                            if (found != null)
                            {
                                window = found;
                                break;
                            }

                            if (newAppProcess.HasExited)
                            {
                                LogProcessExit("Unpackaged application exited before producing a top-level window", newAppProcess);
                                break;
                            }
                        }
                    }

                    if (newAppProcess != null && (window == null || !WindowBelongsToProcess(window, newAppProcess.ProcessId)))
                    {
                        TimeSpan remaining = SlowLaunchGraceTimeout - sw.Elapsed;
                        if (remaining > TimeSpan.Zero)
                        {
                            UICondition processWindowCondition = _windowCondition.AndWith(
                                UICondition.Create(UIProperty.Get("ProcessId"), (int)newAppProcess.ProcessId));
                            UIObject matchedWindow = WaitForWindowOrProcessExit(
                                () => TryFindRootWindow(processWindowCondition),
                                () => newAppProcess.HasExited,
                                remaining,
                                SlowLaunchPollInterval);

                            if (matchedWindow != null && WindowBelongsToProcess(matchedWindow, newAppProcess.ProcessId))
                            {
                                window = matchedWindow;
                            }
                        }
                    }
                }

                if (newAppProcess == null)
                {
                    throw new UIObjectNotFoundException(
                        $"Unable to uniquely identify newly started unpackaged process '{unpackagedExeFullPath}'.");
                }

                if (window == null || !WindowBelongsToProcess(window, newAppProcess.ProcessId))
                {
                    throw new UIObjectNotFoundException(
                        $"Newly started unpackaged process {newAppProcess.ProcessId} ({newAppProcess.ProcessName}) did not produce a matching window.");
                }

                launchedProcess = newAppProcess;
                newAppProcess = null;
                launchPreExistingPids = preExistingPids;
                succeeded = true;
                return window;
            }
            finally
            {
                if (!succeeded)
                {
                    try
                    {
                        if (newAppProcess == null)
                        {
                            ProcessLookupStatus finalLookup = TryFindSingleMatchingProcess(
                                null,
                                expectedProcessName,
                                out newAppProcess,
                                preExistingPids,
                                expectedProcessPath: unpackagedExeFullPath);
                            if (finalLookup == ProcessLookupStatus.Ambiguous || finalLookup == ProcessLookupStatus.LookupFailed)
                            {
                                throw new LaunchCleanupException(
                                    $"Unable to unambiguously identify newly started unpackaged process '{unpackagedExeFullPath}' for cleanup (status: {finalLookup}).");
                            }
                        }

                        if (newAppProcess != null && !newAppProcess.HasExited)
                        {
                            Log.Warning(
                                "Unpackaged launch failed or timed out while newly started process {0} ({1}) was still running; terminating it before retrying.",
                                newAppProcess.ProcessId,
                                newAppProcess.ProcessName);
                            if (!newAppProcess.TryTerminate(null, expectedProcessName, expectedProcessPath: unpackagedExeFullPath) && !newAppProcess.HasExited)
                            {
                                throw new LaunchCleanupException(
                                    $"Failed to terminate newly started unpackaged process {newAppProcess.ProcessId} ({newAppProcess.ProcessName}) after launch failure.");
                            }
                        }
                    }
                    finally
                    {
                        newAppProcess?.Dispose();
                    }
                }
                else
                {
                    newAppProcess?.Dispose();
                }
            }
        }

        private UIObject LaunchUWPApp(out TrackedWindowProcess launchedProcess, out HashSet<uint> launchPreExistingPids)
        {
            launchedProcess = null;
            launchPreExistingPids = null;
            Debug.Assert(_isUWPApp);
            var nameCondition = UICondition.CreateFromName(_appWindowTitle);
            var topLevelWindowCondition = CreateTopLevelWindowCondition().AndWith(nameCondition);

            string expectedPackageFamilyName = GetExpectedPackageFamilyName();
            string expectedProcessName = GetExpectedProcessName();
            HashSet<uint> preExistingPids = CaptureExistingProcessIds(expectedProcessName, expectedPackageFamilyName);
            if (preExistingPids == null)
            {
                throw new LaunchCleanupException(
                    $"Unable to capture pre-launch process snapshot for UWP application '{expectedProcessName}'.");
            }

            try
            {
                UIObject window = UAPApp.Launch(_appName, topLevelWindowCondition);
                launchPreExistingPids = preExistingPids;
                return window;
            }
            catch
            {
                ProcessLookupStatus lookupStatus = TryFindSingleMatchingProcess(
                    expectedPackageFamilyName,
                    expectedProcessName,
                    out TrackedWindowProcess orphanedUwpProcess,
                    preExistingPids);
                if (lookupStatus == ProcessLookupStatus.Ambiguous || lookupStatus == ProcessLookupStatus.LookupFailed)
                {
                    throw new LaunchCleanupException(
                        $"Unable to unambiguously identify newly activated UWP process '{expectedProcessName}' for cleanup (status: {lookupStatus}).");
                }

                if (lookupStatus == ProcessLookupStatus.Found)
                {
                    bool transferredHandle = false;
                    try
                    {
                        if (!orphanedUwpProcess.HasExited)
                        {
                            Log.Comment(
                                "UAPApp.Launch timed out while newly activated UWP process {0} ({1}) is still starting; waiting for its window before terminating.",
                                orphanedUwpProcess.ProcessId,
                                orphanedUwpProcess.ProcessName);
                            UIObject lateWindow = null;
                            try
                            {
                                lateWindow = WaitForWindowOrProcessExit(
                                    () => TryFindMatchingUwpCoreWindow(topLevelWindowCondition, orphanedUwpProcess.ProcessId),
                                    () => orphanedUwpProcess.HasExited,
                                    SlowLaunchGraceTimeout,
                                    SlowLaunchPollInterval);
                            }
                            catch (Exception ex) when (ex is COMException || ex is ElementNotAvailableException || ex is TimeoutException)
                            {
                                Log.Warning(
                                    "Transient UIA error while waiting for UWP process {0} window: {1}",
                                    orphanedUwpProcess.ProcessId,
                                    ex.Message);
                            }

                            if (lateWindow != null)
                            {
                                launchedProcess = orphanedUwpProcess;
                                transferredHandle = true;
                                launchPreExistingPids = preExistingPids;
                                return lateWindow;
                            }

                            if (!orphanedUwpProcess.HasExited)
                            {
                                Log.Warning(
                                    "UWP launch timed out while newly activated process {0} ({1}) was still running without a window; terminating it before retrying.",
                                    orphanedUwpProcess.ProcessId,
                                    orphanedUwpProcess.ProcessName);
                                if (!orphanedUwpProcess.TryTerminate(expectedPackageFamilyName, expectedProcessName) && !orphanedUwpProcess.HasExited)
                                {
                                    throw new LaunchCleanupException(
                                        $"Failed to terminate newly activated UWP process {orphanedUwpProcess.ProcessId} ({orphanedUwpProcess.ProcessName}) after launch failure.");
                                }
                            }
                        }
                    }
                    finally
                    {
                        if (!transferredHandle)
                        {
                            orphanedUwpProcess.Dispose();
                        }
                    }
                }

                throw;
            }
        }

        private UIObject TryFindMatchingUwpCoreWindow(UICondition topLevelWindowCondition, uint expectedProcessId)
        {
            foreach (UIObject topLevelWindow in UIObject.Root.Children)
            {
                try
                {
                    if (!topLevelWindow.Matches(topLevelWindowCondition))
                    {
                        continue;
                    }

                    if (WindowBelongsToProcess(topLevelWindow, expectedProcessId))
                    {
                        return topLevelWindow;
                    }

                    // On desktop, topLevelWindow is ApplicationFrameWindow; inspect each matching frame for the expected PID's CoreWindow.
                    if (topLevelWindow.Children.TryFind(
                        _windowCondition.AndWith(UICondition.Create(UIProperty.Get("ProcessId"), (int)expectedProcessId)),
                        out UIObject coreWindow) &&
                        WindowBelongsToProcess(coreWindow, expectedProcessId))
                    {
                        return coreWindow;
                    }
                }
                catch (Exception ex) when (ex is COMException || ex is ElementNotAvailableException)
                {
                    // Skip transient windows that disappeared during enumeration.
                }
            }

            return null;
        }

        private UIObject LaunchNonUWPApp(out TrackedWindowProcess launchedProcess, out HashSet<uint> launchPreExistingPids)
        {
            launchedProcess = null;
            launchPreExistingPids = null;
            Debug.Assert(!_isUWPApp);
            var nameCondition = UICondition.CreateFromName(_appWindowTitle);
            var topLevelWindowCondition = _desktopWindowCondition.AndWith(nameCondition);

            string expectedPackageFamilyName = GetExpectedPackageFamilyName();
            string expectedProcessName = GetExpectedProcessName();
            HashSet<uint> preExistingPids = CaptureExistingProcessIds(expectedProcessName, expectedPackageFamilyName);
            if (preExistingPids == null)
            {
                throw new LaunchCleanupException(
                    $"Unable to capture pre-launch process snapshot for packaged desktop application '{expectedProcessName}'.");
            }

            TrackedWindowProcess activatedProcess = null;
            uint activationPid = 0;
            bool isConfirmedNewLaunch = false;
            bool succeeded = false;

            try
            {
                UIObject window = null;

                using (AppLaunchWaiter waiter = new AppLaunchWaiter(topLevelWindowCondition))
                {
                    // We need the app itself to be launched as a non-elevated process, as referencing the activatable WinRT types
                    // specified in AppxManifest.xml is not currently supported in an elevated process.
                    // Calling CoCreateInstance with CLSCTX_LOCAL_SERVER gets us an instance that will not launch an elevated app.
                    // This is essentially what UAPApp.Launch does, except for this step - using UAPApp.Launch here would result in
                    // the app being elevated.
                    activationPid = ActivateApplication(_appName, null, NativeMethods.ActivateOptions.None);
                    if (activationPid != 0)
                    {
                        activatedProcess = TrackedWindowProcess.TryOpenByPid(activationPid);
                        isConfirmedNewLaunch =
                            activatedProcess != null &&
                            preExistingPids != null &&
                            !preExistingPids.Contains(activationPid) &&
                            activatedProcess.MatchesIdentity(expectedPackageFamilyName, expectedProcessName);
                    }

                    Stopwatch sw = Stopwatch.StartNew();
                    while (sw.Elapsed < SlowLaunchGraceTimeout)
                    {
                        if (waiter.TryWait(SlowLaunchPollInterval))
                        {
                            UIObject candidate = waiter.Source;
                            if (activatedProcess != null && WindowBelongsToProcess(candidate, activatedProcess.ProcessId))
                            {
                                window = candidate;
                                break;
                            }

                            waiter.Reset();
                        }

                        if (activatedProcess != null)
                        {
                            var activatedWindowCondition = topLevelWindowCondition.AndWith(
                                UICondition.Create(UIProperty.Get("ProcessId"), (int)activatedProcess.ProcessId));
                            UIObject matchedWindow = TryFindRootWindow(activatedWindowCondition);
                            if (matchedWindow != null)
                            {
                                window = matchedWindow;
                                break;
                            }

                            if (activatedProcess.HasExited)
                            {
                                LogProcessExit("Activated packaged desktop process exited before producing a top-level window", activatedProcess);
                                break;
                            }
                        }
                    }

                    if (activatedProcess != null && (window == null || !WindowBelongsToProcess(window, activatedProcess.ProcessId)))
                    {
                        TimeSpan remaining = SlowLaunchGraceTimeout - sw.Elapsed;
                        if (remaining > TimeSpan.Zero)
                        {
                            var activatedWindowCondition = topLevelWindowCondition.AndWith(
                                UICondition.Create(UIProperty.Get("ProcessId"), (int)activatedProcess.ProcessId));
                            UIObject matchedWindow = WaitForWindowOrProcessExit(
                                () => TryFindRootWindow(activatedWindowCondition),
                                () => activatedProcess.HasExited,
                                remaining,
                                SlowLaunchPollInterval);

                            if (matchedWindow != null && WindowBelongsToProcess(matchedWindow, activatedProcess.ProcessId))
                            {
                                window = matchedWindow;
                            }
                        }
                    }
                }

                if (activatedProcess == null)
                {
                    throw new UIObjectNotFoundException(
                        $"Packaged desktop activation for '{_appName}' (PID {activationPid}) did not yield a trackable process handle.");
                }

                if (window == null || !WindowBelongsToProcess(window, activatedProcess.ProcessId))
                {
                    throw new UIObjectNotFoundException(
                        $"Activated process {activatedProcess.ProcessId} ({activatedProcess.ProcessName}) did not produce a matching window.");
                }

                NativeMethods.SetForegroundWindow(window.NativeWindowHandle);
                launchedProcess = activatedProcess;
                activatedProcess = null;
                launchPreExistingPids = preExistingPids;
                succeeded = true;
                return window;
            }
            finally
            {
                if (!succeeded)
                {
                    if (activatedProcess != null)
                    {
                        try
                        {
                            if (!activatedProcess.HasExited)
                            {
                                if (isConfirmedNewLaunch)
                                {
                                    Log.Warning(
                                        "Packaged desktop launch failed or timed out while newly activated process {0} ({1}) was still running; terminating it before retrying.",
                                        activatedProcess.ProcessId,
                                        activatedProcess.ProcessName);
                                    if (!activatedProcess.TryTerminate(expectedPackageFamilyName, expectedProcessName) && !activatedProcess.HasExited)
                                    {
                                        throw new LaunchCleanupException(
                                            $"Failed to terminate newly activated process {activatedProcess.ProcessId} ({activatedProcess.ProcessName}) after packaged desktop launch failure.");
                                    }
                                }
                                else if (activationPid != 0 && !preExistingPids.Contains(activationPid))
                                {
                                    throw new LaunchCleanupException(
                                        $"Newly activated packaged desktop process {activatedProcess.ProcessId} ({activatedProcess.ProcessName}) failed identity verification and is still running; refusing to terminate or retry.");
                                }
                            }
                        }
                        finally
                        {
                            activatedProcess.Dispose();
                        }
                    }
                    else if (activationPid != 0 &&
                        (preExistingPids == null || !preExistingPids.Contains(activationPid)) &&
                        TrackedWindowProcess.IsProcessAliveByPid(activationPid))
                    {
                        throw new LaunchCleanupException(
                            $"Newly activated packaged desktop process {activationPid} could not be opened for cleanup and is still running.");
                    }
                }
                else
                {
                    activatedProcess?.Dispose();
                }
            }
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
            int appWindowsProcessId = GetProcessIdFromAppWindow();

            if (appWindowsProcessId == -1)
            {
                Log.Comment("App window not found, process may have already exited.");
            }
            else
            {
                try
                {
                    if (CloseAppWindowWithCloseButton())
                    {
                        if (!Process.GetProcessById(appWindowsProcessId).WaitForExit(20 * 1000 /*milliseconds*/))
                        {
                            Log.Comment("Invoked the close button, but the process has not exited as expected.");
                        }
                    }
                    else
                    {
                        Log.Comment("Failed to close application window. We will fall back to terminating the app process.");
                    }

                    EnsureApplicationProcessHasExited(appWindowsProcessId);
                }
                catch (System.ArgumentException)
                {
                    // Ignore. GetProcessById throws if the process has already exited.
                }
            }

            if (Process != null)
            {
                Process.Dispose();
                Process = null;
            }
        }

        private class ProcessComparer : IEqualityComparer<Process>
        {
            public bool Equals(Process x, Process y)
            {
                return
                    (x == null && y != null) ||
                    (x != null && y == null) ||
                    (x.Id != y.Id);
            }

            public int GetHashCode(Process obj)
            {
                return obj.GetHashCode();
            }
        }

        private void EnsureApplicationProcessHasExited(int appWindowsProcessId)
        {
            // Ensure that the application process has exited. 
            // Terminate the process and wait if necessary.

            // To ensure that we don't end up in an unexpected state, we use multiple ways to 
            // find application processes
            // 1. Find processes by name matching the app name
            // 2. Use the proc id from the app window UIA object
            // 3. Use the Process obj we found when this Application object was initialized.
            // This is just a sanity check. Under normal circumstances, there should only be 
            // one app process. 

            var appProcesses = Process.GetProcessesByName(Path.GetFileNameWithoutExtension(_appProcessName)).ToList();

            if (appWindowsProcessId != -1)
            {
                appProcesses.Add(Process.GetProcessById(appWindowsProcessId));
            }

            if (Process != null)
            {
                appProcesses.Add(Process);
            }

            foreach (var proc in appProcesses.Distinct(new ProcessComparer()))
            {
                if (!proc.HasExited && !KillProcessAndWaitForExit(proc))
                {
                    throw new Exception($"Unable to kill process: {proc}");
                }
            }
        }

        public int GetProcessIdFromAppWindow()
        {
            var topWindowCondition = _windowCondition.OrWith(_appFrameWindowCondition);

            if (UIObject.Root.Children.TryFind(topWindowCondition, out UIObject topWindowObj))
            {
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
            Log.Comment($"Killing process {process.Id}");
            if (process.HasExited)
            {
                return true;
            }
            else
            {
                process.Kill();
                return process.WaitForExit(10000 /*milliseconds*/);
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

            public const uint WAIT_OBJECT_0 = 0x00000000;
            public const uint STILL_ACTIVE = 259;
            public const int ERROR_SUCCESS = 0;
            public const int ERROR_ACCESS_DENIED = 5;
            public const int ERROR_INSUFFICIENT_BUFFER = 122;
            public const int APPMODEL_ERROR_NO_PACKAGE = 15700;

            [DllImport("kernel32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
            public static extern int GetPackageFamilyName(
                SafeProcessHandle hProcess,
                ref uint packageFamilyNameLength,
                StringBuilder packageFamilyName);

            [DllImport("user32.dll", SetLastError = true)]
            public static extern uint GetWindowThreadProcessId(
                IntPtr hWnd,
                out uint lpdwProcessId);

            [DllImport("user32.dll")]
            [return: MarshalAs(UnmanagedType.Bool)]
            public static extern bool IsWindow(IntPtr hWnd);

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern bool GetExitCodeProcess(
                IntPtr hProcess,
                out uint lpExitCode);

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern bool GetExitCodeProcess(
                SafeProcessHandle hProcess,
                out uint lpExitCode);

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern bool TerminateProcess(
                SafeProcessHandle hProcess,
                uint uExitCode);

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern uint WaitForSingleObject(
                SafeProcessHandle hHandle,
                uint dwMilliseconds);

            [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
            public static extern bool QueryFullProcessImageName(
                SafeProcessHandle hProcess,
                uint dwFlags,
                StringBuilder lpExeName,
                ref uint lpdwSize);

            [DllImport("kernel32.dll", SetLastError = true)]
            public static extern bool CloseHandle(IntPtr hObject);
        }
    }
}
