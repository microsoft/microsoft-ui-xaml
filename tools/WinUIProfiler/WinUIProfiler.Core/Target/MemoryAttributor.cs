// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Symbols;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

namespace WinUIProfiler.Engine.Target;

// Names the code at an address of a module. Never throws for missing symbols: the result then has no function.
internal interface ICodeNames
{
    void Prepare(IEnumerable<string> modules); // the modules that will be asked about, most important first
    CodeSite Find(string module, uint rva);
    IReadOnlyList<string> Missing { get; }
}

// The heap allocations that were alive at the walk, with the call that made each one. Frames are innermost first.
internal sealed record HeapStackSnapshot(IReadOnlyDictionary<ulong, HeapStackBlock> Blocks, IReadOnlyList<ulong[]> Stacks, long EventsLost,
    string? Problem);

internal readonly record struct HeapStackBlock(ulong Bytes, int Stack)
{
    internal const int NoStack = -1;
}

// One user of memory: everything with the same layer, name and call site. Kinds are those of MemoryAttribution.
internal sealed class MemoryName(string layer, string kind, string name, string? site, string source, bool heuristic)
{
    internal string Layer { get; } = layer;
    internal string Kind { get; } = kind;
    internal string Name { get; } = name;
    internal string? Site { get; } = site;
    internal string Source { get; } = source;
    internal bool Heuristic { get; } = heuristic;
    internal long Bytes;
    internal long Blocks;
}

// BlockNames has the index in Names for each heap block of the ledger, or -1 for blocks that are not resident.
internal sealed record MemoryNameList(MemoryName[] Names, int[] BlockNames)
{
    // All resident private bytes again, by the range or heap block they are in.
    internal IReadOnlyList<MemoryPiece> Pieces { get; init; } = [];
    internal IReadOnlyList<(ulong Start, ulong End, string Path)> Images { get; init; } = []; // by address
}

// Name is the index in MemoryNameList.Names and Block that in the walk, or -1. Address is 0 for bytes without one place, such as the
// headers of a heap. Module is the path of the DLL that asked for the memory or whose file it is, if known.
internal readonly record struct MemoryPiece(int Name, long Bytes, int Block, ulong Address, ulong Length, ulong Allocation, string? Module);

