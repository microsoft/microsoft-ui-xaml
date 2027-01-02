// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using SQLitePCL;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

/// <summary>
/// The GPU views (ElementSurfaces, ElementTextures and TextureElements) of recordings the app's own writer stores, as
/// SessionFile.ReadGpu, the gpu command and any SQLite reader see them. Each event's Seq is its 1-based position and,
/// unless an event sets it, its QPC is 1000 times that.
/// </summary>
internal static class GpuViewTests
{
    private const string MaxHandle = "0xffffffffffffffff";
    private static readonly DateTime Created = new(2026, 1, 1, 0, 0, 0, DateTimeKind.Utc);

    internal static void Run()
    {
        MemoryTimeline();
        MemoryOverview();
        AllocationOverview();
        SharedTexture();
        PeerAndCompNode();
        LatestPeerAndCompNode();
        UncertainTextureIdentity();
        ClockOrdering();
        ReusedSurfaceAndTexture();
        LateSurfaceInit();
        UncertainLateSurfaceInit();
        ReorderedAllocationStarts();
        ReorderedAllocationStops();
        AmbiguousAllocation();
        UnlinkedCompetingResource();
        TrimmedCompetingResource();
        ReorderedKernelResource();
        ReorderedThunkResource();
        ReorderedGlobalAllocation();
        AllocationSizeAtUpdate();
        AllocationTotal();
        ReusedSurfaceCount();
        OlderFiles();
        Cancellation();
        Cli();
        Console.WriteLine("Passed: GPU views link elements to surfaces, shared textures and allocations, on new and older files.");
    }

    private static ProfilerEvent MemoryEvent(int id, ulong adapter, byte segment, ulong bytes, long qpc = 0) =>
        new(qpc, 0, 1, 7, XamlProvider.DxgKrnl, false, "Memory", 0,
            [new("pDxgAdapter", adapter), new("PhysicalAdapterIndex", 0u), new("MemorySegmentGroup", segment),
                new(id == 366 ? "NewBudget" : "NewUsage", bytes)], EventId: id);

    private static void MemoryOverview()
    {
        ProfilerEvent[] events =
        [
            MemoryEvent(367, 0x3500, 0, 100, 4000),
            MemoryEvent(367, 0x3500, 1, 200, 2000),
            MemoryEvent(367, 0x3600, 0, 300, 3000),
            MemoryEvent(367, 0x3500, 0, 50, 5000),
            MemoryEvent(367, 0x3500, 0, 40, 5000),
            MemoryEvent(367, 0x3600, 1, 0, 1000),
        ];
        WithRecording(events, path =>
        {
            var overview = SessionFile.ReadGpuOverview(path);
            Equal((ulong?)540, overview.UsageBytes, "App-wide total carries forward each stream, not historical peaks");
            Equal(340UL, overview.LocalBytes, "Local usage includes both adapters");
            Equal(200UL, overview.NonLocalBytes, "Non-local usage remains distinct");
            Expect(overview.Usage.Select(point => point.Bytes).SequenceEqual([600UL, 550UL, 540UL]),
                "App-wide timeline starts only when all streams have usage and respects same-QPC sequence ordering.");
            ExpectThrows<OperationCanceledException>(() => SessionFile.ReadGpuOverview(path,
                new CancellationToken(canceled: true)), "Canceled app-wide overview");
        });
        WithRecording([.. events, MemoryEvent(366, 0x3700, 0, 1000), MemoryEvent(367, 0x3700, 1, 0)], path =>
        {
            var overview = SessionFile.ReadGpuOverview(path);
            Equal((ulong?)null, overview.UsageBytes, "A budget-only adapter does not silently become zero usage");
            Equal(1, overview.MissingUsageSeries, "Missing usage streams are explicit");
            Equal(540UL, overview.ObservedUsageBytes, "Incomplete overview exposes its measured subtotal");
            Equal(0, overview.Usage.Count, "A partial timeline is not presented as a whole-app total");
        });
        WithRecording([], path =>
        {
            var overview = SessionFile.ReadGpuOverview(path);
            Equal((ulong?)null, overview.UsageBytes, "An empty recording has missing, not zero usage");
        });
        WithRecording([MemoryEvent(367, 0x3500, 0, 0), MemoryEvent(367, 0x3500, 1, 0)], path =>
            Equal((ulong?)0, SessionFile.ReadGpuOverview(path).UsageBytes, "An observed zero app-wide total is retained"));
        WithRecording([MemoryEvent(367, 0x3500, 0, 100)], path =>
        {
            var overview = SessionFile.ReadGpuOverview(path);
            Equal((ulong?)null, overview.UsageBytes, "An unrecorded non-local segment does not become zero");
            Equal(1, overview.MissingUsageSeries, "The expected missing counterpart segment is reported");
            Equal(100UL, overview.ObservedUsageBytes, "A single segment remains a measured subtotal");
        });
        WithRecording([MemoryEvent(367, 0x3500, 0, ulong.MaxValue), MemoryEvent(367, 0x3500, 1, 1)], path =>
            ExpectThrows<InvalidDataException>(() => SessionFile.ReadGpuOverview(path), "Overflowing app-wide bytes"));
        const long largeQpc = 9_007_199_254_740_992;
        WithRecording([MemoryEvent(367, 0x3500, 0, 1, largeQpc + 2),
            MemoryEvent(367, 0x3600, 0, 1, largeQpc), MemoryEvent(367, 0x3500, 0, 2, largeQpc + 1),
            MemoryEvent(367, 0x3500, 1, 0), MemoryEvent(367, 0x3600, 1, 0)], path =>
            Expect(SessionFile.ReadGpuOverview(path).Usage.Select(point => point.Bytes).SequenceEqual([3UL, 2UL]),
                "Aggregation orders by raw QPC before sequence even when double-precision display times round together."));
    }

    private static void AllocationOverview()
    {
        WithRecording(
        [
            .. SharedTextureEvents,
            With(Allocation(33, 0x6000), ("hVidMmGlobalAlloc", 0x6000UL), ("allocSize", 8192UL)),
            With(Allocation(33, 0x7000), ("hVidMmGlobalAlloc", 0x7000UL), ("allocSize", null)),
        ], path =>
        {
            var overview = SessionFile.ReadGpuOverview(path);
            var allocations = overview.Allocations;
            Expect(allocations.Available && !allocations.Limited, "Recorded allocation/link tables provide a complete small inventory.");
            Equal(3, allocations.Rows.Count, "Inventory counts adapter allocations, not their device-allocation aliases");
            Equal(4096UL, allocations.TextureBytes, "A shared texture's adapter allocation is counted once across elements");
            Equal(8192UL, allocations.OtherBytes, "Unlinked recorded allocations have their own known section");
            Equal(1L, allocations.UnknownSizeCount, "Unknown allocation bytes remain separate from measured bytes");
            var shared = allocations.Rows.Single(row => row.TextureCount > 0);
            Equal(1L, shared.TextureCount, "Repeated texture observations are not additional textures");
            Equal(3L, shared.ElementCount, "All observed sharing elements are retained");
            Expect(shared.Textures.Contains(MaxHandle, StringComparison.Ordinal), "The known section identifies its texture.");

            Execute(path, "PRAGMA journal_mode = WAL");
            var changed = false;
            using (SessionQueries.Observe(_ =>
            {
                if (changed) return;
                changed = true;
                Execute(path, "UPDATE GraphicsObjects SET SizeBytes = '5000' WHERE Kind = 'AdapterAllocation' AND SizeBytes = '4096'");
            }))
            {
                Equal(4096UL, SessionFile.ReadGpuOverview(path).Allocations.TextureBytes,
                    "Usage and allocations keep the same SQLite snapshot when a writer commits during the read");
            }
            Equal(5000UL, SessionFile.ReadGpuOverview(path).Allocations.TextureBytes,
                "A fresh overview rereads changed SQLite allocation data");
            Execute(path, "UPDATE GraphicsObjects SET SizeBytes = '0' WHERE Kind = 'AdapterAllocation' AND SizeBytes = '8192'");
            Execute(path, $"UPDATE GraphicsObjects SET SizeBytes = '{ulong.MaxValue}' WHERE Kind = 'AdapterAllocation' AND SizeBytes = '5000'");
            Equal(ulong.MaxValue, SessionFile.ReadGpuOverview(path).Allocations.TextureBytes,
                "Allocation totals preserve exact unsigned sizes above SQLite's signed integer range");
            Execute(path, "UPDATE GraphicsObjects SET SizeBytes = '1' WHERE Kind = 'AdapterAllocation' AND SizeBytes = '0'");
            ExpectThrows<InvalidDataException>(() => SessionFile.ReadGpuOverview(path), "Overflowing allocation total");
            Execute(path, "UPDATE GraphicsObjects SET SizeBytes = 'not-bytes' WHERE Kind = 'AdapterAllocation' AND SizeBytes = '1'");
            ExpectThrows<InvalidDataException>(() => SessionFile.ReadGpuOverview(path), "Malformed recorded allocation size");
        });
        WithRecording([.. SharedTextureEvents, Allocation(34, 0x3000)], path =>
            Equal(0, SessionFile.ReadGpuOverview(path).Allocations.Rows.Count, "Stopped allocations are excluded at the recording cutoff"));
        WithRecording([.. SharedTextureEvents, Allocation(34, 0x3000),
            With(Allocation(33, 0x3000), ("allocSize", 8192UL))], path =>
        {
            var allocations = SessionFile.ReadGpuOverview(path).Allocations;
            Equal(1, allocations.Rows.Count, "A reused allocation handle contributes only its new lifetime");
            Equal(0UL, allocations.TextureBytes, "Historical texture links do not leak into a reused allocation lifetime");
            Equal(8192UL, allocations.OtherBytes, "The new lifetime retains its own recorded size");
        });
        WithRecording([MemoryEvent(367, 0x3500, 0, 100)], path =>
        {
            Execute(path, "DROP VIEW ElementTextures; DROP TABLE GraphicsLinks");
            var overview = SessionFile.ReadGpuOverview(path);
            Equal(100UL, overview.ObservedUsageBytes, "Older files without allocation links still show measured usage");
            Expect(!overview.Allocations.Available, "Missing allocation tables are unavailable, not an empty measured inventory.");
        });
        WithRecording([Allocation(33, 0x3000),
            With(Allocation(33, 0x6000), ("hVidMmGlobalAlloc", 0x6000UL))], path =>
        {
            Execute(path, "UPDATE GraphicsObjects SET Handle = '0x0000000000003000' WHERE Kind = 'AdapterAllocation'");
            var allocations = SessionFile.ReadGpuOverview(path).Allocations;
            Equal(2L, allocations.UnknownSizeCount, "Overlapping allocation identities are explicitly ambiguous");
            Equal(0UL, allocations.OtherBytes, "Ambiguous identities cannot double-count known allocation bytes");
        });
        WithRecording([MemoryEvent(367, 0x3500, 0, 100)], path =>
        {
            Execute(path, """
                WITH RECURSIVE Numbers(n) AS (SELECT 1 UNION ALL SELECT n + 1 FROM Numbers WHERE n < 10001)
                INSERT INTO GraphicsObjects
                    (GraphicsObjectId, Kind, Handle, Qualifier, FirstSeq, FirstQpc, KnownFromSeq, KnownFromQpc,
                     LastSeq, LastQpc, FirstObservation, SizeBytes)
                SELECT 100000 + n, 'AdapterAllocation', printf('0x%016x', 100000 + n), '0x0000000000003500',
                    1, 1000, 1, 1000, 1, 1000, 'Rundown', '1' FROM Numbers
                """);
            var allocations = SessionFile.ReadGpuOverview(path).Allocations;
            Expect(allocations.Limited && allocations.Rows.Count == 10_000,
                "Allocation inventories enforce their display bound and expose incomplete totals.");
            Equal(10_000UL, allocations.OtherBytes, "A bounded allocation total covers only the displayed lifetimes");
        });
    }

