// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Ingestion;

namespace WinUIProfiler.Engine.Target;

// Groups the pieces of a ledger by layer, type, element and DLL. Every piece goes to one row of each grouping, and the rows above
// it get the sum of what is below them, so each grouping adds up to the ledger's total.
internal sealed class MemoryBreakdownBuilder
{
    internal const int MaximumRows = 1500;       // of a grouping, without address ranges and the rows for what was too small to list
    internal const int MaximumRanges = 500;      // address ranges of a grouping: there can be far more of them than of anything with a name
    internal const int MaximumObjects = 4 * MaximumRows;
    internal const int MaximumParts = 16;
    internal const int MaximumReferences = 32;
    internal const int MaximumLinks = 32;
    private const int MaximumReached = 512;      // objects looked at for the links of one object
    private const long MaximumWork = 2_000_000;  // links followed for all objects; the process can describe any number
    private const int MaximumText = 300;

    internal const string Unknown = "Unknown";
    internal const string NotTied = "Not tied to an object";
    internal const string NotLinked = "Elements not linked to the tree snapshot";
    internal const string SeveralUsers = "Resources used by several elements";
    internal const string NoUser = "Objects that no element uses";
    internal const string NoDll = "No DLL known";
    internal const string OwnMemory = "This element's own memory";
    internal const string NoPlace = "No location";

    private readonly MemoryNameList list;
    private readonly MemoryObjectDetail? objects;
    private readonly IReadOnlyList<XamlSnapshotNode>? tree;
    private readonly CancellationToken token;
    private readonly ObjectMemory?[] pieceObjects;
    private readonly HashSet<(string Layer, string Kind, string Name)> namesWithObjects = [];
    private readonly Dictionary<ulong, XamlSnapshotNode> nodes = [];
    private readonly Dictionary<ulong, ulong> nodeOf = []; // tree nodes by object
    private long work;
    private bool incompleteLinks; // of an object with more than MaximumReached others

    private MemoryBreakdownBuilder(MemoryNameList list, MemoryObjectDetail? objects, IReadOnlyList<XamlSnapshotNode>? tree, CancellationToken token)
    {
        this.list = list;
        this.objects = objects;
        this.tree = tree;
        this.token = token;
        pieceObjects = new ObjectMemory?[list.Pieces.Count];
    }

    internal static MemoryBreakdown Build(MemoryNameList list, MemoryObjectDetail? objects, IReadOnlyList<XamlSnapshotNode>? tree,
        CancellationToken token) => new MemoryBreakdownBuilder(list, objects, tree, token).Run();

    private MemoryBreakdown Run()
    {
        for (var i = 0; i < list.Pieces.Count; i++)
        {
            var piece = list.Pieces[i];
            var name = list.Names[piece.Name];
            if ((pieceObjects[i] = ObjectOf(piece, name)) is not null && name.Kind != MemoryAttribution.CallSite) namesWithObjects.Add((name.Layer, name.Kind, name.Name));
        }

        var notes = new List<string>();
        var linked = LinkTree();
        List<MemoryBreakdownGrouping> groupings = [Group(MemoryBreakdown.Layer, AddByLayer), Group(MemoryBreakdown.Type, AddByType)];
        if (objects is null) notes.Add("The app did not say which objects use its memory, so it can't be grouped by element.");
        else if (tree is null or { Count: 0 }) notes.Add("The snapshot has no element tree, so memory can't be grouped by element.");
        else groupings.Add(Group(MemoryBreakdown.Element, AddByElement));
        groupings.Add(Group(MemoryBreakdown.Dll, AddByDll));
        if (groupings.Any(grouping => grouping.Rows.Any(row => row.Kind == MemoryBreakdownRow.SmallerKind)))
        {
            notes.Add($"Each grouping lists its {MaximumRows:N0} largest rows and {MaximumRanges:N0} largest address ranges. The rest is in rows named 'Smaller items'.");
        }

        var described = Describe(groupings);
        if (work >= MaximumWork) notes.Add("There were too many links between the objects, so some links and references are missing.");
        else if (incompleteLinks) notes.Add($"Some objects are linked to {MaximumReached:N0} or more others, so some of their links and references can be missing.");
        return new(MemoryBreakdown.CurrentVersion, groupings, described, tree?.Count ?? 0, linked, notes);
    }

