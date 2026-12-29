// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Target;
using static MemoryLedgerTests;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

// Reading the objects of XAML and the compositor, and joining them to blocks with allocation tags.
internal static class MemoryMapTests
{
    internal const string Xaml = "Microsoft.ui.xaml.dll", Compositor = "dcompi.dll";

    internal static void Run()
    {
        ContractSamples();
        SharedAtlas();
        AtlasUse();
        DisplayedSurfaces();
        SameMemoryCountsOnce();
        LargeRegionsAreLimited();
        TwoRundowns();
        BadAnswers();
        RawEvents();
        TooManyLinks();
        StaleLinks();
        LatestReport();
        ConflictingReports();
        ReplacedTexture();
        LiveTextures();
        ChangedBlocks();
        Cycles();
        ProgressEnds();
        LedgerWithObjects();
        OneUserIsNotShared();
        UnknownDll();
        LimitedJoinIsPartial();
        TagsAreReadAgain();
        ManyObjects();
        ObjectFailureKeepsTheLedger();
    }

    internal const ulong Heap = 0x10000;

    internal static NativeLedgerCapture Walk(LedgerBlock[] blocks, params LedgerTagEntry[] entries) => Capture(
        [Region(Heap, LedgerCategory.Heap, 64), Region(0x700000, LedgerCategory.Other, 2), Region(0x710000, LedgerCategory.Other, 3)],
        [MemoryAttributionTests.HeapWith(Heap, 0, blocks, 64)], blocks, tags: new(true, [new() { Module = 0x20000000, Layer = 2 }], entries, [], []));

    internal static LedgerBlock Heaped(uint index, ulong bytes) => MemoryAttributionTests.Block(Heap + index * 0x40, bytes);
    internal static LedgerTagEntry Tagged(LedgerBlock block) => MemoryAttributionTests.Entry(block.Address, block.RequestedBytes, 0);

    // Two elements that use one shared image, one more shared object that nothing uses, and memory that no object claims.
    internal static (MemoryLedgerCapture Capture, ulong[] Ids) Sample()
    {
        LedgerBlock[] blocks = [Heaped(1, 10), Heaped(2, 20), Heaped(3, 30), Heaped(4, 40), Heaped(5, 50), Heaped(6, 60), Heaped(7, 64)];
        ulong Id(int block) => blocks[block].Address;
        var walk = Walk(blocks, [.. blocks.Take(6).Select(Tagged), MemoryAttributionTests.Entry(0x700000, 1 << 20, 0, kind: LedgerTagKind.VirtualAlloc)]);
        var events = new Rundown(Xaml, 2, 1).Object(Id(0), 1).Object(Id(1), 1).Object(Id(2), 5, shared: true).Object(Id(3), 5, shared: true)
            .Block(Id(2), 0x700000, 1 << 20).Block(Id(1), Heap + 0x900, 77).Link(Id(0), Id(2)).Link(Id(1), Id(2)).End();
        var graph = MemoryMapAssembler.Assemble(events, [Xaml], 50);
        return (MemoryAttributionTests.Build(walk, objects: new(graph, [false, false, false, false, false, true, false])),
            [.. blocks.Take(4).Select(block => block.Address)]);
    }

    // An element with two blocks of its own, and a third block that it and its brush both name.
    internal static MemoryLedgerCapture TwoUses()
    {
        LedgerBlock[] blocks = [Heaped(1, 10), Heaped(2, 20), Heaped(3, 30)];
        var (element, brush, both) = (blocks[0].Address, blocks[1].Address, blocks[2].Address);
        var events = new Rundown(Xaml, 2, 1).Object(element, 1).Object(brush, 2).Link(element, brush, true).Block(element, both, 30).Block(brush, both, 30).End();
        return MemoryAttributionTests.Build(Walk(blocks, [.. blocks.Select(Tagged)]), objects: new(MemoryMapAssembler.Assemble(events, [Xaml], 50), new bool[3]));
    }

    private static void LedgerWithObjects()
    {
        var (capture, ids) = Sample();
        ulong Id(int block) => ids[block];
        CheckSums(capture.Ledger);
        var value = capture.Ledger.Objects ?? throw new InvalidOperationException($"The ledger has no objects: {string.Join(" ", capture.Ledger.Notes)}");
        var totals = value.Totals;
        Require(value.Status == MemoryObjectMap.Complete && totals.Elements is { ResidentBytes: 30, Bytes: 30, Blocks: 2, Objects: 2 } &&
            totals.Shared is { ResidentBytes: 30 + 8192, Bytes: 30 + (1 << 20), Blocks: 2, Objects: 1 } && totals.NoUser is { ResidentBytes: 40, Objects: 1 } &&
            totals.NoObject is { ResidentBytes: 50, Blocks: 1 } && totals.Changed is { ResidentBytes: 60, Blocks: 1 } &&
            totals.OtherResidentBytes == capture.Ledger.TotalBytes - 30 - 30 - 8192 - 40 - 50 - 60, $"The totals are wrong: {totals}");
        var shared = value.Items.Single(item => item.Use == MemoryObjectMap.Shared);
        Require(shared is { UserCount: 2, Layer: "xaml" } && shared.Users.Select(user => user.Id).Order().SequenceEqual(
            new[] { MemoryObjectMapper.Hex(Id(0)), MemoryObjectMapper.Hex(Id(1)) }.Order()), "The shared object must list both users.");
        Require(value.MismatchCount == 1 && value.Mismatches[0] is { Reason: "notFound", ExpectedBytes: 77 }, "A block that is not there must be reported.");
        Require(capture.Detail!.Objects!.BlockObjects.Select(item => item?.Id ?? 0).SequenceEqual([Id(0), Id(1), Id(2), Id(3), 0UL, 0UL, 0UL]), "Each block must have its object.");
        Require(value.DroppedLinks == 0 && value.Producers.Single().Targets!.Single() is { Id: "0x1", ThreadId: 77, Objects: 4, HeldMs: >= 0, Status: 0 },
            "The answer of each thread must be kept.");
        // With more threads than the ledger has room for, those that were held longest are kept.
        var many = new MemoryObjectGraph([new(Compositor, 4, true, 40, 40, 0, 0, [.. Enumerable.Range(1, 40).Select(i => new MemoryRundownTarget((ulong)i, 1, 0, i, 0))])],
            [], new Dictionary<ulong, (MemoryMapObject, uint)>(), new Dictionary<ulong, IReadOnlyDictionary<ulong, MemoryMapBlock>>(), [],
            new Dictionary<ulong, MemoryMapTexture>(), 0);
        var map = MemoryObjectMapper.Build(new(many, []), new([], []), 0, 0, default).Map;
        Require(map.Producers[0].Targets is { Count: MemoryObjectMapper.MaximumTargets } kept && kept[0].Id == "0x28" && kept.All(target => target.Id != "0x1") &&
            map.Notes.Single().StartsWith("8 ", StringComparison.Ordinal), "The longest times must be kept, and the note must say how many were left out.");
        Require(MemoryObjectKinds.Label(MemoryMap.KindName(9)) == "Other XAML object", "Kind 9 must have its name.");
        for (var kind = 1U; kind < 200; kind++)
            Require(MemoryMap.KindName(kind).StartsWith("kind", StringComparison.Ordinal) || MemoryObjectKinds.Label(MemoryMap.KindName(kind)) != "Unknown kind", $"Kind {kind} must have a name.");
        var summary = MemoryLedgerCodec.Validate(MemoryLedgerCollector.Summarize(capture.Ledger));
        Require(summary.Objects is { Items.Count: 0, Totals.Shared: { ResidentBytes: 30 + 8192, OmittedObjects: 1 } }, "A cut ledger keeps the totals of the objects.");

        foreach (var (what, changed) in new (string, MemoryObjectMap)[]
        {
            ("dropped count", value with { DroppedLinks = -1 }),
            ("target", value with { Producers = [value.Producers[0] with { Targets = [value.Producers[0].Targets![0] with { HeldMs = -1 }] }] }),
            ("version", value with { Version = 2 }),
            ("sum", value with { Totals = totals with { OtherResidentBytes = totals.OtherResidentBytes + 1 } }),
            ("item", value with { Items = [.. value.Items.Skip(1)] }),
            ("use", value with { Items = [.. value.Items.Select(item => item with { UserCount = 0, Users = [] })] }),
            ("part", value with { Totals = totals with { Elements = totals.Elements with { ResidentBytes = 40 }, NoObject = totals.NoObject with { ResidentBytes = 40 } } })
        }) Throws<InvalidDataException>(() => MemoryLedgerCodec.Validate(capture.Ledger with { Objects = changed }), $"A wrong {what} must be rejected.");
    }

