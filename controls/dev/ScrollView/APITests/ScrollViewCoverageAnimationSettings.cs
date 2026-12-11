// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;

using WEX.Logging.Interop;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ScrollViewShared
{
    // Turns the machine-wide (per-session) "Show animations in Windows" setting off and restores it for the ScrollView
    // coverage tests. ScrollView and its ScrollBarController read it through SharedHelpers::IsAnimationsEnabled
    // (UISettings.AnimationsEnabled, controls\dev\DllHost\SharedHelpers.cpp) and have no test hook, so their
    // animations-off routes are only reachable by toggling SPI_SETCLIENTAREAANIMATION.
    //
    // Compiled into BOTH test assemblies: MUXControlsTestApp (ScrollView_APITests.projitems, ScrollViewCoverageTests) and
    // MUXControls.Test (ScrollView_InteractionTests.projitems, ScrollViewCoverageInteractionTests), so both classes use the
    // same recovery marker. Plain C# + WEX logging/verification only, available in both assemblies.
    //
    // Before animations are turned off, the original value is persisted in the recovery marker. Both classes restore it
    // from the toggling test's finally block and from ClassCleanup; ScrollViewCoverageInteractionTests also restores it
    // from TestCleanup (ScrollViewCoverageTests derives from ApiTestBase, which already owns the [TestCleanup] fixture).
    // ClassInitialize of either class restores it from the marker if a test host was killed before those ran. The saved
    // value and the marker are cleared only after a successful restore, so a failed SystemParametersInfo call is retried
    // by the next restore point.
    // Residual risk: if the host dies and neither class runs again in that session, the setting stays off until the next
    // run of these classes (or a manual reset); tests that skip when animations are off would then skip.
    internal static class ScrollViewCoverageAnimationSettings
    {
        private const uint SPI_GETCLIENTAREAANIMATION = 0x1042;
        private const uint SPI_SETCLIENTAREAANIMATION = 0x1043;
        private const uint SPIF_SENDCHANGE = 0x0002;

        private static readonly string s_recoveryMarkerPath =
            global::System.IO.Path.Combine(global::System.IO.Path.GetTempPath(), "MUXControls.ScrollViewCoverage.ClientAreaAnimation.original.txt");

        // Original value to restore while this process has animations turned off.
        private static bool? s_clientAreaAnimationToRestore = null;

        public static bool GetClientAreaAnimation()
        {
            int value = 0;
            if (!SystemParametersInfoGet(SPI_GETCLIENTAREAANIMATION, 0, ref value, 0))
            {
                // Stop here even where Verify failures do not throw (MUXControlsTestApp): continuing with a wrong original
                // value would leave the OS animations setting off after the toggling test.
                ThrowSystemParametersInfoFailure("SPI_GETCLIENTAREAANIMATION");
            }
            return value != 0;
        }

        public static void TurnOffClientAreaAnimation(bool originalClientAreaAnimation)
        {
            Log.Comment($"Writing recovery marker {s_recoveryMarkerPath} before turning OS animations off.");
            global::System.IO.File.WriteAllText(s_recoveryMarkerPath, originalClientAreaAnimation ? "1" : "0");
            s_clientAreaAnimationToRestore = originalClientAreaAnimation;

            Log.Comment("SystemParametersInfo(SPI_SETCLIENTAREAANIMATION, False)");
            if (!SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(0), SPIF_SENDCHANGE))
            {
                ThrowSystemParametersInfoFailure("SPI_SETCLIENTAREAANIMATION");
            }
        }

        private static void ThrowSystemParametersInfoFailure(string action)
        {
            string message = $"SystemParametersInfo({action}) failed: {Marshal.GetLastWin32Error()}";
            Verify.Fail(message);
            throw new InvalidOperationException(message);
        }

        public static void RestoreClientAreaAnimationIfNeeded()
        {
            if (s_clientAreaAnimationToRestore.HasValue)
            {
                bool original = s_clientAreaAnimationToRestore.Value;
                Log.Comment($"Restoring SPI_SETCLIENTAREAANIMATION to {original}");
                if (TryRestoreClientAreaAnimation(original))
                {
                    s_clientAreaAnimationToRestore = null;
                    DeleteRecoveryMarker();
                }
            }
            else
            {
                RestoreClientAreaAnimationFromRecoveryMarker();
            }
        }

        public static void RestoreClientAreaAnimationFromRecoveryMarker()
        {
            try
            {
                if (global::System.IO.File.Exists(s_recoveryMarkerPath))
                {
                    bool original = global::System.IO.File.ReadAllText(s_recoveryMarkerPath).Trim() != "0";
                    Log.Warning($"Found OS animations recovery marker from an interrupted run; restoring SPI_SETCLIENTAREAANIMATION to {original}.");
                    if (TryRestoreClientAreaAnimation(original))
                    {
                        DeleteRecoveryMarker();
                    }
                }
            }
            catch (Exception e)
            {
                Log.Warning("Could not process the OS animations recovery marker: " + e.Message);
            }
        }

        private static bool TryRestoreClientAreaAnimation(bool original)
        {
            if (SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(original ? 1 : 0), SPIF_SENDCHANGE))
            {
                return true;
            }

            Log.Warning($"SystemParametersInfo(SPI_SETCLIENTAREAANIMATION, {original}) failed with {Marshal.GetLastWin32Error()}; keeping the recovery marker for a later retry.");
            return false;
        }

        private static void DeleteRecoveryMarker()
        {
            try
            {
                global::System.IO.File.Delete(s_recoveryMarkerPath);
            }
            catch (Exception e)
            {
                Log.Warning("Could not delete the OS animations recovery marker: " + e.Message);
            }
        }

        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
        private static extern bool SystemParametersInfoGet(uint uiAction, uint uiParam, ref int pvParam, uint fWinIni);

        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
        private static extern bool SystemParametersInfoSet(uint uiAction, uint uiParam, IntPtr pvParam, uint fWinIni);
    }
}