    private ObjectMemory? ObjectOf(in MemoryPiece piece, MemoryName name) => objects is null ? null
        : piece.Block >= 0 ? objects.BlockObjects[piece.Block]
        : name.Source == MemoryBreakdownRow.TagSource ? objects.RegionObjects.GetValueOrDefault(piece.Allocation) : null;

    // XAML reports an element's peer, which is also the address in the tree snapshot. An element without a peer can't be linked.
    private long LinkTree()
    {
        if (tree is null || objects is null) return 0;
        var byAddress = new Dictionary<ulong, ulong>();
        foreach (var node in tree)
        {
            nodes.TryAdd(node.Id, node);
            if (Address(node.ObjectAddress) is { } address and not 0) byAddress.TryAdd(address, node.Id);
        }

        foreach (var (id, (item, _)) in objects.Graph.Objects)
        {
            if (item.Kind == MemoryMap.ElementKind && item.PeerId != 0 && byAddress.TryGetValue(item.PeerId, out var node)) nodeOf[id] = node;
        }

        return nodeOf.Values.Distinct().LongCount();
    }

    private static ulong? Address(string? text) => text is not null && text.StartsWith("0x", StringComparison.OrdinalIgnoreCase) &&
        ulong.TryParse(text.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out var value) ? value : null;

    // ---- Groupings ----

    private sealed class Node
    {
        internal required Node? Parent;
        internal required string Kind;
        internal required string Name;
        internal readonly List<Node> Children = [];
        internal long Bytes;
        internal long Count;
        internal bool Any;            // has a piece below it, so that Inferred and Source mean something
        internal bool Inferred = true;
        internal string? Source;
        internal ulong? Object;
        internal ulong Address;
        internal ulong Length;
        internal ulong? TreeNode;

        internal void Add(long bytes, long count, bool inferred, string? source)
        {
            Bytes = checked(Bytes + bytes);
            Count += count;
            Source = !Any || Source == source ? source : null;
            Inferred &= inferred;
            Any = true;
        }

        internal void Take(Node from)
        {
            Add(from.Bytes, from.Count, from.Inferred, from.Source);
            (from.Bytes, from.Count, from.Any, from.Inferred, from.Source) = (0, 0, false, true, null);
        }
    }

    // Rows on their way. Nodes has each parent before its children.
    private sealed class Rows
    {
        private readonly Dictionary<(Node? Parent, string Kind, string Key), Node> known = [];
        internal readonly List<Node> Nodes = [];

        internal Node Get(Node? parent, string kind, string name, string? key = null)
        {
            if (known.TryGetValue((parent, kind, key ?? name), out var node)) return node;
            node = new() { Parent = parent, Kind = kind, Name = name };
            known.Add((parent, kind, key ?? name), node);
            parent?.Children.Add(node);
            Nodes.Add(node);
            return node;
        }


        internal Node Object(Node? parent, ulong id, string name)
        {
            var node = Get(parent, MemoryBreakdownRow.ObjectKind, name, MemoryObjectMapper.Hex(id));
            node.Object = id;
            return node;
        }
    }

    private MemoryBreakdownGrouping Group(string id, Action<Rows, MemoryPiece, MemoryName, ObjectMemory?> add)
    {
        var rows = new Rows();
        for (var i = 0; i < list.Pieces.Count; i++)
        {
            if ((i & 1023) == 0) token.ThrowIfCancellationRequested();
            if (list.Pieces[i].Bytes != 0) add(rows, list.Pieces[i], list.Names[list.Pieces[i].Name], pieceObjects[i]);
        }

        // Memory of the row itself needs its own row next to those below it. Any is set only for such memory so far.
        foreach (var node in rows.Nodes.Where(node => node is { Any: true, Children.Count: not 0 }).ToArray())
        {
            rows.Get(node, MemoryBreakdownRow.GroupKind, NoPlace).Take(node);
        }

        for (var i = rows.Nodes.Count - 1; i >= 0; i--)
        {
            var node = rows.Nodes[i];
            node.Parent?.Add(node.Bytes, node.Count, node.Inferred, node.Source);
        }

        return new(id, Choose(rows));
    }

