// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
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
        [Description("TouchInjection.Run spaces out the overdue frames of a tap instead of letting them leave in one burst.")]
        public void RunHoldsBackOverdueFramesOfTap()
        {
            var clock = new Stopwatch();
            TouchInjection.Run("Tap", () =>
            {
                clock.Start();
                for (int i = 0; i < 12; i++)
                {
                    // MITA logs each frame right before it injects it. These are all overdue, so nothing waits in between.
                    MitaLog.OutImplementation("Inject Pointer: {0}", new object[] { "ID: 0 (10, 10) flags: PRIMARY, CONFIDENCE, ContactMoves" });
                }
                clock.Stop();
            });

            // 11 intervals of 10 ms, with some room for rounding. A busy machine only adds to that.
            Verify.IsGreaterThanOrEqual(clock.Elapsed.TotalMilliseconds, 100.0, "Overdue frames must not leave in one burst.");
        }
    }
}
