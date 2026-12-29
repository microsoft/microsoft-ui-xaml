// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using System.Text;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Symbols;
using WinUIProfiler.Engine.Target;
using static MemoryLedgerTests;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

// Naming the memory of a ledger from allocation tags and launch call stacks.
internal static class MemoryAttributionTests
{
    internal const ulong App = 0x10000000, Xaml = 0x20000000, D3D = 0x30000000, Ntdll = 0x40000000, Combase = 0x50000000, Dcomp = 0x60000000;
    private const ulong Heap = 0x10000, Heap2 = 0x80000;
    private const uint None = LedgerTagEntry.NoSite;

    internal static async Task RunAsync()
    {
        Names();
        TagsAndRegions();
        LaunchStacks();
        WarpMemory();
        ManyNames();
        InvalidAttributionIsRejected();
        NamingFailureKeepsTheLedger();
        AllocationMap();
        if (OperatingSystem.IsWindows()) await LiveTraceAsync();
    }

    private sealed class FakeNames(params (string Module, uint Rva, CodeSite Site)[] known) : ICodeNames
    {
        internal string[] Prepared = [];
        public IReadOnlyList<string> Missing => ["unnamed.dll"];
        public void Prepare(IEnumerable<string> modules) => Prepared = [.. modules.Select(module => Path.GetFileName(module)!)];
        public CodeSite Find(string module, uint rva)
        {
            var name = Path.GetFileName(module);
            return known.FirstOrDefault(item => item.Module == name && item.Rva == rva).Site ?? new CodeSite(name, rva);
        }
    }

    private static readonly FakeNames Code = new(
        ("Microsoft.ui.xaml.dll", 0x100, new("Microsoft.ui.xaml.dll", 0x100, "CButton::Create", ["CButton::operator new"])),
        ("Microsoft.ui.xaml.dll", 0x200, new("Microsoft.ui.xaml.dll", 0x200, "CImage::Load")),
        ("Microsoft.ui.xaml.dll", 0x300, new("Microsoft.ui.xaml.dll", 0x300, "operator new")),
        ("ntdll.dll", 0x10, new("ntdll.dll", 0x10, "RtlAllocateHeap")), ("ntdll.dll", 0x20, new("ntdll.dll", 0x20, "LdrpAllocateEntry")),
        ("combase.dll", 0x10, new("combase.dll", 0x10, "CoTaskMemAlloc")),
        ("d3d11.dll", 0x10, new("d3d11.dll", 0x10, "CDevice::CreateTexture")));

    internal static LedgerBlock Block(ulong address, ulong requested, ulong? resident = null, uint heap = 0) =>
        new() { Address = address, RequestedBytes = requested, ResidentBytes = resident ?? requested, HeapIndex = heap, Backend = 1 };
    internal static LedgerTagEntry Entry(ulong address, ulong bytes, ulong caller, uint table = 0, LedgerTagKind kind = LedgerTagKind.Heap,
        uint site = None, bool mib = false) =>
        new() { Address = address, Bytes = bytes, Caller = caller, Table = table, Kind = kind, Site = site, SizeInMib = mib ? 1u : 0 };

    private static unsafe LedgerTagSite Site(string pool, params ulong[] frames)
    {
        var site = new LedgerTagSite { FrameCount = (uint)frames.Length };
        for (var i = 0; i < frames.Length; i++) site.Frames[i] = frames[i];
        Encoding.ASCII.GetBytes(pool).AsSpan().CopyTo(new Span<byte>(site.Name, LedgerTagSite.NameLength));
        return site;
    }

    // The heap pages hold the resident bytes of the given blocks, 100 bytes of headers and free space.
    internal static unsafe LedgerHeap HeapWith(ulong address, uint index, LedgerBlock[] blocks, long pages, long withoutRecord = 0)
    {
        var heap = new LedgerHeap { Address = address, Blocks = (ulong)blocks.Length };
        var live = (ulong)(blocks.Where(block => block.HeapIndex == index).Sum(block => (long)block.ResidentBytes) + withoutRecord);
        (heap.ResidentBytes[0], heap.ResidentBytes[3], heap.ResidentBytes[4]) = (live, 100, (ulong)pages * 4096 - live - 100);
        return heap;
    }

