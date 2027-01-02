// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Contracts;

namespace WinUIProfiler.Engine.Snapshots;

// One row of two snapshots of the same process. The bytes of a side where it is missing are 0. UnlistedBytes is more than 0 when it
// can be there after all, among the rows that were too small to list: then it had at most that many bytes.
public sealed class SnapshotMemoryChange
{
    public required string Kind { get; init; }
    public required string Name { get; init; }
    public SnapshotMemoryItem? Before { get; init; }
    public SnapshotMemoryItem? After { get; init; }
    public required long BeforeBytes { get; init; }
    public required long AfterBytes { get; init; }
    public long? BeforeCount { get; init; }
    public long? AfterCount { get; init; }
    public long UnlistedBytes { get; init; }
    public long ChangeBytes => AfterBytes - BeforeBytes;
    public long? ChangeCount => AfterCount - BeforeCount;
    public bool HasChildren => LazyChildren is not null;
    public IReadOnlyList<SnapshotMemoryChange> Children => LazyChildren?.Value ?? [];
    internal Lazy<IReadOnlyList<SnapshotMemoryChange>>? LazyChildren { get; init; }
}

// Compares the groupings that both snapshots have. At every level the changes add up to the change of the row above. Objects and
// addresses are only comparable within one run of the process, which SnapshotDiffData checks.
public sealed class SnapshotMemoryComparison
{
    private readonly record struct Key(string Kind, string Name, string? Id);
    public SnapshotMemoryData Before { get; }
    public SnapshotMemoryData After { get; }
    public string? Missing { get; } // why they can't be compared, or null
    public IReadOnlyList<string> Groupings { get; }
    private readonly SnapshotTreeData beforeTree;
    private readonly SnapshotTreeData afterTree;

    internal SnapshotMemoryComparison(SnapshotViewerData before, SnapshotViewerData after) : this(before, before.Memory, after, after.Memory) { }

    // The memory of each side is its private working set, or the GPU memory of both.
    public SnapshotMemoryComparison(SnapshotViewerData before, SnapshotMemoryData beforeMemory, SnapshotViewerData after, SnapshotMemoryData afterMemory)
    {
        Before = beforeMemory;
        After = afterMemory;
        beforeTree = before.Xaml;
        afterTree = after.Xaml;
        Missing = Before.Missing is { } earlier ? $"First snapshot: {earlier}" : After.Missing is { } later ? $"Second snapshot: {later}" : null;
        Groupings = Missing is not null ? [] : [.. Before.Groupings.Select(grouping => grouping.Id).Where(id => After.Grouping(id) is not null)];
    }

    public long ChangeBytes => After.TotalBytes - Before.TotalBytes;

    // Largest change first.
    public IReadOnlyList<SnapshotMemoryChange> Compare(string grouping)
    {
        if (!Groupings.Contains(grouping)) throw new ArgumentException($"The snapshots can't be compared by {grouping}.", nameof(grouping));
        var before = Before.Grouping(grouping)!;
        var after = After.Grouping(grouping)!;
        // Rows were kept by size, address ranges apart from the others, so one that isn't listed is at most as large as the smallest that is.
        // The kinds of memory, and the layers of a snapshot without a breakdown, have a limit for each parent instead: then this is null.
        static (long Range, long Other)? Smallest(SnapshotMemoryData data, SnapshotMemoryGrouping rows)
        {
            if (rows.Id == MemoryBreakdown.Region || data.Ledger?.Breakdown is null) return null;
            long Of(bool range) => rows.Rows().Where(row => row.Kind != MemoryBreakdownRow.SmallerKind && row.Kind == MemoryBreakdownRow.RangeKind == range)
                .Select(row => row.Bytes).DefaultIfEmpty(0).Min();
            return (Of(true), Of(false));
        }

        return Compare(before.Roots, after.Roots, Smallest(Before, before), Smallest(After, after));
    }