    private static void MemoryTimeline()
    {
        ProfilerEvent Memory(int id, ulong adapter, ushort physical, byte segment, object value, long qpc = 0) =>
            new(qpc, 0, 1, 7, XamlProvider.DxgKrnl, false, "Memory", 0,
                [new("pDxgAdapter", adapter), new("PhysicalAdapterIndex", physical), new("MemorySegmentGroup", segment),
                    new(id == 366 ? "NewBudget" : "NewUsage", value)], EventId: id);
        WithRecording(
        [
            Memory(367, ulong.MaxValue, 0, 0, 100UL, 4000),
            Memory(366, ulong.MaxValue, 0, 0, ulong.MaxValue, 2000),
            Memory(367, ulong.MaxValue, 0, 0, 0UL, 5000),
            Memory(367, ulong.MaxValue, 0, 0, 50UL, 5000),
            Memory(367, ulong.MaxValue, 0, 1, 200UL),
            Memory(366, ulong.MaxValue, 1, 0, 300UL),
            Memory(367, 0x3500, 0, 0, 400UL),
            Memory(367, 0x3500, 0, 0, -1L),
            Memory(367, 0, 0, 0, 500UL),
            Memory(367, 0x3500, 0, 0, 600UL) with { Provider = XamlProvider.Xaml },
            Memory(367, 0x3500, 0, 0, 650UL) with { ProcessId = 2 },
            Memory(33, 0x3500, 0, 0, 700UL)
        ], path =>
        {
            var report = SessionFile.ReadGpuMemory(path);
            Equal(4, report.Series.Count, "GPU memory adapter/physical/segment isolation");
            Equal(2L, report.InvalidEvents, "Malformed memory samples are counted, not zero-filled");
            var local = report.Series.Single(series => series.Adapter == MaxHandle &&
                series.PhysicalAdapterIndex == 0 && series.MemorySegmentGroup == 0);
            Expect(local.Usage.Select(point => point.Bytes).SequenceEqual([100UL, 0UL, 50UL]),
                "Memory usage preserves zero and sorts by timestamp then sequence.");
            Equal(ulong.MaxValue, local.Budget.Single().Bytes, "Unsigned memory bytes retain their full range");
            Expect(local.Budget[0].Milliseconds < local.Usage[0].Milliseconds,
                "A budget observed earlier does not synthesize an earlier usage value.");
            var budgetOnly = report.Series.Single(series => series.PhysicalAdapterIndex == 1);
            Equal(0, budgetOnly.Usage.Count, "An adapter with only budget has no fabricated usage");
            Expect(!report.Limited, "A complete small memory history isn't marked limited.");
            var latest = SessionFile.ReadGpuMemory(path, maxEvents: 2);
            Expect(latest.Limited && latest.InvalidEvents == 2 && latest.Series.Count == 0,
                "The memory display limit counts invalid events too, without pulling older valid values forward.");
            var recent = SessionFile.ReadGpuMemory(path, maxEvents: 4);
            Expect(recent.Limited && recent.InvalidEvents == 2 &&
                recent.Series.Single(series => series.Adapter == "0x0000000000003500").Usage.Single().Bytes == 400UL,
                "Limited memory reads keep the newest events and discard the look-ahead event.");
            ExpectThrows<OperationCanceledException>(() => SessionFile.ReadGpuMemory(path,
                cancellationToken: new CancellationToken(canceled: true)), "Cancelled GPU memory read");
            ExpectThrows<ArgumentOutOfRangeException>(() => SessionFile.ReadGpuMemory(path, maxEvents: 0),
                "Zero GPU memory event limit");
        });
        WithRecording(
        [
            Memory(367, 0x3500, 0, 0, 100UL) with { EventId = null, Name = "VidMmProcessUsageChange" },
            Memory(366, 0x3500, 0, 0, 200UL) with { EventId = null, Name = "VidMmProcessBudgetChange" }
        ], path =>
        {
            var report = SessionFile.ReadGpuMemory(path);
            Equal(100UL, report.Series.Single().Usage.Single().Bytes, "Legacy event-name memory usage");
            Equal(200UL, report.Series.Single().Budget.Single().Bytes, "Legacy event-name memory budget");
        });
        WithRecording([], path => Equal(0, SessionFile.ReadGpuMemory(path).Series.Count, "No GPU memory events"));
        WithRecording(
        [
            Memory(367, 0x3500, 0, 0, 100UL) with { Fields = [] },
            Memory(367, 0x3500, 0, 0, 100UL) with
                { Fields = [new("pDxgAdapter", 0x3500UL), new("NewUsage", 100UL)] }
        ], path =>
        {
            var report = SessionFile.ReadGpuMemory(path);
            Equal(2L, report.InvalidEvents, "Missing memory payload fields are counted");
            Equal(0, report.Series.Count, "Missing identities are not assigned a default memory segment");
        });
    }

    // One texture with an adapter and a device allocation (Seq 1-3), shown through surfaces 0x5000 (Seq 4-5) and 0x5010
    // (Seq 7-8). Element 0x7000's brush is on 0x5000 until Seq 10; element 0x7010's brush is on 0x5010 and its mask on
    // 0x5000 until it leaves visual 0x6010 at Seq 13; element 0x7020's brush takes 0x5010 on visual 0x6000 (Seq 11). The
    // peer and CompNode (Seq 14-15) come after those bindings start, and the last binding (Seq 20) names no element.
    private static ProfilerEvent[] SharedTextureEvents =>
    [
        Texture(12, ulong.MaxValue),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Update(0x5000, ulong.MaxValue),
        Binding(0x6000, 0x7000, 0x5000),
        Surface(0x5010),
        Update(0x5010, ulong.MaxValue),
        Binding(0x6010, 0x7010, 0x5010),
        Binding(0x6000, 0x7000, 0),
        Binding(0x6000, 0x7020, 0x5010),
        Binding(0x6010, 0x7010, 0x5000, role: 1),
        Binding(0x6010, 0, 0),
        Event("PeerAssociated", new("ElementId", 0x7000UL), new("PeerHandle", ulong.MaxValue)),
        Event("CompPeerLinked", new("UIElementId", 0x7000UL), new("CompNodeId", 0x8000UL),
            new("ParentCompNodeId", 0UL), new("UIElementPeerHandle", ulong.MaxValue)),
        Event("CompNodeChildInserted", new("ParentCompNodeId", 0x8000UL), new("ChildCompNodeId", 0x8010UL)),
        Event("WucVisualRootSet", new("VisualId", 0x6000UL), new("TargetId", 0x9000UL)),
        Event("WucVisualChildInserted", new("ParentVisualId", 0x6000UL), new("ChildVisualId", 0x6010UL)),
        Event("WucVisualChildRemoved", new("ParentVisualId", 0x6000UL), new("ChildVisualId", 0x6010UL)),
        Event("VisualSurfaceChanged", new("VisualId", 0x6020UL), new("SurfaceId", 0x5000UL), new("Role", 0u))
    ];

