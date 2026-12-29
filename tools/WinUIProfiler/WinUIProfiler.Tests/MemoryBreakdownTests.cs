// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Xml.Linq;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Target;
using static MemoryLedgerTests;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

// The rows of the Memory tab, the comparison and "snapshot memory --group-by", which all come from the breakdown of a ledger.
internal static class MemoryBreakdownTests
{
    private const ulong Grid = 0x10100, Button = 0x10200, Brush = 0x10300, Image = 0x10400, Unused = 0x10500, NoPeer = 0x10600, NoObject = 0x10700, NoSymbol = 0x10800;
    private const ulong Untagged = 0x10900, UnknownRegion = 0x700000, ImageRegion = 0x710000;
    private const ulong GridNode = ulong.MaxValue - 1, ButtonNode = ulong.MaxValue - 2; // of SnapshotStorageTests.Capture

    internal static async Task RunAsync()
    {
        Groupings();
        WithoutObjectsOrTree();
        Limits();
        Details();
        ManyLinks();
        ManySurfaces();
        TaggedFileIsNotTheObjects();
        KindOfMemory();
        InvalidBreakdownsAreRejected();
        MissingMemory();
        Notes();
        Comparison();
        ComparisonOfUnevenRows();
        ComparisonOfRenamedRows();
        ConnectionStatesHaveNames();
        await StoredAndShownAsync();
    }

    private static MemoryLedger Scene(ulong brush = 30, ulong image = 40, bool tree = true, bool objects = true, string? reason = null,
        string phase = MemoryLedger.BeforeInjection) => SceneCapture(brush, image, tree, objects, reason, phase).Ledger;

    // A grid with a button. The button has a brush, and both use an image that also has a region of its own.
    private static MemoryLedgerCapture SceneCapture(ulong brush = 30, ulong image = 40, bool tree = true, bool objects = true, string? reason = null,
        string phase = MemoryLedger.BeforeInjection)
    {
        const ulong Create = MemoryAttributionTests.Xaml + 0x100, Load = MemoryAttributionTests.Xaml + 0x200, Nameless = MemoryAttributionTests.Xaml + 0x400;
        (ulong Address, ulong Bytes, ulong Caller)[] memory =
        [
            (Grid, 10, Create), (Button, 20, Create), (Brush, brush, Load), (Image, image, Load), (Unused, 50, Load), (NoPeer, 60, Create),
            (NoObject, 70, Create), (NoSymbol, 80, Nameless), (Untagged, 90, 0)
        ];
        memory = [.. memory.Where(item => item.Bytes > 0)];
        var blocks = memory.Select(item => MemoryAttributionTests.Block(item.Address, item.Bytes)).ToArray();
        LedgerTagEntry[] tags =
        [
            .. memory.Where(item => item.Address != Untagged).Select(item => MemoryAttributionTests.Entry(item.Address, item.Bytes, item.Caller)),
            MemoryAttributionTests.Entry(ImageRegion, 3 * 4096, Load, kind: LedgerTagKind.VirtualAlloc)
        ];
        var walk = Capture(
            [
                Region(MemoryMapTests.Heap, LedgerCategory.Heap, 4), Region(UnknownRegion, LedgerCategory.Other, 2), Region(ImageRegion, LedgerCategory.Other, 3),
                .. MemoryAttributionTests.Images()
            ],
            [MemoryAttributionTests.HeapWith(MemoryMapTests.Heap, 0, blocks, 4)], blocks, mappings: MemoryAttributionTests.Modules(),
            tags: new(true, [new() { Module = MemoryAttributionTests.Xaml, Layer = 2 }], tags, [], []));
        var rundown = new MemoryMapTests.Rundown(MemoryMapTests.Xaml, 2, 1)
            .Object(Grid, 1, peer: 0xFFFFFFFFFFFFFFF1).Object(Button, 1, peer: 0xFFFFFFFFFFFFFFF2).Object(NoPeer, 1)
            .Object(Image, 5, shared: true).Object(Unused, 5, shared: true).Object(NoSymbol, 2)
            .Block(Image, ImageRegion, 3 * 4096)
            .Link(Grid, Image).Link(Button, Image).Link(Grid, NoSymbol);
        if (brush > 0) rundown.Object(Brush, 2).Link(Button, Brush);
        return MemoryAttributionTests.Build(walk, reason: reason, phase: phase, tree: tree ? SnapshotStorageTests.Capture(100).XamlNodes : null,
            objects: objects ? new(MemoryMapAssembler.Assemble(rundown.End(), [MemoryMapTests.Xaml], 50), new bool[blocks.Length]) : null);
    }

    private static SnapshotViewerData View(MemoryLedger? ledger, long qpc = 100) =>
        SnapshotViewerData.FromDocument(ledger is null ? SnapshotStorageTests.Capture(qpc) : TreeSnapshotCodec.WithMemory(SnapshotStorageTests.Capture(qpc), ledger));

    // Every level of every grouping adds up, in the file and on the screen.
    private static SnapshotMemoryData CheckRows(MemoryLedger ledger)
    {
        CheckSums(ledger);
        Require(ledger.Breakdown is not null, $"The ledger has no groupings: {string.Join(" ", ledger.Notes)}");
        MemoryLedgerCodec.Validate(ledger);
        var data = View(ledger).Memory;
        foreach (var grouping in data.Groupings)
        {
            Require(grouping.Roots.Sum(row => row.Bytes) == ledger.TotalBytes, $"The {grouping.Id} rows must sum to the total.");
            foreach (var row in grouping.Rows().Where(row => row.Children.Count > 0))
                Require(row.Children.Sum(child => child.Bytes) == row.Bytes && row.Children.All(child => child.Parent == row), $"The rows below {row.Name} ({grouping.Id}) must sum to it.");
        }

        foreach (var item in ledger.Breakdown!.Objects.Where(item => item.OmittedParts == 0))
            Require(item.Parts.Sum(part => part.ResidentBytes) == item.ResidentBytes, $"The parts of {item.Id} must sum to it.");
        return data;
    }

