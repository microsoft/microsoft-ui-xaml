// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Contracts;

namespace WinUIProfiler.Engine.Snapshots;

// One row of a grouping. The children of a row add up to its bytes, and so do the roots to the snapshot's total.
public sealed class SnapshotMemoryItem
{
    public required string Id { get; init; }
    public required string Kind { get; init; } // a kind of MemoryBreakdownRow
    public required string Name { get; init; }
    public required long Bytes { get; init; }
    public long? Count { get; init; }          // null where the snapshot doesn't have it
    public bool Inferred { get; init; }
    public bool Estimated { get; init; }
    internal bool AlwaysListed { get; init; }  // listed whatever its size
    public string? ObjectId { get; init; }
    public string? Address { get; init; }
    public long? Length { get; init; }
    public IReadOnlyList<string> Nearby { get; init; } = [];
    public ulong? TreeNode { get; init; }
    public string? Source { get; init; }
    public IReadOnlyList<SnapshotMemorySection> Sections { get; init; } = []; // what else to say about a row of GPU memory
    public SnapshotMemoryItem? Parent { get; internal set; }
    public IReadOnlyList<SnapshotMemoryItem> Children { get; internal set; } = [];

    public IEnumerable<SnapshotMemoryItem> Descendants()
    {
        var pending = new Stack<SnapshotMemoryItem>([this]);
        while (pending.TryPop(out var item))
        {
            yield return item;
            for (var index = item.Children.Count - 1; index >= 0; index--) pending.Push(item.Children[index]);
        }
    }
}

public sealed class SnapshotMemoryGrouping
{
    public string Id { get; }
    public IReadOnlyList<SnapshotMemoryItem> Roots { get; }

    internal SnapshotMemoryGrouping(string id, IEnumerable<(SnapshotMemoryItem Item, string? ParentId)> rows)
    {
        Id = id;
        var all = rows.ToArray();
        var items = all.ToDictionary(row => row.Item.Id, row => row.Item, StringComparer.Ordinal);
        foreach (var group in all.Where(row => row.ParentId is not null).GroupBy(row => row.ParentId!, StringComparer.Ordinal))
        {
            var parent = items[group.Key];
            parent.Children = Sort(group.Select(row => row.Item));
            foreach (var child in parent.Children) child.Parent = parent;
        }
        Roots = Sort(all.Where(row => row.ParentId is null).Select(row => row.Item));
    }

    public IEnumerable<SnapshotMemoryItem> Rows() => Roots.SelectMany(root => root.Descendants());

    // The largest first; the row for what was too small to list is last.
    private static SnapshotMemoryItem[] Sort(IEnumerable<SnapshotMemoryItem> items) =>
        [.. items.OrderBy(item => item.Kind == MemoryBreakdownRow.SmallerKind).ThenByDescending(item => item.Bytes).ThenBy(item => item.Name, StringComparer.Ordinal)];
}

// One stage of the way from an element to its pixels. Links is empty when the snapshot has no link to that stage.
public sealed record SnapshotMemoryChainStage(string Stage, IReadOnlyList<SnapshotMemoryChainItem> Items)
{
    public const string Element = "element";
    public const string Visual = "visual";
    public const string Surface = "surface";
    public const string Atlas = "atlas";
    public const string Texture = "texture";

    // The stage of a kind of object, or null when it isn't on the way.
    internal static string? Of(string? kind) => kind switch
    {
        "xamlSurface" => Surface,
        Element or Visual or Surface or Atlas or Texture => kind,
        _ => null
    };
}

public sealed record SnapshotMemoryChainItem(string Id, string Label, string? Detail);

// The memory of one snapshot as the screen and the command line show it.
public sealed partial class SnapshotMemoryData
{
    public MemoryLedger? Ledger { get; }
    public string? Missing { get; }          // why there is nothing to show, or null
    public IReadOnlyList<string> Notes { get; } // what is incomplete, the most important first
    public IReadOnlyList<SnapshotMemoryGrouping> Groupings { get; }
    private readonly Dictionary<string, MemoryBreakdownObject> objects;
    private readonly Dictionary<ulong, MemoryBreakdownObject> elements;

    public long TotalBytes => Gpu is null ? Ledger?.TotalBytes ?? 0 : GpuRowBytes; // of the rows
    public long PrivateWorkingSetBytes => PrivateWorkingSet(Ledger?.CounterBefore, TotalBytes);
    // What Windows reports. The rows' total takes its place when there is no counter.
    public static long PrivateWorkingSet(long? counter, long total) => counter ?? total;
    public MemoryCoverage? Coverage => Ledger?.Attribution?.Coverage;
    // Neither in a layer nor inferred to be. Null when the snapshot doesn't say who uses the memory.
    public long? UnknownBytes => Coverage is { } coverage ? coverage.NoLayerBytes - coverage.InferredBytes : null;

    // Why heap blocks without a tag are Unknown, or null when call stacks were recorded.
    public string? NoStacksReason => Ledger?.Attribution?.HeapStacks is { Available: false } stacks ? stacks.Reason ?? "Call stacks were not recorded." : null;
    // Whether starting the app again with call stacks turned on would name those blocks.
    public bool StacksWereOff => NoStacksReason is MemoryHeapStacks.NotTurnedOn or MemoryHeapStacks.StartedEarlier;

