// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;

namespace WinUIProfiler.Engine.Target;

// What the process said about its objects after a walk. Changed has an item for each tag entry of the walk.
internal sealed record MemoryObjectCapture(MemoryObjectGraph Graph, bool[] Changed);

// The tagged memory of a walk. The first items are heap blocks, and Blocks has the index of each of these in the walk. The
// others are whole allocations outside the heaps.
internal sealed record TaggedMemoryList(TaggedMemory[] Items, int[] Blocks);

// Everything known about the objects, for the session recording. BlockObjects has the item of each heap block of the walk,
// and RegionObjects that of each allocation outside the heaps, by address.
internal sealed record MemoryObjectDetail(MemoryObjectGraph Graph, MemoryObjectUse Use, ObjectMemory?[] BlockObjects,
    IReadOnlyDictionary<ulong, ObjectMemory> RegionObjects);

// Puts the objects next to the ledger: joins them to its tagged memory and keeps the largest.
internal static class MemoryObjectMapper
{
    internal const int MaximumItems = 256; // of each use
    internal const int MaximumUsers = 16;
    internal const int MaximumMismatches = 64;
    internal const int MaximumTextures = 256;
    internal const int MaximumProducers = 64;
    internal const int MaximumTargets = 32; // what one DLL can have
    private const int MaximumText = 300;

    internal static (MemoryObjectMap Map, MemoryObjectDetail Detail) Build(MemoryObjectCapture capture, TaggedMemoryList memory, int blocks,
        long total, CancellationToken token, long maximumWork = MemoryObjectJoin.MaximumWork)
    {
        var graph = capture.Graph;
        var use = new MemoryObjectJoin(graph, maximumWork).Run(memory.Items, token);
        var owners = new ObjectMemory?[blocks];
        for (var i = 0; i < memory.Blocks.Length; i++) owners[memory.Blocks[i]] = use.Owners[i];
        var regions = new Dictionary<ulong, ObjectMemory>();
        for (var i = memory.Blocks.Length; i < memory.Items.Length; i++)
        {
            if (use.Owners[i] is { } owner) regions[memory.Items[i].Address] = owner;
        }

        var parts = use.Items.ToLookup(UseOf);
        var items = new List<MemoryObjectItem>();
        MemoryObjectPart Part(string name)
        {
            var all = parts[name].ToArray();
            items.AddRange(all.Take(MaximumItems).Select(item => Item(graph, item, name)));
            var rest = all.Skip(MaximumItems).ToArray();
            return new(all.Sum(item => item.Resident), all.Sum(item => item.Bytes), all.Sum(item => item.Blocks), all.Length, rest.Length,
                rest.Sum(item => item.Resident));
        }

        var elements = Part(MemoryObjectMap.Element);
        var oneUser = Part(MemoryObjectMap.OneUser);
        var shared = Part(MemoryObjectMap.Shared);
        var noUser = Part(MemoryObjectMap.NoUser);
        var changed = memory.Items.Count(item => item.Changed);
        var noObject = new MemoryObjectPart(use.NoObjectResident, use.NoObjectBytes,
            memory.Items.Length - changed - elements.Blocks - oneUser.Blocks - shared.Blocks - noUser.Blocks, 0);
        var tagged = elements.ResidentBytes + oneUser.ResidentBytes + shared.ResidentBytes + noUser.ResidentBytes +
            use.NoObjectResident + use.ChangedResident;
        var notes = graph.Notes.Take(58).Select(Shorten).ToList();
        if (graph.Notes.Count > notes.Count) notes.Add($"{graph.Notes.Count - notes.Count:N0} more notes were left out.");
        if (changed != 0) notes.Add($"{changed:N0} tagged allocations were freed, or could not be checked, before the objects were read.");
        if (graph.DroppedLinks != 0) notes.Add($"{graph.DroppedLinks:N0} links were ignored, because an object they name was gone or replaced, or two DLLs describe it differently.");
        var unknown = graph.Rundowns.Where(rundown => rundown.Objects != 0 && !MemoryMap.Producers.Contains(rundown.Producer, StringComparer.OrdinalIgnoreCase)).ToArray();
        if (unknown.Length != 0) notes.Add(Shorten($"Objects were also reported by DLLs that this version doesn't know: {string.Join(", ", unknown.Select(rundown => rundown.Producer))}"));
        var targets = graph.Rundowns.Sum(rundown => (long)Math.Max(0, rundown.Answers.Count - MaximumTargets));
        if (targets != 0) notes.Add($"{targets:N0} threads or devices that answered faster than those listed were left out.");
        if (use.Limited) notes.Add("There were too many links between the objects. Memory that was not yet assigned is listed as having no object.");
        var map = new MemoryObjectMap(MemoryObjectMap.CurrentVersion, graph.Complete && !use.Limited ? MemoryObjectMap.Complete : MemoryObjectMap.Partial,
            [.. graph.Rundowns.Take(MaximumProducers).Select(Producer)],
            new(total, elements, shared, noUser, noObject, new(use.ChangedResident, use.ChangedBytes, changed, 0), total - tagged, use.SameMemoryBytes, oneUser),
            items,
            [.. use.Mismatches.Take(MaximumMismatches).Select(item => new MemoryObjectMismatch(Hex(item.Object), Hex(item.Address),
                Size(item.Expected), Size(item.Found), item.Reason))], use.Mismatches.Count,
            [.. graph.Textures.Values.OrderByDescending(Texels).ThenBy(texture => texture.TextureId).Take(MaximumTextures).Select(texture =>
                new MemoryObjectTexture(Hex(texture.TextureId), texture.OwnerId == 0 ? null : Hex(texture.OwnerId), texture.Width, texture.Height,
                    texture.Format, texture.MipLevels, texture.ArraySize, texture.SampleCount))], graph.Textures.Count,
            graph.DroppedLinks, notes, graph.Atlases.Count == 0 ? null : [.. graph.Atlases.Values.Where(IsPossible)
                .OrderByDescending(atlas => (double)atlas.Width * atlas.Height).ThenBy(atlas => atlas.AtlasId).Take(MaximumTextures).Select(atlas =>
                    new MemoryObjectAtlas(Hex(atlas.AtlasId), atlas.Width, atlas.Height, atlas.Surfaces, atlas.UsedPixels, atlas.PaddingPixels, atlas.PendingPixels))]);
        return (map, new(graph, use, owners, regions));
    }