    private static SnapshotMemoryItem Find(SnapshotMemoryData data, string grouping, params string[] path)
    {
        var rows = data.Grouping(grouping)!.Roots;
        SnapshotMemoryItem? found = null;
        foreach (var name in path)
        {
            found = rows.SingleOrDefault(row => row.Name == name) ?? throw new InvalidOperationException(
                $"There is no '{name}' of {string.Join(" / ", path)} by {grouping}, only {string.Join(", ", rows.Select(row => $"{row.Name} [{row.ObjectId}]"))}.");
            rows = found.Children;
        }

        return found!;
    }

    private static void Groupings()
    {
        var data = CheckRows(Scene());
        Require(data.Groupings.Select(grouping => grouping.Id).Order().SequenceEqual(["dll", "element", "layer", "region", "type"]), "All groupings must be offered.");

        // Total, layer, type, object.
        var create = Find(data, "layer", "XAML", "CButton");
        Require(create.Bytes == 10 + 20 + 60 + 70 && create.Children.Count(row => row.Kind == MemoryBreakdownRow.ObjectKind) == 3 &&
            create.Children.Single(row => row.Name == MemoryBreakdownBuilder.NotTied).Bytes == 70, "A type must list its objects and what no object has.");
        Require(Find(data, "layer", "XAML", "CImage::Load").Children.Single(row => row.ObjectId == MemoryObjectMapper.Hex(Image)) is { Bytes: 40 + 3 * 4096, Count: 2 },
            "An object must have its blocks and its regions.");
        Require(Find(data, "layer", "XAML", "T").Children.Single().ObjectId == MemoryObjectMapper.Hex(NoSymbol), "Without symbols the object's type must name the row.");
        Require(Find(data, "type", "CButton", "XAML").Bytes == create.Bytes, "The type grouping must have the same memory.");

        // An element has its own memory, what only it uses, and the elements below it.
        var grid = data.Grouping("element")!.Roots.Single(row => row.TreeNode == GridNode);
        var button = grid.Children.Single(row => row.TreeNode == ButtonNode);
        Require(button.Bytes == 20 + 30 && button.ObjectId == MemoryObjectMapper.Hex(Button) && grid.Bytes == 10 + 80 + button.Bytes,
            $"The element rows are wrong: {grid.Bytes}, {button.Bytes}");
        Require(data.FindElement(ButtonNode)?.Item.Id == button.Id && data.FindTreeNode(button) == ButtonNode &&
            data.FindTreeNode(button.Children.Single(row => row.ObjectId == MemoryObjectMapper.Hex(Brush))) == ButtonNode, "Rows and tree nodes must lead to each other.");
        Require(Find(data, "element", MemoryBreakdownBuilder.SeveralUsers).Bytes == 40 + 3 * 4096 && Find(data, "element", MemoryBreakdownBuilder.NoUser).Bytes == 50 &&
            Find(data, "element", MemoryBreakdownBuilder.NotLinked).Bytes == 60 && Find(data, "element", MemoryBreakdownBuilder.NotTied).Bytes >= 70,
            "Memory outside the element tree must be listed by why it is there.");
        Require(data.Ledger!.Breakdown is { TreeElements: 2, LinkedElements: 2 }, "Both elements must be linked.");
        Require(Find(data, "dll", "Microsoft.ui.xaml.dll").Bytes >= create.Bytes + 40 + 3 * 4096, "A DLL must have what it allocated.");

        // Unknown opens to addresses, sizes and nearby DLLs, and is the same in every grouping.
        foreach (var id in new[] { "layer", "type", "element", "dll" })
        {
            var unknown = Find(data, id, MemoryBreakdownBuilder.Unknown);
            var ranges = unknown.Descendants().Where(row => row.Kind == MemoryBreakdownRow.RangeKind).ToArray();
            Require(unknown.Bytes == data.UnknownBytes && ranges.Any(row => row is { Address: "0x700000", Length: 8192, Bytes: 8192, Nearby.Count: > 0 }) &&
                ranges.Any(row => row is { Address: "0x10900", Bytes: 90 }), $"The unknown memory by {id} must have its ranges.");
        }
    }

    private static void WithoutObjectsOrTree()
    {
        foreach (var (ledger, reason) in new[] { (Scene(tree: false), "no element tree"), (Scene(objects: false), "did not say which objects") })
        {
            var data = CheckRows(ledger);
            Require(data.Grouping("element") is null && data.Groupings.Count == 4 && data.Notes.Any(note => note.Contains(reason, StringComparison.Ordinal)),
                $"The element grouping must be missing with a reason ({reason}): {string.Join(" ", data.Notes)}");
        }
    }

    private static void Limits()
    {
        const int Elements = 2000, Ranges = 1200;
        var blocks = Enumerable.Range(1, Elements + Ranges).Select(i => MemoryMapTests.Heaped((uint)i, (ulong)(i % 50 + 1))).ToArray();
        var rundown = new MemoryMapTests.Rundown(MemoryMapTests.Xaml, 2, 1);
        foreach (var block in blocks.Take(Elements)) rundown.Object(block.Address, 1);
        var data = CheckRows(MemoryAttributionTests.Build(MemoryMapTests.Walk(blocks, [.. blocks.Take(Elements).Select(MemoryMapTests.Tagged)]),
            objects: new(MemoryMapAssembler.Assemble(rundown.End(), [MemoryMapTests.Xaml], 50), new bool[blocks.Length])).Ledger);
        foreach (var id in new[] { "layer", "type", "dll" })
        {
            var rows = data.Grouping(id)!.Rows().ToLookup(row => row.Kind);
            var others = rows.Where(kind => kind.Key is not (MemoryBreakdownRow.RangeKind or MemoryBreakdownRow.SmallerKind)).Sum(kind => kind.Count());
            Require(rows[MemoryBreakdownRow.RangeKind].Count() is > 400 and <= MemoryBreakdownBuilder.MaximumRanges && others <= MemoryBreakdownBuilder.MaximumRows &&
                rows[MemoryBreakdownRow.ObjectKind].Count() > MemoryBreakdownBuilder.MaximumRows - 50,
                $"By {id}, many ranges must not displace the objects: {string.Join(", ", rows.Select(kind => $"{kind.Key} {kind.Count()}"))}");
            Require(rows[MemoryBreakdownRow.SmallerKind].Count() >= 2 && rows[MemoryBreakdownRow.SmallerKind].All(row => row.Parent is null || row.Parent.Children[^1] == row),
                "What isn't listed must be one row, after the others.");
        }

        Require(data.Notes.Any(note => note.Contains("Smaller items", StringComparison.Ordinal)), "A note must say that rows are missing.");
    }

