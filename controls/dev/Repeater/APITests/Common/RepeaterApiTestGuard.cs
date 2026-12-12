// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;

using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common
{
    // UI-thread runner for Repeater API tests. Import with
    // "using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.RepeaterApiTestGuard;".
    internal static class RepeaterApiTestGuard
    {
        // Runs the body on the UI thread. An exception thrown by a product call is turned into a test failure on the test
        // thread instead of escaping the UI-thread callback (which can take down te.processhost); Verify failures keep
        // propagating unchanged.
        internal static void RunGuarded(string context, Action body)
        {
            Exception failure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e) when (!(e is VerifyFailureException))
                {
                    failure = e;
                }
            });

            if (failure != null)
            {
                Verify.Fail($"{context}: unexpected {failure.GetType().Name} HResult=0x{failure.HResult:X8}: {failure}");
            }
        }
    }
}