    internal static string UseOf(ObjectMemory item) => !item.Shared ? MemoryObjectMap.Element : item.Users.Length switch
    {
        0 => MemoryObjectMap.NoUser,
        1 => MemoryObjectMap.OneUser,
        _ => MemoryObjectMap.Shared
    };

    internal static string LayerOf(uint layer) => MemoryLayers.Of(layer) ?? MemoryAttribution.UnknownLayer;

    private static MemoryObjectItem Item(MemoryObjectGraph graph, ObjectMemory item, string use)
    {
        var (layer, kind, typeName, name) = Describe(graph, item.Id);
        return new(Hex(item.Id), use, layer, kind, typeName, name, item.Resident, item.Bytes, item.Blocks, item.Users.Length,
            item.Shared ? [.. item.Users.Take(MaximumUsers).Select(id => new MemoryObjectUser(Hex(id), Text(graph.Objects[id].Object.TypeName),
                Text(graph.Objects[id].Object.Name)))] : []);
    }

    // A block can name an object that the DLL did not describe.
    internal static (string Layer, string Kind, string? TypeName, string? Name) Describe(MemoryObjectGraph graph, ulong id) =>
        graph.Objects.TryGetValue(id, out var found)
            ? (LayerOf(found.Layer), MemoryMap.KindName(found.Object.Kind), Text(found.Object.TypeName), Text(found.Object.Name))
            : (MemoryAttribution.UnknownLayer, "unknown", null, null);

    private static MemoryObjectProducer Producer(MemoryRundown rundown) => new(Shorten(rundown.Producer), LayerOf(rundown.Layer), rundown.Complete,
        rundown.Targets, rundown.Ends, rundown.Objects, Milliseconds(rundown.DurationTicks), [.. rundown.Answers.OrderByDescending(item => item.Ticks)
            .Take(MaximumTargets).Select(item => new MemoryObjectTarget(Hex(item.Id), item.ThreadId, item.Objects,
                item.Ticks is { } ticks ? Milliseconds(ticks) : null, item.Status))]);

    internal static double Milliseconds(long ticks) => Math.Round(1000.0 * Math.Max(0, ticks) / Stopwatch.Frequency, 3);
    // The process wrote it, so it can be anything.
    private static bool IsPossible(MemoryMapAtlas atlas) => atlas is { Width: <= int.MaxValue, Height: <= int.MaxValue } &&
        (ulong)atlas.UsedPixels + atlas.PaddingPixels + atlas.PendingPixels <= (ulong)atlas.Width * atlas.Height;
    private static double Texels(MemoryMapTexture texture) => (double)texture.Width * texture.Height * texture.ArraySize * texture.SampleCount;
    private static long Size(ulong value) => (long)Math.Min(value, long.MaxValue); // the process wrote it, so it can be anything
    private static string? Text(string value) => string.IsNullOrEmpty(value) ? null : Shorten(value);
    private static string Shorten(string text) => text.Length <= MaximumText ? text : text[..(MaximumText - 3)] + "...";
    internal static string Hex(ulong value) => "0x" + value.ToString("X", System.Globalization.CultureInfo.InvariantCulture);
}