    private static void Details()
    {
        var data = CheckRows(Scene());
        var image = data.Object(MemoryObjectMapper.Hex(Image))!;
        var brush = data.Object(MemoryObjectMapper.Hex(Brush))!;
        var button = data.Element(ButtonNode)!;
        Require(button is { ResidentBytes: 20, TreeNode: ButtonNode } && button.References.Any(item => item.Id == image.Id && item is { UserCount: 2, ResidentBytes: 40 + 3 * 4096 }),
            "What an element shares must be a reference with its user count, not its memory.");
        var sections = SnapshotMemoryData.Describe(button);
        Require(sections.Any(section => section.Title.StartsWith("References", StringComparison.Ordinal)) && sections.All(section => !section.Title.StartsWith("Used by", StringComparison.Ordinal)),
            "The details of an element must list its references.");
        Require(brush is { Use: MemoryObjectMap.OneUser, UserCount: 1, Users: [{ } user] } && user.Id == button.Id && image is { Use: MemoryObjectMap.Shared, UserCount: 2 },
            "A resource must have its users.");
        Require(image.Parts.Count > 0 && image.Parts.All(part => part.Name == "CImage::Load") && image.Parts.Any(part => part.Site is not null), "A part must have its call site.");

        var path = SnapshotMemoryData.Describe(brush).Single(section => section.Title == "From the element to the screen").Lines;
        Require(path.Count(line => line.Detail == SnapshotMemoryData.LinkNotRecorded) == 4, "Each link that wasn't recorded must be named.");
        var chain = SnapshotMemoryData.Chain(brush);
        Require(chain.Count() == 5 && chain[0].Items.Single().Id == button.Id && chain.Skip(1).All(stage => stage.Items.Count == 0), "The chain must start with the brush's element.");

        // The way from an element to the compositor's texture, across both DLLs.
        LedgerBlock[] blocks = [.. new uint[] { 1, 2, 3, 4 }.Select(i => MemoryMapTests.Heaped(i, 10))];
        ulong Id(int index) => blocks[index].Address;
        SnapshotMemoryData Linked(bool owned)
        {
            var events = new MemoryMapTests.Rundown(MemoryMapTests.Xaml, 2, 1).Object(Id(0), 1).Object(Id(1), 10).Link(Id(0), Id(1), true).Link(Id(1), Id(2), kind: 4).End();
            events.AddRange(new MemoryMapTests.Rundown("dcompi.dll", 4, 1).Object(Id(2), 102, shared: true).Object(Id(3), 103).Link(Id(2), Id(3), owned, 5).End());
            return CheckRows(MemoryAttributionTests.Build(MemoryMapTests.Walk(blocks, [.. blocks.Select(MemoryMapTests.Tagged)]),
                objects: new(MemoryMapAssembler.Assemble(events, [MemoryMapTests.Xaml, "dcompi.dll"], 50), new bool[4])).Ledger);
        }

        var linked = Linked(true);
        chain = SnapshotMemoryData.Chain(linked.Object(MemoryObjectMapper.Hex(Id(0)))!);
        Require(chain.Select(stage => stage.Items.Count).SequenceEqual([1, 0, 1, 1, 1]) && chain[4].Items[0].Id == MemoryObjectMapper.Hex(Id(3)),
            $"The chain must cross the DLLs: {string.Join(",", chain.Select(stage => stage.Items.Count))}");
        foreach (var (owned, index) in new[] { (true, 2), (false, 2), (false, 3) })
        {
            var item = Linked(owned).Object(MemoryObjectMapper.Hex(Id(index)))!;
            chain = SnapshotMemoryData.Chain(item);
            Require(chain.Select(stage => stage.Items.SingleOrDefault()?.Id).SequenceEqual([MemoryObjectMapper.Hex(Id(0)), null, .. Enumerable.Range(1, 3).Select(i => MemoryObjectMapper.Hex(Id(i)))]),
                $"An atlas or a texture must lead back to its element: {string.Join(",", chain.Select(stage => stage.Items.Count))}");
            Require(item.References.All(reference => reference.Id == MemoryObjectMapper.Hex(Id(3))), "What leads to an object isn't something it uses.");
        }

        // A XAML surface and the compositor's surface are in the same stage.
        var surfaces = new MemoryMapTests.Rundown(MemoryMapTests.Xaml, 2, 1).Object(Id(0), 1).Object(Id(1), 10).Link(Id(0), Id(1)).Link(Id(1), Id(2), kind: 4).End();
        surfaces.AddRange(new MemoryMapTests.Rundown("dcompi.dll", 4, 1).Object(Id(2), 101).End());
        var both = CheckRows(MemoryAttributionTests.Build(MemoryMapTests.Walk(blocks, [.. blocks.Select(MemoryMapTests.Tagged)]),
            objects: new(MemoryMapAssembler.Assemble(surfaces, [MemoryMapTests.Xaml, "dcompi.dll"], 50), new bool[4])).Ledger);
        foreach (var index in new[] { 1, 2 })
        {
            var ids = SnapshotMemoryData.Chain(both.Object(MemoryObjectMapper.Hex(Id(index)))!)[2].Items.Select(item => item.Id);
            Require(ids.SequenceEqual([MemoryObjectMapper.Hex(Id(index)), MemoryObjectMapper.Hex(Id(3 - index))]), $"Both surfaces must be in the chain: {string.Join(",", ids)}");
        }

        Require(brush.Users[0].TreeNode == ButtonNode, "A user must have its tree node, because its own object can be missing from the list.");

        var lines = data.Describe(data.Grouping("layer")!.Rows().Single(row => row.Address == "0x700000")).SelectMany(section => section.Lines).ToArray();
        Require(lines.Any(line => line.Detail?.StartsWith("0x700000", StringComparison.Ordinal) == true) &&
            lines.Any(line => line.Text.Contains("a hint, not an owner", StringComparison.Ordinal)), "A range must show where it is.");
    }