    internal static LedgerMapping[] Modules() =>
    [
        Mapping(App, 4, @"C:\app\app.exe"), Mapping(Xaml, 4, @"C:\app\Microsoft.ui.xaml.dll"), Mapping(D3D, 4, @"C:\Windows\System32\d3d11.dll"),
        Mapping(Ntdll, 4, @"C:\Windows\System32\ntdll.dll"), Mapping(Combase, 4, @"C:\Windows\System32\combase.dll"),
        Mapping(Dcomp, 4, @"C:\app\dcompi.dll")
    ];

    internal static LedgerRegion[] Images() =>
        [.. new[] { App, Xaml, D3D, Ntdll, Combase, Dcomp }.Select(address => Region(address, LedgerCategory.Image, 1))];

    internal static MemoryLedgerCapture Build(NativeLedgerCapture capture, HeapStackSnapshot? stacks = null, string? reason = null, ICodeNames? names = null,
        MemoryObjectCapture? objects = null, string? noObjects = null, WarpRegion[]? warp = null, IReadOnlyList<XamlSnapshotNode>? tree = null, string phase = MemoryLedger.BeforeInjection) =>
        MemoryLedgerCollector.Build(new(capture.Target, phase, new(@"C:\symbols\ntdll.pdb", "ntdll.pdb/1", null),
            new DateTime(2026, 1, 1, 0, 0, 3, DateTimeKind.Utc), 1000, capture, null, stacks, reason, objects, noObjects, warp), [], CancellationToken.None, names ?? Code, tree);

    private static MemoryAttribution Attribution(MemoryLedgerCapture capture)
    {
        CheckSums(capture.Ledger);
        var ledger = capture.Ledger;
        var value = ledger.Attribution ?? throw new InvalidOperationException($"The ledger has no names: {string.Join(" ", ledger.Notes)}");
        Require(value.Rows.Where(row => row.ParentId is null).Sum(row => row.Bytes) == ledger.TotalBytes, "The layers must sum to the total.");
        foreach (var parent in value.Rows.Where(row => row.ParentId is not null).GroupBy(row => row.ParentId))
            Require(value.Rows.Single(row => row.Id == parent.Key).Bytes == parent.Sum(row => row.Bytes), $"The rows under {parent.Key} must sum to it.");
        var c = value.Coverage;
        Require(c.LayerBytes + c.SharedBytes + c.NoLayerBytes == ledger.TotalBytes &&
            c.TypeBytes + c.FunctionBytes + c.CallSiteBytes + c.CategoryBytes + c.UnnamedBytes == ledger.TotalBytes, "Coverage must sum to the total.");
        Require(capture.Detail!.Names!.Names.Sum(name => name.Bytes) == ledger.TotalBytes, "The stored names must sum to the total.");
        return value;
    }

    private static long Bytes(MemoryAttribution value, string layer, string kind, string name) =>
        value.Rows.SingleOrDefault(row => row.Id == $"{layer}/{kind}/{name}")?.Bytes ?? 0;

    private static void Holds(MemoryAttribution value, long bytes, string layer, string kind, string name) => Require(Bytes(value, layer, kind, name) == bytes,
        $"{layer}/{kind}/{name} must hold {bytes} bytes. Rows: {string.Join("; ", value.Rows.Select(row => $"{row.Id}={row.Bytes}"))}");

    private static void Names()
    {
        static AllocationName? Choose(params CodeSite[] calls) => AllocationNames.Choose(calls);
        foreach (var (site, name, isType) in new (CodeSite, string?, bool)[]
        {
            (new("m", 1, "CPanel::Add", ["std::make_unique<CChild,0>", "ctl::other"]), "CChild", true),
            (new("m", 1, "CFoo::Create"), "CFoo", true),
            (new("m", 1, "CFoo::Init", Type: "CBar"), "CBar", true),
            (new("m", 1, "CFoo::Init", Type: "unsigned char[16]"), "CFoo::Init", false),
            (new("m", 1, "Text::Copy", ["std::allocator<wchar_t>::allocate"]), "Text::Copy", false),
            (new("m", 1), null, false)
        })
        {
            var chosen = Choose(site);
            Require(chosen?.Text == name && (chosen?.IsType ?? false) == isType, $"{site.Function} must be named {name}, not {chosen?.Text}.");
        }

        Require(Choose(new("m", 1, "operator new"), new CodeSite("m", 2, "CFoo::Init"))!.Text == "CFoo::Init", "A helper's caller names the memory.");
        Require(Choose(new("m", 1), new CodeSite("m", 2, "CFoo::Init")) is null, "Code without a name must not take its caller's name.");
        Require(MemoryLayers.Of(@"C:\app\Microsoft.UI.Xaml.Controls.dll") == MemoryLayers.Xaml && MemoryLayers.Of(@"C:\app\my.dll") == MemoryLayers.App &&
            MemoryLayers.Of(@"C:\x\dwmcorei_hotpatch.dll") == MemoryLayers.Compositor, "DLL names decide the layer.");
        Require(MemoryLayers.IsWrapper(@"C:\Windows\System32\ntdll_hotpatch.dll") && !MemoryLayers.IsWrapper(@"C:\app\my.dll"), "Heap wrappers are known by name.");
    }