    private void AddByLayer(Rows rows, MemoryPiece piece, MemoryName name, ObjectMemory? item)
    {
        if (name.Layer == MemoryAttribution.UnknownLayer) AddUnknown(rows, piece, name, item);
        else AddPlace(rows, NameRow(rows, rows.Get(null, MemoryBreakdownRow.LayerKind, MemoryLayers.Name(name.Layer), name.Layer), name, item), piece, name, item);
    }

    private void AddByType(Rows rows, MemoryPiece piece, MemoryName name, ObjectMemory? item)
    {
        if (name.Layer == MemoryAttribution.UnknownLayer) AddUnknown(rows, piece, name, item);
        else AddPlace(rows, rows.Get(NameRow(rows, null, name, item), MemoryBreakdownRow.LayerKind, MemoryLayers.Name(name.Layer), name.Layer), piece, name, item);
    }

    private void AddByDll(Rows rows, MemoryPiece piece, MemoryName name, ObjectMemory? item)
    {
        if (name.Layer == MemoryAttribution.UnknownLayer)
        {
            AddUnknown(rows, piece, name, item);
            return;
        }

        var module = piece.Module is { } path ? rows.Get(null, MemoryBreakdownRow.ModuleKind, Shorten(Path.GetFileName(path)), path.ToUpperInvariant())
            : rows.Get(null, MemoryBreakdownRow.GroupKind, NoDll);
        AddPlace(rows, NameRow(rows, module, name, item), piece, name, item);
    }

    private void AddByElement(Rows rows, MemoryPiece piece, MemoryName name, ObjectMemory? item)
    {
        if (item is null)
        {
            if (name.Layer == MemoryAttribution.UnknownLayer) AddUnknown(rows, piece, name, item);
            else
            {
                var layer = rows.Get(rows.Get(null, MemoryBreakdownRow.GroupKind, NotTied), MemoryBreakdownRow.LayerKind, MemoryLayers.Name(name.Layer), name.Layer);
                AddPlace(rows, NameRow(rows, layer, name, null), piece, name, null, alone: true);
            }

            return;
        }

        var use = MemoryObjectMapper.UseOf(item);
        if (use is MemoryObjectMap.Shared or MemoryObjectMap.NoUser)
        {
            var kind = MemoryObjectKinds.Label(MemoryObjectMapper.Describe(objects!.Graph, item.Id).Kind);
            var group = rows.Get(null, MemoryBreakdownRow.GroupKind, use == MemoryObjectMap.Shared ? SeveralUsers : NoUser);
            Count(rows.Object(rows.Get(group, MemoryBreakdownRow.NameKind, kind), item.Id, Label(item.Id)), piece, name);
            return;
        }

        var element = use == MemoryObjectMap.Element ? item.Id : item.Users[0];
        Node row;
        if (nodeOf.TryGetValue(element, out var treeNode)) row = TreeRow(rows, treeNode);
        else
        {
            var type = MemoryObjectMapper.Describe(objects!.Graph, element).TypeName ?? "Unknown type";
            row = rows.Get(rows.Get(rows.Get(null, MemoryBreakdownRow.GroupKind, NotLinked), MemoryBreakdownRow.NameKind, type),
                MemoryBreakdownRow.ElementKind, Label(element), MemoryObjectMapper.Hex(element));
        }

        row.Object ??= element;
        Count(rows.Object(row, item.Id, item.Id == element ? OwnMemory : Label(item.Id)), piece, name);
    }

    // The row of an element in the tree, below the rows of its ancestors.
    private Node TreeRow(Rows rows, ulong id)
    {
        var path = new List<XamlSnapshotNode>();
        var seen = new HashSet<ulong>();
        for (ulong? next = id; next is { } current && seen.Add(current) && nodes.TryGetValue(current, out var node); next = node.ParentId) path.Add(node);
        Node? row = null;
        for (var i = path.Count - 1; i >= 0; i--)
        {
            var node = path[i];
            row = rows.Get(row, MemoryBreakdownRow.ElementKind, Shorten(Label(node.Type, node.Name)), "tree/" + node.Id.ToString(CultureInfo.InvariantCulture));
            row.TreeNode = node.Id;
        }

        return row!;
    }