    private static void ManyLinks()
    {
        MemoryLedger Linked(int count)
        {
            var blocks = Enumerable.Range(1, count + 1).Select(i => MemoryMapTests.Heaped((uint)i, 10)).ToArray();
            var rundown = new MemoryMapTests.Rundown(MemoryMapTests.Xaml, 2, 1);
            foreach (var block in blocks) rundown.Object(block.Address, 2);
            foreach (var block in blocks.Skip(1)) rundown.Link(blocks[0].Address, block.Address);
            return CheckRows(MemoryAttributionTests.Build(MemoryMapTests.Walk(blocks, [.. blocks.Select(MemoryMapTests.Tagged)]),
                objects: new(MemoryMapAssembler.Assemble(rundown.End(), [MemoryMapTests.Xaml], 50), new bool[blocks.Length])).Ledger).Ledger!;
        }

        const string Incomplete = "can be missing";
        Require(Linked(600).Breakdown!.Notes.Any(note => note.Contains(Incomplete, StringComparison.Ordinal)), "Links that weren't followed must have a note.");
        Require(Linked(20).Breakdown!.Notes.All(note => !note.Contains(Incomplete, StringComparison.Ordinal)), "Complete links need no note.");
    }

    // Each stage of the way to an atlas has to be there, however many surfaces the atlas has.
    private static void ManySurfaces()
    {
        const int Count = 40;
        var blocks = Enumerable.Range(1, 2 * Count + 1).Select(i => MemoryMapTests.Heaped((uint)i, 10)).ToArray();
        var rundown = new MemoryMapTests.Rundown("dcompi.dll", 4, 1).Object(blocks[0].Address, 102);
        for (var i = 1; i <= Count; i++)
        {
            var (surface, visual) = (blocks[i].Address, blocks[Count + i].Address);
            rundown.Object(surface, 101).Object(visual, 100).Link(surface, blocks[0].Address, kind: 4).Link(visual, surface, kind: 2);
        }

        var data = CheckRows(MemoryAttributionTests.Build(MemoryMapTests.Walk(blocks, [.. blocks.Select(MemoryMapTests.Tagged)]),
            objects: new(MemoryMapAssembler.Assemble(rundown.End(), ["dcompi.dll"], 50), new bool[blocks.Length])).Ledger);
        var atlas = data.Object(MemoryObjectMapper.Hex(blocks[0].Address))!;
        var chain = SnapshotMemoryData.Chain(atlas).Select(stage => stage.Items.Count).ToArray();
        Require(atlas is { Links.Count: 32, OmittedLinks: 2 * Count - 32 } && chain is [0, 1, 31, 1, 0], $"A link of each stage must be listed: {atlas.Links.Count}, {string.Join(",", chain)}");
    }

    // The memory of a mapped file is the file's, also when it has a tag. The object must not have it a second time.
    private static void TaggedFileIsNotTheObjects()
    {
        LedgerBlock[] blocks = [MemoryAttributionTests.Block(Image, 40)];
        var walk = Capture([Region(MemoryMapTests.Heap, LedgerCategory.Heap, 4), Region(ImageRegion, LedgerCategory.Mapped, 3), .. MemoryAttributionTests.Images()],
            [MemoryAttributionTests.HeapWith(MemoryMapTests.Heap, 0, blocks, 4)], blocks,
            mappings: [.. MemoryAttributionTests.Modules(), Mapping(ImageRegion, 3, @"C:\app\data.bin")],
            tags: new(true, [new() { Module = MemoryAttributionTests.Xaml, Layer = 2 }],
                [
                    MemoryAttributionTests.Entry(Image, 40, MemoryAttributionTests.Xaml + 0x200),
                    MemoryAttributionTests.Entry(ImageRegion, 3 * 4096, MemoryAttributionTests.Xaml + 0x200, kind: LedgerTagKind.Mapped)
                ], [], []));
        var rundown = new MemoryMapTests.Rundown(MemoryMapTests.Xaml, 2, 1).Object(Image, 5, shared: true).Block(Image, ImageRegion, 3 * 4096);
        var data = CheckRows(MemoryAttributionTests.Build(walk, objects: new(MemoryMapAssembler.Assemble(rundown.End(), [MemoryMapTests.Xaml], 50), new bool[2])).Ledger);
        Require(data.Object(MemoryObjectMapper.Hex(Image))?.ResidentBytes == 40, $"The file's memory must be counted once: {data.Object(MemoryObjectMapper.Hex(Image))?.ResidentBytes}");
    }