    private static void TagsAndRegions()
    {
        LedgerBlock[] blocks =
        [
            Block(Heap + 0x100, 64), Block(Heap + 0x200, 128), Block(Heap + 0x300, 256), Block(Heap + 0x400, 32, 0),
            Block(Heap + 0x500, (3 << 20) / 2, 4096), Block(Heap + 0x600, 48), Block(Heap + 0x700, 40), Block(Heap2 + 0x100, 80, heap: 1)
        ];
        NativeTags tags = new(true,
            [new() { Module = Xaml, Layer = 2, Dropped = 3, Repeated = 1 }, new() { Module = Dcomp, Layer = 4, SiteOverflows = 2 }],
            [
                Entry(Heap + 0x100, 64, Xaml + 0x100), Entry(Heap + 0x200, 127, Xaml + 0x100), Entry(Heap + 0x300, 256, 0, site: 0),
                Entry(Heap + 0x400, 32, Xaml + 0x100), Entry(Heap + 0x500, 2 << 20, Xaml + 0x200, mib: true), Entry(Heap + 0x900, 64, Xaml + 0x100),
                Entry(Heap + 0x100, 64, Dcomp + 0x100, table: 1), Entry(Heap + 0x600, 48, 0, table: 1), Entry(Heap2 + 0x100, 80, Dcomp + 0x123, table: 1),
                Entry(0x700000, 8 << 20, Xaml + 0x200, kind: LedgerTagKind.VirtualAlloc), Entry(0x7F0000, 4096, 0, kind: LedgerTagKind.VirtualAlloc),
                Entry(Heap, 4096, 0, kind: LedgerTagKind.VirtualAlloc), Entry(0x720000, 4096, Dcomp + 0x44, table: 1, kind: LedgerTagKind.Mapped)
            ],
            [Site("Glyphs", Xaml + 0x300)],
            [new() { Address = 0x710000, Bytes = 1 << 20 }, new() { Address = 0x999000, Bytes = 1 << 20 },
                new() { Address = 0x740000, Bytes = 1 << 20 }]);
        var capture = Build(Capture(
            [
                Region(Heap, LedgerCategory.Heap, 4), Region(Heap2, LedgerCategory.Heap, 1), Region(0x700000, LedgerCategory.Other, 2),
                Region(0x710000, LedgerCategory.Other, 3), Region(0x720000, LedgerCategory.Mapped, 1), Region(0x730000, LedgerCategory.Other, 5),
                Region(0x742000, LedgerCategory.Other, 1) with { Allocation = 0x740000 }, // the start of the allocation isn't there
                Region(0x100000, LedgerCategory.Stack, 1, owner: 7), Region(0x600000, LedgerCategory.Teb, 1), .. Images()
            ],
            [HeapWith(Heap, 0, blocks, 4, withoutRecord: 10), HeapWith(Heap2, 1, blocks, 1)], blocks,
            [new() { ThreadId = 7, StartAddress = Dcomp + 0x10 }], Modules(), tags: tags));
        var value = Attribution(capture);
        Holds(value, 64, "xaml", "type", "CButton");
        Holds(value, 4096 + 2 * 4096, "xaml", "function", "CImage::Load");
        Holds(value, 256, "xaml", "category", "Glyphs");
        Holds(value, 48, "compositor", "unnamed", "Tagged memory without a call site");
        Holds(value, 80, "compositor", "callSite", "dcompi.dll+0x123");
        Holds(value, 4096, "compositor", "callSite", "dcompi.dll+0x44");
        Holds(value, 128 + 40, "unknown", "unnamed", "Heap blocks without a tag; call stacks were not recorded");
        Holds(value, 10, "unknown", "unnamed", "Heap memory in use without a block record");
        Holds(value, 6 * 4096, "unknown", "unnamed", "VirtualAlloc memory without a tag");
        Holds(value, 3 * 4096, "tracking", "category", "Allocation tag tables");
        Holds(value, 4096, "compositor", "category", "Thread stacks");
        Holds(value, 100, "shared", "category", "Heap headers and rounding");
        Holds(value, 100, "compositor", "category", "Heap headers and rounding"); // it made every block of the second heap
        Holds(value, 0x8000, "windows", "category", "Charged by Windows, not visible from the process");
        var xaml = value.TagTables[0];
        Require(xaml is { HeapEntries: 6, Matched: 4, SizeMismatches: 1, WithoutBlock: 1, Repeated: 1, RegionEntries: 3, RegionsNotFound: 2, Dropped: 3 } &&
            xaml is { RegionBytes: 2 * 4096, TrackingBytes: 3 * 4096 }, $"The first table's counts are wrong: {xaml}");
        Require(value.TagTables[1] is { HeapEntries: 3, Matched: 2, Repeated: 1, RegionEntries: 1, RegionBytes: 4096, SiteOverflows: 2 },
            $"The second table's counts are wrong: {value.TagTables[1]}");
        Require(!value.HeapStacks.Available && value.HeapStacks.Reason is not null && value.Unnamed[0].Bytes == 5 * 4096, "Missing stacks and the largest unknown must be listed.");
        Require(Code.Prepared[0] == "Microsoft.ui.xaml.dll", "The module with the most memory is prepared first.");
        var names = capture.Detail!.Names!;
        Require(names.BlockNames[3] == -1 && names.Names[names.BlockNames[0]].Name == "CButton" && names.Names[names.BlockNames[0]] is { Bytes: 64, Blocks: 1 },
            "Each resident block must point to its name.");

        var summary = MemoryLedgerCollector.Summarize(capture.Ledger);
        MemoryLedgerCodec.Validate(summary);
        Require(summary.Attribution is { TagTables.Count: 0, Unnamed.Count: 0 } small && small.Coverage == value.Coverage && small.Rows.All(row => row.ParentId is null),
            "A cut ledger keeps the layers and the coverage.");
    }

