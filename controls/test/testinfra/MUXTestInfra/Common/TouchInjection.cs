// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

using WEX.Logging.Interop;

using MitaLog = Microsoft.Windows.Apps.Test.Foundation.Utilities.Log;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common
{
    // Runs a MITA touch gesture, and retries it when Windows rejects one of its frames with ERROR_INVALID_PARAMETER
    // (bug 65248069). MITA schedules each frame at a fixed offset from the start of the gesture, so when the test
    // process falls about 100 ms behind (for example while the machine is busy starting processes), MITA injects all
    // the overdue frames back-to-back, and Windows rejects one partway through that burst. Every failed attempt is
    // logged with the frames MITA injected and some machine state.
    //
    // A tap is also behind each time it hits the element that was tapped last: MITA first waits 550 ms on the same clock,
    // so that the two taps don't become a double tap. The app gets the input of a rejected attempt too, so a tap that is
    // retried counts twice. That's why Run holds back the overdue frames of a tap, so that they leave at MITA's own pace.
    public static class TouchInjection
    {
        private const int ErrorInvalidParameter = 87;
        private const int MaxAttempts = 3;
        private const int FrameIntervalMs = 10; // between two frames of MITA
        private const int SM_CXSCREEN = 0;
        private const int SM_CYSCREEN = 1;

        public static void Run(string gesture, Action inject)
        {
            for (int attempt = 1; ; attempt++)
            {
                try
                {
                    RunAttempt(gesture, inject, attempt);
                    return;
                }
                catch (Win32Exception e) when (e.NativeErrorCode == ErrorInvalidParameter && attempt < MaxAttempts)
                {
                    Log.Warning($"Windows rejected a touch frame during {gesture}, so the gesture is being retried (attempt {attempt + 1} of {MaxAttempts}). See bug 65248069.");
                    Thread.Sleep(200);
                }
            }
        }

        private static void RunAttempt(string gesture, Action inject, int attempt)
        {
            // MITA's log hook is process-wide, so other threads (for example UI Automation event callbacks) can log
            // through it while the gesture runs.
            var frames = new ConcurrentQueue<string>();
            int gestureThread = Environment.CurrentManagedThreadId;
            double nextFrameMs = 0;
            var clock = Stopwatch.StartNew();
            DateTime startTime = DateTime.Now;
            string screenAtStart = DescribeScreen();
            IntPtr foregroundAtStart = GetForegroundWindow();

            Action<string, object[]> previousOut = MitaLog.OutImplementation;
            MitaLog.OutImplementation = (format, args) =>
            {
                previousOut?.Invoke(format, args);

                // MITA logs each frame right before it injects it, so a frame leaves when this returns.
                string message = Format(format, args);
                bool isTapFrame = gesture == "Tap" && Environment.CurrentManagedThreadId == gestureThread && message.StartsWith("Inject Pointer: ", StringComparison.Ordinal);
                while (isTapFrame && clock.Elapsed.TotalMilliseconds < nextFrameMs)
                {
                    Thread.Sleep(1);
                }
                frames.Enqueue($"+{clock.Elapsed.TotalMilliseconds:F1} ms: {message}");
                if (isTapFrame)
                {
                    nextFrameMs = clock.Elapsed.TotalMilliseconds + FrameIntervalMs;
                }
            };

            try
            {
                inject();
            }
            catch (Win32Exception e)
            {
                LogFailure(gesture, attempt, e, clock.Elapsed, frames.ToArray(), startTime, screenAtStart, foregroundAtStart);
                throw;
            }
            finally
            {
                MitaLog.OutImplementation = previousOut;
            }
        }

        private static void LogFailure(string gesture, int attempt, Win32Exception e, TimeSpan elapsed, string[] frames,
            DateTime startTime, string screenAtStart, IntPtr foregroundAtStart)
        {
            try
            {
                var report = new StringBuilder();
                report.AppendLine($"Touch injection failed {elapsed.TotalMilliseconds:F0} ms into {gesture} (attempt {attempt} of {MaxAttempts}): Win32 error {e.NativeErrorCode} ({e.Message}). Diagnostics for bug 65248069:");
                report.AppendLine("Frames MITA injected, timed from the start of the gesture:");
                foreach (string frame in frames)
                {
                    report.AppendLine("  " + frame);
                }
                report.AppendLine($"Screen: {screenAtStart} at the start, {DescribeScreen()} at the failure.");
                report.AppendLine($"Foreground window: {DescribeWindow(foregroundAtStart)} at the start, {DescribeWindow(GetForegroundWindow())} at the failure.");
                report.AppendLine("Processes started from 5 s before the gesture until the failure, timed from the start of the gesture:");
                foreach (var started in GetProcessesStartedSince(startTime.AddSeconds(-5)))
                {
                    report.AppendLine($"  {(started.Start - startTime).TotalMilliseconds:+0;-0} ms: {started.Name} ({started.Id})");
                }
                var textInputHosts = GetProcessesStartedSince(DateTime.MinValue).Where(p => p.Name == "TextInputHost").ToList();
                report.AppendLine(textInputHosts.Count == 0
                    ? "TextInputHost isn't running."
                    : "TextInputHost started " + string.Join(", ", textInputHosts.Select(p => $"{(p.Start - startTime).TotalMilliseconds:+0;-0} ms from the start of the gesture ({p.Id})")) + ".");
                Log.Comment(report.ToString());
            }
            catch (Exception diagnosticsException)
            {
                Log.Comment($"Couldn't collect touch injection diagnostics: {diagnosticsException.Message}");
            }
        }

        private static List<(string Name, int Id, DateTime Start)> GetProcessesStartedSince(DateTime since)
        {
            var started = new List<(string Name, int Id, DateTime Start)>();
            foreach (Process process in Process.GetProcesses())
            {
                using (process)
                {
                    try
                    {
                        if (process.StartTime >= since)
                        {
                            started.Add((process.ProcessName, process.Id, process.StartTime));
                        }
                    }
                    catch (Exception)
                    {
                        // Protected and exiting processes don't expose a start time.
                    }
                }
            }
            return started.OrderBy(p => p.Start).ToList();
        }

        // This runs inside MITA's logging, on whichever thread logged, so it must never throw.
        private static string Format(string format, object[] args)
        {
            try
            {
                return args == null || args.Length == 0 ? format : string.Format(format, args);
            }
            catch (Exception)
            {
                return format;
            }
        }

        private static string DescribeScreen()
        {
            return $"{GetSystemMetrics(SM_CXSCREEN)}x{GetSystemMetrics(SM_CYSCREEN)} at {GetDpiForSystem()} DPI";
        }

        private static string DescribeWindow(IntPtr window)
        {
            if (window == IntPtr.Zero)
            {
                return "none";
            }

            var className = new StringBuilder(256);
            GetClassName(window, className, className.Capacity);
            GetWindowThreadProcessId(window, out uint processId);
            string processName;
            try
            {
                using (Process process = Process.GetProcessById((int)processId))
                {
                    processName = process.ProcessName;
                }
            }
            catch (Exception)
            {
                processName = "an exited process";
            }
            return $"0x{window.ToInt64():x} ({className}) in {processName} ({processId})";
        }

        [DllImport("user32.dll")]
        private static extern int GetSystemMetrics(int index);

        [DllImport("user32.dll")]
        private static extern uint GetDpiForSystem();

        [DllImport("user32.dll")]
        private static extern IntPtr GetForegroundWindow();

        [DllImport("user32.dll")]
        private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetClassName(IntPtr window, StringBuilder className, int maxCount);
    }
}