    // A resource with one user counts for that element, and moves to the shared part with a second one.
    private static void OneUserIsNotShared()
    {
        LedgerBlock[] blocks = [Heaped(1, 10), Heaped(2, 20), Heaped(3, 30), Heaped(4, 40)];
        MemoryLedger Ledger(params (int From, int To)[] links)
        {
            var rundown = new Rundown(Xaml, 2, 1).Object(blocks[0].Address, 1).Object(blocks[1].Address, 1)
                .Object(blocks[2].Address, 5, shared: true).Object(blocks[3].Address, 5, shared: true);
            foreach (var (from, to) in links) rundown.Link(blocks[from].Address, blocks[to].Address);
            var ledger = MemoryAttributionTests.Build(Walk(blocks, [.. blocks.Select(Tagged)]), objects: new(MemoryMapAssembler.Assemble(rundown.End(), [Xaml], 50), new bool[4])).Ledger;
            CheckSums(ledger);
            return MemoryLedgerCodec.Validate(JsonSerializer.Deserialize<MemoryLedger>(JsonSerializer.SerializeToUtf8Bytes(ledger))!);
        }

        var ledger = Ledger((0, 2), (0, 3), (1, 3));
        var value = ledger.Objects!;
        var totals = value.Totals;
        Require(totals is { Elements.ResidentBytes: 30, OneUser: { ResidentBytes: 30, Objects: 1 }, Shared: { ResidentBytes: 40, Objects: 1 }, OneElementResidentBytes: 60 },
            $"Only the resource with two users is shared: {totals}");
        var one = value.Items.Single(item => item.Use == MemoryObjectMap.OneUser);
        Require(one.UserCount == 1 && one.Users.Single().Id == MemoryObjectMapper.Hex(blocks[0].Address), "The only user must be named.");
        Require(Ledger((0, 2), (1, 2), (0, 3), (1, 3)).Objects!.Totals is { OneUser.Objects: 0, Shared.ResidentBytes: 70 }, "With a second user the resource is shared.");
        Require(MemoryLedgerCollector.Summarize(ledger).Objects!.Totals.OneUser is { ResidentBytes: 30, OmittedObjects: 1 }, "A cut ledger keeps the total.");

        // Snapshots saved before the part existed have these resources in the shared one.
        var old = value with
        {
            Items = [.. value.Items.Select(item => item.Use == MemoryObjectMap.OneUser ? item with { Use = MemoryObjectMap.Shared } : item)],
            Totals = totals with { OneUser = null, Shared = new(totals.Shared.ResidentBytes + 30, totals.Shared.Bytes + 30, 2, 2) }
        };
        Require(MemoryLedgerCodec.Validate(ledger with { Objects = old }).Objects!.Totals.OneElementResidentBytes == 30, "An older snapshot must still open.");
        foreach (var (what, changed) in new (string, MemoryObjectMap)[]
        {
            ("missing part", value with { Totals = totals with { OneUser = null, OtherResidentBytes = totals.OtherResidentBytes + 30 } }),
            ("sum", value with { Totals = totals with { OneUser = totals.OneUser! with { ResidentBytes = 20 }, OtherResidentBytes = totals.OtherResidentBytes + 10 } }),
            ("number of users", value with { Items = [.. value.Items.Select(item => item.Use == MemoryObjectMap.OneUser ? item with { UserCount = 2 } : item)] })
        }) Throws<InvalidDataException>(() => MemoryLedgerCodec.Validate(ledger with { Objects = changed }), $"A wrong {what} must be rejected.");
    }

    // A DLL that this version doesn't know counts like the others, but the result says where its objects are from.
    private static void UnknownDll()
    {
        const string Other = "other.dll";
        const ulong Number = 0x7700000001;
        MemoryMapEvent[] events = [.. new Rundown(Xaml, 2, 1).Object(0x100, 1).Link(0x100, 0x500, true).End(), new MemoryMapAnnounce(100, 1, Number, 4, Other, 1, 0),
            new MemoryMapStart(100, Number, 1), new MemoryMapObject(101, Number, 1, 0x500, 103, "T", "", false, 0), new MemoryMapEnd(102, Number, 1, 1, 0, 0, 0, 0, 0),
            new MemoryMapAnnounce(100, 1, 0x7800000001, 4, "empty.dll", 1, 0),
            new MemoryMapStart(100, 0x7800000001, 1), new MemoryMapEnd(102, 0x7800000001, 1, 0, 0, 0, 0, 0, 0), new MemoryMapAnnounce(100, 1, 0, 4, "refused.dll", 0, 0)];
        MemoryObjectMap Map(params MemoryMapEvent[] items) => MemoryObjectMapper.Build(new(MemoryMapAssembler.Assemble(items, [Xaml], 50), [false, false]),
            new([Tag(0x100, 10), Tag(0x500, 20)], [0, 1]), 2, 30, default).Map;
        var map = Map(events[..^1]);
        Require(map is { Status: MemoryObjectMap.Complete, Totals.Elements.Bytes: 30 } && map.Producers.Any(item => item is { Module: Other, Complete: true }) &&
            map.Notes.Single().EndsWith($"doesn't know: {Other}", StringComparison.Ordinal), "An unknown DLL that answers correctly must count and be named.");
        Require(Map(events).Notes.Count(note => note.Contains("refused.dll", StringComparison.Ordinal)) == 1, "A DLL that was refused reported nothing.");
    }

    // A join that stops at its limit doesn't know all users, and a saved snapshot must still say so.
    private static void LimitedJoinIsPartial()
    {
        var (capture, _) = Sample();
        var rundown = new Rundown(Xaml, 2, 1).Object(0x100, 1);
        for (var i = 0x1000UL; i < 0x1100; i++) rundown.Object(i, 2).Link(i, i + 1, kind: MemoryMap.SameMemoryLink);
        var graph = MemoryMapAssembler.Assemble(rundown.Object(0x1100, 2).End(), [Xaml], 50);
        MemoryObjectMap Map(long work) => MemoryObjectMapper.Build(new(graph, [false, false]), new([Tag(0x100, 10), Tag(0x1000, 20)], [0, 1]), 2,
            capture.Ledger.TotalBytes, default, work).Map;
        Require(graph.Complete && Map(MemoryObjectJoin.MaximumWork) is { Status: MemoryObjectMap.Complete, Notes.Count: 0 }, "Without the limit the answer must be complete.");
        var saved = MemoryLedgerCodec.Validate(JsonSerializer.Deserialize<MemoryLedger>(JsonSerializer.SerializeToUtf8Bytes(capture.Ledger with { Objects = Map(100) }))!).Objects!;
        Require(saved.Status == MemoryObjectMap.Partial && saved.Notes.Single().StartsWith("There were too many links", StringComparison.Ordinal),
            "A join that was limited must be saved as partial.");
    }