    private static void SharedTexture() => WithRecording(SharedTextureEvents, path =>
    {
        var surfaces = Read(path, GpuView.ElementSurfaces);
        Expect(!surfaces.TemporaryViews, "A new recording has the GPU views.");
        Equal("6,9,11,12,20", Column(surfaces, "BindingSeq"), "ElementSurfaces bindings");
        Equal("10,13,null,13,null", Column(surfaces, "EndSeq"), "ElementSurfaces ends");
        Equal("SurfaceCleared,ElementUnlinked,null,ElementUnlinked,null", Column(surfaces, "EndReason"), "ElementSurfaces end reasons");
        Equal("Reported,Reported,Reported,Reported,NotRecorded", Column(surfaces, "ElementState"), "ElementSurfaces element states");
        Equal($"{H(0x7000)},{H(0x7010)},{H(0x7020)},{H(0x7010)},null", Column(surfaces, "ElementId"), "ElementSurfaces elements");
        Equal("Brush,Brush,Brush,Mask,Brush", Column(surfaces, "Role"), "ElementSurfaces roles");
        Equal("4,7,7,4,4", Column(surfaces, "SurfaceInitSeq"), "ElementSurfaces surface generations");
        Equal($"{H(0x5100)},{H(0x5110)},{H(0x5110)},{H(0x5100)},{H(0x5100)}", Column(surfaces, "NativeSurfaceId"),
            "ElementSurfaces native surfaces");
        Equal($"{H(0x6000)},{H(0x6010)},{H(0x6000)},{H(0x6010)},{H(0x6020)}", Column(surfaces, "VisualId"), "ElementSurfaces visuals");
        Equal(Repeat("null", 5), Column(surfaces, "PeerHandle"), "Peers known only after every element binding started");
        Equal(Repeat("null", 5), Column(surfaces, "CompNodeId"), "CompNodes known only after every element binding started");
        Equal("null", Format(Row(surfaces, 4, "ElementObjectId")), "The object of a binding that names no element");

        var textures = Read(path, GpuView.ElementTextures);
        Equal("6,12,20,9,11", Column(textures, "BindingSeq"), "ElementTextures bindings");
        Equal("5,5,5,8,8", Column(textures, "ObservationSeq"), "ElementTextures updates");
        Equal(Repeat("BeforeBinding", 5), Column(textures, "ObservationTiming"), "ElementTextures timings");
        Equal(Repeat(MaxHandle, 5), Column(textures, "TextureHandle"), "ElementTextures texture handles");
        Equal(Repeat("ObservedLifetime", 5), Column(textures, "TextureResolution"), "ElementTextures resolutions");
        Equal(Repeat("4096", 5), Column(textures, "AllocationBytes"), "ElementTextures allocation sizes");
        var textureId = (long)Row(textures, 0, "TextureGraphicsObjectId")!;
        Equal(Repeat(Format(textureId), 5), Column(textures, "TextureGraphicsObjectId"), "ElementTextures texture lifetimes");
        Expect(textures.Rows.All(row => row[Index(textures, "AdapterAllocationId")] is long),
            "Every element texture reaches the texture's adapter allocation.");

        var shared = Read(path, GpuView.TextureElements);
        Equal(1L, shared.Total, "Textures");
        Equal("3", Column(shared, "ElementCount"), "Elements sharing the texture");
        Equal("2", Column(shared, "SurfaceCount"), "Surfaces showing the texture");
        Equal("5", Column(shared, "BindingCount"), "Bindings showing the texture");
        Equal("2", Column(shared, "ObservationCount"), "Updates showing the texture");
        Equal("1", Column(shared, "AllocationCount"), "The texture's adapter allocations");
        Equal("4096", Column(shared, "AllocationBytes"), "The texture's allocation size, counted once");
        var elements = (JsonElement)Row(shared, 0, "Elements")!;
        Equal(3, elements.GetArrayLength(), "Elements listed with the texture");
        var both = elements.EnumerateArray().Single(item => item.GetProperty("ElementId").GetString() == H(0x7010));
        Equal(2L, both.GetProperty("Bindings").GetInt64(), "Element 0x7010's bindings to the texture");
        var roles = both.GetProperty("Roles").GetString()!;
        Expect(roles.Contains("Brush", StringComparison.Ordinal) && roles.Contains("Mask", StringComparison.Ordinal),
            $"Element 0x7010 shows the texture as a brush and a mask; its roles were {roles}.");

        var element = Read(path, GpuView.ElementSurfaces, new(ElementAddress: 0x7010));
        Equal("9,12", Column(element, "BindingSeq"), "Element 0x7010's surfaces");
        var objectId = (long)Row(element, 0, "ElementObjectId")!;
        Equal(2L, Read(path, GpuView.ElementSurfaces, new(ElementObjectId: objectId)).Total, "Element 0x7010's surfaces by object");
        Equal("6,12,20", Column(Read(path, GpuView.ElementTextures, new(SurfaceAddress: 0x5000)), "BindingSeq"),
            "Surface 0x5000's element textures");
        Equal(5L, Read(path, GpuView.ElementTextures, new(TextureAddress: -1)).Total, "The texture's element textures by handle");
        Equal(5L, Read(path, GpuView.ElementTextures, new(TextureGraphicsObjectId: textureId)).Total,
            "The texture's element textures by lifetime");
        Equal("12", Column(Read(path, GpuView.ElementTextures, new(ElementAddress: 0x7010, SurfaceAddress: 0x5000)), "BindingSeq"),
            "Element 0x7010's textures through surface 0x5000");
        Equal(1L, Read(path, GpuView.TextureElements, new(ElementAddress: 0x7010)).Total, "Textures element 0x7010 shares");
        Equal(0L, Read(path, GpuView.TextureElements, new(ElementAddress: 0x1)).Total, "Textures an unknown element shares");
        Equal(1L, Read(path, GpuView.TextureElements, new(ElementObjectId: objectId)).Total, "Textures element 0x7010 shares, by object");
        Equal(1L, Read(path, GpuView.TextureElements, new(ElementAddress: 0x7010, ElementObjectId: objectId)).Total,
            "Textures element 0x7010 shares, by address and object");
        foreach (var view in Enum.GetValues<GpuView>())
        {
            Equal(0L, Read(path, view, new(ElementAddress: 0x7000, ElementObjectId: objectId)).Total,
                $"{view} rows of element 0x7000's address and element 0x7010's object");
        }

        var last = Read(path, GpuView.ElementTextures, offset: 4, count: 2);
        Equal("11", Column(last, "BindingSeq"), "The last page");
        Equal(5L, last.Total, "The last page's total");
        var beyond = Read(path, GpuView.ElementTextures, offset: 10);
        Equal(0, beyond.Rows.Count, "Rows past the end");
        Equal(5L, beyond.Total, "The total past the end");
        Equal("6,12", Column(Read(path, GpuView.ElementTextures, count: 2), "BindingSeq"), "The first page");

        ExpectThrows<ArgumentOutOfRangeException>(() => Read(path, (GpuView)7), "An undefined view");
        ExpectThrows<ArgumentOutOfRangeException>(() => Read(path, GpuView.ElementTextures, offset: -1), "A negative offset");
        ExpectThrows<ArgumentOutOfRangeException>(() => Read(path, GpuView.ElementTextures, count: -1), "A negative count");
        ExpectThrows<ArgumentException>(() => Read(path, GpuView.TextureElements, new(SurfaceAddress: 0x5000)),
            "A surface filter on TextureElements");
        ExpectThrows<ArgumentException>(() => Read(path, GpuView.ElementSurfaces, new(TextureAddress: 0x1000)),
            "A texture filter on ElementSurfaces");
        ExpectThrows<ArgumentException>(() => Read(path, GpuView.ElementSurfaces, new(TextureGraphicsObjectId: textureId)),
            "A texture lifetime filter on ElementSurfaces");
        ExpectThrows<FileNotFoundException>(() => Read(Path.Combine(Path.GetDirectoryName(path)!, "missing.sqlite"),
            GpuView.ElementTextures), "A missing file");
        ExpectThrows<OperationCanceledException>(() => SessionFile.ReadGpu(path, GpuView.ElementTextures, null, 0, 0,
            new CancellationToken(canceled: true)), "A cancelled read");

        // Any SQLite reader sees the views, without the profiler.
        Equal("5", Query(path, "SELECT COUNT(*) FROM ElementSurfaces"), "ElementSurfaces rows in SQL");
        Equal("5", Query(path, "SELECT COUNT(*) FROM ElementTextures"), "ElementTextures rows in SQL");
        Equal("1", Query(path, "SELECT COUNT(*) FROM TextureElements"), "TextureElements rows in SQL");
        Equal("3", Query(path, "SELECT COUNT(*) FROM TextureElements t, json_each(t.Elements)"), "Elements listed in SQL");
        Equal("3", Query(path, "SELECT COUNT(*) FROM QueryCatalog WHERE Name IN ('ElementSurfaces', 'ElementTextures', 'TextureElements')"),
            "The GPU views in the query catalog");
        Equal(MaxHandle, Query(path, $"SELECT Handle FROM GraphicsObjects WHERE GraphicsObjectId = {textureId}"),
            "The texture lifetime's handle");
    });