    private static void LaunchStacks()
    {
        LedgerBlock[] blocks = [.. Enumerable.Range(1, 7).Select(i => Block(Heap + (ulong)i * 0x100, (ulong)i * 8))];
        ulong[][] frames =
        [
            [Ntdll + 0x10, Combase + 0x10, D3D + 0x10, App + 0x10], // COM allocated for Direct3D
            [Ntdll + 0x10, Ntdll + 0x20],                         // the loader for itself
            [0x7777, 0x8888],                                      // no module
            [Ntdll + 0x10, Xaml + 0x999, Xaml + 0x200]            // code without a name
        ];
        var stacks = new HeapStackSnapshot(new Dictionary<ulong, HeapStackBlock>
        {
            [Heap + 0x100] = new(8, 0), [Heap + 0x200] = new(16, 1), [Heap + 0x300] = new(24, 2), [Heap + 0x400] = new(32, 3),
            [Heap + 0x500] = new(41, 0), [Heap + 0x600] = new(48, HeapStackBlock.NoStack), [Heap + 0x700] = new(56, 0)
        }, frames, 0, null);
        NativeTags tags = new(true, [new() { Module = Xaml, Layer = 2 }], [Entry(Heap + 0x700, 56, Xaml + 0x100)], [], []);
        MemoryAttribution With(HeapStackSnapshot recorded) => Attribution(Build(Capture([Region(Heap, LedgerCategory.Heap, 1), .. Images()],
            [HeapWith(Heap, 0, blocks, 1)], blocks, mappings: Modules(), tags: tags), recorded));
        var value = With(stacks);
        Holds(value, 8, "directx", "function", "CDevice::CreateTexture");
        Holds(value, 16, "windows", "function", "LdrpAllocateEntry");
        Holds(value, 24, "unknown", "unnamed", "Heap blocks allocated by code outside any module");
        Holds(value, 32, "xaml", "callSite", "Microsoft.ui.xaml.dll+0x999");
        Holds(value, 40 + 48, "unknown", "unnamed", "Heap blocks without a tag or call stack");
        Holds(value, 56, "xaml", "type", "CButton");
        Require(value.HeapStacks is { Available: true, BlocksMatched: 4, BlocksWithoutStack: 1, SizeMismatches: 1, EventsLost: 0, Reason: null },
            $"The stack counts are wrong: {value.HeapStacks}");
        // The exact size of these blocks is unknown, so the recorded one only has to fit.
        LedgerBlock[] unsized = [.. blocks.Select(block => block with { SizeUnknown = 1, RequestedBytes = block.RequestedBytes + 7 })];
        unsized[1].RequestedBytes = 15;
        tags = new(true, [new() { Module = Xaml, Layer = 2 }], [Entry(Heap + 0x700, 56, Xaml + 0x100), Entry(Heap + 0x600, 56, Xaml + 0x100)], [], []);
        value = Attribution(Build(Capture([Region(Heap, LedgerCategory.Heap, 1), .. Images()], [HeapWith(Heap, 0, unsized, 1)], unsized,
            mappings: Modules(), tags: tags), stacks));
        Require(value.TagTables[0] is { Matched: 1, SizeMismatches: 1 } && value.HeapStacks is { BlocksMatched: 4, SizeMismatches: 1 },
            $"Blocks of unknown size must be matched when the recorded size fits: {value.TagTables[0]} {value.HeapStacks}");
        tags = new(true, [], [], [], [], Unsearched: true);
        Require(With(stacks).Notes.Any(note => note.StartsWith("No allocation tags were found", StringComparison.Ordinal)) &&
            !With(stacks).Notes.Any(note => note.StartsWith("No DLL", StringComparison.Ordinal)), "An incomplete search can't say that no DLL has tags.");
        tags = new(true, [new() { Module = Xaml, Layer = 2 }], [Entry(Heap + 0x700, 56, Xaml + 0x100)], [], []);
        foreach (var incomplete in new[] { stacks with { EventsLost = 5 }, stacks with { Problem = "The trace stopped." } })
        {
            value = With(incomplete);
            Holds(value, 8 + 16 + 24 + 32 + 40 + 48, "unknown", "unnamed", "Heap blocks without a tag; the call stacks are incomplete");
            Holds(value, 56, "xaml", "type", "CButton");
            Require(value.HeapStacks is { Available: false, Reason: not null, BlocksMatched: 0 } && value.HeapStacks.EventsLost == incomplete.EventsLost,
                $"Incomplete stacks must not name memory: {value.HeapStacks}");
        }

        value = Attribution(Build(Capture([Region(Heap, LedgerCategory.Private, 1)], heapDetail: false), reason: "The app was already running."));
        Holds(value, 4096, "unknown", "unnamed", "Heaps and other VirtualAlloc memory, not separated");
        Require(value.HeapStacks.Reason == "The app was already running." && value.Notes.Any(note => note.Contains("Heap blocks could not be read", StringComparison.Ordinal)),
            "Missing heap detail and stacks must be explained.");
    }