    // A table in version 1 of the tag format with two shards, the second in its second buffer.
    private static void TagsAreReadAgain()
    {
        const ulong Table = 0x1000, Module = 0x20000000;
        var memory = new byte[0x5000];
        var absent = ulong.MaxValue;
        void Write(ulong address, params uint[] values)
        {
            for (var i = 0; i < values.Length; i++) BitConverter.TryWriteBytes(memory.AsSpan((int)address + 4 * i), values[i]);
        }

        bool Read(ulong address, Span<byte> buffer)
        {
            if (address + (ulong)buffer.Length > Math.Min(absent, (ulong)memory.Length)) return false;
            memory.AsSpan((int)address, buffer.Length).CopyTo(buffer);
            return true;
        }

        Write(Table, 0x47415441, 0x31424154, 1, 128, 2, 0, 2, 64, 16);
        Write(Table + 128, 2, 0, 0x2000, 0, 4, 0);
        Write(Table + 192, 4, 1, 0, 0, 0, 0, 0x3000, 0, 4, 0);
        Write(0x2000, 0x10040, 0, 10, 0x100, 0x10080 | 1, 0, 20, 1, 0, 0, 0, 0, 0x100C0, 0, 31, 0x100);
        Write(0x3000, 0x700000 | 2 | 4, 0, 8, 0x200, 0x10100, 0, 40, 0, 0x10140 | 12, 0, 50, 0x100);
        LedgerTagEntry Entry(ulong address, ulong bytes, uint site, uint? index = null) =>
            MemoryAttributionTests.Entry(address, bytes, site == 0 ? 0 : Module + site) with { Site = index ?? LedgerTagEntry.NoSite };
        NativeTags tags = new(true, [new() { Module = 1 }, new() { Module = Module, Address = Table }],
            [
                Entry(0x10040, 10, 0x100), Entry(0x10080, 20, 0, 3), Entry(0x700000, 8 << 20, 0x200), Entry(0x10100, 40, 0), // the same
                Entry(0x100C0, 30, 0x100), Entry(0x10040, 10, 0x104), Entry(0x10140, 50, 0x100), Entry(0x10180, 10, 0x100) // size, site, inner, freed
            ], [new() { Table = 0 }, new() { Table = 0 }, new() { Table = 1 }, new() { Table = 1 }], []);
        for (var i = 0; i < tags.Entries.Length; i++) tags.Entries[i].Table = 1;
        var (changed, unreadable) = MemoryTagCheck.Run(tags, Read, CancellationToken.None);
        Require(changed.SequenceEqual([false, false, false, false, true, true, true, true]) && unreadable == 1,
            $"Tags that are different must be found: {string.Join(",", changed)}, {unreadable} parts not read.");
        // The second shard's buffer now starts 16 bytes before a page that isn't resident. The entries before it still count.
        absent = 0x4000;
        Write(Table + 192 + 24, 0x3FF0);
        Write(0x3FF0, 0x700000 | 2 | 4, 0, 8, 0x200);
        (changed, unreadable) = MemoryTagCheck.Run(tags, Read, CancellationToken.None);
        Require(!changed[0] && !changed[2] && changed[3] && unreadable == 1, "Pages outside the working set must be left out, and only their tags.");
        Write(Table + 192 + 24, 0x3000);
        Write(Table + 128, 3); // always being written
        (changed, unreadable) = MemoryTagCheck.Run(tags, Read, CancellationToken.None);
        Require(changed[0] && changed[1] && !changed[2] && unreadable == 2, "Tags that cannot be read must not count.");
    }

    private static void ManyObjects()
    {
        var blocks = Enumerable.Range(1, 300).Select(i => Heaped((uint)i, 32)).ToArray();
        var rundown = new Rundown(Xaml, 2, 1);
        foreach (var block in blocks) rundown.Object(block.Address, 1);
        var value = MemoryAttributionTests.Build(Walk(blocks, [.. blocks.Select(Tagged)]),
            objects: new(MemoryMapAssembler.Assemble(rundown.End(), [Xaml], 50), new bool[300])).Ledger.Objects!;
        Require(value.Items.Count == 256 && value.Totals.Elements is { Objects: 300, OmittedObjects: 44, OmittedResidentBytes: 44 * 32 },
            "Objects that are not listed must stay in the totals.");
    }

    private static void ObjectFailureKeepsTheLedger()
    {
        LedgerBlock[] blocks = [Heaped(1, 10)];
        var ledger = MemoryAttributionTests.Build(Walk(blocks, Tagged(blocks[0])), noObjects: "The trace did not start.").Ledger;
        Require(ledger.Objects is null && ledger.Attribution is not null && ledger.Notes.Any(note => note.Contains("The trace did not start.", StringComparison.Ordinal)),
            "Without objects, the ledger must say why.");
        ledger = MemoryAttributionTests.Build(Walk(blocks, Tagged(blocks[0])), objects: new(MemoryMapAssembler.Assemble([], [Xaml], 50), [])).Ledger;
        Require(ledger.Objects is null && ledger.Attribution is not null, "A failed join must keep the names.");
    }

    // The samples and results of the providers' contract. They come from the reference reader.
    private static void ContractSamples()
    {
        var folder = Path.Combine(AppContext.BaseDirectory, "MemoryMapSamples");
        using var expected = JsonDocument.Parse(File.ReadAllText(Path.Combine(folder, "expected.json")));
        var count = 0;
        foreach (var sample in expected.RootElement.EnumerateObject())
        {
            count++;
            var (events, request) = ReadSample(Path.Combine(folder, sample.Name + ".jsonl"));
            var graph = MemoryMapAssembler.Assemble(events, [.. sample.Value.GetProperty("tagged").EnumerateArray().Select(item => item.GetString()!)], request);
            var use = new MemoryObjectJoin(graph).Run([.. sample.Value.GetProperty("tags").EnumerateArray().Select(tag =>
                new TaggedMemory(tag[0].GetUInt64(), tag[1].GetUInt64(), tag[1].GetInt64(), tag[2].GetUInt32()))], CancellationToken.None);
            var result = sample.Value.GetProperty("result");
            var actual = JsonSerializer.SerializeToElement(new
            {
                status = graph.Rundowns.ToDictionary(item => item.Producer, item => item.Complete ? "complete" : "partial"),
                notes = graph.Notes,
                totals = new
                {
                    owned = use.Items.Where(item => !item.Shared).Sum(item => item.Bytes),
                    shared = use.Items.Where(item => item.Shared).Sum(item => item.Bytes),
                    none = use.NoObjectBytes
                },
                shared = use.Items.Where(item => item.Shared).OrderBy(item => item.Id).ToDictionary(item => item.Id.ToString(),
                    item => new { bytes = item.Bytes, users = item.Users }),
                ownedBy = use.Items.Where(item => !item.Shared).OrderBy(item => item.Id).ToDictionary(item => item.Id.ToString(), item => item.Bytes),
                textures = graph.Textures.Keys.Order(),
                stale = use.Mismatches.Select(item => item.Address)
            });
            Require(JsonElement.DeepEquals(actual, result), $"Sample {sample.Name} must give{Environment.NewLine}{result}{Environment.NewLine}not{Environment.NewLine}{actual}");
        }

        Require(count == 15, "All contract samples must run.");
    }

    private static (List<MemoryMapEvent> Events, long Request) ReadSample(string path)
    {
        var events = new List<MemoryMapEvent>();
        long request = 0, deadline = long.MaxValue;
        var lines = File.ReadLines(path).Where(line => line.Length != 0).Select(line => JsonDocument.Parse(line).RootElement).ToArray();
        // The process that the sample is about is the one of its first real event.
        var pid = lines.First(line => line.GetProperty("provider").GetString() is { Length: > 0 }).GetProperty("pid").GetInt32();
        foreach (var line in lines)
        {
            var time = (long)Math.Round(line.GetProperty("time").GetDouble() * 10_000_000);
            var name = line.GetProperty("event").GetString()!;
            if (name == "$request") request = time;
            else if (name == "$deadline") deadline = time;
            else if (line.GetProperty("pid").GetInt32() == pid && MemoryMap.Parse(name, time, key =>
                !line.GetProperty("data").TryGetProperty(key, out var value) ? null :
                value.ValueKind == JsonValueKind.String ? value.GetString() :
                value.ValueKind is JsonValueKind.True or JsonValueKind.False ? value.GetBoolean() :
                value.TryGetUInt64(out var number) ? number : value.GetInt64()) is { } item)
            {
                events.Add(item);
            }
        }

        return ([.. events.Where(item => item.Time <= deadline)], request);
    }