    // The peer and CompNode a binding shows are the element's latest at its start: an unlink leaves no CompNode.
    private static void PeerAndCompNode() => WithRecording(
    [
        Event("PeerAssociated", new("ElementId", 0x7000UL), new("PeerHandle", ulong.MaxValue)),
        Event("CompPeerLinked", new("UIElementId", 0x7000UL), new("CompNodeId", 0x8000UL),
            new("ParentCompNodeId", 0UL), new("UIElementPeerHandle", ulong.MaxValue)),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Event("CompPeerUnlinked", new("UIElementId", 0x7000UL), new("CompNodeId", 0x8000UL)),
        Surface(0x5010),
        Binding(0x6000, 0x7000, 0x5010)
    ], path =>
    {
        var rows = Read(path, GpuView.ElementSurfaces);
        Equal("4,7", Column(rows, "BindingSeq"), "Bindings");
        Equal($"{MaxHandle},{MaxHandle}", Column(rows, "PeerHandle"), "Peers, with all 64 bits");
        Equal("2,2", Column(rows, "PeerSeq"), "The events giving the peers");
        Equal($"{H(0x8000)},null", Column(rows, "CompNodeId"), "CompNodes");
        Equal("2,5", Column(rows, "CompNodeSeq"), "The events giving the CompNodes");
        Equal("7,null", Column(rows, "EndSeq"), "Ends");
        Equal("SurfaceChanged,null", Column(rows, "EndReason"), "End reasons");
        Equal($"{H(0x5100)},{H(0x5110)}", Column(rows, "NativeSurfaceId"), "Native surfaces");
    });

    // A peer or comp node report (CompPeerLinked is both) of an element, at its effective QPC.
    private sealed record Mark(int Seq, long Qpc, ulong Element, ulong? Peer, ulong? CompNode, bool IsComp);

    // Over many bindings of two elements, each binding's peer and comp node are its element's latest reports before its
    // start by QPC, then Seq: including a report that arrives after the binding but happened before it, ties at the
    // binding's QPC on either side, unlinks, and a ChildAdded (its child's report, not its parent's).
    private static void LatestPeerAndCompNode()
    {
        List<ProfilerEvent> events = [Surface(0x5000), Surface(0x5010)];
        List<Mark> marks = [];
        List<(int Seq, long Qpc, ulong Element)> bindings = [];
        int Add(ProfilerEvent profilerEvent)
        {
            events.Add(profilerEvent);
            return events.Count;
        }

        long QpcOf(int seq) => events[seq - 1].TimestampQpc != 0 ? events[seq - 1].TimestampQpc : seq * 1000L;
        void AddMark(ProfilerEvent profilerEvent, ulong element, ulong? peer, ulong? compNode, bool isComp)
        {
            var seq = Add(profilerEvent);
            marks.Add(new(seq, QpcOf(seq), element, peer, compNode, isComp));
        }

        static ProfilerEvent Associate(ulong element, ulong peer) =>
            Event("PeerAssociated", new("ElementId", element), new("PeerHandle", peer));
        static ProfilerEvent Link(ulong element, ulong compNode, ulong peer) =>
            Event("CompPeerLinked", new("UIElementId", element), new("CompNodeId", compNode),
                new("ParentCompNodeId", 0UL), new("UIElementPeerHandle", peer));

        for (var i = 0; i < 48; i++)
        {
            var (peer, compNode) = (0x9000UL + (ulong)i, 0x8000UL + (ulong)i);
            var bound = Add(Binding(0x6000, 0x7000, i % 2 == 0 ? 0x5000UL : 0x5010UL));
            bindings.Add((bound, QpcOf(bound), 0x7000));
            var other = Add(Binding(0x6010, 0x7010, i % 2 == 0 ? 0x5010UL : 0x5000UL));
            bindings.Add((other, QpcOf(other), 0x7010));
            if (i % 4 == 1)
            {
                AddMark(Associate(0x7010, peer + 0x100), 0x7010, peer + 0x100, null, false);
            }

            switch (i % 6)
            {
                case 0:
                    AddMark(Associate(0x7000, peer), 0x7000, peer, null, false);
                    break;
                case 1:
                    AddMark(Link(0x7000, compNode, peer), 0x7000, peer, compNode, true);
                    break;
                case 2:
                    AddMark(Associate(0x7000, peer) with { TimestampQpc = QpcOf(bound) - 500 }, 0x7000, peer, null, false);
                    break;
                case 3:
                    AddMark(Event("CompPeerUnlinked", new("UIElementId", 0x7000UL), new("CompNodeId", compNode)),
                        0x7000, null, null, true);
                    break;
                case 4:
                    // At the QPC of the next event, the next binding.
                    AddMark(Event("ChildAdded", new("ParentId", 0x7010UL), new("ChildId", 0x7000UL), new("ChildPeerHandle", peer))
                        with { TimestampQpc = (events.Count + 2) * 1000L }, 0x7000, peer, null, false);
                    break;
                default:
                    AddMark(Link(0x7000, compNode, peer) with { TimestampQpc = QpcOf(bound) }, 0x7000, peer, compNode, true);
                    break;
            }
        }

        Mark? Latest(int seq, long qpc, ulong element, Func<Mark, bool> kind) => marks
            .Where(m => m.Element == element && kind(m) && (m.Qpc < qpc || m.Qpc == qpc && m.Seq < seq))
            .OrderBy(m => m.Qpc).ThenBy(m => m.Seq).LastOrDefault();
        var expected = bindings.OrderBy(b => b.Qpc).ThenBy(b => b.Seq).Select(b => (b.Seq,
            Peer: Latest(b.Seq, b.Qpc, b.Element, m => m.Peer is not null), Comp: Latest(b.Seq, b.Qpc, b.Element, m => m.IsComp)))
            .ToList();
        string Expected(Func<(int Seq, Mark? Peer, Mark? Comp), object?> value) => string.Join(",", expected.Select(b => Format(value(b))));
        WithRecording([.. events], path =>
        {
            var rows = Read(path, GpuView.ElementSurfaces);
            Equal(Expected(b => b.Seq), Column(rows, "BindingSeq"), "Bindings");
            Equal(Expected(b => b.Peer?.Seq), Column(rows, "PeerSeq"), "The reports giving the peers");
            Equal(Expected(b => b.Peer?.Peer is { } peer ? H(peer) : null), Column(rows, "PeerHandle"), "Peers");
            Equal(Expected(b => b.Comp?.Seq), Column(rows, "CompNodeSeq"), "The reports giving the comp nodes");
            Equal(Expected(b => b.Comp?.CompNode is { } node ? H(node) : null), Column(rows, "CompNodeId"), "Comp nodes");
        });
    }

    // Two lifetimes at the texture's address make its identity ambiguous, rather than picking one.
    private static void UncertainTextureIdentity() => WithRecording(
    [
        Texture(14, 0x1000),
        Texture(8, 0x1000),
        Surface(0x5000),
        Update(0x5000, 0x1000),
        Binding(0x6000, 0x7000, 0x5000)
    ], path =>
    {
        var rows = Read(path, GpuView.ElementTextures);
        Equal("AmbiguousLifetime", Column(rows, "TextureResolution"), "The resolution of a texture with two lifetimes");
        Equal("null", Column(rows, "TextureGraphicsObjectId"), "The lifetime of an ambiguous texture");
        Equal("null", Column(rows, "AllocationBytes"), "The allocation of an ambiguous texture");
        Equal("BeforeBinding", Column(rows, "ObservationTiming"), "The update's timing");
    });

    private static void ClockOrdering()
    {
        // Updates follow QPC order rather than arrival, and bindings at one QPC are bounded by Seq.
        WithRecording(
        [
            Surface(0x5000),
            Update(0x5000, 0x1000),
            Binding(0x6000, 0x7000, 0x5000) with { TimestampQpc = 5000 },
            Update(0x5000, 0x1000) with { TimestampQpc = 3000 },
            Binding(0x6000, 0x7000, 0) with { TimestampQpc = 5000 },
            Binding(0x6000, 0x7010, 0x5000) with { TimestampQpc = 5000 },
            Update(0x5000, 0x1000) with { TimestampQpc = 5000 },
            Binding(0x6000, 0x7010, 0) with { TimestampQpc = 5000 }
        ], path =>
        {
            var surfaces = Read(path, GpuView.ElementSurfaces);
            Equal("3,6", Column(surfaces, "BindingSeq"), "Bindings at one QPC");
            Equal("5,8", Column(surfaces, "EndSeq"), "Ends at one QPC");
            Equal("SurfaceCleared,SurfaceCleared", Column(surfaces, "EndReason"), "End reasons at one QPC");
            var textures = Read(path, GpuView.ElementTextures);
            Equal("3,6,6", Column(textures, "BindingSeq"), "Bindings with updates");
            Equal("4,4,7", Column(textures, "ObservationSeq"), "The updates, by QPC");
            Equal("BeforeBinding,BeforeBinding,DuringBinding", Column(textures, "ObservationTiming"), "The updates' timings");
        });

        // An update at the QPC of the texture's Stop is still in its lifetime.
        WithRecording(
        [
            Texture(12, 0x1000),
            Surface(0x5000),
            Binding(0x6000, 0x7000, 0x5000),
            Update(0x5000, 0x1000),
            Texture(13, 0x1000) with { TimestampQpc = 4000 }
        ], path =>
        {
            var rows = Read(path, GpuView.ElementTextures);
            Equal("ObservedLifetime", Column(rows, "TextureResolution"), "An update at its texture's Stop");
            Equal("DuringBinding", Column(rows, "ObservationTiming"), "An update while the binding lasts");
        });

        // An unknown role and an uninitialized surface are reported as they are, not rejected.
        WithRecording([Binding(0x6000, 0x7000, 0x5000, role: 42)], path =>
        {
            var rows = Read(path, GpuView.ElementSurfaces);
            Equal("42", Column(rows, "Role"), "An unknown role");
            Equal("null", Column(rows, "SurfaceInitSeq"), "A surface never initialized");
            Equal("0", Column(rows, "SurfaceInitAfterBinding"), "A surface never initialized");
            Equal(0L, Read(path, GpuView.ElementTextures).Total, "Textures of a surface never updated");
        });
    }