    private IReadOnlyList<SnapshotMemoryChange> Compare(IReadOnlyList<SnapshotMemoryItem> before, IReadOnlyList<SnapshotMemoryItem> after,
        (long Range, long Other)? smallestBefore, (long Range, long Other)? smallestAfter)
    {
        const string Smaller = MemoryBreakdownRow.SmallerKind;
        // What a row that is missing on that side can still have there.
        static long Unlisted(long smallerBytes, (long Range, long Other) smallest, string kind) =>
            Math.Min(smallerBytes, kind == MemoryBreakdownRow.RangeKind ? smallest.Range : smallest.Other);
        static (long Range, long Other) SmallestOf(IEnumerable<SnapshotMemoryItem> rows)
        {
            var bytes = rows.Where(row => row.Kind != Smaller && !row.AlwaysListed).Select(row => row.Bytes).DefaultIfEmpty(0).Min();
            return (bytes, bytes);
        }

        var (leastBefore, leastAfter) = (smallestBefore ?? SmallestOf(before), smallestAfter ?? SmallestOf(after));
        var (smallerBytesBefore, smallerBytesAfter) = (before.Where(row => row.Kind == Smaller).Sum(row => row.Bytes), after.Where(row => row.Kind == Smaller).Sum(row => row.Bytes));
        var left = before.Where(row => row.Kind != Smaller).GroupBy(row => KeyOf(row, beforeTree, Before)).ToDictionary(group => group.Key, group => group.ToArray());
        var right = after.Where(row => row.Kind != Smaller).GroupBy(row => KeyOf(row, afterTree, After)).ToDictionary(group => group.Key, group => group.ToArray());
        var smallerBefore = before.Where(row => row.Kind == Smaller).ToList();
        var smallerAfter = after.Where(row => row.Kind == Smaller).ToList();
        var changes = new List<SnapshotMemoryChange>();
        foreach (var key in left.Keys.Union(right.Keys))
        {
            var (old, now) = (left.GetValueOrDefault(key) ?? [], right.GetValueOrDefault(key) ?? []);
            var unlisted = old.Length == 0 ? Unlisted(smallerBytesBefore, leastBefore, key.Kind)
                : now.Length == 0 ? Unlisted(smallerBytesAfter, leastAfter, key.Kind) : 0;
            if (unlisted > 0 && old.Sum(row => row.Bytes) + now.Sum(row => row.Bytes) <= unlisted)
            {
                // It can have the same size on the side that doesn't list it, so it says nothing by itself.
                smallerBefore.AddRange(old);
                smallerAfter.AddRange(now);
                continue;
            }

            var split = old.Concat(now).Any(row => row.Children.Count > 0);
            var (oldChildren, newChildren) = split ? (Children(old), Children(now)) : ([], []);
            changes.Add(Create(key.Kind, now.Concat(old).First().Name, old, now, unlisted,
                split ? new(() => Compare(oldChildren, newChildren, smallestBefore, smallestAfter)) : null));
        }

        if (smallerBefore.Count + smallerAfter.Count > 0)
            changes.Add(Create(Smaller, "Smaller items", smallerBefore, smallerAfter, 0, null));
        return [.. changes.OrderByDescending(change => Math.Abs(change.ChangeBytes)).ThenByDescending(change => change.AfterBytes)
            .ThenBy(change => change.Name, StringComparer.Ordinal)];

        // A row that is only split up in the other snapshot still has to add up here.
        static SnapshotMemoryItem[] Children(SnapshotMemoryItem[] rows) => [.. rows.SelectMany(row => row.Children.Count > 0 ? row.Children :
            [new() { Id = row.Id, Kind = MemoryBreakdownRow.GroupKind, Name = "No location", Bytes = row.Bytes, Count = row.Count, Inferred = row.Inferred }])];
    }

    private static SnapshotMemoryChange Create(string kind, string name, IReadOnlyList<SnapshotMemoryItem> before, IReadOnlyList<SnapshotMemoryItem> after,
        long unlisted, Lazy<IReadOnlyList<SnapshotMemoryChange>>? children)
    {
        static long? Count(IReadOnlyList<SnapshotMemoryItem> rows) => rows.Any(row => row.Count is null) ? null : rows.Sum(row => row.Count!.Value);
        return new()
        {
            Kind = kind, Name = name, Before = before.Count == 1 ? before[0] : null, After = after.Count == 1 ? after[0] : null,
            BeforeBytes = before.Sum(row => row.Bytes), AfterBytes = after.Sum(row => row.Bytes), BeforeCount = Count(before), AfterCount = Count(after),
            UnlistedBytes = unlisted, LazyChildren = children
        };
    }

    // Node IDs are local to a snapshot, so elements are matched by address and type, as in the comparison of the trees.
    private const string UnknownKind = "unknown"; // its DLL didn't describe the object

    private Key KeyOf(SnapshotMemoryItem row, SnapshotTreeData tree, SnapshotMemoryData data)
    {
        if (row.TreeNode is { } id && tree.Nodes.TryGetValue(id, out var node)) return new(row.Kind, node.Type, node.ObjectAddress);
        if (row.ObjectId is not { } known) return new(row.Kind, row.Name, row.Address);
        // An object's name can change while it lives, for example when its type becomes known. With another kind or type it is a new
        // object at the same address.
        var reused = Before.Object(known) is { } old && After.Object(known) is { } now &&
            (old.Kind != now.Kind && old.Kind != UnknownKind && now.Kind != UnknownKind || old.TypeName is not null && now.TypeName is not null && old.TypeName != now.TypeName);
        return new(row.Kind, reused && data.Object(known) is { } item ? $"{item.Kind} {item.TypeName}" : "", known);
    }
}
