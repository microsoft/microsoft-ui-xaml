// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Diagnostics;
using System.Linq;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.Windows.Apps.Test.Foundation;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class ApplicationCleanupTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            Log.Comment("ApplicationCleanupTests initialized.");
        }

        [TestMethod]
        [Description("Closing an untracked unpackaged Application (AssemblyCleanup pattern) with an empty process name skips Process.GetProcessesByName('') without throwing Win32Exception (5).")]
        public void CloseUntrackedUnpackagedAppWithEmptyProcessNameSkipsMachineSweep()
        {
            Process exitedProcess = null;
            Process unrelatedSibling = null;

            try
            {
                exitedProcess = StartIdleHelperProcess();
                unrelatedSibling = StartIdleHelperProcess();

                int exitedPid = exitedProcess.Id;
                exitedProcess.Kill();
                Verify.IsTrue(exitedProcess.WaitForExit(5000), "Helper process should exit after Kill.");

                // Untracked Application (Process == null) with empty _appProcessName:
                // exercise both the vanished-PID close path and the direct sweep-by-name guard (appWindowsProcessId == -1).
                var app = CreateUnpackagedApplication(processName: string.Empty);
                app.Close(exitedPid, isApplicationFrameHost: false, closeAppWindow: () => false);
                app.Close(exitedPid, isApplicationFrameHost: true, closeAppWindow: () => false);
                app.EnsureApplicationProcessHasExited(appWindowsProcessId: -1, sweepByProcessName: true);

                Verify.IsFalse(unrelatedSibling.HasExited, "Empty-name cleanup must not touch unrelated processes.");
            }
            finally
            {
                CleanupHelperProcess(exitedProcess);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("Closing a tracked unpackaged Application with no configured process name forcibly terminates only the launched process and leaves siblings running.")]
        public void CloseUnpackagedAppWithEmptyProcessNameOnlyCleansTrackedProcess()
        {
            Process trackedProcess = null;
            Process trackedObserver = null;
            Process unrelatedSibling = null;

            try
            {
                trackedProcess = StartIdleHelperProcess();
                trackedObserver = Process.GetProcessById(trackedProcess.Id);
                _ = trackedObserver.SafeHandle;
                unrelatedSibling = StartIdleHelperProcess();

                var app = CreateUnpackagedApplication(processName: string.Empty);
                app.SetTrackedProcessForTesting(trackedProcess);

                app.Close(trackedProcess.Id, isApplicationFrameHost: false, closeAppWindow: () => false);

                Verify.IsNull(app.Process, "Close should dispose and clear Application.Process.");
                Verify.IsTrue(trackedObserver.WaitForExit(5000), "Close should terminate the tracked process.");
                Verify.AreEqual(-1, trackedObserver.ExitCode, "Tracked process should be forcibly terminated by Kill, not closed passively.");
                Verify.IsFalse(unrelatedSibling.HasExited, "Close must not terminate unrelated processes.");
            }
            finally
            {
                CleanupHelperProcess(trackedProcess);
                CleanupHelperProcess(trackedObserver);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("Closing a windowless Application with no configured process name forcibly terminates only the tracked process and leaves siblings running.")]
        public void CloseWindowlessUnpackagedAppOnlyCleansTrackedProcess()
        {
            Process trackedProcess = null;
            Process trackedObserver = null;
            Process unrelatedSibling = null;

            try
            {
                trackedProcess = StartIdleHelperProcess();
                trackedObserver = Process.GetProcessById(trackedProcess.Id);
                _ = trackedObserver.SafeHandle;
                unrelatedSibling = StartIdleHelperProcess();

                var app = CreateUnpackagedApplication(processName: string.Empty);
                app.SetTrackedProcessForTesting(trackedProcess);

                app.Close();

                Verify.IsNull(app.Process, "Close should dispose and clear Application.Process.");
                Verify.IsTrue(trackedObserver.WaitForExit(5000), "Close should terminate the tracked windowless process.");
                Verify.AreEqual(-1, trackedObserver.ExitCode, "Windowless tracked process should be terminated by Kill, not closed passively.");
                Verify.IsFalse(unrelatedSibling.HasExited, "Close must not terminate unrelated processes.");
            }
            finally
            {
                CleanupHelperProcess(trackedProcess);
                CleanupHelperProcess(trackedObserver);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("When Close confirms target exit for an untracked named app, it skips by-name sweep so another same-name instance is not killed.")]
        public void CloseWithNamedAppSkipsNameSweepAfterConfirmedExit()
        {
            Process targetProcess = null;
            Process targetObserver = null;
            Process unrelatedSibling = null;

            try
            {
                targetProcess = StartIdleHelperProcess();
                targetObserver = Process.GetProcessById(targetProcess.Id);
                _ = targetObserver.SafeHandle;
                unrelatedSibling = StartIdleHelperProcess();

                // Untracked Application (Process == null) ensures appProcesses.Count == 0 after targetProcess exits,
                // so this test directly exercises Close()'s sweepByProcessName: !windowProcessExited decision.
                var app = CreateUnpackagedApplication(processName: "ping.exe");

                app.Close(
                    targetProcess.Id,
                    isApplicationFrameHost: false,
                    closeAppWindow: () =>
                    {
                        targetProcess.Kill();
                        return targetProcess.WaitForExit(5000);
                    });

                Verify.IsTrue(targetObserver.WaitForExit(5000), "Target process should have exited.");
                Verify.IsFalse(unrelatedSibling.HasExited, "Confirmed-exit Close must not kill another same-name instance.");
            }
            finally
            {
                CleanupHelperProcess(targetProcess);
                CleanupHelperProcess(targetObserver);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("When an untracked named app exits before the close-button fallback runs, Close skips the name sweep so other same-name instances survive.")]
        public void CloseWithNamedAppSkipsNameSweepWhenWindowProcessVanishesBeforeFallback()
        {
            Process targetProcess = null;
            Process unrelatedSibling = null;

            try
            {
                targetProcess = StartIdleHelperProcess();
                unrelatedSibling = StartIdleHelperProcess();

                int targetPid = targetProcess.Id;
                targetProcess.Kill();
                Verify.IsTrue(targetProcess.WaitForExit(5000), "Target process should exit after Kill.");

                var app = CreateUnpackagedApplication(processName: "ping.exe");
                app.Close(targetPid, isApplicationFrameHost: false, closeAppWindow: () => false);

                Verify.IsFalse(unrelatedSibling.HasExited, "Vanished non-host PID must not trigger a process-name sweep that kills sibling instances.");
            }
            finally
            {
                CleanupHelperProcess(targetProcess);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("When Close falls back to killing a known target PID for a named app, it terminates only that PID and leaves other same-name instances running.")]
        public void CloseWithNamedAppOnlyKillsKnownTargetPidOnFallback()
        {
            Process targetProcess = null;
            Process targetObserver = null;
            Process unrelatedSibling = null;

            try
            {
                targetProcess = StartIdleHelperProcess();
                targetObserver = Process.GetProcessById(targetProcess.Id);
                _ = targetObserver.SafeHandle;
                unrelatedSibling = StartIdleHelperProcess();

                var app = CreateUnpackagedApplication(processName: "ping.exe");
                app.SetTrackedProcessForTesting(targetProcess);

                app.Close(targetProcess.Id, isApplicationFrameHost: false, closeAppWindow: () => false);

                Verify.IsNull(app.Process, "Close should dispose and clear Application.Process.");
                Verify.IsTrue(targetObserver.WaitForExit(5000), "Fallback Close should terminate the target process.");
                Verify.AreEqual(-1, targetObserver.ExitCode, "Fallback Close should forcibly terminate the target process.");
                Verify.IsFalse(unrelatedSibling.HasExited, "Fallback Close must not kill another same-name instance when target PID is known.");
            }
            finally
            {
                CleanupHelperProcess(targetProcess);
                CleanupHelperProcess(targetObserver);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("EnsureApplicationProcessHasExited preserves Application.Process ownership so Close() handles disposal.")]
        public void EnsureApplicationProcessHasExitedWithEmptyProcessNamePreservesProcessOwnership()
        {
            Process trackedExited = null;
            Process unrelatedSibling = null;

            try
            {
                trackedExited = StartIdleHelperProcess();
                unrelatedSibling = StartIdleHelperProcess();

                trackedExited.Kill();
                Verify.IsTrue(trackedExited.WaitForExit(5000), "Helper process should exit after Kill.");

                var app = CreateUnpackagedApplication(processName: string.Empty);
                app.SetTrackedProcessForTesting(trackedExited);
                app.EnsureApplicationProcessHasExited(appWindowsProcessId: -1, sweepByProcessName: true);

                Verify.IsTrue(trackedExited.HasExited, "Application.Process should remain undisposed until Close().");
                Verify.IsFalse(unrelatedSibling.HasExited, "Unrelated sibling process must remain running.");
            }
            finally
            {
                CleanupHelperProcess(trackedExited);
                CleanupHelperProcess(unrelatedSibling);
            }
        }

        [TestMethod]
        [Description("ProcessComparer deduplicates identical PIDs and safely handles null and disposed Process wrappers.")]
        public void ProcessComparerDeduplicatesSamePidAndHandlesDisposedProcess()
        {
            var comparer = new Application.ProcessComparer();
            using var current1 = Process.GetCurrentProcess();
            using var current2 = Process.GetProcessById(current1.Id);
            var disposed = Process.GetCurrentProcess();
            disposed.Dispose();

            Verify.IsTrue(comparer.Equals(current1, current2), "Same PID should compare equal.");
            Verify.AreEqual(comparer.GetHashCode(current1), comparer.GetHashCode(current2), "Same PID should hash identically.");
            Verify.IsFalse(comparer.Equals(current1, null), "Non-null and null should not compare equal.");
            Verify.IsFalse(comparer.Equals(disposed, current1), "Disposed Process should not compare equal to a live Process.");
            Verify.AreEqual(0, comparer.GetHashCode(disposed), "Disposed Process should hash cleanly without throwing.");

            var deduped = new[] { current1, current2, null, disposed }.Distinct(comparer).ToList();
            Verify.AreEqual(3, deduped.Count, "Distinct should collapse duplicate PID wrappers while keeping null and disposed distinct.");
        }

        [TestMethod]
        [Description("A desktop app that is slow to show its window is not started a second time while it runs, unless two more tries do not find the window either.")]
        public void SlowDesktopAppIsStartedAgainOnlyWhenNeeded()
        {
            const int Never = 0;

            // The first start never shows a window in time. A later start does, unless the window shows up by itself.
            foreach (var (windowShowsInTry, keepsRunning, expectedStarts, expectedTries) in new[]
            {
                (2, true, 1, 2),
                (3, true, 1, 3),
                (4, true, 1, 4),
                (5, true, 2, 5), // The second start is slow, too.
                (Never, false, 2, 2), // Exited, so the next try starts it again.
                (Never, true, 2, 4), // Hangs, so the fourth try starts it again.
            })
            {
                Log.Comment($"Window shows in try {windowShowsInTry}, app keeps running: {keepsRunning}");
                Application app = CreateUnpackagedApplication(processName: string.Empty);
                string window = null;
                int starts = 0;
                int tries = 0;

                // Like LaunchApp: a try that returns is the last one, and one that throws is followed by another.
                while (tries < 5)
                {
                    try
                    {
                        window = app.LaunchOnce(
                            ++tries,
                            start: () => ++starts > 1 && windowShowsInTry == Never ? "window" : throw new UIObjectNotFoundException("The window did not show in time."),
                            findWindow: () => tries == windowShowsInTry ? "window" : null,
                            isRunning: () => keepsRunning);
                        break;
                    }
                    catch (UIObjectNotFoundException)
                    {
                    }
                }

                Verify.AreEqual("window", window, "The launch should find the app's window.");
                Verify.AreEqual(expectedStarts, starts, "Number of times the app was started.");
                Verify.AreEqual(expectedTries, tries, "Number of tries.");
            }
        }

        private static Application CreateUnpackagedApplication(string processName)
        {
            return new Application(
                packageName: string.Empty,
                packageFamilyName: string.Empty,
                appName: string.Empty,
                testAppMainWindowTitle: "MUXTestInfra_ApplicationCleanupTests_" + Guid.NewGuid().ToString("N"),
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
            // ping.exe to localhost sleeps without reading stdin, so Process.Dispose() cannot cause
            // it to exit passively; only Kill() terminates it early (with ExitCode == -1).
            var startInfo = new ProcessStartInfo("ping.exe", "-n 120 127.0.0.1")
            {
                UseShellExecute = false,
                CreateNoWindow = true,
            };

            return Process.Start(startInfo);
        }

        private static void CleanupHelperProcess(Process process)
        {
            if (process == null)
            {
                return;
            }

            try
            {
                if (!process.HasExited)
                {
                    process.Kill();
                    process.WaitForExit(5000);
                }
            }
            catch (InvalidOperationException)
            {
                // Already disposed or exited.
            }
            catch (System.ComponentModel.Win32Exception)
            {
                // Process already terminating.
            }
            finally
            {
                process.Dispose();
            }
        }
    }
}