    // A rundown of one target. End has the right counts unless a test changes them.
    internal sealed class Rundown(string producer, uint layer, uint count, long time = 100)
    {
        private readonly ulong id = Number(producer, count);
        private readonly List<MemoryMapEvent> events = [new MemoryMapAnnounce(time, 1, Number(producer, count), layer, producer, 1, 0), new MemoryMapStart(time, Number(producer, count), 1, 77)];
        internal static ulong Number(string producer, uint count) => ((ulong)MemoryMap.NumberOf(producer) << 32) | count;
        internal Rundown Object(ulong address, uint kind, bool shared = false, ulong peer = 0) =>
            Add(new MemoryMapObject(time, id, 1, address, kind, "T", "", shared, peer));
        internal Rundown Block(ulong from, ulong address, ulong size) => Add(new MemoryMapBlock(time, id, 1, from, address, size, 0));
        internal Rundown Link(ulong from, ulong to, bool owns = false, uint kind = 1) => Add(new MemoryMapLink(time, id, 1, from, to, kind, owns));
        internal Rundown Add(MemoryMapEvent item) { events.Add(item); return this; }
        internal List<MemoryMapEvent> End(uint lost = 0, uint status = 0) => [.. events, new MemoryMapEnd(time + 5, id, 1,
            (uint)events.OfType<MemoryMapObject>().Count() + lost, (uint)events.OfType<MemoryMapBlock>().Count(), (uint)events.OfType<MemoryMapLink>().Count(),
            (uint)events.OfType<MemoryMapTexture>().Count(), status, 0)];
    }

    private static TaggedMemory Tag(ulong address, ulong bytes, uint layer = 2, long? resident = null, bool isBlock = true, bool changed = false) =>
        new(address, bytes, resident ?? (long)bytes, layer, isBlock, changed);

    private static (MemoryObjectGraph Graph, MemoryObjectUse Use) Join(IEnumerable<MemoryMapEvent> events, string[] tagged, params TaggedMemory[] memory) =>
        Join(events, tagged, MemoryObjectJoin.MaximumWork, memory);

    private static (MemoryObjectGraph Graph, MemoryObjectUse Use) Join(IEnumerable<MemoryMapEvent> events, string[] tagged, long maximumWork,
        params TaggedMemory[] memory)
    {
        var graph = MemoryMapAssembler.Assemble(events, tagged, 50);
        var use = new MemoryObjectJoin(graph, maximumWork).Run(memory, CancellationToken.None);
        Require(use.Items.Sum(item => item.Resident) + use.NoObjectResident + use.ChangedResident == memory.Sum(item => item.Resident),
            "The objects' resident memory must sum to the blocks'.");
        Require(use.Items.Sum(item => item.Bytes) + use.NoObjectBytes + use.ChangedBytes + use.SameMemoryBytes == memory.Sum(item => (long)item.Bytes),
            "The objects' memory must sum to the blocks'.");
        return (graph, use);
    }

    private static void Holds(MemoryObjectUse use, ulong id, bool shared, long bytes, params ulong[] users)
    {
        var item = use.Items.SingleOrDefault(item => item.Id == id && item.Shared == shared);
        Require(item is not null && item.Bytes == bytes && item.Users.SequenceEqual(users),
            $"Object {id} must hold {bytes} bytes for {string.Join(",", users)}, not {item?.Bytes} for {string.Join(",", item?.Users ?? [])}.");
    }

    // Two elements draw in one atlas of the compositor. Its bytes count once, and the elements only keep their own.
    private static void SharedAtlas()
    {
        var events = new Rundown(Xaml, 2, 1).Object(0x100, 1).Object(0x200, 1).Object(0x300, 10).Object(0x400, 10)
            .Link(0x100, 0x300, true).Link(0x200, 0x400, true).Link(0x300, 0x1000).Link(0x400, 0x1000).End();
        events.AddRange(new Rundown(Compositor, 4, 2).Object(0x1000, 102, shared: true).Object(0x2000, 103).Block(0x2000, 0x10000, 65536)
            .Link(0x1000, 0x2000, true).End());
        var (graph, use) = Join(events, [Xaml, Compositor], Tag(0x100, 10), Tag(0x200, 20), Tag(0x300, 5), Tag(0x400, 6), Tag(0x1000, 100, 4),
            Tag(0x2000, 50, 4), Tag(0x10000, 65536, 4, resident: 8192, isBlock: false), Tag(0x20000, 7));
        Require(graph.Complete && use.Items.Count == 3 && use.NoObjectBytes == 7, "The atlas must be the only shared object.");
        Holds(use, 0x100, false, 15, 0x100);
        Holds(use, 0x200, false, 26, 0x200);
        Holds(use, 0x1000, true, 100 + 50 + 65536, 0x100, 0x200);
    }

    // XAML says which visual an element displays. From there, the compositor's links lead to the surface, the atlas and its texture.
    private static void DisplayedSurfaces()
    {
        const uint Displays = 2, ToSurface = 3, ToAtlas = 4, ToTexture = 5;
        TaggedMemory[] memory = [Tag(0x100, 10), Tag(0x200, 20), Tag(0x1000, 100, 4), Tag(0x1100, 200, 4), Tag(0x2000, 300, 4), Tag(0x3000, 400, 4), Tag(0x4000, 500, 4),
            Tag(0x40000, 65536, 4, resident: 8192, isBlock: false)];
        // Element 0x100 displays visual 0x1000 and element 0x200 displays 0x1100.
        MemoryObjectUse Read(bool secondDrawsSurface, bool isAtlasShared, bool owns)
        {
            var xaml = new Rundown(Xaml, 2, 1).Object(0x100, 1).Object(0x200, 1).Link(0x100, 0x1000, owns, Displays).Link(0x200, 0x1100, owns, Displays);
            var compositor = new Rundown(Compositor, 4, 2).Object(0x1000, 100).Object(0x1100, 100).Object(0x2000, 101).Object(0x3000, 102, isAtlasShared).Object(0x4000, 103)
                .Link(0x1000, 0x2000, true, ToSurface).Link(0x2000, 0x3000, true, ToAtlas).Link(0x3000, 0x4000, true, ToTexture).Block(0x4000, 0x40000, 65536);
            if (secondDrawsSurface) compositor.Link(0x1100, 0x2000, true, ToSurface);
            var (graph, use) = Join([.. xaml.End(), .. compositor.End()], [Xaml, Compositor], memory);
            Require(graph is { Complete: true, DroppedLinks: 0 } && use.NoObjectBytes == 0, "Every block must have an object.");
            return use;
        }

        var use = Read(secondDrawsSurface: false, isAtlasShared: false, owns: true);
        Holds(use, 0x100, false, 10 + 100 + 300 + 400 + 500 + 65536, 0x100);
        Holds(use, 0x200, false, 20 + 200, 0x200);

        use = Read(secondDrawsSurface: true, isAtlasShared: false, owns: true);
        Holds(use, 0x100, false, 10 + 100, 0x100);
        Holds(use, 0x200, false, 20 + 200, 0x200);
        Require(use.Items.Where(item => item.Shared).Sum(item => item.Bytes) == 300 + 400 + 500 + 65536 &&
            use.Items.Where(item => item.Shared).All(item => item.Users.SequenceEqual([0x100UL, 0x200UL])), "A surface that two elements draw, and all it owns, must be shared by both.");

        use = Read(secondDrawsSurface: false, isAtlasShared: true, owns: true);
        Holds(use, 0x100, false, 10 + 100 + 300, 0x100);
        Holds(use, 0x3000, true, 400 + 500 + 65536, 0x100);

        // An element that only uses its visual has none of the memory behind it, but is still named as the user.
        use = Read(secondDrawsSurface: false, isAtlasShared: false, owns: false);
        Holds(use, 0x100, false, 10, 0x100);
        Require(use.Items.Where(item => item.Shared && item.Users.SequenceEqual([0x100UL])).Sum(item => item.Bytes) == 100 + 300 + 400 + 500 + 65536,
            "The user of a visual must be the user of all behind it.");
    }