    // Memory that the kernel allocated for WARP has no tag or call stack. The WARP objects that point into it show whose it is.
    private static void WarpMemory()
    {
        const ulong Warp = 0x70000000, First = 0x110000000, Second = 0x210000000, Small = 0x300000000, Tagged = 0x400000000, Header = 0xBAD;
        const int Objects = WarpMemoryCheck.MinimumObjects;
        var blocks = Enumerable.Range(0, 3 * Objects).Select(i => Block(Heap + (ulong)i * 0x40, 48)).ToArray();
        var native = Capture(
            [
                Region(Heap, LedgerCategory.Heap, 1), Region(First, LedgerCategory.Other, 10), Region(Second, LedgerCategory.Other, 20),
                Region(Small, LedgerCategory.Other, 1), Region(Tagged, LedgerCategory.Other, 1), Region(Warp, LedgerCategory.Image, 1), .. Images()
            ],
            [HeapWith(Heap, 0, blocks, 1)], blocks, mappings: [.. Modules(), Mapping(Warp, 4, @"C:\Windows\System32\D3D10Warp.dll")],
            tags: new(true, [new() { Module = Xaml, Layer = 2 }], [Entry(Tagged, 4096, Xaml + 0x200, kind: LedgerTagKind.VirtualAlloc)], [], []));

        // Block i holds the words that contents(i) gives.
        WarpRegion[] Run(NativeLedgerCapture capture, Func<int, ulong[]> contents, ulong later = WarpMemoryCheck.ReservedBytes)
        {
            var queries = 0;
            return WarpMemoryCheck.Run(capture, (address, buffer) =>
            {
                buffer.Clear();
                System.Runtime.InteropServices.MemoryMarshal.AsBytes(contents((int)((address - Heap) / 0x40)).AsSpan()).CopyTo(buffer);
                return true;
            }, allocation => allocation == Small ? 1 << 20 : allocation == First && queries++ > 0 ? later : WarpMemoryCheck.ReservedBytes, CancellationToken.None);
        }

        static ulong[] Object(ulong target) => [Header, 0, Warp + 0x500, 7, target];
        static ulong[] Foreign(ulong target) => [D3D + 0x500, target];
        MemoryAttribution With(WarpRegion[] found) => Attribution(Build(native, warp: found));
        const string Name = "WARP textures and related memory (inferred)", Untagged = "VirtualAlloc memory without a tag";

        var regions = Run(native, i => i < Objects ? Object(First + (ulong)i * 4096) : i == Objects ? Foreign(First) : i == Objects + 1 ? Object(Small) : i == Objects + 2 ? Object(Tagged) : [0, First]);
        Require(regions is [{ Allocation: First, WarpObjects: Objects, OtherObjects: 1 }, { Allocation: Second, WarpObjects: 0, OtherObjects: 0 }],
            $"Only objects count, and only for untagged memory of the right size: {string.Join("; ", regions)}");
        var value = With(regions);
        Holds(value, 10 * 4096, "directx", "inferred", Name);
        Holds(value, 21 * 4096, "unknown", "unnamed", Untagged);
        Require(value.Rows.Single(row => row.Name == Name).Heuristic && value.Unnamed.All(item => item.Where?.Contains("WARP", StringComparison.Ordinal) != true),
            "The row must be marked as inferred, and nothing else may be called WARP memory.");
        var without = With([]);
        Holds(without, 31 * 4096, "unknown", "unnamed", Untagged);
        Require(value.Coverage == without.Coverage with { InferredBytes = 10 * 4096 } && value.Coverage.LayerPercentWithInferred > value.Coverage.LayerPercent &&
            value.Coverage.DetailPercentWithInferred > value.Coverage.DetailPercent, "Inferred memory must change only the second coverage figure.");
        Require(MemoryLedgerCollector.Summarize(Build(native, warp: regions).Ledger).Attribution!.Coverage == value.Coverage, "A cut ledger keeps the inferred bytes.");

        // A small number after the upper half of an old pointer must not count, and must not hide a real pointer behind it.
        const ulong Boundary = 0x500000000;
        var atBoundary = Run(native with { Regions = [.. native.Regions, Region(Boundary, LedgerCategory.Other, 10)] },
            i => i < Objects ? [Header, 0, Warp + 0x500, Boundary + 1, Boundary + 0x20000] : i == Objects ? [D3D + 0x500, Boundary, Boundary + 0x20000] : [D3D + 0x500, Boundary + 0xFFFF]);
        Require(atBoundary.Single(region => region.Allocation == Boundary) is { WarpObjects: Objects, OtherObjects: 1 } && WarpMemoryCheck.Choose(atBoundary).Found == Boundary,
            $"Numbers that only look like addresses must not hide WARP's memory: {string.Join("; ", atBoundary)}");

        void Unclear(string what, WarpRegion[] found, params ulong[] noted)
        {
            var result = With(found);
            Holds(result, 31 * 4096, "unknown", "unnamed", Untagged);
            var marked = result.Unnamed.Where(item => item.Where?.EndsWith(", probably WARP textures and related memory", StringComparison.Ordinal) == true).Select(item => item.Where!).ToArray();
            Require(result.Coverage.InferredBytes == 0 && marked.Length == noted.Length && noted.All(address => marked.Any(text => text.Contains($"{address:X}", StringComparison.OrdinalIgnoreCase))),
                $"{what} must stay unknown. Marked: {string.Join("; ", marked)}");
        }

        Unclear("Two allocations that fit", Run(native, i => Object(i % 2 == 0 ? First : Second)), First, Second);
        Unclear("Memory with too few WARP objects", Run(native, i => i < Objects - 1 ? Object(First) : []), First);
        Unclear("Memory that other DLLs use as much", Run(native, i => i < Objects ? Object(First) : i < 2 * Objects ? Foreign(First) : []), First);
        Unclear("Memory without WARP objects", Run(native, i => Foreign(First)));
        Unclear("An allocation that was replaced", Run(native, i => Object(First), later: 1 << 20), First);
        Require(Run(native with { Mappings = Modules() }, i => Object(First)).Length == 0, "Without WARP there is nothing to look for.");
        var absent = native with { Blocks = [.. blocks.Select(block => block with { ResidentBytes = 0 })] };
        Require(Run(absent, i => throw new InvalidOperationException("read")).All(region => region.WarpObjects == 0), "Blocks outside the working set must not be read.");
    }