    private static void KindOfMemory()
    {
        // Heap memory that couldn't be read opens to its ranges, or to one row when they weren't saved.
        var ledger = Sample().Ledger;
        foreach (var (value, kind) in new[] { (ledger, MemoryBreakdownRow.RangeKind), (MemoryLedgerCollector.Summarize(ledger), MemoryBreakdownRow.SmallerKind) })
        {
            var unknown = View(value).Memory.Grouping("region")!.Roots.Single(row => row.Id == "unknown");
            Require(unknown.Children.Single() is { Bytes: 4096 } range && range.Kind == kind && (kind == MemoryBreakdownRow.SmallerKind || range is { Address: "0x15000", Length: 4096 }),
                "Unknown heap memory must open to its ranges.");
        }

        var cut = View(MemoryLedgerCollector.Summarize(ledger)).Memory;
        Require(cut.Notes.Any(note => note.Contains("too large", StringComparison.Ordinal)) && cut.Notes.All(note => !note.Contains("older profiler", StringComparison.Ordinal)),
            "A cut snapshot must say why it has no objects.");

        // The number at the top is the one from Windows, also when the rows have more.
        var above = View(Build(Capture([Region(0x700000, LedgerCategory.Other, 4)], hidden: -4096)).Ledger).Memory;
        Require(above.PrivateWorkingSetBytes == 3 * 4096 && above.TotalBytes == 4 * 4096 && SnapshotMemoryData.PrivateWorkingSet(null, 5) == 5,
            "The private working set must be the Windows counter.");

        // A changed number of smaller items is one change.
        SnapshotViewerData Many(int count, long qpc) => View(Build(Capture([.. Enumerable.Range(0, count)
            .Select(i => Region(0x1000000 + (ulong)i * 0x10000, LedgerCategory.Other, i < 255 ? 2u : 1u))])).Ledger, qpc);
        var changes = All(new SnapshotDiffData(Many(400, 100), Many(420, 200)).Memory.Compare("region")).Where(row => row.ChangeBytes != 0 && !row.HasChildren).ToArray();
        Require(changes is [{ ChangeBytes: 20 * 4096, Before: not null, After: not null }], $"The smaller items must be compared with each other: {Text(changes)}");

        // An allocation that is only too small to be listed among the others of its kind isn't gone.
        SnapshotViewerData Pushed(int others, long qpc) => View(Build(Capture([Region(0x900000, LedgerCategory.Other, 2),
            .. Enumerable.Range(0, others).Select(i => Region(0x1000000 + (ulong)i * 0x10000, LedgerCategory.Other, 3))])).Ledger, qpc);
        var pushed = new SnapshotDiffData(Pushed(10, 100), Pushed(300, 200)).Memory;
        Require(pushed.Before.Grouping("region")!.Rows().Any(row => row.Name.Contains("0x900000", StringComparison.Ordinal)) &&
            All(pushed.Compare("region")).All(row => !row.Name.Contains("0x900000", StringComparison.Ordinal)), "Memory that can be among the smaller items must not look removed.");
    }

    private static void InvalidBreakdownsAreRejected()
    {
        var good = Scene();
        var breakdown = good.Breakdown!;
        var first = breakdown.Groupings[0];
        MemoryLedger With(IEnumerable<MemoryBreakdownRow> rows) =>
            good with { Breakdown = breakdown with { Groupings = [first with { Rows = [.. rows] }, .. breakdown.Groupings.Skip(1)] } };
        MemoryLedger Change(MemoryBreakdownRow old, MemoryBreakdownRow changed) => With(first.Rows.Select(row => row == old ? changed : row));
        var root = first.Rows.First(row => row.ParentId is null);
        var item = first.Rows.First(row => row.ObjectId is not null);
        foreach (var (name, bad) in new (string, MemoryLedger)[]
        {
            ("version", good with { Breakdown = breakdown with { Version = 2 } }),
            ("total", Change(root, root with { Bytes = root.Bytes + 1 })),
            ("level", Change(item, item with { Bytes = item.Bytes + 1 })),
            ("repeated row", With([.. first.Rows, first.Rows[0]])),
            ("order of rows", With(first.Rows.Reverse())),
            ("object", Change(item, item with { ObjectId = "0x1" })),
            ("repeated grouping", good with { Breakdown = breakdown with { Groupings = [.. breakdown.Groupings, first] } }),
            ("number of linked elements", good with { Breakdown = breakdown with { LinkedElements = 3 } }),
            ("part", good with { Breakdown = breakdown with { Objects = [breakdown.Objects[0] with { ResidentBytes = 1 }, .. breakdown.Objects.Skip(1)] } }),
            ("part of a longer list", good with { Breakdown = breakdown with { Objects = [breakdown.Objects[0] with { ResidentBytes = 1, OmittedParts = 1 }, .. breakdown.Objects.Skip(1)] } })
        }) Throws<InvalidDataException>(() => MemoryLedgerCodec.Validate(bad), $"A wrong {name} must be rejected.");
    }

    private static void MissingMemory()
    {
        var none = View(null);
        Require(none.Memory is { Missing: MemoryLedger.NotCaptured, Groupings.Count: 0, TotalBytes: 0 } && none.Document.XamlNodes.Count == 2, "A snapshot without memory must show its trees and say so.");

        var failed = View(FailedLedger("The process could not be suspended."), 200);
        Require(failed.Memory is { Missing: "Memory could not be measured: The process could not be suspended.", Groupings.Count: 0 } && failed.Document.XamlNodes.Count == 2,
            $"A failed measurement must leave the trees and say why: {failed.Memory.Missing}");
        var comparison = new SnapshotDiffData(View(Scene()), failed).Memory;
        Require(comparison.Missing?.StartsWith("Second snapshot: ", StringComparison.Ordinal) == true && comparison.Groupings.Count == 0, "A comparison must say which side has no memory.");

        var old = View(Scene() with { Breakdown = null }).Memory;
        Require(old.Missing is null && old.Groupings.Select(grouping => grouping.Id).SequenceEqual(["layer", "region"]) && old.Notes.Any(note => note.Contains("no objects to open", StringComparison.Ordinal)) &&
            old.Groupings.All(grouping => grouping.Roots.Sum(row => row.Bytes) == old.TotalBytes), "A ledger from before the groupings must still show its layers.");
    }

