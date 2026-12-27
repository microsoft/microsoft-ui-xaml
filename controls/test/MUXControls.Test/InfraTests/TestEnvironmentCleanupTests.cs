// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Diagnostics;
using System.IO;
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
        [Description("TerminateProcesses terminates the given process, also after one it cannot read, disposes it, and leaves other processes running.")]
        public void TerminateProcessesTerminatesOnlyTheGivenProcesses()
        {
            Process target = null;
            Process targetObserver = null;
            Process unrelated = null;

            try
            {
                target = StartIdleProcess();
                targetObserver = Process.GetProcessById(target.Id);
                _ = targetObserver.SafeHandle;
                unrelated = StartIdleProcess();

                // Reading a Process that was never started throws, like one that goes away during the cleanup.
                TestEnvironment.TerminateProcesses(new[] { new Process(), target });

                Verify.IsTrue(targetObserver.WaitForExit(5000), "The given process should be terminated.");
                Verify.AreEqual(-1, targetObserver.ExitCode, "The given process should be terminated via Kill().");
                Verify.Throws<InvalidOperationException>(() => _ = target.HasExited, "The given Process should be disposed.");
                Verify.IsFalse(unrelated.HasExited, "Other processes should keep running.");
            }
            finally
            {
                // The observer goes first: while target holds its handle, the process ID cannot be reused.
                CleanupProcess(targetObserver);
                CleanupProcess(target);
                CleanupProcess(unrelated);
            }
        }

        [TestMethod]
        [Description("TerminateProcesses accepts a process that has already exited, and disposes it.")]
        public void TerminateProcessesAcceptsAnExitedProcess()
        {
            Process exited = null;

            try
            {
                exited = StartIdleProcess();
                exited.Kill();
                Verify.IsTrue(exited.WaitForExit(5000), "The helper process should exit after Kill().");

                TestEnvironment.TerminateProcesses(new[] { exited });

                Verify.Throws<InvalidOperationException>(() => _ = exited.HasExited, "The exited Process should be disposed.");
            }
            finally
            {
                CleanupProcess(exited);
            }
        }

        private static Process StartIdleProcess()
        {
            return Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "ping.exe"), "-n 120 127.0.0.1")
            {
                UseShellExecute = false,
                CreateNoWindow = true,
            });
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
                // Already disposed or exited.
            }
            catch (System.ComponentModel.Win32Exception)
            {
                // Already terminating.
            }
            finally
            {
                process.Dispose();
            }
        }
    }
}
