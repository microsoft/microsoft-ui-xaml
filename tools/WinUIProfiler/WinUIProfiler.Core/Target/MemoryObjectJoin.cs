// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Ingestion;

namespace WinUIProfiler.Engine.Target;

// Memory with an allocation tag that was in use at the walk. Bytes is the size asked for; Resident is its private working set.
// Changed: it was freed, and maybe reused, before the objects were read, so no object can be trusted to be its user.
internal readonly record struct TaggedMemory(ulong Address, ulong Bytes, long Resident, uint Layer, bool IsBlock = true, bool Changed = false);

// An object's own memory and the elements that use it.
internal sealed class ObjectMemory(ulong id, bool shared)
{
    internal ulong Id { get; } = id;
    internal bool Shared { get; } = shared;
    internal long Bytes;
    internal long Resident;
    internal long Blocks;
    internal ulong[] Users = []; // sorted
}

// An object that says it uses memory which was not found there. Its memory is not counted for it.
internal sealed record ObjectMismatch(ulong Object, ulong Address, ulong Expected, ulong Found, string Reason)
{
    internal const string NotFound = "notFound";
    internal const string Smaller = "smaller";
    internal const string Changed = "changed";
}

internal sealed record MemoryObjectUse(IReadOnlyList<ObjectMemory> Items, ObjectMemory?[] Owners, // the item of each tagged memory
    IReadOnlyList<ObjectMismatch> Mismatches, long NoObjectBytes, long NoObjectResident, long ChangedBytes, long ChangedResident,
    long SameMemoryBytes, bool Limited); // Limited: there were too many links, so the rest of the memory was left without an object

// Decides which object each tagged block belongs to. Every block counts once: for the only element that uses it and owns the way
// to it, else for a shared object, else for none.
internal sealed class MemoryObjectJoin
{
    internal const long MaximumWork = 10_000_000; // links followed, users kept and controls looked at; the process can describe any number of either
    private static readonly ulong[] None = [];
    private readonly long maximumWork;
    private long work;
    private readonly MemoryObjectGraph graph;
    private readonly Dictionary<ulong, List<ulong>> usedBy = [];
    private readonly Dictionary<ulong, List<ulong>> ownedBy = [];
    private readonly Dictionary<ulong, ulong> sameAs = [];
    private readonly Dictionary<ulong, ulong[]> users = [];
    private readonly Dictionary<ulong, ulong[]> owners = [];
    private readonly (ulong Peer, ulong Object)[] peers;

    internal MemoryObjectJoin(MemoryObjectGraph graph, long maximumWork = MaximumWork)
    {
        this.graph = graph;
        this.maximumWork = maximumWork;
        foreach (var (from, to, kind, owns) in graph.Links)
        {
            Add(usedBy, to, from);
            if (owns) Add(ownedBy, to, from);
            // With several targets, the smallest is used, so that the result doesn't depend on the order of events.
            if (kind == MemoryMap.SameMemoryLink && from != to) sameAs[from] = sameAs.TryGetValue(from, out var known) ? Math.Min(known, to) : to;
        }

        peers = [.. graph.Objects.Values.Where(item => item.Object.PeerId != 0).Select(item => (item.Object.PeerId, item.Object.ObjectId)).Order()];

        static void Add(Dictionary<ulong, List<ulong>> map, ulong key, ulong value)
        {
            if (!map.TryGetValue(key, out var list)) map.Add(key, list = []);
            list.Add(value);
        }
    }

    internal MemoryObjectUse Run(IReadOnlyList<TaggedMemory> memory, CancellationToken token)
    {
        var byAddress = new Dictionary<ulong, TaggedMemory>();
        foreach (var item in memory) byAddress.TryAdd(item.Address, item);
        var mismatches = Mismatches(byAddress);
        var items = new Dictionary<(bool Shared, ulong Id), ObjectMemory>();
        var userSets = new Dictionary<ObjectMemory, HashSet<ulong>>();
        var itemOf = new ObjectMemory?[memory.Count];
        long noBytes = 0, noResident = 0, changedBytes = 0, changedResident = 0, sameBytes = 0;
        // Objects whose mapping counts. Those that say they use the same memory have only another view of it.
        var mapped = memory.Where(item => !item.IsBlock && !item.Changed).SelectMany(item =>
        {
            token.ThrowIfCancellationRequested();
            return Claim(item);
        }).Where(id => Same(id) == id).ToHashSet();
        foreach (var i in Enumerable.Range(0, memory.Count).OrderBy(i => memory[i].Address))
        {
            token.ThrowIfCancellationRequested();
            var block = memory[i];
            if (block.Changed)
            {
                changedBytes = checked(changedBytes + (long)block.Bytes);
                changedResident = checked(changedResident + block.Resident);
                continue;
            }

            var named = Claim(block);
            var claim = named.Select(Same).Distinct().Order().ToArray();
            var used = Reach(claim, usedBy, users);
            var owner = NearestShared(claim);
            var isOwned = claim.Length == 1 && owner == 0 && used.Length == 1 && Reach(claim, ownedBy, owners).AsSpan().SequenceEqual(used);
            work += used.Length;
            if (claim.Length == 0 || IsLimited)
            {
                noBytes = checked(noBytes + (long)block.Bytes);
                noResident = checked(noResident + block.Resident);
                continue;
            }

            var id = isOwned ? used[0] : owner != 0 ? owner : claim[0];
            if (!items.TryGetValue((!isOwned, id), out var item))
            {
                items.Add((!isOwned, id), item = new(id, !isOwned));
                userSets.Add(item, []);
            }

            userSets[item].UnionWith(used);
            itemOf[i] = item;
            item.Blocks++;
            // Pages are only in the walk once. A second mapping of the same memory has a size too, which must not count again.
            item.Resident = checked(item.Resident + block.Resident);
            var isSecond = !block.IsBlock && named.All(source => Same(source) != source) && claim.Any(mapped.Contains);
            if (isSecond) sameBytes = checked(sameBytes + (long)block.Bytes);
            else item.Bytes = checked(item.Bytes + (long)block.Bytes);
            if (!block.IsBlock) mapped.UnionWith(claim);
        }

        foreach (var (item, set) in userSets) item.Users = [.. set.Order()];
        return new([.. items.Values.OrderByDescending(item => item.Resident).ThenByDescending(item => item.Bytes).ThenBy(item => item.Id)], itemOf,
            mismatches, noBytes, noResident, changedBytes, changedResident, sameBytes, IsLimited);
    }

