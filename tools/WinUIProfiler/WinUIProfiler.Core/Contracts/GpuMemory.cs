// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Contracts;

// The GPU memory Windows charged the process for at a snapshot. It is read from the session, because the events that tell it
// arrive after the snapshot is saved. It is never added to the private working set: some of it can be in both.
public sealed record GpuMemory(
    string? Missing, // why there is nothing to show, or null
    IReadOnlyList<GpuAdapterUsage> Usage,
    IReadOnlyList<GpuAllocation> Allocations)
{
    public bool Trimmed { get; init; }       // the session no longer has its first events
    public bool StillArriving { get; init; } // the recording has no events yet from after the snapshot
    public long LostEvents { get; init; }

    public const string NotRecorded = "This session has no GPU memory. Either the app used none, or the session was recorded with an earlier version of the profiler. If the app draws with WARP, the software renderer, its textures are in the CPU memory.";
    public const string NoSession = "GPU memory is read from the session that the snapshot was taken in, and that session file was not found.";
    public const string NoUsage = "Windows charged the app for no GPU memory at this snapshot. If the app draws with WARP, the software renderer, its textures are in the CPU memory.";
}

// SegmentGroup is 0 for local memory, which is all there is on an integrated GPU, and 1 for memory of the system that a discrete GPU uses.
public sealed record GpuAdapterUsage(string Adapter, long PhysicalAdapter, long SegmentGroup, long Bytes);

// One allocation that a Direct3D device of the process made resident. CpuResidentBytes is the part that is known to be in the
// private working set too.
public sealed record GpuAllocation(long Id, string Handle, string Adapter, string? GlobalAllocation, long? Bytes, long? Flags, ulong? Address,
    bool HasResource, long? ResourceId, string? ResourceKind, string? ResourceHandle, string? Descriptor, bool OtherDevice, long CpuResidentBytes);
