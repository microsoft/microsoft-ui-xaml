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
        [Description("GetAssemblyCleanupProcessNames preserves microsoft.photos on local developer runs and enables Hx* cleanup only on isolated CI/Helix test agents.")]
        public void GetAssemblyCleanupProcessNamesConfinesHxSweepToIsolatedAgents()
        {
            // Local developer machine (no CI/Helix env vars) -> only microsoft.photos.
            var localList = TestEnvironment.GetAssemblyCleanupProcessNames(_ => null);
            Verify.IsFalse(TestEnvironment.IsIsolatedTestAgent(_ => null), "Local machine should not be treated as an isolated agent.");
            Verify.AreEqual(1, localList.Count, "Local runs must preserve the effective microsoft.photos-only sweep.");
            Verify.AreEqual("microsoft.photos", localList[0]);

            // Explicit TF_BUILD=false must remain local.
            var tfFalseList = TestEnvironment.GetAssemblyCleanupProcessNames(name => name == "TF_BUILD" ? "false" : null);
            Verify.AreEqual(1, tfFalseList.Count, "TF_BUILD=false must not enable the isolated-agent Hx* sweep.");

            // Isolated agents: TF_BUILD=True, HELIX_WORKITEM_ID, or HELIX_CORRELATION_PAYLOAD.
            foreach (var envVar in new[]
            {
                ("TF_BUILD", "True"),
                ("TF_BUILD", "true"),
                ("HELIX_WORKITEM_ID", "MUXControls.InteractionTests.Example"),
                ("HELIX_CORRELATION_PAYLOAD", @"C:\payload"),
            })
            {
                Func<string, string> env = key => key == envVar.Item1 ? envVar.Item2 : null;
                Verify.IsTrue(TestEnvironment.IsIsolatedTestAgent(env), $"{envVar.Item1}={envVar.Item2} should be recognized as an isolated test agent.");
                var agentList = TestEnvironment.GetAssemblyCleanupProcessNames(env);
                Verify.AreEqual(5, agentList.Count, $"Isolated agent ({envVar.Item1}) should include all 5 cleanup targets.");
                Verify.IsTrue(System.Linq.Enumerable.Contains(agentList, "microsoft.photos"));
                Verify.IsTrue(System.Linq.Enumerable.Contains(agentList, "HxAccounts"));
                Verify.IsTrue(System.Linq.Enumerable.Contains(agentList, "HxCalendarAppImm"));
                Verify.IsTrue(System.Linq.Enumerable.Contains(agentList, "HxOutlook"));
                Verify.IsTrue(System.Linq.Enumerable.Contains(agentList, "HxTsr"));
            }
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
            Verify.AreEqual("foo", TestEnvironment.NormalizeProcessNameForLookup("foo .exe"));
            Verify.AreEqual(string.Empty, TestEnvironment.NormalizeProcessNameForLookup("   .exe"));
        }

        [TestMethod]
        [Description("TerminateProcessesByName handles enumeration exceptions and already-exited processes without throwing while still disposing wrappers.")]
        public void TerminateProcessesByNameHandlesEnumerationErrorsAndAlreadyExitedProcesses()
        {
            Process exited = null;
            try
            {
                string pingPath = System.IO.Path.Combine(Environment.SystemDirectory, "ping.exe");
                exited = Process.Start(new ProcessStartInfo(pingPath, "-n 120 127.0.0.1")
                {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                });
                exited.Kill();
                Verify.IsTrue(exited.WaitForExit(5000), "Helper process should exit after Kill.");

                int invocations = 0;
                TestEnvironment.TerminateProcessesByName(
                    new[] { "throwWin32", "throwInvalidOp", "alreadyExited" },
                    name =>
                    {
                        invocations++;
                        if (name == "throwWin32")
                        {
                            throw new System.ComponentModel.Win32Exception(5);
                        }
                        if (name == "throwInvalidOp")
                        {
                            throw new InvalidOperationException("Process enumeration unavailable.");
                        }
                        return new[] { exited };
                    },
                    exitTimeoutMs: 1000);

                Verify.AreEqual(3, invocations, "Enumeration failures on earlier entries must not abort subsequent entries.");
                Verify.Throws<InvalidOperationException>(() => _ = exited.HasExited, "Already-exited Process wrapper should still be disposed.");
            }
            finally
            {
                CleanupProcess(exited);
            }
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
                Verify.Throws<InvalidOperationException>(() => _ = target.HasExited, "Matched Process wrapper should be disposed after termination.");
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