    private bool IsLimited => work > maximumWork;

    private List<ObjectMismatch> Mismatches(Dictionary<ulong, TaggedMemory> memory)
    {
        var result = new List<ObjectMismatch>();
        foreach (var (address, declared) in graph.Blocks.OrderBy(block => block.Key))
        {
            foreach (var (id, block) in declared.OrderBy(item => item.Key))
            {
                if (!memory.TryGetValue(address, out var found)) result.Add(new(id, address, block.Size, 0, ObjectMismatch.NotFound));
                else if (found.Changed) result.Add(new(id, address, block.Size, found.Bytes, ObjectMismatch.Changed));
                else if (found.Bytes < block.Size) result.Add(new(id, address, block.Size, found.Bytes, ObjectMismatch.Smaller));
            }
        }

        // An object also uses the block it is in, without having to say so or giving a size.
        foreach (var address in graph.Objects.Keys.Order())
        {
            if (memory.TryGetValue(address, out var found) && found.Changed && graph.Blocks.GetValueOrDefault(address)?.ContainsKey(address) != true)
            {
                result.Add(new(address, address, 0, found.Bytes, ObjectMismatch.Changed));
            }
        }

        return result;
    }

    // The objects a block belongs to: the object at its address, else those that name it, else the element whose control is in it.
    // One that says the block is larger doesn't count, because then it isn't the block it means.
    private ulong[] Claim(TaggedMemory block)
    {
        if (IsLimited) return None;
        graph.Blocks.TryGetValue(block.Address, out var declared);
        bool Fits(ulong id) => declared?.GetValueOrDefault(id) is not { } item || item.Size <= block.Bytes;
        if (graph.Objects.ContainsKey(block.Address) && Fits(block.Address)) return [block.Address];
        if (declared is not null) return [.. declared.Keys.Where(Fits)];
        if (block.Layer != MemoryMap.ControlsLayer) return None;
        var index = Array.BinarySearch(peers, (block.Address, 0UL));
        var result = new List<ulong>();
        for (var i = index < 0 ? ~index : index; i < peers.Length && peers[i].Peer - block.Address < block.Bytes; i++)
        {
            // The size of a region is the process's own, so any number of regions can seem to contain every control.
            work++;
            if (IsLimited) return None;
            result.Add(peers[i].Object);
        }

        return [.. result.Distinct()];
    }

    // Follows SameMemory links to the object that counts. In a cycle that is the smallest ID.
    private ulong Same(ulong id)
    {
        if (!sameAs.TryGetValue(id, out var next)) return id;
        var path = new List<ulong> { id };
        var seen = new HashSet<ulong>(path);
        while (!IsLimited)
        {
            work++;
            if (!seen.Add(next)) return path.Skip(path.IndexOf(next)).Min();
            path.Add(next);
            if (!sameAs.TryGetValue(next, out var after)) return next;
            next = after;
        }

        return id;
    }

    // The elements from which links lead to any of the objects. An element reaches itself.
    private ulong[] Reach(ulong[] claim, Dictionary<ulong, List<ulong>> sources, Dictionary<ulong, ulong[]> known)
    {
        if (claim.Length == 1 && known.TryGetValue(claim[0], out var result)) return result;
        var seen = new HashSet<ulong>(claim);
        var pending = new Stack<ulong>(claim);
        while (!IsLimited && pending.TryPop(out var id))
        {
            work++;
            if (!sources.TryGetValue(id, out var list)) continue;
            work += list.Count;
            foreach (var source in list)
            {
                if (seen.Add(source)) pending.Push(source);
            }
        }

        result = [.. seen.Where(id => graph.Objects.TryGetValue(id, out var item) && item.Object.Kind == MemoryMap.ElementKind).Order()];
        work += result.Length;
        if (claim.Length == 1) known.Add(claim[0], result);
        return result;
    }

    // Memory owned by a shared object is shared as well, however far below it is. 0 if there is no such object.
    private ulong NearestShared(ulong[] claim)
    {
        var seen = new HashSet<ulong>(claim);
        var level = claim;
        while (level.Length != 0 && !IsLimited)
        {
            work += level.Sum(id => 1L + (ownedBy.GetValueOrDefault(id)?.Count ?? 0));
            var shared = level.Where(id => graph.Objects.TryGetValue(id, out var item) && item.Object.Shared).ToArray();
            if (shared.Length != 0) return shared.Min();
            level = [.. level.SelectMany(id => ownedBy.GetValueOrDefault(id) ?? []).Where(seen.Add)];
        }

        return 0;
    }
}