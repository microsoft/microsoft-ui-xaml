// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Storage;

// A part of a recording, in milliseconds from its start as its events are timed. Both ends belong to it, a null one is
// open, and times before the recording's start are negative.
public readonly record struct SessionTimeRange(double? FromMilliseconds = null, double? ToMilliseconds = null)
{
    public bool IsWhole => FromMilliseconds is null && ToMilliseconds is null;

    // The first and last tick of the events' clock in the range. An event's own milliseconds find the event again, although
    // converting them back can miss its tick by a rounding error.
    internal (long First, long Last) ToQpc(long startQpc, long frequency)
    {
        const double roundingError = 0.01;
        return (FromMilliseconds is { } from ? Qpc(Math.Ceiling(Ticks(from) - roundingError)) : long.MinValue,
            ToMilliseconds is { } to ? Qpc(Math.Floor(Ticks(to) + roundingError)) : long.MaxValue);

        double Ticks(double milliseconds) => milliseconds * frequency / 1000.0;

        long Qpc(double ticks) => startQpc + (long)Math.Clamp(ticks, -1e18, 1e18);
    }
}