    private static void Notes()
    {
        SnapshotMemoryData Data(string? reason, string phase = MemoryLedger.AfterInjection) => View(Scene(reason: reason, phase: phase)).Memory;
        Require(Data(MemoryHeapStacks.NotTurnedOn) is { StacksWereOff: true, NoStacksReason: MemoryHeapStacks.NotTurnedOn } &&
            Data(MemoryHeapStacks.StartedEarlier).StacksWereOff, "Without call stacks the screen must be able to say how to get them.");
        Require(Data("The trace could not be started.") is { StacksWereOff: false, NoStacksReason: "The trace could not be started." },
            "A failed trace must not be shown as one that was turned off.");
        Require(Data(MemoryHeapStacks.NotTurnedOn).EarlyWarning is null, "A later snapshot must have no warning.");
        var early = Data(MemoryHeapStacks.NotTurnedOn, MemoryLedger.BeforeInjection);
        Require(early.EarlyWarning?.StartsWith("Measured 3.0 s after", StringComparison.Ordinal) == true && early.Notes[0] == early.EarlyWarning,
            $"The first snapshot must say how early it is: {early.EarlyWarning}");
        Require(View(Scene() with { ProcessAgeMs = 10_000 }).Memory.EarlyWarning is null, "An app that has run for a while needs no warning.");
    }

    private static void CheckChanges(IReadOnlyList<SnapshotMemoryChange> rows, long before, long after)
    {
        Require(rows.Sum(row => row.BeforeBytes) == before && rows.Sum(row => row.AfterBytes) == after, "The changes must add up to the row above.");
        Require(rows.Zip(rows.Skip(1)).All(pair => Math.Abs(pair.First.ChangeBytes) >= Math.Abs(pair.Second.ChangeBytes)), "The largest change must be first.");
        foreach (var row in rows.Where(row => row.HasChildren)) CheckChanges(row.Children, row.BeforeBytes, row.AfterBytes);
    }

    private static IEnumerable<SnapshotMemoryChange> All(IEnumerable<SnapshotMemoryChange> rows) => rows.SelectMany(row => All(row.Children).Prepend(row));

    private static void Comparison()
    {
        var (before, after) = (View(Scene()), View(Scene(brush: 0, image: 240), 200));
        var comparison = new SnapshotDiffData(before, after).Memory;
        Require(comparison.Missing is null && comparison.Groupings.Count == 5, "Both snapshots have every grouping.");
        foreach (var id in comparison.Groupings) CheckChanges(comparison.Compare(id), before.Memory.TotalBytes, after.Memory.TotalBytes);
        var rows = All(comparison.Compare("layer")).ToArray();
        Require(rows.Single(row => row.After?.ObjectId == MemoryObjectMapper.Hex(Image)) is { ChangeBytes: 200, ChangeCount: 0, Before: not null }, "An object must be compared with itself.");
        Require(rows.Single(row => row.Before?.ObjectId == MemoryObjectMapper.Hex(Brush)) is { ChangeBytes: -30, After: null }, "A freed object must be shown as gone.");
        Throws<ArgumentException>(() => comparison.Compare("other"), "An unknown grouping must be rejected.");

        var document = SnapshotStorageTests.Capture(200);
        var other = SnapshotViewerData.FromDocument(document with { CreationTimeFileTime = document.CreationTimeFileTime + 1 });
        Throws<InvalidDataException>(() => new SnapshotDiffData(before, other), "Objects of two process runs must not be compared.");
    }

    // A ledger with the given rows by layer; the rest of its memory is one more row.
    private static SnapshotViewerData Rows(long qpc, params (string Id, string? Parent, string Name, long Bytes)[] rows)
    {
        var ledger = Scene();
        var rest = ledger.TotalBytes - rows.Where(row => row.Parent is null).Sum(row => row.Bytes);
        var layers = rows.Select(row => new MemoryBreakdownRow(row.Id, row.Parent, row.Name == "Smaller" ? MemoryBreakdownRow.SmallerKind : MemoryBreakdownRow.NameKind, row.Name, row.Bytes, 1))
            .Append(new("rest", null, MemoryBreakdownRow.LayerKind, "Rest", rest, 1));
        return View(ledger with { Breakdown = ledger.Breakdown! with { Objects = [], Groupings = [new("layer", [.. layers])] } }, qpc);
    }

    private static void ComparisonOfUnevenRows()
    {
        // Split up on only one side: the rows below still explain the whole change.
        var split = new SnapshotDiffData(Rows(100, ("1", null, "A", 100)), Rows(200, ("1", null, "A", 150), ("2", "1", "x", 150))).Memory;
        var below = split.Compare("layer").Single(row => row.Name == "A").Children;
        Require(below.Count == 2 && below.Single(row => row.Name == "x").ChangeBytes == 150 && below.Single(row => row.Name == MemoryBreakdownBuilder.NoPlace).ChangeBytes == -100,
            $"The side without rows below must have one for its memory: {Text(below)}");

        // c isn't listed in the first snapshot, but it can be among the smaller items there.
        var limited = new SnapshotDiffData(
            Rows(100, ("1", null, "P", 1000), ("2", "1", "a", 700), ("4", "1", "Smaller", 300)),
            Rows(200, ("1", null, "P", 1000), ("2", "1", "a", 700), ("3", "1", "c", 90), ("4", "1", "Smaller", 210))).Memory;
        CheckChanges(limited.Compare("layer"), limited.Before.TotalBytes, limited.After.TotalBytes);
        Require(All(limited.Compare("layer")).All(row => row.Name != "c" && row.ChangeBytes == 0), $"A row that can be among the smaller ones on the other side must not look new: {Text(All(limited.Compare("layer")))}");

        // Memory without a name is always listed, so a small one doesn't mean that all others are listed too.
        SnapshotViewerData Layers(long qpc, params (string Id, string Kind, long Bytes)[] names)
        {
            var ledger = Scene();
            return View(ledger with { Breakdown = null, Attribution = ledger.Attribution! with { Rows = [new("xaml", null, "layer", "layer", "XAML", ledger.TotalBytes),
                .. names.Select(name => new MemoryLedgerRow("xaml/" + name.Id, "xaml", "type", name.Kind, name.Id, name.Bytes))] } }, qpc);
        }

        var total = Scene().TotalBytes;
        var older = new SnapshotDiffData(
            Layers(100, ("none", "unnamed", 16), ("a", "callSite", 8000), ("b", "callSite", total - 8016)),
            Layers(200, ("none", "unnamed", 16), ("b", "callSite", total - 8016), ("smaller", "callSite", 8000))).Memory.Compare("layer");
        Require(All(older).All(row => row.Name != "a" && row.ChangeBytes == 0), $"A name that can be among the smaller ones must not look removed: {Text(All(older))}");
    }

