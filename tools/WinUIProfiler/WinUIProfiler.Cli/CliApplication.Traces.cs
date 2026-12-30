// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static partial class CliApplication
{
    // A creation time as live and snapshot capture take it too: a UTC FILETIME, as GetProcessTimes returns.
    private static DateTime ParseCreationTime(string text) =>
        long.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var fileTime) && fileTime > 0 &&
            fileTime <= DateTime.MaxValue.ToFileTimeUtc()
            ? DateTime.FromFileTimeUtc(fileTime) : throw new ArgumentException("--creation-time must be a positive process FILETIME.");

    // The session of the trace's process. The trace's clock frequency is stored before any event, as the app stores it, so
    // the file's times never depend on how long the process ran.
    private static SessionStart TraceSession(Options options, TraceClock? clock) =>
        new(options.ProcessId!.Value, null, options.CreatedUtc, clock?.Frequency ?? OfflineEtlSource.ReadQpcFrequency(options.InputPath),
            null, SessionCoverage.Trace, options.InputPath, options.LauncherProcessId, TraceStartQpc: clock?.StartQpc,
            TraceClockIsQpc: clock?.IsQpc);

    // What the options say about the process's launch. A creation time that can't be placed on the trace's clock still tells
    // which process it is, so it's only a warning.
    private static KnownLaunch TraceLaunch(Options options, TraceClock? clock, TextWriter error)
    {
        var launch = new KnownLaunch(clock, options.CreatedUtc, options.LauncherProcessId);
        if (launch is { CreatedUtc: not null, CreatedQpc: null })
        {
            error.WriteLine("Warning: --creation-time can't be placed on the trace's clock, so the launch isn't timed from it.");
        }

        return launch;
    }
}