    // A first snapshot's memory is measured before its elements are read, which right after launch can miss most of what they use.
    public string? EarlyWarning => Missing is null && Ledger is { Phase: MemoryLedger.BeforeInjection, ProcessAgeMs: < StartingMs } ledger
        ? string.Create(CultureInfo.InvariantCulture, $"Measured {ledger.ProcessAgeMs / 1000.0:0.0} s after the app started and before its elements were read, so memory it used later is missing. Take another snapshot to see it.") : null;
    private const long StartingMs = 10_000;

    public SnapshotMemoryData(MemoryLedger? ledger)
    {
        Ledger = ledger;
        Missing = ledger is null ? MemoryLedger.NotCaptured
            : ledger.Status == MemoryLedger.Failed ? $"Memory could not be measured: {ledger.Reason}" : null;
        objects = (ledger?.Breakdown?.Objects ?? []).ToDictionary(item => item.Id, StringComparer.Ordinal);
        elements = objects.Values.Where(item => item.TreeNode is not null).GroupBy(item => item.TreeNode!.Value)
            .ToDictionary(group => group.Key, group => group.First());
        Notes = ledger is null || Missing is not null ? [] : EarlyWarning is { } early ? [early, .. FindNotes(ledger)] : FindNotes(ledger);
        Groupings = ledger is null || Missing is not null ? [] : FindGroupings(ledger);
    }

    public SnapshotMemoryGrouping? Grouping(string id) => Groupings.FirstOrDefault(grouping => grouping.Id == id);
    public MemoryBreakdownObject? Object(string? id) => id is null ? null : objects.GetValueOrDefault(id);
    // Null when XAML didn't report the element's memory, or when it is too small to be listed.
    public MemoryBreakdownObject? Element(ulong treeNode) => elements.GetValueOrDefault(treeNode);

    // The row that shows an element of the tree snapshot with everything below it.
    public (SnapshotMemoryGrouping Grouping, SnapshotMemoryItem Item)? FindElement(ulong treeNode)
    {
        if (Grouping(MemoryBreakdown.Element) is not { } grouping) return null;
        return grouping.Rows().FirstOrDefault(row => row.TreeNode == treeNode && row.Kind == MemoryBreakdownRow.ElementKind) is { } item
            ? (grouping, item) : null;
    }

    // The links from an object towards the screen. An object that isn't an element starts with the elements that use it.
    public static IReadOnlyList<SnapshotMemoryChainStage> Chain(MemoryBreakdownObject item)
    {
        SnapshotMemoryChainItem Self() => new(item.Id, Label(item), null);
        // A XAML surface leads to a surface of the compositor, so the object can share its stage with others.
        SnapshotMemoryChainStage Stage(string stage) => new(stage, [.. (SnapshotMemoryChainStage.Of(item.Kind) == stage ? [Self()] : Array.Empty<SnapshotMemoryChainItem>())
            .Concat(item.Links.Where(link => SnapshotMemoryChainStage.Of(link.ToKind) == stage).Select(link => new SnapshotMemoryChainItem(link.To, link.ToLabel, link.Detail)))
            .Concat(From(stage)).DistinctBy(found => found.Id)]);
        IEnumerable<SnapshotMemoryChainItem> From(string stage) => item.Links.Where(link => SnapshotMemoryChainStage.Of(link.FromKind) == stage)
            .Select(link => new SnapshotMemoryChainItem(link.From, link.FromLabel, null));
        return
        [
            new(SnapshotMemoryChainStage.Element, item.Kind == SnapshotMemoryChainStage.Element ? [Self()]
                : [.. item.Users.Select(user => new SnapshotMemoryChainItem(user.Id, Label(user.TypeName ?? "Element", user.Name), null))
                    .Concat(From(SnapshotMemoryChainStage.Element)).DistinctBy(found => found.Id)]),
            Stage(SnapshotMemoryChainStage.Visual),
            Stage(SnapshotMemoryChainStage.Surface),
            Stage(SnapshotMemoryChainStage.Atlas),
            Stage(SnapshotMemoryChainStage.Texture)
        ];
    }

    public static string Label(MemoryBreakdownObject item) => Label(item.TypeName ?? MemoryObjectKinds.Label(item.Kind), item.Name);
    private static string Label(string type, string? name) => name is null ? type : $"{type} \"{name}\"";

    private static SnapshotMemoryGrouping[] FindGroupings(MemoryLedger ledger)
    {
        var region = new SnapshotMemoryGrouping(MemoryBreakdown.Region, [.. Convert(ledger.Rows, layers: false), .. UnknownRanges(ledger)]);
        if (ledger.Breakdown is { } breakdown)
        {
            return [.. breakdown.Groupings.Select(grouping => new SnapshotMemoryGrouping(grouping.Id, grouping.Rows.Select(row => (new SnapshotMemoryItem
            {
                Id = row.Id, Kind = row.Kind, Name = row.Name, Bytes = row.Bytes, Count = row.Count, Inferred = row.Inferred, ObjectId = row.ObjectId,
                Address = row.Address, Length = row.Length, Nearby = row.Nearby ?? [], TreeNode = row.TreeNode, Source = row.Source
            }, row.ParentId)))), region];
        }

        // Saved before the groupings existed.
        return ledger.Attribution is { } attribution ? [new(MemoryBreakdown.Layer, Convert(attribution.Rows, layers: true)), region] : [region];
    }