    // A surface or texture address used again is a new surface generation or texture lifetime, and a binding never
    // takes an update of an earlier generation.
    private static void ReusedSurfaceAndTexture() => WithRecording(
    [
        Texture(12, 0x1000),
        Surface(0x5000),
        Update(0x5000, 0x1000),
        Binding(0x6000, 0x7000, 0x5000),
        Texture(13, 0x1000),
        Texture(12, 0x1000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Update(0x5000, 0x1000),
        Binding(0x6000, 0x7000, 0),
        Surface(0x5010),
        Update(0x5010, 0x1234),
        Binding(0x6010, 0x7010, 0x5010)
    ], path =>
    {
        var surfaces = Read(path, GpuView.ElementSurfaces);
        Equal("4,8,13", Column(surfaces, "BindingSeq"), "Bindings");
        Equal("2,7,11", Column(surfaces, "SurfaceInitSeq"), "Surface generations");
        Equal("7,10,null", Column(surfaces, "EndSeq"), "Ends");
        Equal("SurfaceReused,SurfaceCleared,null", Column(surfaces, "EndReason"), "End reasons");

        var textures = Read(path, GpuView.ElementTextures);
        Equal("4,8,13", Column(textures, "BindingSeq"), "Bindings with updates");
        Equal("3,9,12", Column(textures, "ObservationSeq"), "Updates of each generation");
        Equal("BeforeBinding,DuringBinding,BeforeBinding", Column(textures, "ObservationTiming"), "Update timings");
        Equal("ObservedLifetime,ObservedLifetime,AddressOnly", Column(textures, "TextureResolution"), "Texture resolutions");
        var first = Row(textures, 0, "TextureGraphicsObjectId");
        var second = Row(textures, 1, "TextureGraphicsObjectId");
        Expect(first is long && second is long && !first.Equals(second),
            $"A reused texture address has two lifetimes; they were {Format(first)} and {Format(second)}.");
        Equal("null,null,null", Column(textures, "AllocationBytes"), "Allocations of textures without any");

        var shared = Read(path, GpuView.TextureElements);
        Equal(3L, shared.Total, "Textures");
        Equal("AddressOnly,ObservedLifetime,ObservedLifetime", Column(shared, "TextureResolution"), "Texture resolutions");
    });

    // A surface first initialized after a binding names it, before anything drew it.
    private static ProfilerEvent[] LateSurfaceInitEvents =>
    [
        Binding(0x6000, 0x7000, 0x5000),
        Surface(0x5000),
        Update(0x5000, 0x1000),
        Binding(0x6000, 0x7000, 0x5000)
    ];

    // With the process's whole history, that is the binding's surface initialized late, not a reuse.
    private static void LateSurfaceInit() =>
        WithRecording(LateSurfaceInitEvents, path => ExpectLateInit(path, "A recording from the process's start"));

    // Without it, the init can be a new surface reusing the pointer of one the recording never saw initialized, so it
    // ends the binding like any other and whether it was late is unknown. A surface never initialized wasn't late.
    private static void UncertainLateSurfaceInit()
    {
        WithRecording(LateSurfaceInitEvents, path => ExpectUncertainInit(path, "A recording connected to a running process"),
            SessionCoverage.Connection);
        WithRecording([Binding(0x6000, 0x7000, 0x5000)], path => Equal("0",
            Column(Read(path, GpuView.ElementSurfaces), "SurfaceInitAfterBinding"),
            "A surface never initialized, in a recording connected to a running process"), SessionCoverage.Connection);
        WithRecording(LateSurfaceInitEvents, path =>
        {
            (string Change, string What)[] incomplete =
            [
                ("CompleteFromSeq = 2", "A trimmed recording"),
                ("CompleteFromSeq = NULL, LostByEtw = 3", "A recording that lost events"),
                ("LostByEtw = 0, DroppedByProfiler = 3", "A recording that dropped events"),
                ("DroppedByProfiler = 0, Coverage = 'Trace'", "A recorded trace without the process's start"),
            ];
            foreach (var (change, what) in incomplete)
            {
                Execute(path, $"UPDATE SessionInfo SET {change}");
                ExpectUncertainInit(path, what);
            }

            Execute(path, "UPDATE SessionInfo SET ProcessStartQpc = 500");
            ExpectLateInit(path, "A recorded trace with the process's start");
        });
    }

    private static void ExpectLateInit(string path, string what)
    {
        var surfaces = Read(path, GpuView.ElementSurfaces);
        Equal("1", Column(surfaces, "BindingSeq"), $"{what}: bindings");
        Equal("1", Column(surfaces, "SurfaceInitAfterBinding"), $"{what}: a surface initialized after its binding");
        Equal("2", Column(surfaces, "SurfaceInitSeq"), $"{what}: the surface's generation");
        Equal("null", Column(surfaces, "EndSeq"), $"{what}: the binding's end");
        var textures = Read(path, GpuView.ElementTextures);
        Equal("3", Column(textures, "ObservationSeq"), $"{what}: the update");
        Equal("DuringBinding", Column(textures, "ObservationTiming"), $"{what}: the update's timing");
    }

    private static void ExpectUncertainInit(string path, string what)
    {
        var surfaces = Read(path, GpuView.ElementSurfaces);
        Equal("1,4", Column(surfaces, "BindingSeq"), $"{what}: bindings");
        Equal("null,0", Column(surfaces, "SurfaceInitAfterBinding"), $"{what}: whether each surface was initialized late");
        Equal("null,2", Column(surfaces, "SurfaceInitSeq"), $"{what}: the surfaces' generations");
        Equal("2,null", Column(surfaces, "EndSeq"), $"{what}: the bindings' ends");
        Equal("SurfaceReused,null", Column(surfaces, "EndReason"), $"{what}: the bindings' end reasons");
        var textures = Read(path, GpuView.ElementTextures);
        Equal("4", Column(textures, "BindingSeq"), $"{what}: the binding with the update");
        Equal("3", Column(textures, "ObservationSeq"), $"{what}: the update");
        Equal("BeforeBinding", Column(textures, "ObservationTiming"), $"{what}: the update's timing");
    }

    // Allocations are resolved at the update's QPC, not in arrival order: the device allocation's Start arrives before
    // the first update but happens after it, and the adapter allocation's arrives first but happens after the second.
    private static void ReorderedAllocationStarts() => WithRecording(
    [
        Texture(12, 0x1000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Allocation(33, 0x3000) with { TimestampQpc = 8000 },
        Allocation(36, 0x4000) with { TimestampQpc = 6000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 5000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 9000 }
    ], path =>
    {
        var (device, adapter) = Allocations(path);
        var rows = Read(path, GpuView.ElementTextures);
        Equal("6,7,8", Column(rows, "ObservationSeq"), "The updates");
        Equal($"null,{device},{device}", Column(rows, "DeviceAllocationId"), "Device allocations, from their Start's QPC");
        Equal($"null,null,{adapter}", Column(rows, "AdapterAllocationId"), "Adapter allocations, from their Start's QPC");
        Equal("null,null,4096", Column(rows, "AllocationBytes"), "Allocation sizes, from their Starts' QPCs");
    });

    // Allocations whose Stops arrive before an update that happened earlier are still the update's.
    private static void ReorderedAllocationStops() => WithRecording(
    [
        Texture(12, 0x1000),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Allocation(37, 0x4000) with { TimestampQpc = 9000 },
        Allocation(34, 0x3000) with { TimestampQpc = 9000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 10000 }
    ], path =>
    {
        var (device, adapter) = Allocations(path);
        var rows = Read(path, GpuView.ElementTextures);
        Equal("8,9", Column(rows, "ObservationSeq"), "The updates");
        Equal($"{device},null", Column(rows, "DeviceAllocationId"), "Device allocations, until their Stop's QPC");
        Equal($"{adapter},null", Column(rows, "AdapterAllocationId"), "Adapter allocations, until their Stop's QPC");
        Equal("4096,null", Column(rows, "AllocationBytes"), "Allocation sizes, until their Stops' QPCs");
    });

    // Another resource with the texture's kernel handle, whose Start arrives after the texture's Stop but happens before
    // it, makes the allocation ambiguous while both are alive, rather than choosing one.
    private static void AmbiguousAllocation() => WithRecording(
    [
        Texture(12, 0x1000),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Texture(13, 0x1000) with { TimestampQpc = 9000 },
        Texture(12, 0x1100) with { TimestampQpc = 6000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 5500 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 }
    ], path =>
    {
        var (device, _) = Allocations(path);
        var rows = Read(path, GpuView.ElementTextures);
        Equal("8,9", Column(rows, "ObservationSeq"), "The updates");
        Equal("ObservedLifetime,ObservedLifetime", Column(rows, "TextureResolution"), "The texture at both updates");
        Equal($"{device},null", Column(rows, "DeviceAllocationId"), "The device allocation, until another resource claims it");
        Equal("4096,null", Column(rows, "AllocationBytes"), "The allocation size, until another resource claims it");
    });

    // Another resource with the texture's kernel handle claims it while alive even if it never links to the device
    // allocation: its Stop arrives before its Start, so the index never saw it alive.
    private static void UnlinkedCompetingResource() => WithRecording(
    [
        Texture(12, 0x1000),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Texture(13, 0x1100) with { TimestampQpc = 9000 },
        Texture(12, 0x1100) with { TimestampQpc = 6000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 5500 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 }
    ], path =>
    {
        Equal("0", Query(path, $"""
            SELECT COUNT(*) FROM GraphicsLinks l JOIN GraphicsObjects g ON g.GraphicsObjectId = l.SourceId
            WHERE g.Handle = '{H(0x1100)}'
            """), "Links from the competing resource");
        var (device, _) = Allocations(path);
        var rows = Read(path, GpuView.ElementTextures);
        Equal("8,9", Column(rows, "ObservationSeq"), "The updates");
        Equal($"{device},null", Column(rows, "DeviceAllocationId"), "The device allocation, until another resource claims it");
        Equal("4096,null", Column(rows, "AllocationBytes"), "The allocation size, until another resource claims it");
    });

    // A live buffer whose Start was trimmed, so its kernel handle is unknown, could claim the texture's: allocations
    // wait for its Stop, or for a rundown that gives its handle.
    private static void TrimmedCompetingResource()
    {
        foreach (var rundown in new[] { false, true })
        {
            var events = new List<ProfilerEvent> { With(Texture(6, 0x20), ("hKMResource", 0x2600UL)) };
            events.AddRange(Enumerable.Range(0, 6000).Select(_ =>
                new ProfilerEvent(0, 0, 1, 7, XamlProvider.Xaml, false, "Filler", 0, [new("Value", new string('x', 256))])));
            events.AddRange([Texture(12, 0x1000), Allocation(33, 0x3000), Allocation(36, 0x4000), Surface(0x5000),
                Binding(0x6000, 0x7000, 0x5000)]);
            if (rundown)
            {
                events.Add(With(Texture(8, 0x20), ("hKMResource", 0UL)));
            }

            events.AddRange([Update(0x5000, 0x1000), Texture(7, 0x20), Update(0x5000, 0x1000)]);
            WithRecording([.. events], path =>
            {
                Equal("1", Query(path, """
                    SELECT COUNT(*) FROM GraphicsObjects g WHERE g.Kind = 'Buffer' AND g.Trimmed
                        AND NOT EXISTS (SELECT 1 FROM GraphicsObjectEvents e
                            WHERE e.GraphicsObjectId = g.GraphicsObjectId AND e.Role = 'Start')
                    """), "Buffers whose Start was trimmed");
                var (device, _) = Allocations(path);
                var rows = Read(path, GpuView.ElementTextures);
                var what = rundown ? "after a rundown gives the buffer's handle" : "until the buffer's Stop";
                Equal(rundown ? $"{device},{device}" : $"null,{device}", Column(rows, "DeviceAllocationId"),
                    $"The device allocation, {what}");
                Equal(rundown ? "4096,4096" : "null,4096", Column(rows, "AllocationBytes"), $"The allocation size, {what}");
            }, limitBytes: 1024 * 1024);
        }
    }

    // The texture's later kernel handle arrives before an update that happened earlier, and the index links the texture
    // to a device allocation with that handle; the update keeps the allocation with the handle it had then.
    private static void ReorderedKernelResource() => WithRecording(
    [
        Texture(12, 0x1000),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        With(Texture(14, 0x1000), ("hKMResource", 0x2600UL)) with { TimestampQpc = 9000 },
        With(Allocation(33, 0x3100), ("hVidMmGlobalAlloc", 0x3100UL), ("allocSize", 8192UL)) with { TimestampQpc = 6000 },
        With(Allocation(36, 0x4100), ("hVidMmGlobalAlloc", 0x3100UL), ("hThunkResource", 0x2600UL)) with { TimestampQpc = 6500 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 }
    ], path =>
    {
        var later = ObjectId(path, "DeviceAllocation", 0x4100);
        Equal("1", Query(path, $"SELECT COUNT(*) FROM GraphicsLinks WHERE TargetId = {later} AND Kind = 'ResourceAllocation'"),
            "Links to the later device allocation");
        var rows = Read(path, GpuView.ElementTextures);
        Equal(ObjectId(path, "DeviceAllocation", 0x4000), Column(rows, "DeviceAllocationId"),
            "The device allocation with the texture's kernel handle at the update");
        Equal(ObjectId(path, "AdapterAllocation", 0x3000), Column(rows, "AdapterAllocationId"), "Its adapter allocation");
        Equal("4096", Column(rows, "AllocationBytes"), "Its size");
    });

    // A rundown that happened earlier changes the device allocation's hThunkResource but arrives after a later one, so
    // the index keeps its link to the texture; the update between the two drops the device allocation, whose
    // hThunkResource then wasn't the texture's kernel handle.
    private static void ReorderedThunkResource() => WithRecording(
    [
        Texture(12, 0x1000),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Allocation(38, 0x4000) with { TimestampQpc = 9000 },
        With(Allocation(38, 0x4000), ("hThunkResource", 0x2700UL)) with { TimestampQpc = 6000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 }
    ], path =>
    {
        Equal("1", Query(path, "SELECT COUNT(*) FROM GraphicsLinks WHERE Kind = 'ResourceAllocation' AND EndSeq IS NULL"),
            "The open link to the device allocation");
        var rows = Read(path, GpuView.ElementTextures);
        Equal("ObservedLifetime", Column(rows, "TextureResolution"), "The texture at the update");
        Equal("null", Column(rows, "DeviceAllocationId"), "No device allocation with the texture's kernel handle then");
        Equal("null", Column(rows, "AllocationBytes"), "No size");
    });

    // The device allocation's later global allocation arrives before an update that happened earlier, and the index
    // links it to a second adapter allocation; the update keeps the adapter allocation it had then.
    private static void ReorderedGlobalAllocation() => WithRecording(
    [
        Texture(12, 0x1000),
        Allocation(33, 0x3000),
        Allocation(36, 0x4000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        With(Allocation(38, 0x4000), ("hVidMmGlobalAlloc", 0x3100UL)) with { TimestampQpc = 9000 },
        With(Allocation(33, 0x3100), ("hVidMmGlobalAlloc", 0x3100UL), ("allocSize", 8192UL)) with { TimestampQpc = 6000 },
        Update(0x5000, 0x1000) with { TimestampQpc = 7000 }
    ], path =>
    {
        var later = ObjectId(path, "AdapterAllocation", 0x3100);
        Equal("1", Query(path, $"SELECT COUNT(*) FROM GraphicsLinks WHERE TargetId = {later} AND Kind = 'AllocationGlobal'"),
            "Links to the later adapter allocation");
        var rows = Read(path, GpuView.ElementTextures);
        Equal(ObjectId(path, "DeviceAllocation", 0x4000), Column(rows, "DeviceAllocationId"), "The device allocation");
        Equal(ObjectId(path, "AdapterAllocation", 0x3000), Column(rows, "AdapterAllocationId"),
            "The adapter allocation with the device allocation's global handle at the update");
        Equal("4096", Column(rows, "AllocationBytes"), "Its size");
    });

    // AllocationBytes is the adapter allocation's size at each update, from its latest Start or rundown then, also with
    // a signed kernel handle, an unsigned global handle above long.MaxValue and a zero size. A negative size is skipped
    // and one above long.MaxValue is capped. TextureElements adds each adapter allocation once, at the largest size an
    // update saw.
    private static void AllocationSizeAtUpdate()
    {
        const ulong global = ulong.MaxValue - 9;
        const string capped = "9223372036854775807";
        (ProfilerEvent[] Events, string Bytes, string Largest)[] cases =
        [
            ([Texture(12, 0x1000), Allocation(33, 0x3000), Allocation(36, 0x4000), With(Allocation(35, 0x3000), ("allocSize", 8192UL))],
                "4096,8192", "8192"),
            ([Texture(12, 0x1000), With(Allocation(33, 0x3000), ("allocSize", null)), Allocation(36, 0x4000),
                With(Allocation(35, 0x3000), ("allocSize", 8192UL))], "null,8192", "8192"),
            ([With(Texture(12, 0x1000), ("hKMResource", -1)), With(Allocation(33, 0x3000), ("hVidMmGlobalAlloc", global)),
                With(Allocation(36, 0x4000), ("hVidMmGlobalAlloc", global), ("hThunkResource", (ulong)uint.MaxValue)),
                With(Allocation(35, 0x3000), ("hVidMmGlobalAlloc", global), ("allocSize", 0UL))], "4096,0", "4096"),
            ([Texture(12, 0x1000), Allocation(33, 0x3000), Allocation(36, 0x4000), With(Allocation(35, 0x3000), ("allocSize", -1L))],
                "4096,4096", "4096"),
            ([Texture(12, 0x1000), Allocation(33, 0x3000), Allocation(36, 0x4000),
                With(Allocation(35, 0x3000), ("allocSize", ulong.MaxValue))], $"4096,{capped}", capped),
        ];
        foreach (var (events, bytes, largest) in cases)
        {
            WithRecording(
            [
                events[0],
                events[1],
                events[2],
                Surface(0x5000),
                Binding(0x6000, 0x7000, 0x5000),
                Update(0x5000, 0x1000),
                events[3],
                Update(0x5000, 0x1000)
            ], path =>
            {
                var (device, adapter) = Allocations(path);
                var rows = Read(path, GpuView.ElementTextures);
                Equal($"{device},{device}", Column(rows, "DeviceAllocationId"), $"The device allocations ({bytes})");
                Equal($"{adapter},{adapter}", Column(rows, "AdapterAllocationId"), $"The adapter allocations ({bytes})");
                Equal(bytes, Column(rows, "AllocationBytes"), "The allocation sizes at the updates");
                var texture = Read(path, GpuView.TextureElements);
                Equal("1", Column(texture, "AllocationCount"), $"The texture's adapter allocations ({bytes})");
                Equal(largest, Column(texture, "AllocationBytes"), $"The texture's allocation size ({bytes})");
            });
        }
    }

    // TextureElements adds a texture's distinct adapter allocations exactly, also above 2^53, caps a total above
    // long.MaxValue instead of failing, also when the high 32 bits' total times 2^32 overflows, and leaves a total of
    // unknown sizes null: the device allocation's rundown moves it to a second adapter allocation between the texture's
    // two updates.
    private static void AllocationTotal()
    {
        const string capped = "9223372036854775807";
        (ulong? First, ulong? Second, string Bytes, string Total)[] cases =
        [
            (4096, 8192, "4096,8192", "12288"),
            ((1UL << 62) + 1, (1UL << 61) + 3, "4611686018427387905,2305843009213693955", "6917529027641081860"),
            ((1UL << 63) - 4097, 4096, "9223372036854771711,4096", capped),
            ((1UL << 63) - 4096, 4096, "9223372036854771712,4096", capped),
            (1UL << 62, 1UL << 62, "4611686018427387904,4611686018427387904", capped),
            (ulong.MaxValue, 4096, $"{capped},4096", capped),
            (null, null, "null,null", "null"),
        ];
        foreach (var (first, second, bytes, total) in cases)
        {
            WithRecording(
            [
                Texture(12, 0x1000),
                With(Allocation(33, 0x3000), ("allocSize", first)),
                Allocation(36, 0x4000),
                Surface(0x5000),
                Binding(0x6000, 0x7000, 0x5000),
                Update(0x5000, 0x1000),
                With(Allocation(33, 0x3100), ("hVidMmGlobalAlloc", 0x3100UL), ("allocSize", second)),
                With(Allocation(38, 0x4000), ("hVidMmGlobalAlloc", 0x3100UL)),
                Update(0x5000, 0x1000)
            ], path =>
            {
                var rows = Read(path, GpuView.ElementTextures);
                Equal($"{ObjectId(path, "AdapterAllocation", 0x3000)},{ObjectId(path, "AdapterAllocation", 0x3100)}",
                    Column(rows, "AdapterAllocationId"), $"The adapter allocations at the updates ({bytes})");
                Equal(bytes, Column(rows, "AllocationBytes"), "The allocation sizes at the updates");
                var texture = Read(path, GpuView.TextureElements);
                Equal("2", Column(texture, "AllocationCount"), $"The texture's adapter allocations ({bytes})");
                Equal(total, Column(texture, "AllocationBytes"), $"The texture's allocation total ({bytes})");
            });
        }
    }

    // TextureElements counts each generation of a reused surface pointer that showed the texture as a surface.
    private static void ReusedSurfaceCount() => WithRecording(
    [
        Texture(12, 0x1000),
        Surface(0x5000),
        Binding(0x6000, 0x7000, 0x5000),
        Update(0x5000, 0x1000),
        Surface(0x5000),
        Binding(0x6010, 0x7010, 0x5000),
        Update(0x5000, 0x1000)
    ], path =>
    {
        var rows = Read(path, GpuView.TextureElements);
        Equal("2", Column(rows, "SurfaceCount"), "The surfaces that showed the texture");
        Equal("2", Column(rows, "ElementCount"), "The elements that showed the texture");
    });

    // A file written before the views (and before EventTypes.Launcher and SessionInfo.ProcessStartQpc) gets them as TEMP
    // views, without changing it.
    private static void OlderFiles() => WithRecording(SharedTextureEvents, path =>
    {
        var views = Enum.GetValues<GpuView>();
        var expected = views.ToDictionary(view => view, view => Dump(Read(path, view)));
        Execute(path, """
            DROP VIEW TextureElements;
            DROP VIEW ElementTextures;
            DROP VIEW ElementSurfaces;
            DROP VIEW LaunchSummary;
            ALTER TABLE EventTypes RENAME COLUMN Launcher TO WasLauncher;
            ALTER TABLE SessionInfo DROP COLUMN ProcessStartQpc;
            """);
        var bytes = File.ReadAllBytes(path);
        foreach (var view in views)
        {
            var rows = Read(path, view);
            Expect(rows.TemporaryViews, $"Reading {view} of an older file creates the views as TEMP views.");
            Equal(expected[view], Dump(rows), $"{view} of an older file");
        }

        Expect(bytes.AsSpan().SequenceEqual(File.ReadAllBytes(path)), "Reading an older file doesn't change it.");

        Execute(path, """
            DROP VIEW GraphicsResourceAllocations;
            DROP TABLE GraphicsLinks;
            """);
        var surfaces = Read(path, GpuView.ElementSurfaces);
        Equal(5L, surfaces.Total, "ElementSurfaces of a file without graphics links");
        ExpectThrows<InvalidDataException>(() => Read(path, GpuView.ElementTextures), "ElementTextures of a file without graphics links");
        ExpectThrows<InvalidDataException>(() => Read(path, GpuView.TextureElements), "TextureElements of a file without graphics links");
    });

    // Cancelling a read interrupts the statement it runs, which does a view's work before its first row, and the count of
    // a page past the last row; a cancel after the last statement still throws rather than return the page. Each read is
    // cancelled as it reports a statement: the session's is its first and the page's its second.
    private static void Cancellation() => WithRecording([.. Enumerable.Range(0, 300).SelectMany(ShownTexture)], path =>
    {
        var none = new GpuFilter(ElementAddress: 0x1);
        foreach (var view in Enum.GetValues<GpuView>())
        {
            var (page, reported) = ReadCancelled(path, view, none, 0, after: 1);
            Expect(page.InnerException is SqliteException { SqliteErrorCode: raw.SQLITE_INTERRUPT },
                $"Cancelling {view} interrupts its page's statement.");
            Equal(1, reported, $"The statements {view} finished before its page's was interrupted");

            var (count, counted) = ReadCancelled(path, view, null, 1_000_000, after: 2);
            Expect(count.InnerException is SqliteException { SqliteErrorCode: raw.SQLITE_INTERRUPT },
                $"Cancelling {view} interrupts its count of a page past the last row.");
            Equal(2, counted, $"The statements {view} finished before its count was interrupted");

            var (last, _) = ReadCancelled(path, view, none, 0, after: 2);
            Expect(last.InnerException is null, $"Cancelling {view} after its last statement throws.");
        }
    });

    private static void Cli() => WithRecording(SharedTextureEvents, path =>
    {
        var json = RunJson("gpu", path, "--json");
        Equal("ElementTextures", json.GetProperty("View").GetString(), "The gpu command's default view");
        Equal(5L, json.GetProperty("Total").GetInt64(), "The gpu command's total");
        Equal(5L, json.GetProperty("Returned").GetInt64(), "The gpu command's rows");
        Equal(JsonValueKind.Null, json.GetProperty("NextOffset").ValueKind, "The gpu command's next offset after the last page");
        Expect(!json.GetProperty("TemporaryViews").GetBoolean(), "A new recording has the GPU views.");
        Expect(json.GetProperty("Notes").EnumerateArray().Any(note => note.GetString()!.Contains("AllocationBytes is", StringComparison.Ordinal)),
            "The gpu command says AllocationBytes is shared.");
        Equal(MaxHandle, json.GetProperty("Rows")[0].GetProperty("TextureHandle").GetString(), "The gpu command's texture handle");

        var shared = RunJson("gpu", path, "--view", "textureelements", "--json");
        Equal(3, shared.GetProperty("Rows")[0].GetProperty("Elements").GetArrayLength(), "The gpu command's elements of a texture");
        Equal(2L, RunJson("gpu", path, "--view", "ElementSurfaces", "--element", "0x7010", "--json").GetProperty("Total").GetInt64(),
            "The gpu command's surfaces of an element");
        Equal(5L, RunJson("gpu", path, "--texture", MaxHandle, "--json").GetProperty("Total").GetInt64(),
            "The gpu command's element textures of a texture");
        var last = RunJson("gpu", path, "--offset", "4", "--count", "2", "--json");
        Equal(1L, last.GetProperty("Returned").GetInt64(), "The gpu command's last page");
        Equal(JsonValueKind.Null, last.GetProperty("NextOffset").ValueKind, "The gpu command's next offset after the last page");
        Equal(2L, RunJson("gpu", path, "--count", "2", "--json").GetProperty("NextOffset").GetInt64(), "The gpu command's next offset");

        var text = new StringWriter();
        Equal(0, CliApplication.Run(["gpu", path], text, new StringWriter(), CancellationToken.None), "The gpu command's exit code");
        Expect(text.ToString().Contains("5 of 5 ElementTextures rows, from offset 0.", StringComparison.Ordinal),
            $"The gpu command ends with a count of the rows; it wrote: {text}");
        Equal(0, CliApplication.Run(["gpu", "--help"], new StringWriter(), new StringWriter(), CancellationToken.None),
            "The gpu command's help");

        string[][] invalid =
        [
            ["--view", "bogus"],
            ["--element", "zz"],
            ["--view", "TextureElements", "--surface", "0x5000"],
            ["--view", "ElementSurfaces", "--texture", "0x1"],
            ["--object", "0"],
            ["--count", "-1"],
        ];
        foreach (var arguments in invalid)
        {
            ExpectExit(2, ["gpu", path, .. arguments]);
        }

        ExpectExit(2, ["gpu", Path.ChangeExtension(path, ".etl")]);
        ExpectExit(3, ["gpu", Path.Combine(Path.GetDirectoryName(path)!, "missing.sqlite")]);
        ExpectExit(4, ["gpu", path], new CancellationToken(canceled: true));
    });

    private static ProfilerEvent Event(string name, params EventField[] fields) =>
        new(0, 0, 1, 7, XamlProvider.XamlProfiler, true, name, 0, fields);

    private static ProfilerEvent Surface(ulong surface) =>
        Event("DCompSurfaceInit", new("SurfaceId", surface), new("NativeSurfaceId", surface + 0x100));

    private static ProfilerEvent Update(ulong surface, ulong texture) =>
        Event("DCompSurfaceTextureObserved", new("SurfaceId", surface), new("ResourceId", texture),
            new("Width", 64u), new("Height", 64u), new("MipLevels", 1u), new("ArraySize", 1u),
            new("Format", 65u), new("SampleCount", 1u), new("OffsetX", 0), new("OffsetY", 0));

    private static ProfilerEvent Binding(ulong visual, ulong element, ulong surface, uint role = 0) =>
        Event("VisualSurfaceChanged", new("VisualId", visual), new("SurfaceId", surface),
            new("Role", role), new("UIElementId", element));

    // Direct3D 11 resource events 3-17 are a kind's Start, Stop and rundown in turn: 12-14 are a texture's.
    private static ProfilerEvent Texture(int id, ulong resource) =>
        new(0, 0, 1, 7, XamlProvider.Direct3D11, false, "Texture2D", 0,
            [new("pID3D11Resource", resource), new("pID3D11Device", 0x2000UL), new("hKMResource", 0x2500UL)], EventId: id);

    // DxgKrnl events 33-35 are adapter allocations and 36-38 device allocations.
    private static ProfilerEvent Allocation(int id, ulong allocation) =>
        new(0, 0, 1, 7, XamlProvider.DxgKrnl, false, "Allocation", 0,
            [new("hVidMmGlobalAlloc", 0x3000UL), new("hVidMmAlloc", allocation), new("pDxgAdapter", 0x3500UL),
                new("hDevice", 0x4500UL), new("hThunkResource", 0x2500UL), new("allocSize", 4096UL)], EventId: id);

    // Sets fields of an event; a null value removes the field.
    private static ProfilerEvent With(ProfilerEvent e, params (string Name, object? Value)[] changes)
    {
        var fields = e.Fields.ToList();
        foreach (var (name, value) in changes)
        {
            var index = fields.FindIndex(field => field.Name == name);
            if (value is null)
            {
                fields.RemoveAt(index);
            }
            else
            {
                fields[index] = new(name, value);
            }
        }

        return e with { Fields = fields };
    }

    // The nth of many textures, each shown by its own element through its own surface.
    private static ProfilerEvent[] ShownTexture(int n)
    {
        var at = (ulong)n << 12;
        return
        [
            With(Texture(12, 0x1000_0000UL + at), ("hKMResource", 0x2000_0000UL + at)),
            Surface(0x5000_0000UL + at),
            Update(0x5000_0000UL + at, 0x1000_0000UL + at),
            Binding(0x6000_0000UL + at, 0x7000_0000UL + at, 0x5000_0000UL + at),
        ];
    }

    private static void WithRecording(ProfilerEvent[] events, Action<string> inspect,
        SessionCoverage coverage = SessionCoverage.ProcessStart, long limitBytes = SessionWriter.DefaultLimitBytes)
    {
        var directory = Directory.CreateTempSubdirectory("WinUIProfiler-Gpu-");
        try
        {
            var path = Path.Combine(directory.FullName, "session.sqlite");
            using (var writer = SessionWriter.Create(path, new(1, "GpuTests", Created, 1000, 1, coverage), limitBytes))
            {
                for (var i = 0; i < events.Length; i++)
                {
                    var qpc = events[i].TimestampQpc != 0 ? events[i].TimestampQpc : (i + 1) * 1000;
                    writer.Process(i + 1, events[i] with { TimestampQpc = qpc, RelativeMilliseconds = qpc });
                }
            }

            inspect(path);
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    }

    private static GpuRows Read(string path, GpuView view, GpuFilter? filter = null, int offset = 0, int count = 0) =>
        SessionFile.ReadGpu(path, view, filter, offset, count);

    // Reads a page of 50 rows, cancelled as the read reports its statement number after, and returns the exception it
    // threw for the cancel and the statements it reported.
    private static (OperationCanceledException Error, int Reported) ReadCancelled(string path, GpuView view,
        GpuFilter? filter, int offset, int after)
    {
        using var cancellation = new CancellationTokenSource();
        var reported = 0;
        using var observer = SessionQueries.Observe(_ =>
        {
            if (++reported == after)
            {
                cancellation.Cancel();
            }
        });
        try
        {
            SessionFile.ReadGpu(path, view, filter, offset, 50, cancellation.Token);
        }
        catch (OperationCanceledException error)
        {
            Expect(error.CancellationToken == cancellation.Token, $"Cancelling {view} throws for the read's token.");
            return (error, reported);
        }

        throw new InvalidOperationException($"Cancelling {view} as it reports statement {after} throws " +
            "OperationCanceledException.");
    }

    private static (string Device, string Adapter) Allocations(string path) =>
        (Query(path, "SELECT GraphicsObjectId FROM GraphicsObjects WHERE Kind = 'DeviceAllocation'"),
            Query(path, "SELECT GraphicsObjectId FROM GraphicsObjects WHERE Kind = 'AdapterAllocation'"));

    private static string ObjectId(string path, string kind, ulong handle) =>
        Query(path, $"SELECT GraphicsObjectId FROM GraphicsObjects WHERE Kind = '{kind}' AND Handle = '{H(handle)}'");

    private static int Index(GpuRows rows, string name)
    {
        for (var index = 0; index < rows.Columns.Count; index++)
        {
            if (rows.Columns[index] == name)
            {
                return index;
            }
        }

        throw new InvalidOperationException($"The {rows.View} view has no {name} column.");
    }

    private static object? Row(GpuRows rows, int row, string name) => rows.Rows[row][Index(rows, name)];

    private static string Column(GpuRows rows, string name)
    {
        var index = Index(rows, name);
        return string.Join(",", rows.Rows.Select(row => Format(row[index])));
    }

    private static string Dump(GpuRows rows) =>
        $"{rows.Total}:{string.Join(",", rows.Columns)}\n" +
        string.Join("\n", rows.Rows.Select(row => string.Join(",", row.Select(Format))));

    private static string Format(object? value) => value switch
    {
        null => "null",
        JsonElement json => json.GetRawText(),
        IFormattable formattable => formattable.ToString(null, CultureInfo.InvariantCulture),
        _ => value.ToString() ?? "",
    };

    private static string H(ulong value) => $"0x{value:x16}";

    private static string Repeat(string value, int count) => string.Join(",", Enumerable.Repeat(value, count));

    private static SqliteConnection Connect(string path, SqliteOpenMode mode)
    {
        var connection = new SqliteConnection(new SqliteConnectionStringBuilder
        {
            DataSource = path,
            Mode = mode,
            Pooling = false
        }.ToString());
        connection.Open();
        return connection;
    }

    private static string Query(string path, string sql)
    {
        using var connection = Connect(path, SqliteOpenMode.ReadOnly);
        using var command = connection.CreateCommand();
        command.CommandText = sql;
        return Format(command.ExecuteScalar());
    }

    private static void Execute(string path, string sql)
    {
        using var connection = Connect(path, SqliteOpenMode.ReadWrite);
        using var command = connection.CreateCommand();
        command.CommandText = sql;
        command.ExecuteNonQuery();
    }

    private static JsonElement RunJson(params string[] arguments)
    {
        var output = new StringWriter();
        var error = new StringWriter();
        var exit = CliApplication.Run(arguments, output, error, CancellationToken.None);
        Equal(0, exit, $"The exit code of {string.Join(' ', arguments)} (it wrote: {error})");
        using var document = JsonDocument.Parse(output.ToString());
        return document.RootElement.Clone();
    }

    private static void ExpectExit(int expected, string[] arguments, CancellationToken cancellationToken = default)
    {
        var error = new StringWriter();
        var exit = CliApplication.Run(arguments, new StringWriter(), error, cancellationToken);
        Equal(expected, exit, $"The exit code of {string.Join(' ', arguments)} (it wrote: {error})");
    }

    private static void Expect(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }

    private static void Equal<T>(T expected, T actual, string what)
    {
        if (!EqualityComparer<T>.Default.Equals(expected, actual))
        {
            throw new InvalidOperationException($"{what}: expected {expected}, but it was {actual}.");
        }
    }

    // The exact type: ArgumentOutOfRangeException is an ArgumentException and FileNotFoundException an IOException.
    private static void ExpectThrows<T>(Action action, string what) where T : Exception
    {
        try
        {
            action();
        }
        catch (Exception exception) when (exception.GetType() == typeof(T))
        {
            return;
        }

        throw new InvalidOperationException($"{what} throws {typeof(T).Name}.");
    }
}
