// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.ComponentModel;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using Microsoft.Windows.Apps.Test.Foundation;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using MitaLog = Microsoft.Windows.Apps.Test.Foundation.Utilities.Log;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class InputHelperPenRetryTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            Log.Comment("InputHelperPenRetryTests initialized.");
        }

        [TestMethod]
        [WEX.TestExecution.Markup.Description("RunPointerGesture executes non-pen pointer gestures directly without installing the MITA log hook or retrying Win32 error 87.")]
        public void RunPointerGestureLeavesMouseAndNonPenInputUnchanged()
        {
            foreach (var inputType in new[] { PointerInputType.Mouse, PointerInputType.None, PointerInputType.SingleTouch, PointerInputType.MultiTouch })
            {
                Action<string, object[]> sentinelOut = (_, __) => { };
                Action<string, object[]> previousOut = MitaLog.OutImplementation;
                MitaLog.OutImplementation = sentinelOut;
                try
                {
                    int attempts = 0;
                    bool logHookUnchanged = false;
                    Verify.Throws<Win32Exception>(() =>
                    {
                        InputHelper.RunPointerGesture("MouseDrag", () =>
                        {
                            attempts++;
                            logHookUnchanged = ReferenceEquals(MitaLog.OutImplementation, sentinelOut);
                            throw new Win32Exception(87);
                        }, inputType);
                    }, $"Error 87 must not be retried for {inputType}.");

                    Verify.AreEqual(1, attempts, $"{inputType} gesture must run exactly once without retry.");
                    Verify.IsTrue(logHookUnchanged, $"{inputType} gesture must not install the process-wide MITA log hook.");
                }
                finally
                {
                    MitaLog.OutImplementation = previousOut;
                }
            }
        }

        [TestMethod]
        [WEX.TestExecution.Markup.Description("RunPointerGesture retries transient Win32 error 87 rejections and installs the MITA log hook when PointerInputType.Pen is active.")]
        public void RunPointerGestureRetriesTransientError87OnlyForPenInput()
        {
            Action<string, object[]> sentinelOut = (_, __) => { };
            Action<string, object[]> previousOut = MitaLog.OutImplementation;
            MitaLog.OutImplementation = sentinelOut;
            try
            {
                int attempts = 0;
                bool logHookInstalledDuringGesture = false;
                InputHelper.RunPointerGesture("PenDrag", () =>
                {
                    attempts++;
                    logHookInstalledDuringGesture = !ReferenceEquals(MitaLog.OutImplementation, sentinelOut);
                    if (attempts == 1)
                    {
                        throw new Win32Exception(87);
                    }
                }, PointerInputType.Pen);

                Verify.AreEqual(2, attempts, "Pen gesture should retry transient Win32 error 87 and succeed on the second attempt.");
                Verify.IsTrue(logHookInstalledDuringGesture, "Pen gesture should install the MITA log hook during TouchInjection.Run.");
                Verify.IsTrue(ReferenceEquals(MitaLog.OutImplementation, sentinelOut), "MITA log hook must be restored after pen gesture completes.");
            }
            finally
            {
                MitaLog.OutImplementation = previousOut;
            }
        }
    }
}