// Assigns every byte of a walk to one layer and one name. Uses the allocation tags first, then recorded call stacks; what is
// left stays visible as unnamed memory.
internal sealed class MemoryAttributor(NativeLedgerCapture native, IReadOnlyDictionary<ulong, string> paths,
    IReadOnlyCollection<LedgerRegion> profiler, HeapStackSnapshot? stacks, string? noStacksReason, ICodeNames names,
    IReadOnlyList<WarpRegion>? warp = null)
{
    internal const int MaximumNames = 100;    // rows under a layer
    internal const int MaximumSites = 4;      // rows under a name
    private const int MaximumText = 300;
    private const string FromTag = "tag";
    private const string FromStack = "heapStack";
    private const string FromRegion = "region";
    private readonly Dictionary<(string Layer, string Kind, string Name, string? Site, string Source, bool Heuristic), int> index = [];
    private readonly List<MemoryName> items = [];
    private readonly List<MemoryPiece> pieces = [];
    private readonly Dictionary<ulong, CodeSite?> sites = [];
    private readonly TableCounts[] counts = [.. native.Tags.Tables.Select(_ => new TableCounts())];
    private (ulong Start, ulong End, string Path)[] images = [];
    private long stackMatches;
    private long stackMissing;
    private long stackMismatches;
    private int[] matched = [];                                       // the tag entry of each block, or -1
    private readonly Dictionary<ulong, int> regionTags = [];          // tag entries by allocation address
    private readonly Dictionary<ulong, long> taggedRegionBytes = [];  // resident bytes that got their name from such an entry

    private sealed class TableCounts
    {
        internal long Heap, Matched, Mismatched, WithoutBlock, Repeated, Regions, RegionBytes, RegionsNotFound, Memory;
    }

    internal (MemoryAttribution Attribution, MemoryNameList Names) Run(long total, CancellationToken token)
    {
        var imageBases = native.Regions.Where(region => region.Category == LedgerCategory.Image).Select(region => region.Allocation).ToHashSet();
        images = [.. native.Mappings.Where(mapping => imageBases.Contains(mapping.Address) && paths.ContainsKey(mapping.Address))
            .Select(mapping => (mapping.Address, mapping.Address + mapping.Bytes, paths[mapping.Address])).OrderBy(image => image.Address)];

        var tagged = matched = MatchBlocks();
        PrepareNames(tagged);
        var blockNames = AddBlocks(tagged, token);
        AddRegions(token);
        AddRegion(new(MemoryLayers.Windows, MemoryAttribution.Category, "Charged by Windows, not visible from the process", null, FromRegion, false),
            total - (long)native.Summary.VisibleBytes);

        var sum = items.Sum(item => item.Bytes);
        if (sum != total)
        {
            throw new InvalidDataException($"The names sum to {sum:N0} bytes, but the ledger has {total:N0} bytes.");
        }

        var attribution = new MemoryAttribution(MemoryAttribution.CurrentVersion, Rows(), Coverage(total), Tables(), Stacks(), Unnamed(),
            [.. names.Missing.Take(64).Select(Shorten)], Notes());
        return (attribution, new([.. items], blockNames) { Pieces = pieces, Images = images });
    }

    // The memory with a usable tag. changed has an item for each tag entry. Call after Run.
    internal TaggedMemoryList Tagged(bool[] changed)
    {
        var result = new List<TaggedMemory>();
        var blocks = new List<int>();
        uint Layer(int entry) => native.Tags.Tables[native.Tags.Entries[entry].Table].Layer;
        for (var i = 0; i < matched.Length; i++)
        {
            if (matched[i] < 0) continue;
            var block = native.Blocks[i];
            result.Add(new(block.Address, block.RequestedBytes, checked((long)block.ResidentBytes), Layer(matched[i]), true, changed[matched[i]]));
            blocks.Add(i);
        }

        foreach (var (address, entry) in regionTags)
        {
            result.Add(new(address, native.Tags.Entries[entry].Bytes, taggedRegionBytes.GetValueOrDefault(address), Layer(entry), false, changed[entry]));
        }

        return new([.. result], [.. blocks]);
    }

    // ---- Heap blocks ----

    // The index of the tag entry of each block, or -1.
    private int[] MatchBlocks()
    {
        var blocks = new Dictionary<ulong, int>(native.Blocks.Length);
        for (var i = 0; i < native.Blocks.Length; i++) blocks.TryAdd(native.Blocks[i].Address, i);
        var result = new int[native.Blocks.Length];
        Array.Fill(result, -1);
        for (var i = 0; i < native.Tags.Entries.Length; i++)
        {
            var entry = native.Tags.Entries[i];
            if (entry.Kind != LedgerTagKind.Heap) continue;
            var table = counts[entry.Table];
            table.Heap++;
            if (!blocks.TryGetValue(entry.Address, out var block)) table.WithoutBlock++;
            else if (!SameSize(native.Blocks[block], entry)) table.Mismatched++;
            else if (result[block] >= 0) table.Repeated++;
            else
            {
                table.Matched++;
                result[block] = i;
            }
        }

        return result;
    }

    private static bool SameSize(in LedgerBlock block, in LedgerTagEntry entry) => block.SizeUnknown != 0 ? entry.Bytes <= block.RequestedBytes
        : SameSize(block.RequestedBytes, entry);

    private static bool SameSize(ulong requested, in LedgerTagEntry entry) => entry.SizeInMib == 0 ? requested == entry.Bytes
        : (requested >> 20) + ((requested & 0xFFFFF) != 0 ? 1u : 0u) == entry.Bytes >> 20;

    // Loading symbols is slow, so start with the modules that hold the most memory.
    private void PrepareNames(int[] tagged)
    {
        var bytes = new Dictionary<string, long>(StringComparer.OrdinalIgnoreCase);
        for (var i = 0; i < tagged.Length; i++)
        {
            var block = native.Blocks[i];
            if (block.ResidentBytes == 0) continue;
            var path = tagged[i] >= 0 ? paths.GetValueOrDefault(native.Tags.Tables[native.Tags.Entries[tagged[i]].Table].Module)
                : Stack(block, count: false) is { } frames && Owner(frames) is var owner and >= 0 ? ImageAt(frames[owner])?.Path : null;
            if (path is not null) bytes[path] = bytes.GetValueOrDefault(path) + (long)block.ResidentBytes;
        }

        names.Prepare(bytes.OrderByDescending(item => item.Value).Select(item => item.Key));
    }

    private unsafe int[] AddBlocks(int[] tagged, CancellationToken token)
    {
        var result = new int[native.Blocks.Length];
        Array.Fill(result, -1);
        var live = new long[native.Heaps.Length];
        var layers = new HashSet<string>?[native.Heaps.Length];
        for (var i = 0; i < native.Blocks.Length; i++)
        {
            if ((i & 1023) == 0) token.ThrowIfCancellationRequested();
            var block = native.Blocks[i];
            if (block.ResidentBytes == 0) continue;
            var name = tagged[i] >= 0 ? TagName(native.Tags.Entries[tagged[i]]) : UntaggedName(block);
            result[i] = Add(name, (long)block.ResidentBytes, 1, i, block.Address, block.RequestedBytes, native.Heaps[block.HeapIndex].Address, BlockModule(block, tagged[i]));
            live[block.HeapIndex] += (long)block.ResidentBytes;
            (layers[block.HeapIndex] ??= []).Add(name.Layer);
        }

        for (var i = 0; i < native.Heaps.Length; i++)
        {
            var heap = native.Heaps[i];
            var where = $"{(heap.SegmentHeap != 0 ? "Segment" : "NT")} heap {Hex(heap.Address)}";
            var missing = checked((long)(heap.ResidentBytes[0] + heap.ResidentBytes[1] + heap.ResidentBytes[2]) - live[i]);
            if (missing < 0)
            {
                throw new InvalidDataException($"The blocks of {where} hold more bytes than the heap.");
            }

            AddRegion(Unnamed("Heap memory in use without a block record", where), missing, allocation: heap.Address);
            // Free space and headers belong to one layer only if it made every block of the heap.
            var layer = missing == 0 && layers[i] is { Count: 1 } single && single.First() != MemoryAttribution.UnknownLayer
                ? single.First() : MemoryAttribution.SharedLayer;
            AddRegion(new(layer, MemoryAttribution.Category, "Heap headers and rounding", where, FromRegion, false), (long)heap.ResidentBytes[3],
                allocation: heap.Address);
            AddRegion(new(layer, MemoryAttribution.Category, "Free heap memory in resident pages", where, FromRegion, false),
                (long)heap.ResidentBytes[4], allocation: heap.Address);
        }

        foreach (var range in native.Unknown)
        {
            AddRegion(Unnamed("Unknown heap memory", $"Allocation {Hex(range.Allocation)}"), (long)range.Bytes, range.Address, range.Length, range.Allocation);
        }

        return result;
    }

    private string? BlockModule(in LedgerBlock block, int tag)
    {
        if (tag >= 0) return paths.GetValueOrDefault(native.Tags.Tables[native.Tags.Entries[tag].Table].Module);
        return Stack(block, count: false) is { } frames && Owner(frames) is >= 0 and var owner ? ImageAt(frames[owner])?.Path : null;
    }

    private unsafe MemoryName TagName(in LedgerTagEntry entry)
    {
        var table = native.Tags.Tables[entry.Table];
        var layer = MemoryLayers.Of(table.Layer) ?? (paths.TryGetValue(table.Module, out var path) ? MemoryLayers.Of(path) : MemoryAttribution.UnknownLayer);
        var frames = new List<ulong>();
        string? pool = null;
        if (entry.Site != LedgerTagEntry.NoSite)
        {
            var site = native.Tags.Sites[entry.Site];
            for (var i = 0; i < Math.Min(site.FrameCount, LedgerTagSite.FrameLimit); i++) frames.Add(site.Frames[i]);
            pool = NativeMemoryLedger.Text(site.Name, LedgerTagSite.NameLength);
        }

        if (frames.Count == 0 && entry.Caller != 0) frames.Add(entry.Caller);
        return Name(layer, frames, 0, string.IsNullOrWhiteSpace(pool) ? null : pool, FromTag) ??
            new(layer, MemoryAttribution.NoName, "Tagged memory without a call site", ModuleName(table.Module), FromTag, false);
    }

    private MemoryName UntaggedName(in LedgerBlock block)
    {
        var where = $"Heap {Hex(native.Heaps[block.HeapIndex].Address)}";
        if (Stack(block, count: true) is not { } frames)
        {
            return Unnamed(stacks is null ? "Heap blocks without a tag; call stacks were not recorded" :
                Usable is null ? "Heap blocks without a tag; the call stacks are incomplete" : "Heap blocks without a tag or call stack", where);
        }

        var owner = Owner(frames);
        if (owner >= 0)
        {
            return Name(MemoryLayers.Of(ImageAt(frames[owner])!.Value.Path), frames, owner, null, FromStack)!;
        }

        // Only the C runtime, COM and the loader are on the stack: they allocated for themselves.
        var first = frames.FindIndex(frame => ImageAt(frame) is not null);
        while (first >= 0 && first + 1 < frames.Count && Resolve(frames[first])?.Function is { } function &&
            function.Contains("Heap", StringComparison.Ordinal) && ImageAt(frames[first + 1]) is not null) first++;
        return first >= 0 ? Name(MemoryLayers.Windows, frames, first, null, FromStack)!
            : Unnamed("Heap blocks allocated by code outside any module", where);
    }

    private List<ulong>? Stack(in LedgerBlock block, bool count)
    {
        if (Usable is not { } usable) return null;
        List<ulong>? result = null;
        if (usable.Blocks.TryGetValue(block.Address, out var recorded))
        {
            if (block.SizeUnknown != 0 ? recorded.Bytes > block.RequestedBytes : recorded.Bytes != block.RequestedBytes)
            {
                if (count) stackMismatches++;
                return null;
            }

            if (recorded.Stack >= 0) result = [.. usable.Stacks[recorded.Stack]];
        }

        if (count && result is not null) stackMatches++;
        if (count && result is null) stackMissing++;
        return result;
    }

    // The innermost frame outside the C runtime, COM and the heap itself, or -1.
    private int Owner(List<ulong> frames) => frames.FindIndex(frame => ImageAt(frame) is { } image && !MemoryLayers.IsWrapper(image.Path));

    // Null if no frame is in a known module.
    private MemoryName? Name(string layer, List<ulong> frames, int start, string? pool, string source)
    {
        var chosen = AllocationNames.Choose(frames.Skip(start).Select(frame => Resolve(frame) ?? new CodeSite("", 0)));
        if (chosen is { IsHelper: false })
        {
            return new(layer, chosen.IsType ? MemoryAttribution.Type : MemoryAttribution.Function, Shorten(chosen.Text), Shorten(chosen.Site.Text),
                source, false);
        }

        var call = frames.Skip(start).Select(Resolve).FirstOrDefault(site => site is not null);
        if (pool is not null) return new(layer, MemoryAttribution.Category, Shorten(pool), call is null ? null : Shorten(call.Text), source, false);
        if (chosen is not null) return new(layer, MemoryAttribution.Function, Shorten(chosen.Text), Shorten(chosen.Site.Text), source, false);
        return call is null ? null : new(layer, MemoryAttribution.CallSite, call.Text, null, source, false);
    }

    private CodeSite? Resolve(ulong address)
    {
        if (sites.TryGetValue(address, out var known)) return known;
        CodeSite? site = null;
        if (ImageAt(address) is { } image)
        {
            site = names.Find(image.Path, checked((uint)(address - image.Start)));
        }

        sites.Add(address, site);
        return site;
    }

    private (ulong Start, ulong End, string Path)? ImageAt(ulong address)
    {
        int low = 0, high = images.Length - 1;
        while (low <= high)
        {
            var middle = (low + high) / 2;
            var image = images[middle];
            if (address < image.Start) high = middle - 1;
            else if (address >= image.End) low = middle + 1;
            else return image;
        }

        return null;
    }

    // ---- Everything else ----

    private void AddRegions(CancellationToken token)
    {
        var ours = profiler.Select(region => region.Address).ToHashSet();
        var bases = native.Regions.Where(region => region.Category is LedgerCategory.Other or LedgerCategory.Private or LedgerCategory.Mapped)
            .Select(region => region.Allocation).ToHashSet();
        for (var i = 0; i < native.Tags.Entries.Length; i++)
        {
            var entry = native.Tags.Entries[i];
            if (entry.Kind == LedgerTagKind.Heap) continue;
            counts[entry.Table].Regions++;
            if (!bases.Contains(entry.Address)) counts[entry.Table].RegionsNotFound++;
            else if (!regionTags.TryAdd(entry.Address, i)) counts[entry.Table].Repeated++;
        }

        // A table's list of buffers can be out of date, so only memory that is really there counts.
        var tables = new Dictionary<ulong, uint>();
        var starts = native.Regions.Where(region => region.Address == region.Allocation).Select(region => region.Address).ToHashSet();
        foreach (var memory in native.Tags.Memory.Where(memory => starts.Contains(memory.Address))) tables.TryAdd(memory.Address, memory.Table);
        var (textures, unclear) = WarpMemoryCheck.Choose(warp ?? []);
        var threads = native.Threads.ToLookup(thread => (ulong)thread.ThreadId);
        foreach (var region in native.Regions)
        {
            token.ThrowIfCancellationRequested();
            var bytes = checked((long)region.PrivateResidentBytes);
            if (bytes == 0) continue;
            var path = paths.GetValueOrDefault(region.Allocation);
            void AddHere(MemoryName name, string? module) => AddRegion(name, bytes, region.Address, region.Bytes, region.Allocation, module);
            if (ours.Contains(region.Address))
            {
                AddHere(new(MemoryLayers.Profiler, MemoryAttribution.Category, "The profiler's own DLLs and threads",
                    path is null ? null : Path.GetFileName(path), FromRegion, false), path);
                continue;
            }

            switch (region.Category)
            {
                case LedgerCategory.Heap:
                    break; // added by block
                case LedgerCategory.Image or LedgerCategory.Mapped when path is not null:
                    var file = Path.GetFileName(path);
                    AddHere(new(MemoryLayers.Of(path), MemoryAttribution.Category, region.Category == LedgerCategory.Image
                        ? "Private pages of DLLs and EXEs" : "Private pages of mapped files", file, FromRegion, false), path);
                    break;
                case LedgerCategory.Image:
                    AddHere(Unnamed("Image without a file name", Hex(region.Allocation)), null);
                    break;
                case LedgerCategory.Stack or LedgerCategory.ShadowStack:
                    var start = threads[region.Owner].Select(thread => ImageAt(thread.StartAddress)).FirstOrDefault(image => image is not null)?.Path;
                    var stack = region.Category == LedgerCategory.Stack;
                    AddHere(new(start is null ? MemoryAttribution.UnknownLayer : MemoryLayers.Of(start), MemoryAttribution.Category, stack ? "Thread stacks" : "Shadow stacks",
                        start is null ? stack ? $"Thread {region.Owner}" : null : $"Thread {region.Owner}, started in {Path.GetFileName(start)}",
                        FromRegion, true), start);
                    break;
                case LedgerCategory.Managed:
                    AddHere(new(MemoryLayers.DotNet, MemoryAttribution.Category, "Managed heap", null, FromRegion, true), null);
                    break;
                case LedgerCategory.Teb:
                    AddHere(new(MemoryLayers.Windows, MemoryAttribution.Category, "Thread and process blocks (TEB, PEB)", null, FromRegion, false),
                        null);
                    break;
                default:
                    if (region.Category != LedgerCategory.Mapped && tables.TryGetValue(region.Allocation, out var table))
                    {
                        counts[table].Memory += bytes;
                        AddHere(new(MemoryLayers.Tracking, MemoryAttribution.Category, "Allocation tag tables",
                            ModuleName(native.Tags.Tables[table].Module), FromRegion, false), paths.GetValueOrDefault(native.Tags.Tables[table].Module));
                    }
                    else if (regionTags.TryGetValue(region.Allocation, out var tag))
                    {
                        var entry = native.Tags.Entries[tag];
                        counts[entry.Table].RegionBytes += bytes;
                        taggedRegionBytes[region.Allocation] = checked(taggedRegionBytes.GetValueOrDefault(region.Allocation) + bytes);
                        AddHere(TagName(entry), paths.GetValueOrDefault(native.Tags.Tables[entry.Table].Module));
                    }
                    else if (region.Category == LedgerCategory.Other && region.Allocation == textures)
                    {
                        AddHere(new(MemoryLayers.DirectX, MemoryAttribution.Inferred, "WARP textures and related memory (inferred)", $"Allocation {Hex(region.Allocation)}",
                            FromRegion, true), null);
                    }
                    else
                    {
                        AddHere(Unnamed(region.Category switch
                        {
                            LedgerCategory.Mapped => "Sections without a file or tag",
                            LedgerCategory.Private => "Heaps and other VirtualAlloc memory, not separated",
                            _ => "VirtualAlloc memory without a tag"
                        }, $"Allocation {Hex(region.Allocation)}{(unclear.Contains(region.Allocation) ? ", probably WARP textures and related memory" : "")}"), null);
                    }

                    break;
            }
        }
    }

    // ---- Results ----

    private static MemoryName Unnamed(string what, string? where) =>
        new(MemoryAttribution.UnknownLayer, MemoryAttribution.NoName, what, where, FromRegion, false);

    private void AddRegion(MemoryName name, long bytes, ulong address = 0, ulong length = 0, ulong allocation = 0, string? module = null)
    {
        if (bytes != 0) Add(name, bytes, 0, -1, address, length, allocation, module);
    }

    private int Add(MemoryName name, long bytes, long blocks, int block, ulong address, ulong length, ulong allocation, string? module)
    {
        var key = (name.Layer, name.Kind, name.Name, name.Site, name.Source, name.Heuristic);
        if (!index.TryGetValue(key, out var position))
        {
            position = items.Count;
            index.Add(key, position);
            items.Add(name);
        }

        items[position].Bytes = checked(items[position].Bytes + bytes);
        items[position].Blocks += blocks;
        pieces.Add(new(position, bytes, block, address, length, allocation, module));
        return position;
    }

    private MemoryLedgerRow[] Rows()
    {
        var rows = new List<MemoryLedgerRow>();
        foreach (var layer in items.GroupBy(item => item.Layer).OrderByDescending(group => group.Sum(item => item.Bytes))
            .ThenBy(group => group.Key, StringComparer.Ordinal))
        {
            rows.Add(new(layer.Key, null, "layer", "layer", MemoryLayers.Name(layer.Key), layer.Sum(item => item.Bytes)));
            // Unnamed memory always has rows of its own, however small.
            var groups = layer.GroupBy(item => (item.Kind, item.Name))
                .Select(group => (group.Key, Bytes: group.Sum(item => item.Bytes), Items: group.ToArray()))
                .OrderByDescending(group => group.Key.Kind == MemoryAttribution.NoName).ThenByDescending(group => group.Bytes)
                .ThenBy(group => group.Key.Name, StringComparer.Ordinal).ToArray();
            var shown = groups.Length > MaximumNames ? MaximumNames - 1 : groups.Length;
            foreach (var group in groups.Take(shown))
            {
                var id = $"{layer.Key}/{group.Key.Kind}/{group.Key.Name}";
                rows.Add(new(id, layer.Key, "type", group.Key.Kind, group.Key.Name, group.Bytes, group.Items.All(item => item.Heuristic)));
                var places = group.Items.GroupBy(item => item.Site)
                    .Select(place => (Site: place.Key, Bytes: place.Sum(item => item.Bytes), Heuristic: place.All(item => item.Heuristic)))
                    .OrderByDescending(place => place.Bytes).ThenBy(place => place.Site, StringComparer.Ordinal).ToArray();
                if (places is [{ Site: null }]) continue;
                var listed = places.Length > MaximumSites ? MaximumSites - 1 : places.Length;
                foreach (var place in places.Take(listed))
                {
                    rows.Add(new($"{id}/{place.Site ?? "-"}", id, "object", group.Key.Kind, place.Site ?? "No location", place.Bytes, place.Heuristic));
                }

                if (listed < places.Length)
                {
                    rows.Add(new($"{id}/smaller", id, "object", group.Key.Kind, $"{places.Length - listed:N0} smaller places",
                        places.Skip(listed).Sum(place => place.Bytes)));
                }
            }

            if (shown < groups.Length)
            {
                rows.Add(new($"{layer.Key}/smaller", layer.Key, "type", "smaller", $"{groups.Length - shown:N0} smaller names",
                    groups.Skip(shown).Sum(group => group.Bytes)));
            }
        }

        return [.. rows];
    }

    private MemoryCoverage Coverage(long total)
    {
        long Kind(string kind) => items.Where(item => item.Kind == kind).Sum(item => item.Bytes);
        long Layer(string layer) => items.Where(item => item.Layer == layer).Sum(item => item.Bytes);
        var shared = Layer(MemoryAttribution.SharedLayer);
        var inferred = Kind(MemoryAttribution.Inferred);
        var none = Layer(MemoryAttribution.UnknownLayer) + inferred;
        return new(total, total - shared - none, shared, none, Kind(MemoryAttribution.Type), Kind(MemoryAttribution.Function),
            Kind(MemoryAttribution.CallSite), Kind(MemoryAttribution.Category), Kind(MemoryAttribution.NoName) + inferred, inferred);
    }

    private unsafe MemoryTagTable[] Tables() => [.. native.Tags.Tables.Select((table, i) =>
    {
        var count = counts[i];
        return new MemoryTagTable(ModuleName(table.Module), MemoryLayers.Of(table.Layer) ?? MemoryAttribution.UnknownLayer,
            NativeMemoryLedger.Text(table.Problem, LedgerTagTable.ProblemLength) is { Length: > 0 } problem ? problem : null,
            count.Heap, count.Matched, count.Mismatched, count.WithoutBlock, checked((long)table.Repeated) + count.Repeated, count.Regions,
            count.RegionBytes, count.RegionsNotFound, checked((long)table.Inner), checked((long)table.Dropped), checked((long)table.Replaced),
            checked((long)table.UntrackedFrees), table.SiteOverflows, table.BusyShards, count.Memory);
    }).Take(MemoryLedgerCodec.MaximumTagTables)];

    // After a lost event, a block may have the stack of an earlier block at the same address. No name is better than a wrong one.
    private HeapStackSnapshot? Usable => stacks is { EventsLost: 0, Problem: null } ? stacks : null;

    private MemoryHeapStacks Stacks()
    {
        var reason = stacks is null ? noStacksReason ?? "Call stacks were not recorded." : stacks.Problem ??
            (stacks.EventsLost != 0 ? $"Windows lost {stacks.EventsLost.ToString("N0", CultureInfo.InvariantCulture)} heap events, so the call stacks were not used." : null);
        return new(Usable is not null, reason, stackMatches, stackMissing, stackMismatches, stacks?.EventsLost ?? 0);
    }

    private MemoryUnnamed[] Unnamed() => [.. items.Where(item => item.Kind == MemoryAttribution.NoName || item.Layer == MemoryAttribution.UnknownLayer)
        .OrderByDescending(item => item.Bytes).ThenBy(item => item.Name, StringComparer.Ordinal).ThenBy(item => item.Site, StringComparer.Ordinal)
        .Take(MemoryLedgerCodec.MaximumUnnamed).Select(item => new MemoryUnnamed(item.Layer, item.Name, item.Site, item.Bytes, item.Blocks))];

    private List<string> Notes()
    {
        var notes = new List<string> { "A stack belongs to the layer of the DLL its thread started in." };
        var tables = native.Tags.Tables;
        if (native.Tags.Unsearched) notes.Add("Some DLL data was outside the working set, so allocation tags in it may be missing.");
        if (tables.Length == 0) notes.Add(native.Tags.Unsearched ? "No allocation tags were found." : "No DLL in the process has allocation tags.");
        else notes.Add("DLLs with allocation tags are larger than normal builds, so their image rows cannot be compared with a normal build.");
        if (native.Summary.HeapDetail == 0) notes.Add("Heap blocks could not be read, so heap tags and call stacks were not used.");
        if (!native.Tags.Complete) notes.Add("The search for allocation tags stopped early; some tags are missing.");
        if (tables.Any(table => table.Dropped != 0 || table.Replaced != 0)) notes.Add("Some allocations were not tagged, so the totals of tagged code are too low.");
        if (tables.Any(table => table.SiteOverflows != 0)) notes.Add("Some tags lost their name or call stack.");
        if (names.Missing.Count != 0) notes.Add("Code in modules without symbols is shown as an address.");
        return notes;
    }

    private string ModuleName(ulong allocation) => paths.TryGetValue(allocation, out var path) ? Path.GetFileName(path) : Hex(allocation);
    private static string Hex(ulong value) => "0x" + value.ToString("X", CultureInfo.InvariantCulture);
    private static string Shorten(string text) => text.Length <= MaximumText ? text : text[..(MaximumText - 3)] + "...";
}