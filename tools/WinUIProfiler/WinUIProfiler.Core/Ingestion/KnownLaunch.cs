// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Ingestion;

// What the caller knows about the launch of the process it reads from a trace. CreatedUtc is when the process was
// created, as Windows reports it (GetProcessTimes): it places the creation in a trace without the kernel's event for it,
// and tells the process from others that had its ID. LauncherProcessId is the process that asked Windows to launch it.
// The kernel's event names the parent process instead, which can be another one: Windows can start a packaged app from a
// process of its own.
public sealed record KnownLaunch(TraceClock? Clock, DateTime? CreatedUtc, int? LauncherProcessId)
{
    // How far apart the creation time and the trace's event for the same creation can be, in milliseconds. Usually it's
    // well under one, but the computer's clock can be adjusted between them.
    internal const double ToleranceMilliseconds = 1_000;

    // The creation on the trace's clock. Null when the time isn't known, or isn't on that clock: it's from before the
    // computer started or from after the trace, as when the computer's clock was changed between the two.
    public long? CreatedQpc => CreatedUtc is { } created && !(created > Clock?.EndUtc) ? Clock?.ToQpc(created) : null;

    // The creation time in milliseconds from the trace's start: negative for a process that was running already.
    internal double? CreatedMilliseconds => Clock is not null && CreatedUtc is { } created ? ToMilliseconds(created.ToFileTimeUtc()) : null;

    // A UTC FILETIME in milliseconds from the trace's start.
    internal double ToMilliseconds(long fileTime) =>
        Clock is null ? 0 : (fileTime - Clock.StartUtc.ToFileTimeUtc()) / (double)TimeSpan.TicksPerMillisecond;
}