    // The ranges below the row for heap memory that couldn't be read. The ledger keeps them in a list of their own.
    private static IEnumerable<(SnapshotMemoryItem Item, string? ParentId)> UnknownRanges(MemoryLedger ledger)
    {
        if (ledger.Rows.Where(row => row is { Kind: "unknown", ParentId: null }).ToArray() is not [{ Id: var parent }]) yield break;
        for (var index = 0; index < ledger.UnknownRanges.Count; index++)
        {
            var range = ledger.UnknownRanges[index];
            yield return (new() { Id = $"{parent}/{index}", Kind = MemoryBreakdownRow.RangeKind, Name = $"Memory at {range.Address}", Bytes = range.Bytes,
                Address = range.Address, Length = range.Length }, parent);
        }

        if (ledger.OmittedUnknownBytes > 0)
            yield return (new() { Id = $"{parent}/smaller", Kind = MemoryBreakdownRow.SmallerKind, Bytes = ledger.OmittedUnknownBytes,
                Name = string.Create(CultureInfo.InvariantCulture, $"Smaller items ({ledger.OmittedUnknownRanges:N0})") }, parent);
    }

    private static IEnumerable<(SnapshotMemoryItem Item, string? ParentId)> Convert(IReadOnlyList<MemoryLedgerRow> rows, bool layers) =>
        rows.Select(row => (new SnapshotMemoryItem
        {
            Id = row.Id,
            Kind = row.ParentId is null ? layers ? MemoryBreakdownRow.LayerKind : MemoryBreakdownRow.GroupKind
                : row.Id.EndsWith("/smaller", StringComparison.Ordinal) ? MemoryBreakdownRow.SmallerKind : MemoryBreakdownRow.NameKind,
            Name = row.Name, Bytes = row.Bytes, Inferred = row.Kind == MemoryAttribution.Inferred,
            Estimated = row.Heuristic && row.Kind != MemoryAttribution.Inferred,
            AlwaysListed = row is { Kind: MemoryAttribution.NoName, Level: "type" }
        }, row.ParentId));

    private static string[] FindNotes(MemoryLedger ledger)
    {
        static string Count(long value) => value.ToString("N0", CultureInfo.InvariantCulture);
        var notes = new List<string>();
        if (ledger.Status == MemoryLedger.Partial) notes.Add($"Incomplete: {ledger.Reason ?? "some memory could not be read."}");
        else if (ledger.Reason is { } reason) notes.Add(reason);
        if (ledger.HeapDetail != MemoryLedger.Available) notes.Add($"Heap detail is unavailable: {ledger.HeapDetailReason}");
        if (ledger.CounterBefore is { } counter && counter > ledger.VisibleBytes)
            notes.Add($"Windows counts {Count((counter - ledger.VisibleBytes) / 1024)} KB more than the pages found in the process. They are a row of their own when grouped by kind of memory.");
        if (ledger.Attribution is { } attribution)
        {
            if (!attribution.HeapStacks.Available) notes.Add($"No call stacks: {attribution.HeapStacks.Reason}");
            else if (attribution.HeapStacks.Reason is { } stacks) notes.Add($"Call stacks: {stacks}");
            if (attribution.HeapStacks.EventsLost > 0) notes.Add($"{Count(attribution.HeapStacks.EventsLost)} heap events were lost, so some call stacks are missing.");
            foreach (var table in attribution.TagTables)
            {
                var lost = table.Dropped + table.Replaced + table.SiteOverflows;
                if (table.Problem is { } problem) notes.Add($"Tags of {table.Module}: {problem}");
                if (lost > 0) notes.Add($"Tags of {table.Module} may be missing: {Count(lost)} could not be recorded.");
            }
            notes.AddRange(attribution.Notes);
            if (attribution.MissingSymbols.Count > 0)
                notes.Add($"No symbols for {string.Join(", ", attribution.MissingSymbols.Select(Path.GetFileName))}; their code is shown as addresses.");
        }
        if (ledger.Objects is { } map)
        {
            if (map.Status != MemoryObjectMap.Complete) notes.Add("The objects were not read completely, so more can be missing.");
            notes.AddRange(map.Notes);
        }
        if (ledger.Breakdown is { } breakdown) notes.AddRange(breakdown.Notes);
        else if (ledger.Detail == MemoryLedger.SummaryDetail) notes.Add("This snapshot has no objects to open: they were left out because the snapshot would have been too large.");
        else notes.Add("This snapshot has no objects to open: it was saved by an older profiler, or grouping its memory failed.");
        notes.AddRange(ledger.Notes);
        return [.. notes.Distinct(StringComparer.Ordinal)];
    }
}