    // Without symbols a call site is only an address in a DLL. The object's type says more, and its details still have the call site.
    private Node NameRow(Rows rows, Node? parent, MemoryName name, ObjectMemory? item)
    {
        if (item is null || name.Kind != MemoryAttribution.CallSite) return rows.Get(parent, MemoryBreakdownRow.NameKind, name.Name, $"{name.Kind}/{name.Name}");
        var (_, kind, typeName, _) = MemoryObjectMapper.Describe(objects!.Graph, item.Id);
        var type = Shorten(typeName ?? MemoryObjectKinds.Label(kind));
        return rows.Get(parent, MemoryBreakdownRow.NameKind, type, "objectType/" + type);
    }

    // Who allocated it is not known, so where it is has to do.
    private void AddUnknown(Rows rows, MemoryPiece piece, MemoryName name, ObjectMemory? item)
    {
        var what = NameRow(rows, rows.Get(null, MemoryBreakdownRow.LayerKind, Unknown, MemoryAttribution.UnknownLayer), name, null);
        if (item is not null)
        {
            AddPlace(rows, what, piece, name, item);
            return;
        }

        // The site of an allocation without a call stack is its address, which the range has too.
        if (name.Site is { } site && piece is { Block: >= 0 } or { Address: 0 }) what = rows.Get(what, MemoryBreakdownRow.SiteKind, site);
        Count(piece.Address == 0 ? what : Range(rows, what, piece), piece, name);
    }

    // Below a name: the object it belongs to, else the call site, else the address range.
    private void AddPlace(Rows rows, Node parent, MemoryPiece piece, MemoryName name, ObjectMemory? item, bool alone = false)
    {
        if (item is not null) parent = rows.Object(parent, item.Id, Label(item.Id));
        else
        {
            if (!alone && namesWithObjects.Contains((name.Layer, name.Kind, name.Name))) parent = rows.Get(parent, MemoryBreakdownRow.GroupKind, NotTied);
            if (name.Site is { } site) parent = rows.Get(parent, MemoryBreakdownRow.SiteKind, site);
            else if (piece is { Block: < 0, Address: not 0 }) parent = Range(rows, parent, piece);
        }

        Count(parent, piece, name);
    }

    private static Node Range(Rows rows, Node parent, MemoryPiece piece)
    {
        var address = MemoryObjectMapper.Hex(piece.Address);
        var node = rows.Get(parent, MemoryBreakdownRow.RangeKind, piece.Block >= 0 ? $"Heap block at {address}" : $"Memory at {address}", address);
        (node.Address, node.Length) = (piece.Address, Math.Max(node.Length, piece.Length));
        return node;
    }

    private static void Count(Node node, MemoryPiece piece, MemoryName name) => node.Add(piece.Bytes, 1, name.Kind == MemoryAttribution.Inferred,
        name.Kind == MemoryAttribution.NoName ? MemoryBreakdownRow.NoSource : name.Source);

