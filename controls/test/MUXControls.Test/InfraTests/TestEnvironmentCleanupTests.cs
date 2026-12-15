// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Diagnostics;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class TestEnvironmentCleanupTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            Log.Comment("TestEnvironmentCleanupTests initialized.");
        }

        [TestMethod]
        [Description("NormalizeProcessNameForLookup strips only trailing .exe, preserves dotted names like microsoft.photos, and rejects blank inputs.")]
        public void NormalizeProcessNameForLookupPreservesDottedNamesAndRejectsBlankInputs()
        {
            Verify.AreEqual(string.Empty, TestEnvironment.NormalizeProcessNameForLookup(null));
            Verify.AreEqual(string.Empty, TestEnvironment.NormalizeProcessNameForLookup(string.Empty));
            Verify.AreEqual(string.Empty, TestEnvironment.NormalizeProcessNameForLookup("   "));
            Verify.AreEqual(string.Empty, TestEnvironment.NormalizeProcessNameForLookup(".exe"));
            Verify.AreEqual(string.Empty, TestEnvironment.NormalizeProcessNameForLookup("  .EXE "));
            Verify.AreEqual("microsoft.photos", TestEnvironment.NormalizeProcessNameForLookup("microsoft.photos"));
            Verify.AreEqual("microsoft.photos", TestEnvironment.NormalizeProcessNameForLookup("microsoft.photos.exe"));
            Verify.AreEqual("HxTsr", TestEnvironment.NormalizeProcessNameForLookup(" HxTsr.EXE "));
        }

        [TestMethod]
        [Description("TerminateProcessesByName never invokes process enumeration for blank names and rejects non-positive timeouts.")]
        public void TerminateProcessesByNameValidatesNamesAndTimeoutWithoutLiveMachineSweep()
        {
            var queriedNames = new System.Collections.Generic.List<string>();
            TestEnvironment.TerminateProcessesByName(
                new[] { null, string.Empty, "   ", ".exe", "microsoft.photos.exe", "HxAccounts" },
                name =>
                {
                    queriedNames.Add(name);
                    return Array.Empty<Process>();
                },
                exitTimeoutMs: 1000);

            Verify.AreEqual(2, queriedNames.Count, "Blank and '.exe'-only entries must never reach process enumeration.");
            Verify.AreEqual("microsoft.photos", queriedNames[0]);
            Verify.AreEqual("HxAccounts", queriedNames[1]);

            Verify.Throws<ArgumentOutOfRangeException>(() =>
                TestEnvironment.TerminateProcessesByName(new[] { "HxTsr" }, _ => Array.Empty<Process>(), exitTimeoutMs: 0));
            Verify.Throws<ArgumentOutOfRangeException>(() =>
                TestEnvironment.TerminateProcessesByName(new[] { "HxTsr" }, _ => Array.Empty<Process>(), exitTimeoutMs: -1));
            Verify.Throws<ArgumentOutOfRangeException>(() =>
                TestEnvironment.TerminateProcessesByName(new[] { "HxTsr" }, _ => Array.Empty<Process>(), exitTimeoutMs: -500));
        }

        [TestMethod]
        [Description("TerminateProcessesByName terminates matched processes with a bounded wait, disposes returned wrappers, and leaves unrelated processes running.")]
        public void TerminateProcessesByNameKillsMatchedProcessAndLeavesUnrelatedProcessRunning()
        {
            Process target = null;
            Process targetObserver = null;
            Process unrelated = null;

            try
            {
                string pingPath = System.IO.Path.Combine(Environment.SystemDirectory, "ping.exe");
                var startInfo = new ProcessStartInfo(pingPath, "-n 120 127.0.0.1")
                {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                };
                target = Process.Start(startInfo);
                targetObserver = Process.GetProcessById(target.Id);
                _ = targetObserver.SafeHandle;
                unrelated = Process.Start(startInfo);

                Verify.IsFalse(targetObserver.HasExited, "Target process should be running before cleanup.");
                Verify.IsFalse(unrelated.HasExited, "Unrelated process should be running before cleanup.");

                string observedQuery = null;
                TestEnvironment.TerminateProcessesByName(
                    new[] { "microsoft.photos.exe" },
                    name =>
                    {
                        observedQuery = name;
                        return new[] { target };
                    },
                    exitTimeoutMs: 5000);

                Verify.AreEqual("microsoft.photos", observedQuery, "Trailing .exe should be stripped while keeping the dotted process name.");
                Verify.IsTrue(targetObserver.WaitForExit(5000), "Matched process should be terminated.");
                Verify.AreEqual(-1, targetObserver.ExitCode, "Matched process should be terminated via Kill().");
                Verify.IsFalse(unrelated.HasExited, "Unrelated process must remain running.");
            }
            finally
            {
                CleanupProcess(target);
                CleanupProcess(targetObserver);
                CleanupProcess(unrelated);
            }
        }

        private static void CleanupProcess(Process process)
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
                // Already exited.
            }
            catch (System.ComponentModel.Win32Exception)
            {
                // Process terminating.
            }
            finally
            {
                process.Dispose();
            }
        }
    }
}