    private static MemoryLedgerCapture Many()
    {
        LedgerBlock[] blocks = [.. Enumerable.Range(0, 400).Select(i => Block(Heap + (ulong)i * 0x40, 32))];
        NativeTags tags = new(true, [new() { Module = Xaml, Layer = 2 }],
            [.. blocks.Select((block, i) => Entry(block.Address, 32, Xaml + 0x1000 + (ulong)i))], [], []);
        return Build(Capture([Region(Heap, LedgerCategory.Heap, 4), .. Images()], [HeapWith(Heap, 0, blocks, 4)], blocks, mappings: Modules(), tags: tags));
    }

    private static void ManyNames()
    {
        var capture = Many();
        var value = Attribution(capture);
        Require(value.Rows.Count(row => row.ParentId == "xaml") == MemoryAttributor.MaximumNames && value.Rows.Any(row => row.Id == "xaml/smaller"),
            "Small names must share one row.");
        Require(capture.Detail!.Names!.Names.Length > 400, "All names must be kept for the recording.");
    }

    private static void InvalidAttributionIsRejected()
    {
        var ledger = Many().Ledger;
        MemoryLedgerCodec.Validate(ledger);
        var value = ledger.Attribution!;
        foreach (var (what, changed) in new (string, MemoryAttribution)[]
        {
            ("version", value with { Version = 2 }),
            ("row sum", value with { Rows = [.. value.Rows.Select((row, i) => i == 1 ? row with { Bytes = row.Bytes + 1 } : row)] }),
            ("missing layer", value with { Rows = [.. value.Rows.Where(row => row.Id != "xaml/smaller")] }),
            ("coverage", value with { Coverage = value.Coverage with { TypeBytes = value.Coverage.TypeBytes + 1 } }),
            ("layer coverage", value with { Coverage = value.Coverage with { SharedBytes = value.Coverage.SharedBytes + 1 } }),
            ("inferred coverage", value with { Coverage = value.Coverage with { InferredBytes = value.Coverage.UnnamedBytes + 1 } }),
            ("counter", value with { TagTables = [value.TagTables[0] with { Matched = -1 }] })
        }) Throws<InvalidDataException>(() => MemoryLedgerCodec.Validate(ledger with { Attribution = changed }), $"A wrong {what} must be rejected.");
    }