    // Keeps the largest rows. A row is only looked at once its parent is kept, and what is left out is one row under each parent.
    private List<MemoryBreakdownRow> Choose(Rows rows)
    {
        var order = new Dictionary<Node, int>(rows.Nodes.Count);
        foreach (var node in rows.Nodes) order.Add(node, order.Count);
        var waiting = new PriorityQueue<Node, (long, int)>();
        void Wait(IEnumerable<Node> items)
        {
            foreach (var node in items) waiting.Enqueue(node, (-node.Bytes, order[node]));
        }

        Wait(rows.Nodes.Where(node => node.Parent is null));
        var kept = new Dictionary<Node, string>();
        var result = new List<MemoryBreakdownRow>();
        var left = new List<Node>();
        var ranges = 0;
        while (waiting.TryDequeue(out var node, out _))
        {
            var range = node.Kind == MemoryBreakdownRow.RangeKind;
            if (range ? ranges == MaximumRanges : kept.Count - ranges == MaximumRows)
            {
                left.Add(node);
                continue;
            }

            if (range) ranges++;
            var id = (kept.Count + 1).ToString(CultureInfo.InvariantCulture);
            kept.Add(node, id);
            result.Add(new(id, node.Parent is { } parent ? kept[parent] : null, node.Kind, node.Name, node.Bytes, node.Count, node is { Any: true, Inferred: true },
                node.Object is { } item ? MemoryObjectMapper.Hex(item) : null, range ? MemoryObjectMapper.Hex(node.Address) : null,
                range ? checked((long)node.Length) : null, range ? Nearby(node.Address) : null, node.TreeNode, node.Source));
            Wait(node.Children);
        }

        var rest = new Dictionary<string, (long Bytes, long Count, long Rows, bool Inferred)>();
        foreach (var node in left)
        {
            var parent = node.Parent is { } above ? kept[above] : "";
            var sum = rest.GetValueOrDefault(parent, (0, 0, 0, true));
            rest[parent] = (checked(sum.Bytes + node.Bytes), sum.Count + node.Count, sum.Rows + 1, sum.Inferred && node.Inferred);
        }

        result.AddRange(rest.OrderByDescending(item => item.Value.Bytes).ThenBy(item => item.Key, StringComparer.Ordinal).Select(item =>
            new MemoryBreakdownRow($"{item.Key}/smaller", item.Key.Length == 0 ? null : item.Key, MemoryBreakdownRow.SmallerKind,
                $"Smaller items ({item.Value.Rows:N0})", item.Value.Bytes, item.Value.Count, item.Value.Inferred)));
        return result;
    }

    // The DLLs just before and after an address, or the one it is in. They only hint at who allocated it.
    private string[]? Nearby(ulong address)
    {
        int low = 0, high = list.Images.Count;
        while (low < high)
        {
            var middle = (low + high) / 2;
            if (list.Images[middle].Start <= address) low = middle + 1;
            else high = middle;
        }

        string Name(int index) => Shorten(Path.GetFileName(list.Images[index].Path));
        if (low > 0 && address < list.Images[low - 1].End) return [Name(low - 1)];
        List<string> result = [];
        if (low > 0) result.Add(Name(low - 1));
        if (low < list.Images.Count) result.Add(Name(low));
        return result.Count == 0 ? null : [.. result.Distinct(StringComparer.OrdinalIgnoreCase)];
    }

    // ---- Objects ----

