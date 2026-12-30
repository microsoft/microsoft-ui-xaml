// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Diagnostics.Tracing;
using Microsoft.Diagnostics.Tracing.Parsers;

namespace WinUIProfiler.Engine.Ingestion;

// Whether newer events replaced the oldest ones of a recording that was kept in memory, as WPR does by default. The header
// of its file is like any other's, but Windows writes an event into the file with the time of each processor's last
// replaced event.
internal sealed class ReplacedEvents
{
    // EventTraceGuid (evntrace.h) and the event's type.
    private static readonly Guid EventTrace = new("68fdd900-4a3e-11d1-84f4-0000f80464e3");
    private const int LastReplacedTimes = 82;

    internal ReplacedEvents(ETWTraceEventSource source) =>
        ((ITraceParserServices)source).RegisterEventTemplate(new EmptyTraceData(data => Add(data.EventData()),
            (int)TraceEventID.Illegal, 0, "EventTrace", EventTrace, LastReplacedTimes, "LastReplacedTimes",
            KernelTraceEventParser.ProviderGuid, KernelTraceEventParser.ProviderName));

    internal bool Any { get; private set; }

    // The number of processors in the first 8 bytes, and then the time for each one, 0 when none of its events was replaced.
    private void Add(byte[] data) => Any |= data.Length > sizeof(long) && data.AsSpan(sizeof(long)).ContainsAnyExcept((byte)0);
}
