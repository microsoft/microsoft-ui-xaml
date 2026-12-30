// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Engine.Processing;

// How many composition objects of one kind existed when a snapshot was taken: those created by then and not released, as far
// as they were recorded. Null when the recording doesn't tell. Name is WinUI's name of the kind, null when it isn't known.
// NativeTypes are its type numbers in the native events; one is null when the events don't have it.
public sealed record SnapshotCompositionRow(string? Name, IReadOnlyList<long?> NativeTypes, long? Before, long? After)
{
    public long? Delta => After - Before;
}

// Counts the native objects. WinUI's own events only say when it creates one, not when that is released.
public sealed class SnapshotCompositionComparison
{
    public IReadOnlyList<SnapshotCompositionRow> Rows { get; }

    public SnapshotCompositionComparison(SnapshotCompositionCapture? before, SnapshotCompositionCapture after)
    {
        ArgumentNullException.ThrowIfNull(after);
        var names = Names([.. new[] { before?.Recording, after.Recording }.OfType<CompositionRecording>()]);
        (string? Name, long? Type) Kind(long? type) =>
            type is { } number && names.TryGetValue(number, out var name) ? (name, null) : (null, type);
        Rows = Existing(before).Select(type => (Type: type, IsAfter: false))
            .Concat(Existing(after).Select(type => (Type: type, IsAfter: true)))
            .GroupBy(item => Kind(item.Type))
            .Select(kind => new SnapshotCompositionRow(kind.Key.Name, [.. kind.Select(item => item.Type).Distinct().Order()],
                before is { Available: true } ? kind.Count(item => !item.IsAfter) : null,
                after.Available ? kind.Count(item => item.IsAfter) : null))
            .OrderByDescending(row => row.After).ThenByDescending(row => row.Before)
            .ThenBy(row => row.Name is null).ThenBy(row => row.Name, StringComparer.Ordinal).ThenBy(row => row.NativeTypes[0])
            .ToArray();
    }

    // The types of the objects that had no end by the snapshot: a release, or another object at the same address.
    private static IEnumerable<long?> Existing(SnapshotCompositionCapture? capture) =>
        (capture?.Recording?.NativeLifetimes ?? []).Where(lifetime => lifetime.BoundQpc is null)
            .Select(lifetime => lifetime.ResourceType);

    // A creation in WinUI's events is linked to a native one by thread and time, which can be a coincidence. So a type has a
    // name only when most of its objects are linked to that name.
    private static Dictionary<long, string> Names(IReadOnlyList<CompositionRecording> recordings)
    {
        var objects = recordings.SelectMany(recording => recording.NativeLifetimes)
            .Where(lifetime => lifetime.ResourceType.HasValue).DistinctBy(lifetime => lifetime.NativeResourceId)
            .CountBy(lifetime => lifetime.ResourceType!.Value).ToDictionary();
        return recordings.SelectMany(recording => recording.WinUICreations)
            .Where(creation => creation is { Correlation: "InferredSequence", ResourceType: not null })
            .DistinctBy(creation => creation.WinUISeq)
            .CountBy(creation => (Type: creation.ResourceType!.Value, creation.ResourceName))
            .Where(links => links.Value * 2 > objects.GetValueOrDefault(links.Key.Type))
            .ToDictionary(links => links.Key.Type, links => links.Key.ResourceName);
    }
}