    private static void ComparisonOfRenamedRows()
    {
        var ledger = Scene();
        var id = MemoryObjectMapper.Hex(Image);
        var described = ledger with { Breakdown = ledger.Breakdown! with { Objects = [.. ledger.Breakdown.Objects.Select(item => item.Id == id ? item with { Kind = "unknown", TypeName = null } : item)] } };
        Require(All(new SnapshotDiffData(View(described), View(ledger, 200)).Memory.Compare("layer")).Count(row => (row.Before ?? row.After)?.ObjectId == id) == 1,
            "An object that its DLL describes later is still the same object.");
        var renamed = ledger with { Breakdown = ledger.Breakdown! with { Groupings = [.. ledger.Breakdown.Groupings.Select(grouping => grouping with
            { Rows = [.. grouping.Rows.Select(row => row.ObjectId == id ? row with { Name = "Now known" } : row)] })] } };
        var rows = All(new SnapshotDiffData(View(ledger), View(renamed, 200)).Memory.Compare("layer")).Where(row => (row.Before ?? row.After)?.ObjectId == id).ToArray();
        Require(rows is [{ ChangeBytes: 0, Before: not null, After: not null }], $"An object with a new name is still the same object: {Text(rows)}");

        foreach (var change in new Func<MemoryBreakdownObject, MemoryBreakdownObject>[] { item => item with { Kind = "atlas" }, item => item with { TypeName = "Other" } })
        {
            MemoryLedger With(Func<MemoryBreakdownObject, MemoryBreakdownObject> set) => ledger with
                { Breakdown = ledger.Breakdown with { Objects = [.. ledger.Breakdown.Objects.Select(item => item.Id == id ? set(item with { TypeName = "First" }) : item)] } };
            rows = All(new SnapshotDiffData(View(With(item => item)), View(With(change), 200)).Memory.Compare("layer")).Where(row => (row.Before ?? row.After)?.ObjectId == id).ToArray();
            Require(rows.Length == 2 && rows.All(row => row.Before is null != row.After is null) && rows.Sum(row => row.ChangeBytes) == 0, $"Another object at the same address isn't the same object: {Text(rows)}");
        }
    }

    private static string Text(IEnumerable<SnapshotMemoryChange> rows) => string.Join(", ", rows.Select(row => $"{row.Name} {row.BeforeBytes} -> {row.AfterBytes}"));

    // The app looks up a text for each state, and fails when there is none.
    private static void ConnectionStatesHaveNames()
    {
        const string Strings = @"WinUIProfiler.App\Strings\en-US\Resources.resw";
        var root = new DirectoryInfo(AppContext.BaseDirectory);
        while (root is not null && !File.Exists(Path.Combine(root.FullName, Strings))) root = root.Parent;
        if (root is null)
        {
            Console.WriteLine("Skipped: the names of the connection states need the source files.");
            return;
        }

        var names = XDocument.Load(Path.Combine(root.FullName, Strings)).Root!.Elements("data").Select(item => item.Attribute("name")!.Value).ToHashSet(StringComparer.Ordinal);
        var states = Regex.Matches(File.ReadAllText(Path.Combine(root.FullName, @"WinUIProfiler.Core\Target\TargetConnection.cs")), "Report\\(\"([^\"]+)\"").Select(match => match.Groups[1].Value).Distinct().ToArray();
        Require(states.Length >= 7, "The states must be found.");
        foreach (var state in states)
            Require(names.Contains("State" + state.Replace(" ", "", StringComparison.Ordinal)), $"The app has no text for the state '{state}'.");
    }