    private sealed class FailingNames : ICodeNames
    {
        public IReadOnlyList<string> Missing => [];
        public void Prepare(IEnumerable<string> modules) => throw new IOException("The PDB is damaged.");
        public CodeSite Find(string module, uint rva) => throw new InvalidOperationException();
    }

    private static void NamingFailureKeepsTheLedger()
    {
        var ledger = Build(Capture([Region(0x700000, LedgerCategory.Other, 1)]), names: new FailingNames()).Ledger;
        CheckSums(ledger);
        Require(ledger.Attribution is null && ledger.Notes.Any(note => note.Contains("The PDB is damaged.", StringComparison.Ordinal)),
            "A failure to name memory must not lose the measurement.");
    }

    private static void AllocationMap()
    {
        var map = new HeapAllocationMap(maximumBlocks: 5);
        ulong[] first = [1, 2, 3], same = [1, 2, 3], other = [1, 2, 4];
        map.Allocated(7, 10, 0x100, 16);
        map.Allocated(8, 10, 0x200, 32);
        map.Stack(7, 10, [0xFFFF_8000_0000_0001]); // the kernel part comes separately
        map.Stack(8, 10, other);
        map.Stack(7, 10, first);
        map.Allocated(7, 20, 0x300, 48);
        map.Stack(7, 20, same);
        map.Hold();
        map.Freed(25, 0x200);
        map.Allocated(7, 30, 0x200, 64);
        map.Stack(7, 30, other);
        map.Freed(41, 0x100); // after the walk
        map.Allocated(7, 42, 0x400, 8);
        var taken = map.Take(40, 2);
        Require(taken is { EventsLost: 2, Problem: null, Blocks.Count: 3, Stacks.Count: 2 } && taken.Blocks[0x100].Bytes == 16 && taken.Blocks[0x200].Bytes == 64 &&
            taken.Blocks[0x100].Stack == taken.Blocks[0x300].Stack && taken.Stacks[taken.Blocks[0x200].Stack].SequenceEqual(other),
            "The map must show the blocks as they were at the walk, with shared stacks.");
        taken = map.Take(100, 0);
        Require(taken.Blocks.Count == 3 && !taken.Blocks.ContainsKey(0x100) && taken.Blocks[0x400].Stack == HeapStackBlock.NoStack,
            "Events after the walk must be kept for the next one.");
        map.Hold();
        map.Freed(105, 0x200);
        map.Allocated(7, 106, 0x200, 72);
        map.Stack(7, 106, first);
        map.Release(); // the walk failed
        taken = map.Take(107, 0);
        Require(taken.Blocks[0x200].Bytes == 72 && taken.Stacks[taken.Blocks[0x200].Stack].SequenceEqual(first), "A failed walk must not lose events.");
        map.Freed(110, 0x200);
        map.Freed(110, 0x300);
        Require(map.StackCount == 0, "Stacks of freed blocks must be dropped.");
        for (var i = 0; i < 6; i++) map.Allocated(7, 200 + i, 0x1000 + (ulong)i * 16, 8);
        Require(map.Take(300, 0).Problem is not null, "Reaching the limit must be reported.");
    }