    private List<MemoryBreakdownObject> Describe(IReadOnlyList<MemoryBreakdownGrouping> groupings)
    {
        if (objects is null) return [];
        var ids = groupings.SelectMany(grouping => grouping.Rows).Select(row => Address(row.ObjectId)).OfType<ulong>().ToHashSet();
        var items = objects.Use.Items.ToLookup(item => item.Id);
        var parts = new Dictionary<ulong, Dictionary<(string Use, int Name), (long Bytes, long Blocks)>>();
        for (var i = 0; i < list.Pieces.Count; i++)
        {
            if (pieceObjects[i] is not { } item || !ids.Contains(item.Id)) continue;
            if (!parts.TryGetValue(item.Id, out var known)) parts.Add(item.Id, known = []);
            var key = (MemoryObjectMapper.UseOf(item), list.Pieces[i].Name);
            var sum = known.GetValueOrDefault(key);
            known[key] = (sum.Bytes + list.Pieces[i].Bytes, sum.Blocks + 1);
        }

        // What an element uses is what lists it as a user, so the two always agree.
        var used = new Dictionary<ulong, HashSet<ulong>>();
        foreach (var item in objects.Use.Items.Where(item => item.Shared))
        {
            foreach (var user in item.Users.Where(ids.Contains))
            {
                if (!used.TryGetValue(user, out var known)) used.Add(user, known = []);
                known.Add(item.Id);
            }
        }

        var uses = new Dictionary<ulong, List<(ulong To, uint Kind)>>();
        var usedBy = new Dictionary<ulong, List<(ulong From, uint Kind)>>();
        foreach (var (from, to, kind, _) in objects.Graph.Links)
        {
            if (from == to) continue;
            if (!uses.TryGetValue(from, out var known)) uses.Add(from, known = []);
            known.Add((to, kind));
            if (!usedBy.TryGetValue(to, out var users)) usedBy.Add(to, users = []);
            users.Add((from, kind));
        }

        var result = new List<MemoryBreakdownObject>();
        foreach (var id in ids.OrderByDescending(id => items[id].Sum(item => item.Resident)).ThenBy(id => id))
        {
            token.ThrowIfCancellationRequested();
            var own = items[id].OrderByDescending(item => item.Resident).ToArray();
            var (layer, kind, typeName, name) = MemoryObjectMapper.Describe(objects.Graph, id);
            var (links, reached) = Links(id, uses, usedBy);
            var shared = kind == MemoryMap.KindName(MemoryMap.ElementKind) ? used.GetValueOrDefault(id, []) : reached.Where(other => items[other].Any(item => item.Shared)).ToHashSet();
            shared.Remove(id);
            var references = shared.Select(other => (Id: other, Bytes: items[other].Sum(item => item.Resident), Users: items[other].Max(item => item.Users.LongLength)))
                .OrderByDescending(item => item.Bytes).ThenBy(item => item.Id).ToArray();
            var ownParts = parts.GetValueOrDefault(id, []).OrderByDescending(part => part.Value.Bytes).ThenBy(part => part.Key).ToArray();
            var users = own.Where(item => item.Shared).SelectMany(item => item.Users).Distinct().Take(MemoryObjectMapper.MaximumUsers);
            result.Add(new(MemoryObjectMapper.Hex(id), own.Length == 0 ? MemoryObjectMap.Element : MemoryObjectMapper.UseOf(own[0]), layer, kind, typeName, name,
                own.Sum(item => item.Resident), own.Sum(item => item.Bytes), own.Sum(item => item.Blocks),
                own.Select(item => item.Shared ? item.Users.LongLength : 0).DefaultIfEmpty().Max(),
                nodeOf.TryGetValue(id, out var node) ? node : null,
                [.. users.Select(user => { var known = MemoryObjectMapper.Describe(objects.Graph, user); return new MemoryObjectUser(MemoryObjectMapper.Hex(user), known.TypeName, known.Name,
                    nodeOf.TryGetValue(user, out var userNode) ? userNode : null); })],
                [.. ownParts.Take(MaximumParts).Select(part => new MemoryBreakdownPart(part.Key.Use, list.Names[part.Key.Name].Layer, list.Names[part.Key.Name].Name,
                    list.Names[part.Key.Name].Source, list.Names[part.Key.Name].Site, part.Value.Bytes, part.Value.Blocks))], Math.Max(0, ownParts.Length - MaximumParts),
                [.. references.Take(MaximumReferences).Select(item => new MemoryBreakdownReference(MemoryObjectMapper.Hex(item.Id), Label(item.Id),
                    MemoryObjectMapper.Describe(objects.Graph, item.Id).Layer, item.Bytes, item.Users))], Math.Max(0, references.Length - MaximumReferences),
                Listed(id, links), Math.Max(0, links.Count - MaximumLinks)));
        }

        return result;
    }

    // The first links, but always one for each stage of the way to the screen that has any. Otherwise a stage would look like the DLLs
    // didn't report it, for example for an atlas that many surfaces use.
    private static MemoryBreakdownLink[] Listed(ulong id, List<MemoryBreakdownLink> links)
    {
        if (links.Count <= MaximumLinks) return [.. links];
        var self = MemoryObjectMapper.Hex(id);
        var stages = new HashSet<string>();
        var kept = new HashSet<int>();
        for (var i = 0; i < links.Count; i++)
        {
            if (links[i].To != self && SnapshotMemoryChainStage.Of(links[i].ToKind) is { } to && stages.Add(to)) kept.Add(i);
            if (links[i].From != self && SnapshotMemoryChainStage.Of(links[i].FromKind) is { } from && stages.Add(from)) kept.Add(i);
        }

        for (var i = 0; kept.Count < MaximumLinks; i++) kept.Add(i);
        return [.. kept.Order().Select(i => links[i])];
    }

