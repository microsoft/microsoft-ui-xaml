// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using Microsoft.Diagnostics.Tracing;

namespace WinUIProfiler.Engine.Ingestion;

// The clock that timed a recorded trace's events, from the trace's header: its frequency, whether it is the performance
// counter (QPC) that every process of the computer reads, and when the recording started, on that clock and in UTC.
// TraceEvent converts the trace's times with the same values. EndUtc is when the recording ended, null when the header
// doesn't say.
public sealed record TraceClock(long Frequency, bool IsQpc, long StartQpc, DateTime StartUtc, DateTime? EndUtc = null)
{
    // The header's clock types (WNODE_HEADER.ClientContext).
    private const int QpcClock = 1;
    private const int SystemTimeClock = 2;

    // Null when the trace can't be read or has no header event. Reads only the trace's first event.
    public static TraceClock? Read(string path)
    {
        try
        {
            TraceClock? clock = null;
            using var source = new ETWTraceEventSource(path);
            source.Kernel.EventTraceHeader += data =>
            {
                // Events timed with the system time have UTC timestamps in 100 ns, whatever frequency the header has.
                var frequency = data.ReservedFlags == SystemTimeClock ? TimeSpan.TicksPerSecond : data.PerfFreq;
                if (frequency > 0)
                {
                    var (started, ended) = (data.StartTime.ToUniversalTime(), data.EndTime.ToUniversalTime());
#pragma warning disable CS0618 // The raw timestamp is the header's start time on the events' clock.
                    clock ??= new(frequency, data.ReservedFlags == QpcClock, data.TimeStampQPC, started, ended > started ? ended : null);
#pragma warning restore CS0618
                }
            };
            // The header is the first event of a trace file.
            source.AllEvents += _ => source.StopProcessing();
            source.Process();
            return clock;
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            Trace.TraceWarning($"Could not read the clock of '{path}': {error.Message}");
            return null;
        }
    }

    // A UTC time on this clock. Null when the clock hadn't started yet.
    public long? ToQpc(DateTime utc)
    {
        var qpc = StartQpc + (Int128)(utc.Ticks - StartUtc.Ticks) * Frequency / TimeSpan.TicksPerSecond;
        return qpc > 0 && qpc <= long.MaxValue ? (long)qpc : null;
    }

    // Milliseconds since the recording started, as TraceEvent has them for the trace's events.
    public double ToMilliseconds(long qpc) => (qpc - StartQpc) * 1000.0 / Frequency;
}
