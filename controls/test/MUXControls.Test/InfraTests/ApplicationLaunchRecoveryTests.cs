// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class ApplicationLaunchRecoveryTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            Log.Comment("ApplicationLaunchRecoveryTests initialized.");
        }

        [TestMethod]
        [Description("TrackedWindowProcess.TryTerminate leaves an identity-mismatched process alive and terminates an identity-matched process.")]
        public void TrackedWindowProcessRefusesIdentityMismatchAndTerminatesMatch()
        {
            Process helper = null;

            try
            {
                helper = StartIdleHelperProcess();
                using var tracked = Application.TrackedWindowProcess.TryOpenByPid((uint)helper.Id);
                Verify.IsNotNull(tracked, "TrackedWindowProcess.TryOpenByPid should open the running helper process.");

                Verify.IsFalse(
                    tracked.TryTerminate(expectedPackageFamilyName: null, expectedProcessName: "UnrelatedProcessName"),
                    "TryTerminate must reject a mismatched executable name.");
                Verify.IsFalse(helper.HasExited, "Process with mismatched executable name must remain alive.");

                Verify.IsFalse(
                    tracked.TryTerminate(expectedPackageFamilyName: "Unexpected.PackageFamily_12345", expectedProcessName: "ping"),
                    "TryTerminate must reject an unpackaged process when a package family name is required.");
                Verify.IsFalse(helper.HasExited, "Process with mismatched package family must remain alive.");

                Verify.IsFalse(
                    tracked.TryTerminate(expectedPackageFamilyName: null, expectedProcessName: null),
                    "TryTerminate must refuse when neither package nor executable identity is configured.");
                Verify.IsFalse(helper.HasExited, "Process must remain alive when no expected identity is provided.");

                Verify.IsFalse(
                    tracked.TryTerminate(expectedPackageFamilyName: null, expectedProcessName: "ping", expectedProcessPath: @"C:\UnrelatedDirectory\ping.exe"),
                    "TryTerminate must reject a same-named executable running from a different directory.");
                Verify.IsFalse(helper.HasExited, "Process from another directory must remain alive.");

                Verify.IsTrue(
                    tracked.TryTerminate(expectedPackageFamilyName: null, expectedProcessName: "ping", expectedProcessPath: tracked.ProcessPath),
                    "TryTerminate should terminate a process matching expectedProcessName and expectedProcessPath.");
                Verify.IsTrue(helper.WaitForExit(5000), "Helper process should exit after identity-verified termination.");
            }
            finally
            {
                CleanupHelperProcess(helper);
            }
        }

        [TestMethod]
        [Description("TryTerminateUnhealthyWindow refuses cleanup when identity is missing or lookup fails/is ambiguous, leaves mismatched processes alive, and terminates only a single verified fallback process.")]
        public void TryTerminateUnhealthyWindowEnforcesVerifiedProcessExit()
        {
            Process mismatchedHelper = null;
            Process fallbackHelper = null;
            Process ambiguousA = null;
            Process ambiguousB = null;

            try
            {
                // 1. Neither handle nor identity -> must not falsely report cleanup succeeded.
                var unconfiguredApp = CreateUnpackagedApplication(processName: string.Empty);
                bool waitCalled = false;
                Verify.IsFalse(
                    unconfiguredApp.TryTerminateUnhealthyWindow(trackedProcess: null, waitForWindowClose: () => { waitCalled = true; return true; }),
                    "TryTerminateUnhealthyWindow must return false when no handle and no identity are available.");
                Verify.IsFalse(waitCalled, "Window-close wait should not run when process termination could not be verified.");

                // 2. Tracked handle whose identity mismatches -> must leave process alive and return false.
                mismatchedHelper = StartIdleHelperProcess();
                using (var mismatchedTracked = Application.TrackedWindowProcess.TryOpenByPid((uint)mismatchedHelper.Id))
                {
                    Verify.IsNotNull(mismatchedTracked);
                    var mismatchedApp = CreateUnpackagedApplication(processName: "ExpectedDifferentApp.exe");
                    Verify.IsFalse(
                        mismatchedApp.TryTerminateUnhealthyWindow(mismatchedTracked, waitForWindowClose: () => true),
                        "TryTerminateUnhealthyWindow must fail when the tracked process fails identity verification.");
                    Verify.IsFalse(mismatchedHelper.HasExited, "Identity-mismatched process must remain alive.");

                    // 2b. Tracked handle whose PID is in excludedProcessIds (pre-existing instance) -> must leave process alive and return false.
                    var excludedApp = CreateUnpackagedApplication(processName: "ping.exe");
                    var excluded = new HashSet<uint> { mismatchedTracked.ProcessId };
                    Verify.IsFalse(
                        excludedApp.TryTerminateUnhealthyWindow(mismatchedTracked, waitForWindowClose: () => true, excludedProcessIds: excluded),
                        "TryTerminateUnhealthyWindow must refuse to terminate a tracked process present in excludedProcessIds.");
                    Verify.IsFalse(mismatchedHelper.HasExited, "Pre-existing excluded tracked process must remain alive.");
                }
                CleanupHelperProcess(mismatchedHelper);
                mismatchedHelper = null;

                // 3. No window handle + enumeration failure -> must fail closed (not treat null as exited).
                var lookupFailedApp = CreateUnpackagedApplication(processName: "ping.exe");
                bool waitCalledOnFailure = false;
                Verify.IsFalse(
                    lookupFailedApp.TryTerminateUnhealthyWindow(
                        trackedProcess: null,
                        waitForWindowClose: () => { waitCalledOnFailure = true; return true; },
                        findProcesses: _ => throw new System.ComponentModel.Win32Exception(5)),
                    "TryTerminateUnhealthyWindow must fail closed when process enumeration fails.");
                Verify.IsFalse(waitCalledOnFailure, "Window-close wait should not run after a failed process lookup.");

                // 4. No window handle + two live matching instances -> ambiguous, must fail closed and leave both alive.
                ambiguousA = StartIdleHelperProcess();
                ambiguousB = StartIdleHelperProcess();
                var ambiguousApp = CreateUnpackagedApplication(processName: "ping.exe");
                Verify.IsFalse(
                    ambiguousApp.TryTerminateUnhealthyWindow(
                        trackedProcess: null,
                        waitForWindowClose: () => true,
                        findProcesses: _ => new[] { Process.GetProcessById(ambiguousA.Id), Process.GetProcessById(ambiguousB.Id) }),
                    "TryTerminateUnhealthyWindow must refuse to kill an arbitrary process when multiple instances match.");
                Verify.IsFalse(ambiguousA.HasExited, "Ambiguous matching process A must remain alive.");
                Verify.IsFalse(ambiguousB.HasExited, "Ambiguous matching process B must remain alive.");
                CleanupHelperProcess(ambiguousA);
                ambiguousA = null;
                CleanupHelperProcess(ambiguousB);
                ambiguousB = null;

                // 5. No window handle + single test-owned matching process -> resolves and terminates it.
                fallbackHelper = StartIdleHelperProcess();
                var fallbackApp = CreateUnpackagedApplication(processName: "ping.exe");
                Verify.IsTrue(
                    fallbackApp.TryTerminateUnhealthyWindow(
                        trackedProcess: null,
                        waitForWindowClose: () => true,
                        findProcesses: _ => new[] { Process.GetProcessById(fallbackHelper.Id) }),
                    "TryTerminateUnhealthyWindow should resolve and terminate a single verified fallback process.");
                Verify.IsTrue(fallbackHelper.WaitForExit(5000), "Fallback matching process should be terminated.");

                // 6. Configured identity with authoritatively 0 live matching processes -> requires window closure confirmation.
                var exitedApp = CreateUnpackagedApplication(processName: "ping.exe");
                Verify.IsFalse(
                    exitedApp.TryTerminateUnhealthyWindow(
                        trackedProcess: null,
                        waitForWindowClose: () => false,
                        findProcesses: _ => Array.Empty<Process>()),
                    "TryTerminateUnhealthyWindow must fail if the window never closes.");
                Verify.IsTrue(
                    exitedApp.TryTerminateUnhealthyWindow(
                        trackedProcess: null,
                        waitForWindowClose: () => true,
                        findProcesses: _ => Array.Empty<Process>()),
                    "TryTerminateUnhealthyWindow should succeed once no matching process remains and the window closes.");
            }
            finally
            {
                CleanupHelperProcess(mismatchedHelper);
                CleanupHelperProcess(fallbackHelper);
                CleanupHelperProcess(ambiguousA);
                CleanupHelperProcess(ambiguousB);
            }
        }

        [TestMethod]
        [Description("CaptureExistingProcessIds snapshots all PIDs when only a package family name is configured (directory-installed packaged apps).")]
        public void CaptureExistingProcessIdsSupportsDirectoryInstalledAppsWithoutProcessName()
        {
            Verify.IsNull(
                Application.CaptureExistingProcessIds(expectedProcessName: null, expectedPackageFamilyName: null),
                "CaptureExistingProcessIds should return null when neither process name nor package family is configured.");

            using var current = Process.GetCurrentProcess();
            HashSet<uint> snapshot = Application.CaptureExistingProcessIds(
                expectedProcessName: null,
                expectedPackageFamilyName: "DirectoryInstalled.App_8wekyb3d8bbwe");

            Verify.IsNotNull(snapshot, "Directory-installed packaged apps with empty process name should still receive a PID snapshot.");
            Verify.IsTrue(snapshot.Contains((uint)current.Id), "Snapshot should include currently running processes.");
        }

        [TestMethod]
        [Description("Pre-existing PID snapshots isolate newly started unpackaged processes from pre-existing instances.")]
        public void TryFindSingleMatchingProcessIsolatesNewlyLaunchedUnpackagedProcessFromPreExistingInstances()
        {
            Process preExisting = null;
            Process newlyLaunched = null;

            try
            {
                preExisting = StartIdleHelperProcess();
                var preExistingPids = new HashSet<uint> { (uint)preExisting.Id };

                newlyLaunched = StartIdleHelperProcess();
                Application.ProcessLookupStatus status = Application.TryFindSingleMatchingProcess(
                    expectedPackageFamilyName: null,
                    expectedProcessName: "ping",
                    out Application.TrackedWindowProcess found,
                    excludedProcessIds: preExistingPids,
                    findProcesses: _ => new[] { Process.GetProcessById(preExisting.Id), Process.GetProcessById(newlyLaunched.Id) });

                using (found)
                {
                    Verify.AreEqual(Application.ProcessLookupStatus.Found, status, "Should uniquely locate the newly spawned unpackaged process.");
                    Verify.IsNotNull(found, "TryFindSingleMatchingProcess should return a handle for the newly spawned process.");
                    Verify.AreEqual((uint)newlyLaunched.Id, found.ProcessId, "TryFindSingleMatchingProcess must skip pre-existing PIDs and return only the newly started process.");

                    Verify.IsTrue(found.TryTerminate(expectedPackageFamilyName: null, expectedProcessName: "ping"));
                    Verify.IsTrue(newlyLaunched.WaitForExit(5000), "Newly started process should exit after cleanup.");
                    Verify.IsFalse(preExisting.HasExited, "Pre-existing process must remain untouched.");
                }
            }
            finally
            {
                CleanupHelperProcess(newlyLaunched);
                CleanupHelperProcess(preExisting);
            }
        }

        [TestMethod]
        [Description("A process that survives a failed launch blocks the next launch of the same app until it has exited. Other apps, and processes this run did not start, are not affected.")]
        public void SurvivingProcessBlocksNextLaunchUntilItExits()
        {
            Process helper = null;

            try
            {
                helper = StartIdleHelperProcess();
                var app = CreateUnpackagedApplication(processName: "ping.exe");
                var otherApp = CreateUnpackagedApplication(processName: "ExpectedDifferentApp.exe");
                using (var tracked = Application.TrackedWindowProcess.TryOpenByPid((uint)helper.Id))
                {
                    Verify.IsNotNull(tracked);

                    app.RetainIfStillRunning(tracked, preExistingPids: null);
                    app.RetainIfStillRunning(tracked, preExistingPids: new HashSet<uint> { tracked.ProcessId });
                    app.EnsureSurvivingProcessesHaveExited(tryTerminate: _ => false);

                    app.RetainIfStillRunning(tracked, preExistingPids: new HashSet<uint>());
                }

                Verify.Throws<InvalidOperationException>(
                    () => app.EnsureSurvivingProcessesHaveExited(tryTerminate: _ => false),
                    "A process that is still running should block the next launch of its app.");
                otherApp.EnsureSurvivingProcessesHaveExited(tryTerminate: _ => false);
                Verify.IsFalse(helper.HasExited, "The surviving process should still be running.");

                app.EnsureSurvivingProcessesHaveExited();
                Verify.IsTrue(helper.WaitForExit(5000), "The next launch should terminate the surviving process first.");

                app.EnsureSurvivingProcessesHaveExited(tryTerminate: _ => false);
            }
            finally
            {
                CleanupHelperProcess(helper);
            }
        }

        [TestMethod]
        [Description("WaitForWindowOrProcessExit preserves slow-starting launches until the window appears and aborts immediately when the process exits early.")]
        public void WaitForWindowOrProcessExitHandlesSlowStartupAndEarlyProcessExit()
        {
            // Slow-starting app produces its window on poll #3.
            int slowPolls = 0;
            object expectedWindow = new object();
            object foundWindow = Application.WaitForWindowOrProcessExit<object>(
                tryFindWindow: () => ++slowPolls >= 3 ? expectedWindow : null,
                hasProcessExited: () => false,
                timeout: TimeSpan.FromSeconds(5),
                pollInterval: TimeSpan.FromMilliseconds(10));
            Verify.AreSame(expectedWindow, foundWindow, "Slow-starting window should be returned without premature termination.");
            Verify.AreEqual(3, slowPolls, "Polling should stop as soon as the window appears.");

            // A transient UIA error while the app is still starting is one missed poll, not the end of the wait.
            int flakyPolls = 0;
            object windowAfterError = Application.WaitForWindowOrProcessExit<object>(
                tryFindWindow: () => ++flakyPolls == 1 ? throw new COMException("Simulated transient UIA error.") : expectedWindow,
                hasProcessExited: () => false,
                timeout: TimeSpan.FromSeconds(5),
                pollInterval: TimeSpan.FromMilliseconds(10));
            Verify.AreSame(expectedWindow, windowAfterError, "The wait should continue after a transient UIA error.");
            Verify.AreEqual(2, flakyPolls, "The window should be found on the poll after the error.");

            // Crashed app exits immediately -> abort on first poll instead of waiting out the full timeout.
            int exitPolls = 0;
            Stopwatch exitSw = Stopwatch.StartNew();
            object crashedResult = Application.WaitForWindowOrProcessExit<object>(
                tryFindWindow: () => { ++exitPolls; return null; },
                hasProcessExited: () => true,
                timeout: TimeSpan.FromSeconds(10),
                pollInterval: TimeSpan.FromMilliseconds(50));
            exitSw.Stop();
            Verify.IsNull(crashedResult, "Crashed process should return null.");
            Verify.AreEqual(1, exitPolls, "Should stop immediately once process exit is detected.");
            Verify.IsLessThan(exitSw.ElapsedMilliseconds, 2000L, "Early exit should not wait out the full startup timeout.");

            // Hung app never creates a window -> returns null after bounded timeout.
            object hungResult = Application.WaitForWindowOrProcessExit<object>(
                tryFindWindow: () => null,
                hasProcessExited: () => false,
                timeout: TimeSpan.FromMilliseconds(40),
                pollInterval: TimeSpan.FromMilliseconds(10));
            Verify.IsNull(hungResult, "Hung launch should return null once the bounded grace timeout expires.");
        }

        private static Application CreateUnpackagedApplication(string processName)
        {
            return new Application(
                packageName: string.Empty,
                packageFamilyName: string.Empty,
                appName: string.Empty,
                testAppMainWindowTitle: "MUXTestInfra_ApplicationLaunchRecoveryTests_" + Guid.NewGuid().ToString("N"),
                testAppProcessName: processName,
                testAppInstallerName: string.Empty,
                certSerialNumber: string.Empty,
                baseAppxDir: string.Empty,
                isUWPApp: false,
                unpackagedExePath: string.Empty,
                isPackaged: false);
        }

        private static Process StartIdleHelperProcess()
        {
            var startInfo = new ProcessStartInfo
            {
                FileName = "ping.exe",
                Arguments = "-n 30 127.0.0.1",
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
            };

            Process proc = Process.Start(startInfo);
            Verify.IsNotNull(proc, "Failed to start idle helper process.");
            return proc;
        }

        private static void CleanupHelperProcess(Process proc)
        {
            if (proc == null)
            {
                return;
            }

            try
            {
                if (!proc.HasExited)
                {
                    proc.Kill();
                    proc.WaitForExit(5000);
                }
            }
            catch
            {
            }
            finally
            {
                proc.Dispose();
            }
        }
    }
}
