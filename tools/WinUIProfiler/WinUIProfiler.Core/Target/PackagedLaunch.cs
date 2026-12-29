// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.Versioning;

namespace WinUIProfiler.Engine.Target;

// Finds the process that shows a packaged app's UI. Windows returns the process it activated, but an app can start its
// executable again and show its UI in that second process, as Notepad does. The first process then exits, or waits until
// the second one has.
[SupportedOSPlatform("windows")]
internal static class PackagedLaunch
{
    private static readonly TimeSpan PollInterval = TimeSpan.FromMilliseconds(100);

    // The activated process, or the second one when WinUI is ready there first or the activated one exits. It is also the
    // activated one when that exits without having started a second one, or WinUI is ready in neither within the limit.
    // Disposes activated unless it returns it.
    public static async Task<Process> FindTargetAsync(Process activated, IReadOnlyList<string> executables,
        Func<Process, bool> isApplication, Func<Process, bool> isReady, TimeSpan limit, CancellationToken token)
    {
        try
        {
            // An exited process no longer gives its name, which the recording of a failed launch needs, unless it was read.
            try
            {
                _ = activated.ProcessName;
            }
            catch (InvalidOperationException)
            {
                // It has already exited, but the second process can still be the target.
            }

            var waited = Stopwatch.StartNew();
            while (!isReady(activated))
            {
                // Read before looking for the second process, which exists by the time the first one has exited.
                var exited = activated.HasExited;
                var started = FindStarted(activated, executables, isApplication);
                if (started is not null && (exited || isReady(started)))
                {
                    activated.Dispose();
                    return started;
                }

                started?.Dispose();
                if (exited || waited.Elapsed >= limit)
                {
                    break;
                }

                await Task.Delay(PollInterval, token).ConfigureAwait(false);
            }

            return activated;
        }
        catch
        {
            activated.Dispose();
            throw;
        }
    }

    // The process of the same application that the activated one started. Null when there is none, or more than one, as
    // nothing says which of them shows the UI.
    private static Process? FindStarted(Process activated, IReadOnlyList<string> executables, Func<Process, bool> isApplication)
    {
        var processes = executables
            .SelectMany(name => Process.GetProcessesByName(Path.GetFileNameWithoutExtension(name)))
            .ToArray();
        var found = processes.Where(IsStarted).ToArray() is [var only] ? only : null;
        foreach (var process in processes.Where(process => process != found))
        {
            process.Dispose();
        }

        return found;

        bool IsStarted(Process process)
        {
            try
            {
                // A process from before the activated one can only have had a parent with the same ID.
                return ProcessParent.Find(process)?.ProcessId == activated.Id &&
                    process.StartTime.ToUniversalTime() >= activated.StartTime.ToUniversalTime() && isApplication(process);
            }
            catch (Exception error) when (error is InvalidOperationException or Win32Exception)
            {
                // It has exited, or is not a packaged application.
                return false;
            }
        }
    }
}
