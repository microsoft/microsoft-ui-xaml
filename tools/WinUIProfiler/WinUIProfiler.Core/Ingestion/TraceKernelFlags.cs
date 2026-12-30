// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Diagnostics.Tracing;

namespace WinUIProfiler.Engine.Ingestion;

// What the kernel was asked to record in a trace, so that a trace without an event of a kind can be told from one that
// didn't record that kind. The kernel writes its event flags into the trace when they change and when the recording
// ends. Some of these events have no flags, as before the kernel's events were turned on, so all of them count. A trace
// without the kernel's events has none.
internal sealed class TraceKernelFlags
{
    // EVENT_TRACE_FLAG_IMAGE_LOAD and EVENT_TRACE_FLAG_MEMORY_HARD_FAULTS (evntrace.h). The first group mask holds these
    // flags.
    private const int Images = 0x4;
    private const int HardFaults = 0x2000;

    private int flags;

    internal TraceKernelFlags(ETWTraceEventSource source)
    {
        source.Kernel.EventTraceExtension += data => Add(data.GroupMask1);
        source.Kernel.EventTraceEndExtension += data => Add(data.GroupMask1);
    }

    // Reads only what Add gives it.
    internal TraceKernelFlags()
    {
    }

    internal bool ImagesRecorded => (flags & Images) != 0;

    internal bool HardFaultsRecorded => (flags & HardFaults) != 0;

    internal void Add(int groupMask1) => flags |= groupMask1;
}
