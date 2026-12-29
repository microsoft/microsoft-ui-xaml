// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json.Serialization;

namespace WinUIProfiler.Contracts;

// Who uses the memory of a ledger: its rows go from a layer (XAML, compositor, Windows...) to a name and then to the code that
// allocated it. They cover the same bytes as the ledger's own rows and sum to the same total at every level.
public sealed record MemoryAttribution(
    [property: JsonRequired] int Version,
    [property: JsonRequired] IReadOnlyList<MemoryLedgerRow> Rows,
    [property: JsonRequired] MemoryCoverage Coverage,
    [property: JsonRequired] IReadOnlyList<MemoryTagTable> TagTables,
    [property: JsonRequired] MemoryHeapStacks HeapStacks,
    [property: JsonRequired] IReadOnlyList<MemoryUnnamed> Unnamed, // the largest parts without a layer or a name, largest first
    [property: JsonRequired] IReadOnlyList<string> MissingSymbols, // modules whose code could only be shown as addresses
    [property: JsonRequired] IReadOnlyList<string> Notes)
{
    public const int CurrentVersion = 1;

    // Kinds of rows below a layer: how the name is known.
    public const string Type = "type";           // the allocated type
    public const string Function = "function";   // the function that allocated it
    public const string CallSite = "callSite";   // only the address of the call: no symbols
    public const string Category = "category";   // what the memory is for, such as heap headers or a DLL's pages
    public const string Inferred = "inferred";   // what it is follows from what points to it, not from a tag or call stack
    public const string NoName = "unnamed";

    // Layers that are not a component.
    public const string SharedLayer = "shared";
    public const string UnknownLayer = "unknown";
}

// Bytes of private working set. LayerBytes + SharedBytes + NoLayerBytes is the total, and so is the sum of the next five.
// Inferred memory counts as NoLayerBytes and UnnamedBytes here, although its row is in a layer; InferredBytes says how much that is.
public sealed record MemoryCoverage(
    [property: JsonRequired] long TotalBytes,
    [property: JsonRequired] long LayerBytes,    // one component uses it
    [property: JsonRequired] long SharedBytes,   // heap headers and free space that several components caused together
    [property: JsonRequired] long NoLayerBytes,
    [property: JsonRequired] long TypeBytes,
    [property: JsonRequired] long FunctionBytes,
    [property: JsonRequired] long CallSiteBytes,
    [property: JsonRequired] long CategoryBytes,
    [property: JsonRequired] long UnnamedBytes,
    long InferredBytes = 0) // the oldest snapshots don't have it
{
    [JsonIgnore]
    public double LayerPercent => Percent(LayerBytes);
    [JsonIgnore]
    public double LayerOrSharedPercent => Percent(LayerBytes + SharedBytes);
    [JsonIgnore]
    public double DetailPercent => Percent(TotalBytes - UnnamedBytes);
    [JsonIgnore]
    public double LayerPercentWithInferred => Percent(LayerBytes + InferredBytes);
    [JsonIgnore]
    public double LayerOrSharedPercentWithInferred => Percent(LayerBytes + SharedBytes + InferredBytes);
    [JsonIgnore]
    public double DetailPercentWithInferred => Percent(TotalBytes - UnnamedBytes + InferredBytes);

    private double Percent(long bytes) => TotalBytes == 0 ? 0 : 100.0 * bytes / TotalBytes;
}

// The allocation tags of one DLL and how well they agree with the memory found.
public sealed record MemoryTagTable(
    [property: JsonRequired] string Module,
    [property: JsonRequired] string Layer,
    [property: JsonRequired] string? Problem,
    [property: JsonRequired] long HeapEntries,
    [property: JsonRequired] long Matched,          // a live block of the same size is at the tag's address
    [property: JsonRequired] long SizeMismatches,   // there is a block, but of another size; the tag is not used
    [property: JsonRequired] long WithoutBlock,
    [property: JsonRequired] long Repeated,         // another tag already named the block
    [property: JsonRequired] long RegionEntries,    // VirtualAlloc and section tags
    [property: JsonRequired] long RegionBytes,      // the resident private bytes they name, never their reserved size
    [property: JsonRequired] long RegionsNotFound,
    [property: JsonRequired] long InnerEntries,     // tags inside memory that is already counted; never added
    [property: JsonRequired] long Dropped,          // nonzero Dropped or Replaced: some allocations have no tag
    [property: JsonRequired] long Replaced,
    [property: JsonRequired] long UntrackedFrees,
    [property: JsonRequired] long SiteOverflows,    // nonzero: some names or call stacks were lost
    [property: JsonRequired] long BusyShards,       // each can hide one allocation that was being recorded
    [property: JsonRequired] long TrackingBytes);   // what the table itself uses

// Call stacks of heap allocations recorded since the process started, for blocks without a tag.
public sealed record MemoryHeapStacks(
    [property: JsonRequired] bool Available,
    [property: JsonRequired] string? Reason,        // why they are missing or incomplete
    [property: JsonRequired] long BlocksMatched,
    [property: JsonRequired] long BlocksWithoutStack,
    [property: JsonRequired] long SizeMismatches,
    [property: JsonRequired] long EventsLost)
{
    // The reasons that starting the app again with call stacks turned on would fix.
    public const string NotTurnedOn = "Recording call stacks was not turned on.";
    public const string StartedEarlier = "Call stacks can be recorded only from the start of the app, and it was already running.";
}

public sealed record MemoryUnnamed(
    [property: JsonRequired] string Layer,
    [property: JsonRequired] string What,
    [property: JsonRequired] string? Where,
    [property: JsonRequired] long Bytes,
    [property: JsonRequired] long Blocks);