    // The links from an object, each after the one that leads to it. Those on the way to a surface or texture come first. Links to
    // other elements are left out: what those use isn't this object's. Reached doesn't have the objects that lead to this one.
    private (List<MemoryBreakdownLink> Links, List<ulong> Reached) Links(ulong start, Dictionary<ulong, List<(ulong To, uint Kind)>> uses,
        Dictionary<ulong, List<(ulong From, uint Kind)>> usedBy)
    {
        var graph = objects!.Graph;
        var order = new List<(ulong From, ulong To, uint Kind)>();
        var parent = new Dictionary<ulong, int> { [start] = -1 }; // the link in order that first led to each object
        var pending = new Queue<ulong>([start]);
        while (pending.TryDequeue(out var from) && parent.Count < MaximumReached)
        {
            foreach (var (to, kind) in uses.GetValueOrDefault(from, []))
            {
                if (work >= MaximumWork || parent.Count >= MaximumReached) break;
                work++;
                if (graph.Objects.TryGetValue(to, out var target) && target.Object.Kind == MemoryMap.ElementKind || parent.ContainsKey(to)) continue;
                parent.Add(to, order.Count);
                order.Add((from, to, kind));
                pending.Enqueue(to);
            }
        }

        incompleteLinks |= parent.Count >= MaximumReached;
        var first = new bool[order.Count];
        for (var i = 0; i < order.Count; i++)
        {
            if (!graph.Objects.TryGetValue(order[i].To, out var target) || !OnTheScreen(target.Object.Kind)) continue;
            for (var link = i; link >= 0 && !first[link]; link = parent[order[link].From]) first[link] = true;
        }

        var leading = graph.Objects.TryGetValue(start, out var self) && OnTheScreen(self.Object.Kind) ? LinksTo(start, usedBy) : [];
        var links = order.Where((_, index) => first[index]).Concat(leading).Concat(order.Where((_, index) => !first[index]))
            .Select(link => new MemoryBreakdownLink(MemoryObjectMapper.Hex(link.From), Label(link.From), MemoryMap.LinkName(link.Kind),
                MemoryObjectMapper.Hex(link.To), MemoryObjectMapper.Describe(graph, link.To).Kind, Label(link.To), Detail(link.To),
                MemoryObjectMapper.Describe(graph, link.From).Kind)).ToList();
        return (links, [.. parent.Keys]);
    }

    // The links that lead to an object on the screen, back to the elements. Those from other objects on the screen come first.
    private List<(ulong From, ulong To, uint Kind)> LinksTo(ulong start, Dictionary<ulong, List<(ulong From, uint Kind)>> usedBy)
    {
        var graph = objects!.Graph;
        var result = new List<(ulong From, ulong To, uint Kind)>();
        var known = new HashSet<ulong> { start };
        var pending = new Queue<ulong>([start]);
        while (pending.TryDequeue(out var to) && known.Count < MaximumReached)
        {
            foreach (var (from, kind) in usedBy.GetValueOrDefault(to, []))
            {
                if (work >= MaximumWork || known.Count >= MaximumReached) break;
                work++;
                if (!known.Add(from)) continue;
                result.Add((from, to, kind));
                if (KindOf(from) != MemoryMap.ElementKind) pending.Enqueue(from);
            }
        }

        incompleteLinks |= known.Count >= MaximumReached;
        return [.. result.OrderBy(link => !OnTheScreen(KindOf(link.From)))];

        uint KindOf(ulong id) => graph.Objects.TryGetValue(id, out var item) ? item.Object.Kind : 0;
    }

    // A XAML surface, visual, surface, atlas or texture.
    private static bool OnTheScreen(uint kind) => kind is >= 10 and <= MemoryMap.TextureKind;

    private string? Detail(ulong id) => objects!.Graph.Textures.TryGetValue(id, out var texture)
        ? $"{texture.Width:N0} x {texture.Height:N0}, format {texture.Format}, {texture.MipLevels:N0} mip levels" : null;

    private string Label(ulong id)
    {
        var (_, kind, typeName, name) = MemoryObjectMapper.Describe(objects!.Graph, id);
        return Shorten(Label(typeName ?? MemoryObjectKinds.Label(kind), name));
    }

    private static string Label(string type, string? name) => string.IsNullOrEmpty(name) ? type : $"{type} \"{name}\"";
    private static string Shorten(string text) => text.Length <= MaximumText ? text : text[..(MaximumText - 3)] + "...";
}
