// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using MitaLog = Microsoft.Windows.Apps.Test.Foundation.Utilities.Log;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class TouchInjectionTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            Log.Comment("TouchInjectionTests initialized.");
        }

        [TestMethod]
        [Description("TouchInjection.Run keeps the overdue frames of a tap apart instead of letting them leave in one burst, even if one of them takes long to log.")]
        public void RunHoldsBackOverdueFramesOfTap()
        {
            var frame = new object[] { "ID: 0 (10, 10) flags: PRIMARY, CONFIDENCE, ContactMoves" };
            var clock = Stopwatch.StartNew();
            var logged = new List<double>();
            var left = new List<double>();
            Action<string, object[]> previousOut = MitaLog.OutImplementation;
            MitaLog.OutImplementation = (format, args) =>
            {
                // Other threads can log in between.
                if (args == frame)
                {
                    // One frame takes 30 ms to log, longer than the time between two frames.
                    double start = clock.Elapsed.TotalMilliseconds;
                    while (logged.Count == 4 && clock.Elapsed.TotalMilliseconds < start + 30.0)
                    {
                        Thread.Sleep(1);
                    }
                    logged.Add(clock.Elapsed.TotalMilliseconds);
                }
            };
            try
            {
                TouchInjection.Run("Tap", () =>
                {
                    for (int i = 0; i < 12; i++)
                    {
                        // MITA logs each frame right before it injects it. These are all overdue, so nothing waits in between.
                        MitaLog.OutImplementation("Inject Pointer: {0}", frame);
                        left.Add(clock.Elapsed.TotalMilliseconds);
                    }
                });
            }
            finally
            {
                MitaLog.OutImplementation = previousOut;
            }

            for (int i = 1; i < left.Count; i++)
            {
                // A frame leaves after it was logged, so a busy machine can only make this time longer.
                Verify.IsGreaterThanOrEqual(left[i] - logged[i - 1], 10.0, "Overdue frames must not leave in one burst.");
            }
        }
    }
}