    // How full an atlas is comes in an event of its own, which older compositors don't send.
    private static void AtlasUse()
    {
        MemoryMapAtlas Measured(uint used, ulong atlas = 0x10, long time = 100) => new(time, Rundown.Number(Compositor, 2), 1, atlas, 64, 64, 3, used, 96, 0);
        IReadOnlyList<MemoryObjectAtlas>? Read(params MemoryMapAtlas[] atlases)
        {
            LedgerBlock[] blocks = [Heaped(1, 10)];
            var rundown = new Rundown(Compositor, 4, 2).Object(0x10, MemoryMap.AtlasKind).Object(0x20, MemoryMap.TextureKind);
            foreach (var atlas in atlases) rundown.Add(atlas);
            var ledger = MemoryAttributionTests.Build(Walk(blocks, Tagged(blocks[0])), objects: new(MemoryMapAssembler.Assemble(rundown.End(), [Compositor], 50), new bool[1])).Ledger;
            return ledger.Objects?.Atlases;
        }
        Require(Read() is null, "Without the event, the use of an atlas must be unknown, not zero.");
        Require(Read(Measured(1000)) is [{ Width: 64, Height: 64, Surfaces: 3, UsedPixels: 1000, PaddingPixels: 96, PendingPixels: 0, FreePixels: 3000 }],
            "The parts of an atlas must add up to its size.");
        Require(Read(Measured(1000), Measured(2000, time: 101)) is [{ UsedPixels: 2000 }], "The latest measurement must win.");
        Require(Read(Measured(5000)) is null or [], "An atlas that uses more than its size must be left out.");
        Require(Read(Measured(1000, atlas: 0x20)) is null or [], "Only an atlas can have the use of an atlas.");
    }

    // Two devices open the same texture. Whether it has one address or two, only the first device's texture holds it.
    private static void SameMemoryCountsOnce()
    {
        Rundown Textures() => new Rundown(Compositor, 4, 2).Object(0x100, 1).Object(0x10, 103).Object(0x20, 103)
            .Link(0x100, 0x10, true).Link(0x20, 0x10, kind: MemoryMap.SameMemoryLink);
        var (_, use) = Join(Textures().Block(0x10, 0x10000, 4096).Block(0x20, 0x10000, 4096).End(), [Compositor],
            Tag(0x10000, 4096, 4, isBlock: false), Tag(0x20, 8, 4));
        Holds(use, 0x100, false, 4096 + 8, 0x100);
        Require(use.SameMemoryBytes == 0 && use.Items.Count == 1, "One address must count for one texture.");

        (_, use) = Join(Textures().Block(0x10, 0x10000, 4096).Block(0x20, 0x20000, 4096).End(), [Compositor],
            Tag(0x10000, 4096, 4, isBlock: false), Tag(0x20000, 4096, 4, resident: 0, isBlock: false));
        Require(use.SameMemoryBytes == 4096 && use.Items.Sum(item => item.Bytes) == 4096, "A second mapping must not count again.");

        // The first texture's own small block is not the mapping, so the mapping that only the second one names must count.
        (_, use) = Join(Textures().Block(0x20, 0x20000, 4096).End(), [Compositor], Tag(0x10, 8, 4), Tag(0x20000, 4096, 4, isBlock: false));
        Holds(use, 0x100, false, 4096 + 8, 0x100);
        Require(use.SameMemoryBytes == 0, "The only mapping must count.");

        (_, use) = Join(Textures().Object(0x30, 103).Link(0x30, 0x10, kind: MemoryMap.SameMemoryLink).Block(0x20, 0x20000, 4096).Block(0x30, 0x30000, 4096).End(),
            [Compositor], Tag(0x20000, 4096, 4, isBlock: false), Tag(0x30000, 4096, 4, isBlock: false));
        Holds(use, 0x100, false, 4096, 0x100);
        Require(use.SameMemoryBytes == 4096, "Two views of a texture without a mapping of its own must count once.");
    }

    // The process says how large its regions are. Regions that all seem to contain every control must not make the join slow.
    private static void LargeRegionsAreLimited()
    {
        const ulong Peers = 1000;
        var rundown = new Rundown(Xaml, 2, 1);
        for (ulong i = 0; i < Peers; i++) rundown.Object(0x100 + i, 1, peer: 0x900000 + i);
        var regions = Enumerable.Range(1, 100).Select(i => Tag((ulong)i * 0x1000, 1UL << 40, MemoryMap.ControlsLayer, resident: 4096, isBlock: false)).ToArray();
        var (_, use) = Join(rundown.End(), [Xaml], 5 * (long)Peers, regions);
        Require(use.Limited && use.Items.Count == 0 && use.NoObjectResident == 100 * 4096, "Regions beyond the limit must have no object.");
        (_, use) = Join(rundown.End(), [Xaml], Tag(0x900000, 4096, MemoryMap.ControlsLayer, isBlock: false));
        Require(!use.Limited && use.Items.Count == 1 && use.NoObjectBytes == 0, "A region within the limit must keep its controls.");
    }

    // Another program asks at about the same time, so there are two answers. Only the first one after our request counts.
    private static void TwoRundowns()
    {
        List<MemoryMapEvent> events =
        [
            .. new Rundown(Xaml, 2, 1, time: 10).Object(0x700, 1).End(),
            .. new Rundown(Xaml, 2, 2).Object(0x100, 1).End(),
            .. new Rundown(Xaml, 2, 3, time: 101).Object(0x100, 1).Object(0x200, 1).End()
        ];
        var (graph, _) = Join(events, [Xaml], Tag(0x100, 8));
        Require(graph.Complete && graph.Objects.Keys.SequenceEqual([0x100UL]), "Only the first answer after the request counts.");
    }

    private static void BadAnswers()
    {
        void Partial(IEnumerable<MemoryMapEvent> events, string note, string? problem = null)
        {
            var graph = MemoryMapAssembler.Assemble(events, [Xaml], 50, problem);
            Require(!graph.Complete && graph.Notes.SequenceEqual([note]), $"The note must be '{note}', not '{string.Join("; ", graph.Notes)}'.");
        }

        var number = Rundown.Number(Xaml, 1);
        Partial(new Rundown(Xaml, 2, 1).Object(0x100, 1).End(lost: 1), $"{Xaml}: target 1 lost events");
        Partial(new Rundown(Xaml, 2, 1).Object(0x100, 1).End(status: 3), $"{Xaml}: target 1 ended with status 3");
        Partial([new MemoryMapAnnounce(100, 2, 0, 0, Xaml, 0, 0)], $"{Xaml}: unsupported");
        Partial([new MemoryMapAnnounce(100, 1, number, 2, Xaml, 2, 0)], $"{Xaml}: 2 of 2 targets did not answer");
        Partial([], $"{Xaml}: no answer");
        Partial(new Rundown(Xaml, 2, 1).End(), "process exited", "process exited");
        var good = new Rundown(Xaml, 2, 1).Object(0x100, 1).End();
        Partial(good.Where(item => item is not MemoryMapStart), $"{Xaml}: target 1 lost events");
        Partial([.. good, good[^1]], $"{Xaml}: target 1 answered more than once");
        Partial([.. good, new MemoryMapStart(100, number, 1)], $"{Xaml}: target 1 answered more than once");
        Partial([.. good, new MemoryMapObject(100, number, 2, 0x200, 1, "T", "", false, 0)], $"{Xaml}: 1 more targets than announced");
        // The second target's end was lost, but not its objects.
        Partial([.. good.Skip(1).Prepend(new MemoryMapAnnounce(100, 1, number, 2, Xaml, 2, 0)), new MemoryMapObject(100, number, 2, 0x200, 1, "T", "", false, 0)],
            $"{Xaml}: 1 of 2 targets did not answer");
        Partial([new MemoryMapAnnounce(100, 1, 0, 2, Xaml, 0, 0)], $"{Xaml}: bad rundown number");
        Partial([new MemoryMapAnnounce(100, 1, Rundown.Number(Compositor, 1), 2, Xaml, 0, 0)], $"{Xaml}: bad rundown number");
        Partial([new MemoryMapAnnounce(100, 1, number, 2, "other.dll", 0, 0), .. good], "other.dll: bad rundown number");
        // An object after the end, or before the start, must not stand in for one that was lost.
        foreach (var time in new[] { 99, 106 })
        {
            var stray = new MemoryMapObject(time, number, 1, 0x200, 1, "T", "", false, 0);
            Partial([.. new Rundown(Xaml, 2, 1).End(lost: 1), stray], $"{Xaml}: target 1 lost events");
            Partial([stray, .. new Rundown(Xaml, 2, 1).End(lost: 1)], $"{Xaml}: target 1 lost events");
        }
        MemoryMapEvent[] inverted = [new MemoryMapAnnounce(100, 1, number, 2, Xaml, 1, 0), new MemoryMapEnd(101, number, 1, 0, 0, 0, 0, 0, 0), new MemoryMapStart(110, number, 1)];
        Partial(inverted, $"{Xaml}: target 1 lost events");
        Require(MemoryMapAssembler.Assemble(inverted, [Xaml], 50).Rundowns.Single().Answers.Single().Ticks is null, "An end before the start says nothing about the time.");
        Require(MemoryMap.Parse("MemoryMapEnd", 1, key => key == "HResult" ? null : 1u) is null, "An event without a field must not count.");
        Require(MemoryMap.Parse("MemoryMapAnnounce", 1, key => key == "Version" ? 2u : key == "Producer" ? Xaml : null) is MemoryMapAnnounce { Version: 2 },
            "A newer version may have other fields.");
        // Any number of starts must not make reading slow: each object is compared with one time only.
        const int Many = 100_000;
        var watch = System.Diagnostics.Stopwatch.StartNew();
        Partial([.. good, .. Enumerable.Range(0, Many).Select(_ => new MemoryMapStart(100, number, 1)), .. Enumerable.Range(0, Many).Select(_ => new MemoryMapLink(102, number, 1, 0x100, 0x200, 1, false))],
            $"{Xaml}: target 1 answered more than once");
        Require(watch.Elapsed < TimeSpan.FromSeconds(5), $"Repeated starts took {watch.Elapsed}.");
        try
        {
            MemoryMapAssembler.Assemble(good, [Xaml], 50, token: new CancellationToken(true));
            Require(false, "A cancelled read must stop.");
        }
        catch (OperationCanceledException)
        {
        }

        // Controls isn't asked, and a DLL that isn't loaded is no gap.
        Require(MemoryMapAssembler.Assemble([], [], 50).Complete, "Nothing to answer is complete.");
    }