    // A small Windows program from its first instruction. Skipped if this account may not trace.
    [SupportedOSPlatform("windows")]
    private static async Task LiveTraceAsync()
    {
        HeapTrace? trace = null;
        Process? process = null;
        try
        {
            process = TargetLauncher.LaunchUnpackaged(Path.Combine(Environment.SystemDirectory, "PING.EXE"), "-n 60 127.0.0.1", null, true, id => trace = new(id));
            await Task.Delay(1500);
            Exception? second = null;
            try { new HeapTrace(process.Id).Dispose(); }
            catch (Exception error) { second = error; }
            Require(second is not null && HeapTrace.StartProblem(second).Contains("only one at a time", StringComparison.Ordinal),
                $"A second heap trace must say that one is already running: {second}");
            trace!.Hold();
            var taken = await trace.TakeAsync(Stopwatch.GetTimestamp(), CancellationToken.None);
            var withStack = taken.Blocks.Values.Count(block => block.Stack != HeapStackBlock.NoStack);
            Require(taken.Problem is null && taken.Blocks.Count > 50 && withStack >= taken.Blocks.Count * 9 / 10,
                $"A launched process must have call stacks: {withStack} of {taken.Blocks.Count} blocks. {taken.Problem}");
        }
        catch (Exception error) when (trace is null && (error is UnauthorizedAccessException || HeapTrace.IsBusy(error)))
        {
            Console.WriteLine($"Skipped: {HeapTrace.StartProblem(error)}");
        }
        finally
        {
            trace?.Dispose();
            process?.Kill();
            process?.Dispose();
        }

        // A failure before the first instruction must not leave a suspended process behind.
        var started = 0;
        Throws<InvalidOperationException>(() => TargetLauncher.LaunchUnpackaged(Path.Combine(Environment.SystemDirectory, "PING.EXE"), "-n 60 127.0.0.1", null, true, id =>
        {
            started = id;
            throw new InvalidOperationException("test");
        }), "A failed start must be reported.");
        var gone = false;
        for (var i = 0; i < 50 && !gone; i++)
        {
            try
            {
                using var left = Process.GetProcessById(started);
                gone = left.HasExited;
            }
            catch (ArgumentException) { gone = true; }
            if (!gone) await Task.Delay(100);
        }

        Require(gone, "A process whose start failed must be ended.");
    }
}