    // The screen, the command line and the tables show the same rows, from the file and from the recording.
    private static async Task StoredAndShownAsync()
    {
        var directory = Directory.CreateTempSubdirectory("WinUIProfiler-Breakdown-").FullName;
        try
        {
            var memory = SceneCapture();
            var document = TreeSnapshotCodec.WithMemory(SnapshotStorageTests.Capture(100), memory.Ledger);
            var (jsonPath, path) = (Path.Combine(directory, "snapshot.json"), Path.Combine(directory, "recording.sqlite"));
            await WriteAsync(jsonPath, document);
            using (var writer = SessionWriter.Create(path, SnapshotStorageTests.Source()))
            {
                Require(await writer.SaveSnapshotAsync(document, jsonPath, memory: memory.Detail) == "blocks", "The groupings must be stored with the blocks.");
                writer.Close("Test complete");
            }

            var screen = (await SnapshotViewerData.LoadAsync(jsonPath)).Memory;
            Require(screen.Groupings.Count == 5, "The saved snapshot must have every grouping.");
            var brush = MemoryObjectMapper.Hex(Brush);
            foreach (var file in new[] { jsonPath, path })
            {
                foreach (var grouping in screen.Groupings) CheckPrinted(screen, grouping, file);
                using (var json = JsonDocument.Parse(SnapshotStorageTests.Cli(["snapshot", "memory", file, "--object", brush.ToLowerInvariant(), "--json"])))
                    Require(json.RootElement.GetProperty("item").GetProperty("residentBytes").GetInt64() == 30 && json.RootElement.GetProperty("chain").GetArrayLength() == 5, "An object must be shown by its ID.");
                Require(SnapshotStorageTests.Cli(["snapshot", "memory", file, "--object", brush]).Contains(SnapshotMemoryData.LinkNotRecorded, StringComparison.Ordinal) &&
                    SnapshotStorageTests.Cli(["snapshot", "memory", file, "--group-by", "element"]).Contains("Grid", StringComparison.Ordinal), "The text must show the rows.");
                Exits(file, 3, "--object", "0x1");
                Exits(file, 2, "--group-by", "other");
                Exits(file, 2, "--group-by");
                Exits(file, 2, "--group-by", "layer", "--object", brush);
                Exits(file, 2, "--group-by", "layer", "--shared");
            }

            using (var connection = SessionFile.Open(path))
            {
                foreach (var grouping in memory.Ledger.Breakdown!.Groupings)
                {
                    using var command = connection.CreateCommand();
                    command.CommandText = "SELECT RowId, ParentId, Kind, Name, Bytes, Count, Inferred, Object, Address, Length FROM MemoryBreakdownList WHERE Grouping = $grouping ORDER BY Position";
                    command.Parameters.AddWithValue("$grouping", grouping.Id);
                    using var reader = command.ExecuteReader();
                    var stored = new List<string>();
                    while (reader.Read())
                        stored.Add(string.Join("|", Enumerable.Range(0, reader.FieldCount).Select(i => reader.IsDBNull(i) ? "" : Convert.ToString(reader.GetValue(i), CultureInfo.InvariantCulture))));
                    var expected = grouping.Rows.Select(row => string.Join("|", row.Id, row.ParentId, row.Kind, row.Name, row.Bytes, row.Count, row.Inferred ? 1 : 0, row.ObjectId, row.Address, row.Length)).ToArray();
                    Require(stored.SequenceEqual(expected), $"The table must have the same rows by {grouping.Id}: {stored.Except(expected).FirstOrDefault()} / {expected.Except(stored).FirstOrDefault()}");
                }

                Require(Sql.Scalar(connection, "SELECT COUNT(DISTINCT Grouping) FROM MemoryBreakdownList") == 4 && Sql.Scalar(connection, """
                    SELECT COUNT(*) FROM (SELECT 1 FROM MemoryBreakdownList p JOIN MemoryBreakdownList c ON c.CaptureId = p.CaptureId AND c.Grouping = p.Grouping AND c.ParentId = p.RowId
                    GROUP BY p.CaptureId, p.Grouping, p.RowId HAVING SUM(c.Bytes) <> MAX(p.Bytes))
                    """) == 0, "Each stored row must be the sum of those below it.");
            }

            // A snapshot without the grouping, or without memory, says so.
            await WriteAsync(jsonPath, TreeSnapshotCodec.WithMemory(SnapshotStorageTests.Capture(100), Scene(tree: false)));
            Exits(jsonPath, 3, "--group-by", "element");
            await WriteAsync(jsonPath, SnapshotStorageTests.Capture(100));
            Exits(jsonPath, 3, "--group-by", "layer");
            Require((await SnapshotViewerData.LoadAsync(jsonPath)).Memory.Missing == MemoryLedger.NotCaptured, "A snapshot without memory must open.");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static async Task WriteAsync(string path, TreeSnapshotDocument document)
    {
        await using var output = File.Create(path);
        await TreeSnapshotCodec.WriteAsync(output, document, default);
    }

    private static void Exits(string file, int code, params string[] options) =>
        Require(CliApplication.Run(["snapshot", "memory", file, .. options], TextWriter.Null, TextWriter.Null, default) == code, $"{string.Join(" ", options)} must exit with {code}.");

    private static void CheckPrinted(SnapshotMemoryData screen, SnapshotMemoryGrouping grouping, string file)
    {
        using var json = JsonDocument.Parse(SnapshotStorageTests.Cli(["snapshot", "memory", file, "--group-by", grouping.Id, "--json"]));
        var root = json.RootElement;
        static string Shown(SnapshotMemoryItem row) => string.Join("|", row.Id, row.Parent?.Id, row.Kind, row.Name, row.Bytes, row.Count, row.Inferred, row.Estimated,
            row.ObjectId, row.Address, row.Length, string.Join(",", row.Nearby ?? []), row.TreeNode, row.Source);
        static string Printed(JsonElement row)
        {
            string Value(string name) => row.TryGetProperty(name, out var value) ? value.ToString() : "";
            var nearby = row.TryGetProperty("nearby", out var list) && list.ValueKind == JsonValueKind.Array ? list.EnumerateArray().Select(item => item.GetString()) : [];
            return string.Join("|", Value("id"), Value("parentId"), Value("kind"), Value("name"), Value("bytes"), Value("count"), Value("inferred"), Value("estimated"),
                Value("objectId"), Value("address"), Value("length"), string.Join(",", nearby), Value("treeNode"), Value("source"));
        }

        var (shown, printed) = (grouping.Rows().Select(Shown).ToArray(), root.GetProperty("rows").EnumerateArray().Select(Printed).ToArray());
        Require(shown.SequenceEqual(printed), $"The command line must show the screen's rows by {grouping.Id} ({Path.GetExtension(file)}): {shown.Except(printed).FirstOrDefault()} / {printed.Except(shown).FirstOrDefault()}");
        Require(root.GetProperty("totalBytes").GetInt64() == screen.TotalBytes && root.GetProperty("unknownBytes").GetInt64() == screen.UnknownBytes &&
            root.GetProperty("coverage").GetProperty("layerBytes").GetInt64() == screen.Coverage!.LayerBytes && root.GetProperty("coverage").GetProperty("inferredBytes").GetInt64() == screen.Coverage.InferredBytes &&
            root.GetProperty("notes").EnumerateArray().Select(note => note.GetString()).SequenceEqual(screen.Notes), "The header must be the same too.");
    }
}