    // The bytes come from another process, so an event that ends early must be refused and not read past its end.
    private static void RawEvents()
    {
        static byte[] Bytes(params object[] values)
        {
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream, System.Text.Encoding.Unicode);
            foreach (var value in values)
            {
                if (value is ulong number) writer.Write(number);
                else if (value is uint small) writer.Write(small);
                else writer.Write(((string)value).ToCharArray());
            }

            writer.Flush();
            return stream.ToArray();
        }

        var good = Bytes(1UL, 2UL, 0x100UL, 1u, "Grid\0", "\0", 1u, 0x200UL);
        MemoryMapObject expected = new(7, 1, 2, 0x100, 1, "Grid", "", true, 0x200);
        Require(expected.Equals(MemoryMap.Decode("MemoryMapObject", 7, good)), "An object must be read from its bytes.");
        Require(expected.Equals(MemoryMap.Decode("MemoryMapObject", 7, [.. good, 1, 2, 3])), "A newer build can add fields.");
        for (var length = 0; length < good.Length; length++)
            Require(MemoryMap.Decode("MemoryMapObject", 7, good.AsSpan(0, length)) is null, $"An object cut to {length} bytes must be refused.");
        Require(MemoryMap.Decode("MemoryMapObject", 7, Bytes(1UL, 2UL, 0x100UL, 1u, "Grid without an end")) is null, "Text without an end must be refused.");
        Require(MemoryMap.Decode("MemoryMapAnnounce", 7, Bytes(2u, 1UL, 2u, Xaml + "\0")) is MemoryMapAnnounce { Version: 2, Producer: Xaml },
            "A newer version must be recognized.");
        Require(MemoryMap.Decode("MemoryMapAnnounce", 7, Bytes(1u, 1UL, 2u, "\0", 0u, 0u)) is null &&
            MemoryMap.Decode("MemoryMapAnnounce", 7, Bytes(1u, 1UL, 2u, Xaml + "\0", 0u, 0u)) is MemoryMapAnnounce, "An answer without a name must be refused.");
        Require(MemoryMap.Decode("MemoryMapEnd", 7, Bytes(1UL, 2UL, 3u, 4u, 5u, 6u, 0u, 0x80004005u)) is MemoryMapEnd { Textures: 6, HResult: < 0 },
            "An end must be read from its bytes.");
        var start = Bytes(1u, 1UL, 2u, 5UL, 6u);
        Require(MemoryMap.Decode("MemoryMapStart", 7, start) is MemoryMapStart { TargetId: 5, ThreadId: 6 }, "A start must be read from its bytes.");
        for (var length = 0; length < start.Length; length++)
            Require(MemoryMap.Decode("MemoryMapStart", 7, start.AsSpan(0, length)) is null, $"A start cut to {length} bytes must be refused.");
        Require(MemoryMap.Decode("MemoryMapOther", 7, good) is null && !MemoryMap.IsKnown("MemoryMapOther"), "An unknown event must be refused.");
    }

    // The process can describe any number of links. After a limit, the rest of the memory stays without an object, and the sums still hold.
    private static void TooManyLinks()
    {
        var rundown = new Rundown(Xaml, 2, 1).Object(0x100, 1);
        for (var i = 0x1000UL; i < 0x2000; i++) rundown.Object(i, 2).Link(i, i + 1, kind: MemoryMap.SameMemoryLink);
        rundown.Object(0x2000, 2);
        var (_, use) = Join(rundown.End(), [Xaml], 1000, Tag(0x100, 10), Tag(0x200, 20));
        Require(!use.Limited, "Links that no memory leads to cost nothing.");
        (_, use) = Join(rundown.End(), [Xaml], 1000, Tag(0x100, 10), Tag(0x1000, 20), Tag(0x3000, 30));
        Require(use.Limited && use.NoObjectBytes == 50, "Memory after the limit must have no object.");
        Holds(use, 0x100, false, 10, 0x100);
        (_, use) = Join(rundown.End(), [Xaml], Tag(0x1000, 20));
        Require(!use.Limited, "A long chain must fit the normal limit.");
    }

    // The compositor can name a texture or an atlas that is gone. Such a link is not used, and it is no gap in the answer.
    private static void StaleLinks()
    {
        const string Other = "dwmcorei.dll";
        MemoryMapTexture Texture(ulong id, ulong owner) => new(100, Rundown.Number(Compositor, 2), 1, id, 64, 64, 87, 1, 1, 1, owner);
        List<MemoryMapEvent> Read(bool isLive) =>
        [
            .. new Rundown(Compositor, 4, 2).Object(0x100, 1).Object(0x10, 103).Link(0x100, 0x10, true).Link(0x10, 0x20, kind: MemoryMap.SameMemoryLink)
                .Block(0x10, 0x10000, 4096).Add(Texture(0x10, 0x20)).End(),
            .. (isLive ? new Rundown(Other, 4, 3).Object(0x20, 103).Block(0x20, 0x20000, 4096) : new Rundown(Other, 4, 3)).End()
        ];
        TaggedMemory[] memory = [Tag(0x10000, 4096, 4, isBlock: false), Tag(0x20000, 4096, 4, isBlock: false)];
        var (graph, use) = Join(Read(false), [Compositor, Other], memory);
        Require(graph is { Complete: true, DroppedLinks: 2 } && graph.Links.All(link => link.To == 0x10) && graph.Textures[0x10].OwnerId == 0,
            "Links to a texture that no DLL reported must be dropped and counted.");
        Require(use is { SameMemoryBytes: 0, NoObjectBytes: 4096 }, "A texture that is gone must not take part in the sums.");
        Holds(use, 0x100, false, 4096, 0x100);
        (graph, use) = Join(Read(true), [Compositor, Other], memory);
        Require(graph.DroppedLinks == 0 && graph.Textures[0x10].OwnerId == 0x20 && use.SameMemoryBytes == 4096,
            "A texture that another DLL reported in the same snapshot must be used.");
        List<MemoryMapEvent> destroyed = [.. Read(true), new MemoryMapTextureDestroy(103, 0x20)];
        (graph, use) = Join(destroyed, [Compositor, Other], memory);
        Require(graph.DroppedLinks == 2 && use is { SameMemoryBytes: 0, NoObjectBytes: 4096 }, "A texture destroyed while reading must not be used, nor its memory.");
        Holds(use, 0x100, false, 4096, 0x100);
        // The other end of the link can be the one that is gone. Then the element doesn't use what is left.
        (graph, use) = Join([.. Read(true), new MemoryMapTextureDestroy(103, 0x10)], [Compositor, Other], memory);
        Require(graph.DroppedLinks == 1 && use is { SameMemoryBytes: 0, NoObjectBytes: 4096 } && use.Items.Single() is { Id: 0x20, Users.Length: 0 },
            "A link from a texture that is gone must not be followed.");
        // A new texture at the same address isn't the one that the link and the memory belonged to.
        (graph, use) = Join([.. destroyed, new MemoryMapTextureCreateStart(104, Rundown.Number(Other, 9), 1, 32, 32, 87, 1, 1, 1, 0),
            new MemoryMapTextureCreateStop(104, Rundown.Number(Other, 9), 0x20, 0)], [Compositor, Other], memory);
        Require(graph.DroppedLinks == 2 && graph.Textures.ContainsKey(0x20) && use is { SameMemoryBytes: 0, NoObjectBytes: 4096 },
            "A link must not lead to a later texture at the same address.");
        // Nor does an element use a new texture because it used the old one: its link, the one to the same memory and the owner are dropped.
        graph = MemoryMapAssembler.Assemble([.. Read(true), new MemoryMapTextureDestroy(103, 0x10),
            new MemoryMapTextureCreateStart(104, Rundown.Number(Compositor, 9), 1, 32, 32, 87, 1, 1, 1, 0),
            new MemoryMapTextureCreateStop(104, Rundown.Number(Compositor, 9), 0x10, 0)], [Compositor, Other], 50);
        Require(graph is { DroppedLinks: 2, Links.Count: 0 } && graph.Textures[0x10].Width == 32, "A new texture must not get the users of an old one.");
        Require(MemoryMapAssembler.Assemble(new Rundown(Xaml, 2, 1).Object(0x100, 1).Link(0x100, 0x900).End(), [Xaml], 50) is { DroppedLinks: 0, Links.Count: 1 },
            "Other links to something that was not reported are kept.");
    }

    // Two DLLs report one address at different times, before and after a new texture got it. The later report counts, whichever is read last.
    private static void LatestReport()
    {
        const string Other = "dwmcorei.dll";
        List<MemoryMapEvent> Report(string producer, uint count, long time, ulong size, ulong address = 0x10000) => new Rundown(producer, 4, count, time).Object(0x10, 103).Object(0x100, 105)
            .Link(0x100, 0x10).Block(0x10, address, size).Add(new MemoryMapTexture(time, Rundown.Number(producer, count), 1, 0x10, (uint)size, 1, 87, 1, 1, 1, 0)).End();
        MemoryMapEvent[] Create(long start, long stop, ulong id, ulong owner) => [new MemoryMapTextureCreateStart(start, Rundown.Number(Other, (uint)start + 20), 1, 32, 32, 87, 1, 1, 1, owner),
            new MemoryMapTextureCreateStop(stop, Rundown.Number(Other, (uint)start + 20), id, 0)];
        foreach (var isLast in new[] { false, true })
        {
            var (first, second) = (Report(Compositor, 2, isLast ? 101 : 110, isLast ? 4096UL : 8192UL), Report(Other, 3, isLast ? 110 : 101, isLast ? 8192UL : 4096UL));
            MemoryMapEvent[] events = [.. first, .. second, new MemoryMapTextureDestroy(107, 0x10), .. Create(108, 108, 0x10, 0)];
            var graph = MemoryMapAssembler.Assemble(events, [Compositor, Other], 50);
            Require(graph.DroppedLinks == 0 && graph.Links.Count == 1 && graph.Objects.GetValueOrDefault(0x10UL).Object is { Time: 110 } &&
                graph.Textures[0x10].Width == 8192 && graph.Blocks[0x10000][0x10].Size == 8192, "The latest report of a texture must be used.");
        }

        // The memory of the old texture is not the new one's, also when the old one is destroyed before the target that reports the new one starts.
        var moved = MemoryMapAssembler.Assemble([.. Report(Compositor, 2, 101, 4096), new MemoryMapTextureDestroy(107, 0x10), .. Create(108, 108, 0x10, 0), .. Report(Other, 3, 110, 8192, 0x20000)],
            [Compositor, Other], 50);
        Require(moved.Blocks.Where(block => block.Value.ContainsKey(0x10)).Select(block => block.Key).SequenceEqual([0x20000UL]), "A new texture must not get the memory of an older one.");

        // The owner that a call names can be gone, and its address used again, before the call ends.
        MemoryMapEvent[] live = [new MemoryMapTextureCreateStart(106, Rundown.Number(Other, 9), 1, 32, 32, 87, 1, 1, 1, 0x10),
            new MemoryMapTextureDestroy(107, 0x10), .. Create(108, 108, 0x10, 0), new MemoryMapTextureCreateStop(109, Rundown.Number(Other, 9), 0x20, 0)];
        var late = MemoryMapAssembler.Assemble([.. Report(Other, 3, 101, 4096), .. live], [Other], 50);
        Require(late.Textures[0x20].OwnerId == 0 && late.Textures.ContainsKey(0x10) && late.DroppedLinks == 2, "A new texture must not become the owner of an older one.");
    }

    // Two DLLs describe one ID differently, so nobody can say which of them the link means.
    private static void ConflictingReports()
    {
        const string Other = "dwmcorei.dll";
        MemoryObjectGraph Read(string second, uint kind = 103, uint width = 64, ulong size = 4096, params MemoryMapEvent[] live)
        {
            Rundown Report(string producer, uint count, long time, uint kind, uint width, ulong size) => new Rundown(producer, 4, count, time).Object(0x10, kind)
                .Block(0x10, 0x10000, size).Add(new MemoryMapTexture(time, Rundown.Number(producer, count), 1, 0x10, width, 64, 87, 1, 1, 1, 0x20));
            var first = Report(Compositor, 2, 100, 103, 64, 4096).Object(0x20, 102).Object(0x100, 1).Object(0x200, 1).Link(0x100, 0x10, true).Link(0x100, 0x200)
                .Link(0x10, 0x20, kind: MemoryMap.SameMemoryLink);
            // One DLL that contradicts itself is a later target's report, not a conflict.
            List<MemoryMapEvent> events = second == Compositor
                ? first.Object(0x10, kind).Add(new MemoryMapTexture(100, Rundown.Number(Compositor, 2), 1, 0x10, width, 64, 87, 1, 1, 1, 0x20)).End()
                : [.. first.End(), .. Report(second, 3, 110, kind, width, size).End()];
            var graph = MemoryMapAssembler.Assemble([.. events, .. live], [Compositor, Other], 50);
            Require(second == Compositor || graph.Complete, "A conflict is no gap in the answers.");
            return graph;
        }

        foreach (var (what, graph) in new[] { ("kind", Read(Other, kind: 101)), ("texture size", Read(Other, width: 32)), ("block size", Read(Other, size: 8192)) })
        {
            Require(graph.DroppedLinks == 3 && graph.Links.Single().To == 0x200 && graph.Textures[0x10].OwnerId == 0,
                $"With another {what}, both links and the owner must be dropped and counted, not {graph.DroppedLinks}.");
        }

        foreach (var (what, graph) in new[] { ("The same report", Read(Other)), ("An unknown size", Read(Other, size: 0)), ("An unknown kind", Read(Other, kind: 0)), ("One DLL", Read(Compositor, kind: 101, width: 32)) })
            Require(graph is { DroppedLinks: 0, Links.Count: 3 } && graph.Textures[0x10].OwnerId == 0x20, $"{what} must not be a conflict.");

        // The owner that a texture names can be the one with the conflict.
        var owner = MemoryMapAssembler.Assemble([.. new Rundown(Compositor, 4, 2).Object(0x10, 103).Object(0x20, 102)
            .Add(new MemoryMapTexture(100, Rundown.Number(Compositor, 2), 1, 0x10, 64, 64, 87, 1, 1, 1, 0x20)).End(), .. new Rundown(Other, 4, 3).Object(0x20, 101).End()],
            [Compositor, Other], 50);
        Require(owner.DroppedLinks == 1 && owner.Textures[0x10].OwnerId == 0, "A texture must not keep an owner that two DLLs describe differently.");
    }

    // A surface gets the address of a texture that was destroyed. Whoever used the texture doesn't use the surface.
    private static void ReplacedTexture()
    {
        const string Other = "dwmcorei.dll";
        MemoryMapTexture Texture(ulong id, ulong owner) => new(100, Rundown.Number(Compositor, 2), 1, id, 64, 64, 87, 1, 1, 1, owner);
        Rundown Old() => new Rundown(Compositor, 4, 2).Object(0x10, 103).Object(0x20, 103).Object(0x100, 1).Link(0x100, 0x10, true).Block(0x10, 0x10000, 4096)
            .Add(Texture(0x20, 0x10));
        var old = Old().End();
        var now = new Rundown(Other, 4, 3, 110).Object(0x10, 101).Object(0x200, 1).Link(0x200, 0x10, true).Block(0x10, 0x20000, 8192).End();
        // The surface's DLL can also have started before the texture was destroyed.
        var early = now.Select(item => item is MemoryMapStart ? item with { Time = 100 } : item);
        // The texture usually has its own record too.
        var described = Old().Add(Texture(0x10, 0)).End();
        foreach (var events in new[] { old.Concat(now), now.Concat(old), old.Concat(early), described.Concat(now) })
        {
            var (graph, use) = Join([.. events, new MemoryMapTextureDestroy(107, 0x10)], [Compositor, Other], Tag(0x10000, 4096, 4, isBlock: false), Tag(0x20000, 8192, 4, isBlock: false));
            Require(graph is { Complete: true, DroppedLinks: 2 } && graph.Objects[0x10].Object.Kind == 101 && graph.Textures[0x20].OwnerId == 0,
                "The surface must be listed, without the links and the texture of the old one.");
            Holds(use, 0x200, false, 8192, 0x200);
            Require(use.NoObjectBytes == 4096, "The memory of the old texture must not go to the surface.");
        }
    }

    // Textures destroyed or created while the objects are read. A rundown is newer than what happened before its start.
    private static void LiveTextures()
    {
        MemoryObjectGraph Read(params MemoryMapEvent[] live) => MemoryMapAssembler.Assemble([.. new Rundown(Compositor, 4, 2).Object(0x10, 103).Object(0x20, 102)
            .Add(new MemoryMapTexture(102, Rundown.Number(Compositor, 2), 1, 0x10, 64, 64, 87, 1, 1, 1, 0x20)).End(), .. live], [Compositor], 50);
        MemoryMapEvent[] Create(long time) =>
            [new MemoryMapTextureCreateStart(time, Rundown.Number(Compositor, 9), 1, 32, 32, 87, 1, 1, 1, 0), new MemoryMapTextureCreateStop(time, Rundown.Number(Compositor, 9), 0x10, 0)];
        Require(Read(new MemoryMapTextureDestroy(60, 0x10)) is { Textures.Count: 1, Objects.Count: 2 }, "A destroy before the start must not remove a new texture.");
        Require(Read(new MemoryMapTextureDestroy(103, 0x10), new MemoryMapTextureDestroy(103, 0x20)) is { Textures.Count: 0, Objects.Count: 1 } graph &&
            graph.Objects.ContainsKey(0x20), "A destroy after the start must remove the texture and nothing else.");
        Require(Read([new MemoryMapTextureDestroy(103, 0x10), .. Create(104)]).Textures[0x10] is { Width: 32 }, "A later create must be used.");
        Require(Read([new MemoryMapTextureDestroy(101, 0x10), .. Create(101)]).Textures[0x10] is { Width: 64, OwnerId: 0x20 },
            "The description of a new texture at the same address must be kept.");
    }

    // Blocks that were freed, are smaller or changed while reading are reported, and don't count for the object.
    private static void ChangedBlocks()
    {
        var (_, use) = Join(new Rundown(Xaml, 2, 1).Object(0x100, 1).Block(0x100, 0x5000, 100).Block(0x100, 0x6000, 100).Block(0x100, 0x7000, 100)
            .Block(0x100, 0x8000, 0).End(), [Xaml], Tag(0x100, 8), Tag(0x6000, 50), Tag(0x7000, 100, changed: true), Tag(0x8000, 30));
        Holds(use, 0x100, false, 38, 0x100);
        Require(use.NoObjectBytes == 50 && use.ChangedBytes == 100 && use.Mismatches.Select(item => (item.Address, item.Reason)).SequenceEqual(
            [(0x5000UL, ObjectMismatch.NotFound), (0x6000UL, ObjectMismatch.Smaller), (0x7000UL, ObjectMismatch.Changed)]), "Mismatches must be reported.");

        // The same holds for the block that the object itself is in.
        (_, use) = Join(new Rundown(Xaml, 2, 1).Object(0x100, 1).Object(0x200, 1).Block(0x100, 0x100, 50).End(), [Xaml], Tag(0x100, 30), Tag(0x200, 8, changed: true));
        Require(use.Items.Count == 0 && use.NoObjectBytes == 30 && use.Mismatches.SequenceEqual([new(0x100, 0x100, 50, 30, ObjectMismatch.Smaller),
            new(0x200, 0x200, 0, 8, ObjectMismatch.Changed)]), "An object must not get a block that is not the one it described.");

        // Another object that is wrong about the block doesn't take it from the object that is in it, or from one that is right.
        (_, use) = Join(new Rundown(Xaml, 2, 1).Object(0x100, 1).Object(0x200, 1).Object(0x300, 1).Block(0x200, 0x100, 50).Block(0x200, 0x500, 50)
            .Block(0x300, 0x500, 30).End(), [Xaml], Tag(0x100, 30), Tag(0x500, 30));
        Holds(use, 0x100, false, 30, 0x100);
        Holds(use, 0x300, false, 30, 0x300);
        Require(use.NoObjectBytes == 0 && use.Mismatches.Count == 2 && use.Mismatches.All(item => item.Object == 0x200), "Only the wrong object must be reported.");
    }

    private static void Cycles()
    {
        var (_, use) = Join(new Rundown(Xaml, 2, 1).Object(0x100, 1).Object(0x200, 2).Object(0x300, 2).Link(0x100, 0x200, true)
            .Link(0x200, 0x300, true).Link(0x300, 0x200, true).Link(0x200, 0x300, kind: MemoryMap.SameMemoryLink)
            .Link(0x300, 0x200, kind: MemoryMap.SameMemoryLink).End(), [Xaml], Tag(0x200, 8), Tag(0x300, 9));
        Holds(use, 0x100, false, 17, 0x100);
    }

    private static void ProgressEnds()
    {
        var progress = new MemoryMapAssembler.Progress([Xaml, Compositor], 50);
        foreach (var item in new Rundown(Xaml, 2, 1).Object(0x100, 1).End()) progress.Add(item);
        Require(!progress.Done, "The compositor has not answered.");
        progress.Add(new MemoryMapAnnounce(100, 1, Rundown.Number(Xaml, 2), 4, Compositor, 0, 0));
        progress.Add(new MemoryMapAnnounce(100, 1, Rundown.Number(Compositor, 2), 4, "other.dll", 0, 0));
        Require(!progress.Done, "A bad rundown number must not count as the answer.");
        progress.Add(new MemoryMapAnnounce(100, 1, Rundown.Number(Compositor, 2), 4, Compositor, 2, 0));
        Require(!progress.Done, "The compositor's target has not ended.");
        for (var i = 0; i < 2; i++) progress.Add(new MemoryMapEnd(110, Rundown.Number(Compositor, 2), 1, 0, 0, 0, 0, 0, 0));
        Require(!progress.Done, "An end that comes twice must not stand in for the second target.");
        progress.Add(new MemoryMapEnd(110, Rundown.Number(Compositor, 2), 2, 0, 0, 0, 0, 0, 0));
        Require(progress.Done, "Every target has ended.");
    }
}