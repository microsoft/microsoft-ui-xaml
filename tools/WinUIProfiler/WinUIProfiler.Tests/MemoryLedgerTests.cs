// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Text.Json;
using System.Text.Json.Nodes;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Target;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

internal static class MemoryLedgerTests
{
    private static readonly DateTime Created = new(2026, 1, 1, 0, 0, 0, DateTimeKind.Utc);
    private static readonly ProcessInstanceKey Target = new(42, Created.ToFileTimeUtc(), Guid.NewGuid());
    private static readonly NtdllSymbols Symbols = new(@"C:\symbols\ntdll.pdb", "ntdll.pdb/1", null);

    internal static async Task RunAsync()
    {
        BuilderSumsAtEveryLevel();
        ManyItemsShareOneRow();
        MissingHeapDetail();
        FailedMeasurement();
        RejectsInvalidLedgers();
        SnapshotVersions();
        PendingMeasurement();
        MemoryMapTests.Run();
        await MemoryAttributionTests.RunAsync();
        await MemoryBreakdownTests.RunAsync();
        var live = "";
        if (OperatingSystem.IsWindows() && RuntimeInformation.ProcessArchitecture == Architecture.X64)
        {
            NativeSizes();
            var library = MemoryLedgerIntegration.FindLibrary("LedgerTests") ?? throw new FileNotFoundException(
                "The native memory tests need their own build: MSBuild WinUIProfiler.Native.vcxproj /p:Configuration=Release /p:Platform=x64 /p:LedgerTests=true");
            FakeTarget.Run(library);
            await LiveChildAsync(MemoryLedgerIntegration.FindLibrary("Release") ?? library);
            live = ", heap formats, resume after every failure and a live process";
        }
        Console.WriteLine($"Passed: Memory ledger sums, validation, snapshot versions and reuse{live}.");
    }

    // ---- Rows ----

    internal static NativeLedgerCapture Capture(LedgerRegion[] regions, LedgerHeap[]? heaps = null, LedgerBlock[]? blocks = null,
        LedgerThread[]? threads = null, LedgerMapping[]? mappings = null, LedgerUnknownRange[]? unknown = null, bool heapDetail = true,
        long hidden = 0x8000, NativeTags? tags = null)
    {
        var visible = regions.Sum(region => (long)region.PrivateResidentBytes);
        var summary = new LedgerSummary
        {
            Status = heapDetail && unknown is not { Length: > 0 } ? 0u : 1u,
            HeapDetail = heapDetail ? 1u : 0u,
            StartFileTime100ns = (ulong)Created.AddSeconds(3).ToFileTimeUtc(),
            QpcFrequency = (ulong)Stopwatch.Frequency,
            StartQpc = 1000,
            EndQpc = 2000,
            SuspendedQpc = 500,
            CounterBefore = (ulong)(visible + hidden),
            CounterAfter = (ulong)(visible + hidden),
            CounterAfterReads = (ulong)(visible + hidden + 0x3000),
            VisibleBytes = (ulong)visible,
            BlockCount = (ulong)(blocks?.Length ?? 0)
        };
        return new(Target, summary, "", heapDetail ? "" : "The ntdll symbols are not available.", regions, heaps ?? [], blocks ?? [],
            threads ?? [], mappings ?? [], unknown ?? [], tags ?? new(true, [], [], [], []));
    }

    internal static LedgerRegion Region(ulong address, LedgerCategory category, ulong pages, ulong? owner = null) => new()
    {
        Address = address, Bytes = pages * 4096, Allocation = address, Owner = owner ?? address,
        PrivateResidentBytes = pages * 4096, ResidentBytes = pages * 4096, Protection = 4, Type = 0x20000, Category = category
    };

    internal static MemoryLedgerCapture Build(NativeLedgerCapture capture, params string[] injected) => MemoryLedgerCollector.Build(
        new(Target, MemoryLedger.BeforeInjection, Symbols, Created.AddSeconds(3), 1000, capture, null), injected, CancellationToken.None);

    internal static unsafe MemoryLedgerCapture Sample(int blocks = 3)
    {
        var heap = new LedgerHeap { Address = 0x10000, Blocks = (ulong)blocks };
        (heap.ResidentBytes[0], heap.ResidentBytes[1], heap.ResidentBytes[2]) = (9000, 5000, 1000);
        (heap.ResidentBytes[3], heap.ResidentBytes[4]) = (1384, 4096);
        (heap.NonResidentBytes[0], heap.NonResidentBytes[2]) = (700, 77);
        return Build(Capture(
            [
                Region(0x10000, LedgerCategory.Heap, 6), Region(0x100000, LedgerCategory.Stack, 2, owner: 7),
                Region(0x110000, LedgerCategory.Stack, 1, owner: 8), Region(0x120000, LedgerCategory.ShadowStack, 1),
                Region(0x200000, LedgerCategory.Image, 3), Region(0x300000, LedgerCategory.Image, 2), Region(0x400000, LedgerCategory.Mapped, 1),
                Region(0x500000, LedgerCategory.Managed, 5), Region(0x600000, LedgerCategory.Teb, 1), Region(0x700000, LedgerCategory.Other, 4)
            ],
            [heap],
            Enumerable.Range(0, blocks).Select(i => new LedgerBlock
                { Address = 0x10100 + (ulong)i * 64, RequestedBytes = 32, ResidentBytes = i < 400 ? 32u : 0, HeapIndex = 0, Backend = 1 }).ToArray(),
            [new() { ThreadId = 7, StartAddress = 0x200010 }, new() { ThreadId = 8, StartAddress = 0x300010 }],
            [Mapping(0x200000, 3, @"C:\app\app.exe"), Mapping(0x300000, 2, @"C:\profiler\tap.dll")],
            [new() { Address = 0x15000, Length = 4096, Bytes = 4096, Allocation = 0x10000 }]), @"C:\Profiler\TAP.dll");
    }

    internal static unsafe LedgerMapping Mapping(ulong address, ulong pages, string path)
    {
        var mapping = new LedgerMapping { Address = address, Bytes = pages * 4096 };
        path.AsSpan().CopyTo(new Span<char>(mapping.Path, LedgerMapping.PathLength));
        return mapping;
    }

    private static MemoryLedgerRow Row(MemoryLedger ledger, string id) => ledger.Rows.SingleOrDefault(row => row.Id == id) ??
        throw new InvalidOperationException($"The ledger has no '{id}' row, only: {string.Join(", ", ledger.Rows.Select(row => row.Id))}");

    // Independent of the product's validator, which has its own tests below.
    internal static void CheckSums(MemoryLedger ledger)
    {
        Require(ledger.Status != MemoryLedger.Failed, $"The ledger failed: {ledger.Reason}");
        Require(ledger.Rows.Where(row => row.ParentId is null).Sum(row => row.Bytes) == ledger.TotalBytes, "The top rows must sum to the total.");
        foreach (var group in ledger.Rows.Where(row => row.ParentId is not null).GroupBy(row => row.ParentId!))
            Require(group.Sum(row => row.Bytes) == Row(ledger, group.Key).Bytes, $"The rows under {group.Key} must sum to it.");
        Require(ledger.DifferenceBytes == ledger.TotalBytes - ledger.CounterBefore, "The ledger must state its difference from the Windows counter.");
    }

    private static void BuilderSumsAtEveryLevel()
    {
        var ledger = Sample().Ledger;
        CheckSums(ledger);
        const long page = 4096;
        foreach (var (id, bytes) in new (string, long)[]
        {
            ("heap", 5 * page), ("heap/live", 15000), ("heap/live/blocks", 9000), ("heap/live/vsLarge", 5000), ("heap/live/vsSmall", 1000),
            ("heap/overhead", 1384), ("heap/free", page), ("stack", 3 * page), ("stack/threads/7", 2 * page), ("stack/shadow", page),
            ("image", 3 * page), ("image/app.exe", 3 * page), ("mapped", page), ("managed", 5 * page), ("environment", page),
            ("other/0x700000", 4 * page), ("profiler", 3 * page), ("notVisible", 0x8000), ("unknown", page)
        }) Require(Row(ledger, id).Bytes == bytes, $"{id} must hold {bytes} bytes, not {Row(ledger, id).Bytes}.");
        Require(ledger.Rows.All(row => row.Id != "stack/threads/8" && row.Id != "image/tap.dll"),
            "The profiler's DLLs and threads must not also be counted as the app's.");
        Require(Row(ledger, "managed").Heuristic && !Row(ledger, "heap/live/blocks").Heuristic, "Inferred rows must be marked.");
        Require(ledger.NonResidentLiveBytes == 777 && ledger.TotalBytes == ledger.CounterBefore,
            "Live blocks outside the working set are commit and must not be in the total.");
        Require(ledger.PagesFaultedByRead == 3, "Pages brought in by reading must be reported separately.");
        Require(ledger.UnknownRanges.Single() is { Address: "0x15000", Bytes: 4096, Allocation: "0x10000" },
            "Unknown memory must keep its address range.");

        var summary = MemoryLedgerCollector.Summarize(ledger);
        MemoryLedgerCodec.Validate(summary);
        CheckSums(summary);
        Require(summary.TotalBytes == ledger.TotalBytes && summary.Rows.All(row => row.ParentId is null) && summary.OmittedUnknownBytes == 4096 &&
            summary.Notes.Any(note => note.Contains("Not stored: size limit")), "A reduced ledger must keep its total and say what was left out.");
        var above = Build(Capture([Region(0x700000, LedgerCategory.Other, 4)], hidden: -4096)).Ledger;
        CheckSums(above);
        Require(above.DifferenceBytes == 4096 && Row(above, "notVisible").Bytes == 0,
            "A walk above the counter must show the difference, not a negative row.");
    }

    private static void ManyItemsShareOneRow()
    {
        var ledger = Build(Capture(Enumerable.Range(0, 400)
            .Select(i => Region(0x1000000 + (ulong)i * 0x10000, LedgerCategory.Other, 1 + (ulong)(i % 3))).ToArray())).Ledger;
        CheckSums(ledger);
        Require(ledger.Rows.Count(row => row.ParentId == "other") == 256 && Row(ledger, "other/smaller").Bytes > 0,
            "Many allocations must be cut to a fixed number of rows without losing bytes.");
    }

    private static void MissingHeapDetail()
    {
        var ledger = Build(Capture([Region(0x10000, LedgerCategory.Private, 6), Region(0x100000, LedgerCategory.Stack, 2, owner: 7)],
            heapDetail: false)).Ledger;
        CheckSums(ledger);
        Require(ledger is { Status: MemoryLedger.Partial, HeapDetail: MemoryLedger.Unavailable, HeapDetailReason: not null } &&
            Row(ledger, "private").Bytes == 6 * 4096 && ledger.Rows.All(row => !row.Id.StartsWith("heap/", StringComparison.Ordinal)),
            "Without symbols the region ledger must remain, and heap memory must not be guessed.");
    }

    internal static MemoryLedger FailedLedger(string reason) =>
        MemoryLedgerCollector.Build(new(Target, MemoryLedger.AfterInjection, Symbols, Created, 5, null, reason), [], CancellationToken.None).Ledger;

    private static void FailedMeasurement()
    {
        var ledger = FailedLedger("It broke.");
        MemoryLedgerCodec.Validate(ledger);
        Require(ledger is { Status: MemoryLedger.Failed, Reason: "It broke.", TotalBytes: 0, DifferenceBytes: null, Rows.Count: 0 },
            "A failed measurement must keep its reason and claim no bytes.");
        var inconsistent = Capture([Region(0x700000, LedgerCategory.Other, 4)]);
        var summary = inconsistent.Summary;
        summary.VisibleBytes += 4096;
        Require(Build(inconsistent with { Summary = summary }).Ledger is { Status: MemoryLedger.Failed, Reason: not null },
            "Regions that don't add up must not become a ledger.");
    }

    private static void RejectsInvalidLedgers()
    {
        var good = Sample().Ledger;
        MemoryLedgerCodec.Validate(good);
        MemoryLedgerRow[] Change(string id, Func<MemoryLedgerRow, MemoryLedgerRow> change) =>
            [.. good.Rows.Select(row => row.Id == id ? change(row) : row)];
        foreach (var (name, bad) in new (string, MemoryLedger)[]
        {
            ("version", good with { Version = 2 }), ("domain", good with { Domain = "gpu" }), ("status", good with { Status = "fine" }),
            ("total", good with { TotalBytes = good.TotalBytes + 1 }), ("difference", good with { DifferenceBytes = 1 }),
            ("child sum", good with { Rows = Change("heap/free", row => row with { Bytes = row.Bytes + 1 }) }),
            ("negative row", good with { Rows = Change("mapped", row => row with { Bytes = -1 }) }),
            ("missing parent", good with { Rows = Change("heap/free", row => row with { ParentId = "nowhere" }) }),
            ("level", good with { Rows = Change("mapped", row => row with { Level = "planet" }) }),
            ("cycle", good with { Rows = Change("heap/live", row => row with { ParentId = "heap/live/blocks" }) }),
            ("duplicate", good with { Rows = [.. good.Rows, good.Rows[0]] }),
            ("unknown ranges", good with { UnknownRanges = [] }),
            ("failed with rows", good with { Status = MemoryLedger.Failed, Reason = "x" }),
            ("binary hash", good with { Binaries = [new(@"C:\a.dll", "1", "not a hash")] })
        }) Throws<InvalidDataException>(() => MemoryLedgerCodec.Validate(bad), $"An invalid {name} must be rejected.");
    }

    private static void SnapshotVersions()
    {
        var graphics = new SnapshotResourceCapture("available", 0, 0, 10, new(0, 0, 0, 4, 40, []));
        var empty = JsonSerializer.SerializeToElement(new { });
        var version4 = new TreeSnapshotDocument(4, Guid.NewGuid(), 42, Target.CreationTimeFileTime!.Value, 1000, 0, 10, [new(1, 7, 0, 10, "0x9000")],
            [new(2, 1, null, 0, "Grid", "Root", "0x1", null, empty)], [new(3, 1, null, 0, "ContainerVisual", "0x2", "0x3", empty)],
            [new(2, 3)], [], graphics);
        foreach (var old in new[]
        {
            version4 with { SchemaVersion = 1, ResourceSnapshot = null },
            version4 with { SchemaVersion = 2, ResourceSnapshot = null, LegacyMemorySnapshot = graphics },
            version4 with { SchemaVersion = 3 },
            version4
        })
        {
            var bytes = TreeSnapshotCodec.Encode(old);
            Require(TreeSnapshotCodec.DecodeSaved(bytes).MemoryLedger is null && TreeSnapshotCodec.Decode(bytes).MemoryLedger is null,
                $"Schema {old.SchemaVersion} must still open, without memory.");
        }

        var saved = TreeSnapshotCodec.Encode(TreeSnapshotCodec.WithMemory(version4, Sample().Ledger));
        var read = TreeSnapshotCodec.DecodeSaved(saved);
        Require(read.SchemaVersion == 5 && TreeSnapshotCodec.Encode(read).SequenceEqual(saved), "A snapshot must keep its whole ledger.");
        var older = JsonNode.Parse(TreeSnapshotCodec.Encode(TreeSnapshotCodec.WithMemory(version4, MemoryMapTests.Sample().Capture.Ledger)))!;
        var objects = older["memoryLedger"]!["objects"]!.AsObject();
        Require(objects.Remove("droppedLinks") && objects["producers"]![0]!.AsObject().Remove("targets"), "The object map must have these fields.");
        Require(TreeSnapshotCodec.DecodeSaved(JsonSerializer.SerializeToUtf8Bytes(older)).MemoryLedger!.Objects is { DroppedLinks: 0 } map && map.Producers[0].Targets is null,
            "An older object map must still open.");
        older = JsonNode.Parse(TreeSnapshotCodec.Encode(TreeSnapshotCodec.WithMemory(version4, MemoryMapTests.Sample().Capture.Ledger)))!;
        Require(older["memoryLedger"]!["attribution"]!["coverage"]!.AsObject().Remove("inferredBytes"), "The coverage must have this field.");
        Require(TreeSnapshotCodec.DecodeSaved(JsonSerializer.SerializeToUtf8Bytes(older)).MemoryLedger!.Attribution!.Coverage is { InferredBytes: 0 } coverage &&
            coverage.LayerPercentWithInferred == coverage.LayerPercent, "A snapshot from before the inferred row must still open.");
        older = JsonNode.Parse(TreeSnapshotCodec.Encode(TreeSnapshotCodec.WithMemory(version4, MemoryMapTests.Sample().Capture.Ledger)))!;
        Require(older["memoryLedger"]!.AsObject().Remove("breakdown"), "The ledger must have this field.");
        Require(TreeSnapshotCodec.DecodeSaved(JsonSerializer.SerializeToUtf8Bytes(older)).MemoryLedger is { Breakdown: null, Attribution: not null },
            "A snapshot from before the groupings must still open.");
        Throws<InvalidDataException>(() => TreeSnapshotCodec.Decode(saved), "The target must not be able to send a memory ledger.");
        void Reject(Action<JsonObject> change, string message)
        {
            var json = JsonNode.Parse(saved)!.AsObject();
            change(json);
            Throws<InvalidDataException>(() => TreeSnapshotCodec.DecodeSaved(JsonSerializer.SerializeToUtf8Bytes(json)), message);
        }
        Reject(json => json["schemaVersion"] = 4, "Schema 4 must not carry a ledger.");
        Reject(json => json.Remove("memoryLedger"), "Schema 5 needs its ledger.");
        Reject(json => json["memoryLedger"]!["totalBytes"] = 1, "An altered ledger must be rejected.");
    }

    private static void PendingMeasurement()
    {
        static MemoryMeasurement At(TimeSpan age) => new(Target, MemoryLedger.BeforeInjection, Symbols, Created,
            Stopwatch.GetTimestamp() - (long)(age.TotalSeconds * Stopwatch.Frequency), null, "test");
        var pending = new PendingMemory();
        var fresh = At(TimeSpan.Zero);
        pending.Set(fresh);
        pending.DropStale();
        Require(ReferenceEquals(pending.Take(), fresh) && pending.Take() is null, "The measurement from before injection must be used once.");
        pending.Set(At(PendingMemory.MaximumAge + TimeSpan.FromSeconds(1)));
        Require(pending.Take() is null, "An old measurement must not be used for a later snapshot.");
        var early = Capture([Region(0x700000, LedgerCategory.Other, 1)]);
        var summary = early.Summary;
        summary.EndQpc = 0;
        var failed = At(TimeSpan.Zero) with { Native = early with { Summary = summary } };
        pending.Set(failed);
        Require(ReferenceEquals(pending.Take(), failed), "A walk that failed before it had an end time must still be reported.");
    }

    private static void NativeSizes() => Require((SizeOf<LedgerRequest>(), SizeOf<LedgerSummary>(), SizeOf<LedgerRegion>(), SizeOf<LedgerHeap>(),
        SizeOf<LedgerBlock>(), SizeOf<LedgerThread>(), SizeOf<LedgerMapping>(), SizeOf<LedgerUnknownRange>(),
        SizeOf<LedgerTagTable>(), SizeOf<LedgerTagEntry>(), SizeOf<LedgerTagSite>(), SizeOf<LedgerTagMemory>()) ==
        (48u, 1168u, 64u, 304u, 32u, 32u, 1056u, 32u, 312u, 40u, 192u, 24u), "The managed records must match the native ones.");

    // ---- A real process with known allocations ----

    private const int LiveChildVirtualBytes = 5 << 20;
    private static readonly int[] LiveChildHeapSizes = [40, 1000, 30_000, 3_000_000];

    private const int LiveChildTouchedBytes = 8 << 20;
    private const long LiveChildPageNoise = 16; // measured: 0
    private const long LiveChildHiddenPages = 96; // pages that the counter includes but a walk can't see; measured: 74 to 75
    private static long Pages(ulong value, ulong baseline) => ((long)value - (long)baseline) / 4096;

    [SupportedOSPlatform("windows")]
    private static async Task LiveChildAsync(string library)
    {
        using var child = Process.Start(new ProcessStartInfo(Environment.ProcessPath!, "--memory-ledger-child")
            { RedirectStandardInput = true, RedirectStandardOutput = true, UseShellExecute = false })!;
        try
        {
            var addresses = (await child.StandardOutput.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(60)))!.Split(' ')
                .Select(text => ulong.Parse(text, CultureInfo.InvariantCulture)).ToArray();
            NtdllSymbols symbols;
            try { symbols = await MemoryLedgerCollector.FindSymbolsAsync(CancellationToken.None).WaitAsync(TimeSpan.FromMinutes(1)); }
            catch (TimeoutException) { symbols = new(null, null, "The symbol server did not answer."); }
            async Task<(LedgerSummary Summary, MemoryLedger Ledger, MemoryLedgerDetail? Detail)> MeasureAsync()
            {
                for (var attempt = 1; ; attempt++)
                {
                    var measurement = MemoryLedgerCollector.Measure(library, MemoryLedgerIntegration.Identify((uint)child.Id), symbols,
                        MemoryLedger.BeforeInjection, CancellationToken.None);
                    var summary = measurement.Native!.Summary;
                    // Windows can trim a process at any time. Only a counter that moved during the walk is a reason to measure again.
                    if (Pages(summary.CounterAfter, summary.CounterBefore) is < -LiveChildPageNoise or > LiveChildPageNoise && attempt < 5)
                    {
                        await Task.Delay(500);
                        continue;
                    }
                    var (ledger, detail) = MemoryLedgerCollector.Build(measurement, [], CancellationToken.None);
                    CheckSums(ledger);
                    var excess = Pages(summary.VisibleBytes, summary.CounterBefore);
                    Require(summary.FailedPages == 0 && excess is >= -LiveChildHiddenPages and <= LiveChildPageNoise,
                        $"The walk found {excess} pages more than the counter, and {summary.FailedPages} pages failed.");
                    Require(Pages(summary.CounterAfterReads, summary.CounterAfter) <= LiveChildPageNoise, "Reading the heaps must not grow the working set.");
                    return (summary, ledger, detail);
                }
            }
            async Task SendAsync(string text)
            {
                await child.StandardInput.WriteLineAsync(text);
                Require(await child.StandardOutput.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(30)) == "pong", "The process must still run after the walk.");
            }

            await SendAsync("ping");
            var (before, ledger, detail) = await MeasureAsync();
            await SendAsync("touch");
            var (after, larger, _) = await MeasureAsync();
            if (symbols.Path is null)
            {
                Require(ledger is { HeapDetail: MemoryLedger.Unavailable, HeapDetailReason: not null }, "Missing symbols must be reported.");
            }
            else
            {
                Require(ledger.HeapDetail == MemoryLedger.Available, $"Heap detail must be available with symbols: {ledger.HeapDetailReason}");
                var growth = Row(larger, $"other/0x{addresses[0]:X}").Bytes - Row(ledger, $"other/0x{addresses[0]:X}").Bytes;
            var visible = Pages(after.VisibleBytes, before.VisibleBytes + LiveChildTouchedBytes);
            var counter = Pages(after.CounterBefore, before.CounterBefore + LiveChildTouchedBytes);
            Require(growth == LiveChildTouchedBytes && visible is >= -LiveChildPageNoise and <= LiveChildPageNoise &&
                counter is >= -LiveChildPageNoise and <= LiveChildPageNoise,
                $"8 MB of new memory must add 8 MB, not {growth} bytes to its row; the total is off by {visible} pages and the counter by {counter}.");
            Require(Row(ledger, $"other/0x{addresses[0]:X}").Bytes == LiveChildVirtualBytes,
                    "A VirtualAlloc block must be in its own row, with only the pages that were written.");
                for (var i = 0; i < LiveChildHeapSizes.Length; i++)
                    Require(detail!.Blocks.Any(block => block.Address == addresses[i + 1] && block.RequestedBytes == (ulong)LiveChildHeapSizes[i]),
                        $"The {LiveChildHeapSizes[i]}-byte heap block must be listed with its size.");
            }
        }
        finally
        {
            child.Kill();
            await child.WaitForExitAsync();
        }
    }

    [SupportedOSPlatform("windows")]
    internal static unsafe void RunLiveChild()
    {
        // 14 MB committed, 5 MB written.
        var memory = (byte*)VirtualAlloc(0, 14 << 20, 0x3000, 4);
        new Span<byte>(memory, LiveChildVirtualBytes).Fill(1);
        var addresses = $"{(ulong)memory}";
        foreach (var size in LiveChildHeapSizes)
        {
            var block = NativeMemory.Alloc((nuint)size);
            new Span<byte>(block, size).Fill(2);
            addresses += $" {(ulong)block}";
        }
        Console.WriteLine(addresses);
        while (Console.ReadLine() is { } line)
        {
            if (line == "touch") new Span<byte>(memory + LiveChildVirtualBytes, LiveChildTouchedBytes).Fill(1);
            Console.WriteLine("pong");
        }
    }

    [DllImport("kernel32.dll")]
    private static extern nint VirtualAlloc(nint address, nuint bytes, uint type, uint protection);

    internal static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    internal static void Throws<T>(Action action, string message) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidOperationException(message);
    }

    // ---- A scripted process: the native walker's Windows calls are replaced with these ----

    [SupportedOSPlatform("windows")]
    private static unsafe class FakeTarget
    {
        // The order of LedgerApi in ProcessMemoryLedgerApi.h.
        [StructLayout(LayoutKind.Sequential)]
        private struct Api
        {
            internal delegate* unmanaged<uint, nint> Open;
            internal delegate* unmanaged<nint, int> Close;
            internal delegate* unmanaged<nint*, nint, int> CreateState;
            internal delegate* unmanaged<nint, nint, int> Suspend;
            internal delegate* unmanaged<nint, void*, ulong*, int> Counter;
            internal delegate* unmanaged<nint, ulong, BasicInformation*, nuint> QueryRegion;
            internal delegate* unmanaged<nint, ulong*, uint, int> QueryPages;
            internal delegate* unmanaged<nint, ulong, byte*, nuint, nuint*, int> Read;
            internal delegate* unmanaged<uint, LedgerThread*, uint, uint> Threads;
            internal delegate* unmanaged<nint, ulong> Peb;
            internal delegate* unmanaged<nint, int> SameMachine;
            internal delegate* unmanaged<nint, ulong, char*, uint, int> Mapping;
            internal delegate* unmanaged<char*, uint*, char*, uint, int> Layout;
            internal ulong Ntdll;
            internal ulong MaximumAddress;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct BasicInformation
        {
            internal ulong Base, AllocationBase;
            internal uint AllocationProtect;
            internal ushort Partition;
            internal ulong Bytes;
            internal uint State, Protect, Type;
        }

        private sealed class Memory(ulong address, ulong bytes, ulong allocation, uint state, uint protect, uint type)
        {
            internal readonly ulong Address = address, Bytes = bytes, Allocation = allocation;
            internal readonly uint State = state, Protect = protect, Type = type;
            internal readonly byte[] Data = new byte[state == Commit ? bytes : 0];
            internal readonly HashSet<ulong> Shared = [], Absent = [];
        }

        // The order of HeapLayout in HeapLayout.h.
        private static readonly string[] Fields =
        [
            "peb_heap_count", "peb_heaps", "nt_segments", "nt_large", "nt_encoding", "nt_encode_mask", "nt_front_end", "nt_blocks_index",
            "nt_usage_data", "nt_segment_signature", "nt_heap_pointer", "nt_signature", "segment_link", "segment_base", "segment_first",
            "segment_last", "segment_ucrs", "ucr_link", "ucr_address", "ucr_size", "entry_size", "entry_flags", "entry_unused", "user_subsegment",
            "user_signature", "user_offsets", "user_bitmap", "user_bitmap_data", "subsegment_user", "subsegment_block_size", "subsegment_block_count",
            "virtual_link", "virtual_commit", "virtual_busy", "sh_signature", "sh_contexts", "sh_large", "sh_allocated", "sh_uncommitted",
            "context_unit_shift", "context_first", "context_segments", "page_segment_link", "page_segment_descriptors", "range_unused", "range_flags",
            "range_units", "lfh_state", "lfh_count", "lfh_offsets", "lfh_bitmap", "lfh_encoded_size", "lfh_encoded_first", "vs_size", "chunk_sizes",
            "large_node", "large_address", "tree_root", "tree_min", "node_left", "node_right", "globals_heap_key", "globals_lfh_key",
            "chunk_size.offset", "chunk_size.bit", "chunk_size.width", "chunk_allocated.offset", "chunk_allocated.bit", "chunk_allocated.width",
            "chunk_unused.offset", "chunk_unused.bit", "chunk_unused.width", "chunk_skip.offset", "chunk_skip.bit", "chunk_skip.width",
            "large_unused.offset", "large_unused.bit", "large_unused.width", "large_pages.offset", "large_pages.bit", "large_pages.width",
            "entry_bytes", "user_header_bytes", "sh_bytes", "context_bytes", "range_bytes", "vs_header_bytes", "chunk_header_bytes",
            "context_count", "range_count", "lfh_key_rva", "heap_globals_rva"
        ];

        // Offsets are the test's own; those not listed are 0.
        private static readonly Dictionary<string, uint> Offsets = new()
        {
            ["peb_heap_count"] = 0x10, ["peb_heaps"] = 0x20,
            ["nt_segment_signature"] = 0x10, ["segment_link"] = 0x18, ["nt_heap_pointer"] = 0x28, ["segment_base"] = 0x30, ["segment_first"] = 0x40,
            ["segment_last"] = 0x48, ["segment_ucrs"] = 0x50, ["nt_signature"] = 0x60, ["nt_encode_mask"] = 0x64, ["nt_encoding"] = 0x68,
            ["nt_segments"] = 0x78, ["nt_large"] = 0x88, ["nt_front_end"] = 0x98, ["nt_blocks_index"] = 0xA0, ["nt_usage_data"] = 0xA8,
            ["ucr_address"] = 0x10, ["ucr_size"] = 0x18, ["entry_size"] = 8, ["entry_flags"] = 10, ["entry_unused"] = 15, ["entry_bytes"] = 16,
            ["user_signature"] = 8, ["user_offsets"] = 0x10, ["user_bitmap"] = 0x18, ["user_bitmap_data"] = 0x28, ["user_header_bytes"] = 0x30,
            ["subsegment_block_size"] = 8, ["subsegment_block_count"] = 12, ["virtual_commit"] = 0x20, ["virtual_busy"] = 0x30,
            ["sh_signature"] = 0x10, ["sh_allocated"] = 0x20, ["sh_uncommitted"] = 0x28, ["sh_large"] = 0x30, ["sh_contexts"] = 0x100, ["sh_bytes"] = 0x400,
            ["context_first"] = 1, ["context_segments"] = 8, ["context_bytes"] = 0x40, ["context_count"] = 2,
            ["page_segment_descriptors"] = 0x100, ["range_flags"] = 0x10, ["range_units"] = 0x11, ["range_bytes"] = 0x20, ["range_count"] = RangeCount,
            ["lfh_count"] = 8, ["lfh_offsets"] = 12, ["lfh_bitmap"] = 16, ["lfh_encoded_first"] = 2,
            ["vs_size"] = 0x20, ["vs_header_bytes"] = 0x30, ["chunk_header_bytes"] = 16,
            ["chunk_size.offset"] = 2, ["chunk_size.width"] = 16, ["chunk_allocated.offset"] = 6, ["chunk_allocated.width"] = 8,
            ["chunk_unused.offset"] = 8, ["chunk_unused.bit"] = 16, ["chunk_unused.width"] = 1,
            ["chunk_skip.offset"] = 8, ["chunk_skip.bit"] = 17, ["chunk_skip.width"] = 1,
            ["large_address"] = 0x18, ["large_unused.offset"] = 0x18, ["large_unused.width"] = 16,
            ["large_pages.offset"] = 0x20, ["large_pages.bit"] = 12, ["large_pages.width"] = 52, ["tree_min"] = 8, ["node_right"] = 8,
            ["globals_lfh_key"] = 8, ["lfh_key_rva"] = 0x1000, ["heap_globals_rva"] = 0x1100
        };

        private const uint Commit = 0x1000, Reserve = 0x2000, Free = 0x10000, Private = 0x20000, Mapped = 0x40000, Image = 0x1000000;
        private const uint RangeCount = 64, NtKey = 0x1357;
        private const ulong Ntdll = 0x10000000, Peb = 0x1000000, Teb = 0x1010000, Stack = 0x1100000, App = 0x1200000, View = 0x1300000, Other = 0x1400000,
            Shadow = 0x1500000, NtHeap = 0x2000000, NtLarge = 0x2100000, SegmentHeap = 0x3000000, PageSegment = 0x4000000, Large = 0x5000000,
            MaximumAddress = 0x20000000;
        private const ulong LfhUser = NtHeap + 0x410; // the user area of the NT heap's low-fragmentation container
        private const ulong HeapKey = 0x1122334455667788, LfhKey = 0x99AABBCCDDEEFF00;
        private const nint ProcessHandle = 100, StateHandle = 200;

        private static readonly Lock Gate = new();
        private static readonly List<string> Calls = [];
        private static readonly List<Memory> Regions = [];
        private static string fault = "";
        private static int counters;
        private static bool slept;
        private static ulong unreadable;
        private static CancellationTokenSource? cancel;

        internal static void Run(string library)
        {
            var module = NativeLibrary.Load(library);
            try
            {
                var use = (delegate* unmanaged<Api*, uint, uint>)NativeLibrary.GetExport(module, "WupLedgerTestUse");
                var api = new Api
                {
                    Open = &OnOpen, Close = &OnClose, CreateState = &OnCreateState, Suspend = &OnSuspend, Counter = &OnCounter,
                    QueryRegion = &OnQueryRegion, QueryPages = &OnQueryPages, Read = &OnRead, Threads = &OnThreads, Peb = &OnPeb,
                    SameMachine = &OnSameMachine, Mapping = &OnMapping, Layout = &OnLayout, Ntdll = Ntdll, MaximumAddress = MaximumAddress
                };
                Require(use(&api, (uint)sizeof(Api)) == 0, "The test build must accept the scripted process.");
                try
                {
                    HeapFormats(library);
                    RangeFlags(library);
                    DamagedHeaps(library);
                    UnreadableBitmaps(library);
                    AbsentStructures(library);
                    MissingSymbols(library);
                    TagTables(library);
                    AlwaysResumes(library);
                    Cancellation(library);
                }
                finally { _ = use(null, 0); }
            }
            finally { NativeLibrary.Free(module); }
        }

        private static NativeLedgerCapture Walk(string library, string failure = "", bool symbols = true, CancellationToken token = default)
        {
            (fault, counters, slept) = (failure, 0, false);
            lock (Gate) Calls.Clear();
            return NativeMemoryLedger.Capture(library, Target, symbols ? Symbols.Path : null, token);
        }

        private static MemoryLedger Ledger(NativeLedgerCapture capture) => Build(capture).Ledger;

        private static void HeapFormats(string library)
        {
            Script();
            var capture = Walk(library);
            var ledger = Ledger(capture);
            CheckSums(ledger);
            Require(ledger.HeapDetail == MemoryLedger.Available && capture.Heaps.Length == 2 && capture.Heaps.All(heap => heap.Errors == 0),
                $"The scripted heaps must be read without errors: {ledger.HeapDetailReason} {string.Join("; ", capture.Heaps.Select(FirstError))}");

            // Backend, address, requested bytes.
            (uint, ulong, ulong)[] expected =
            [
                (1, NtHeap + 0x210, 0x100), (2, LfhUser + 0x40, 0x18), (2, LfhUser + 0x80, 0x18), (3, NtLarge + 0x40, 0x2FB0),
                (4, PageSegment + 0x2000, 0x1F00), (5, PageSegment + 0x4040, 0x40), (5, PageSegment + 0x4080, 0x30), (5, PageSegment + 0x40C0, 0x40),
                (6, PageSegment + 0x5040, 0x1FD0), (6, PageSegment + 0x7040, 0xF0), (7, Large, 0x2F00)
            ];
            var found = capture.Blocks.Select(block => ((uint)block.Backend, block.Address, block.RequestedBytes)).Order().ToArray();
            Require(found.SequenceEqual(expected.Order()), $"Every heap format must list its live blocks, and no freed or skipped ones. Found: {string.Join(", ",
                found.Select(block => $"{block.Item1}:0x{block.Address:X}+0x{block.RequestedBytes:X}"))}");
            Require(Row(ledger, "heap/live/blocks").Bytes == 0x100 + 2 * 0x18 + 0x2FB0 + 0x1F00 + 0xB0 + 0x2000 &&
                Row(ledger, "heap/live/vsLarge").Bytes == 0x1FD0 && Row(ledger, "heap/live/vsSmall").Bytes == 0xF0,
                "Live bytes must count only resident pages and keep uncertain chunks apart.");
            Require(ledger.NonResidentLiveBytes == 0xF00 && ledger.TotalBytes == ledger.CounterBefore,
                "The live part of a page outside the working set must be reported but not counted.");
            Require(Row(ledger, "unknown").Bytes == 0x90 && capture.Unknown.Single() is { Address: PageSegment + 0x7000, Length: 4096, Bytes: 0x90 },
                $"A chunk marked to be skipped must be unknown, never live: {string.Join(", ", capture.Unknown.Select(item => $"0x{item.Address:X}+{item.Bytes}"))}");
            foreach (var (id, pages) in new (string, long)[]
            {
                ("stack/threads", 4), ("stack/shadow", 1), ("image/app.exe", 2), ("mapped", 1), ($"other/0x{Other:X}", 4), ("environment", 4)
            }) Require(Row(ledger, id).Bytes == pages * 4096, $"{id} must hold {pages} pages, not {Row(ledger, id).Bytes} bytes; shared pages don't count.");

            var log = Snapshot();
            var firstRead = log.IndexOf("read");
            Require(log.IndexOf("suspend") < log.IndexOf("region") && log.LastIndexOf("pages") < firstRead &&
                log.Take(firstRead).Count(call => call == "counter") >= 3, "The counter and page states must be recorded before any memory is read.");
            Require(log.LastIndexOf("read") < log.IndexOf("resume") && log.IndexOf("resume") < log.IndexOf("mapping"),
                "The process must run again before the results are processed.");
            CheckReleased("none");
        }

        private static void RangeFlags(string library)
        {
            foreach (var flags in new byte[] { 0x00, 0x13, 0x17, 0x1B, 0x23 })
            {
                Script(flags);
                var capture = Walk(library);
                var ledger = Ledger(capture);
                CheckSums(ledger);
                Require(ledger is { Status: MemoryLedger.Partial, HeapDetail: MemoryLedger.Available } && Row(ledger, "unknown").Bytes == 4096 + 0x90 &&
                    capture.Blocks.Length == 11 && capture.Heaps.Any(heap => FirstError(heap).StartsWith("Unsupported page range", StringComparison.Ordinal)),
                    $"Range flag 0x{flags:X2} must be unknown memory, and the ranges around it must still be read.");
            }
        }

        private static void DamagedHeaps(string library)
        {
            void Check(string name, string error, long unknown, params (ulong Address, ulong Value, int Bytes)[] changes)
            {
                Script();
                foreach (var (address, value, bytes) in changes) Put(address, value, bytes);
                var capture = Walk(library);
                var ledger = Ledger(capture);
                CheckSums(ledger);
                Require(ledger is { Status: MemoryLedger.Partial, HeapDetail: MemoryLedger.Available } &&
                    capture.Heaps.Any(heap => FirstError(heap).StartsWith(error, StringComparison.Ordinal)) &&
                    (unknown < 0 || Row(ledger, "unknown").Bytes == 0x90 + unknown) && Row(ledger, $"other/0x{Other:X}").Bytes == 4 * 4096,
                    $"{name}: {ledger.Status}, {Row(ledger, "unknown").Bytes} unknown bytes, {string.Join("; ", capture.Heaps.Select(FirstError))}; " +
                    string.Join(", ", ledger.Rows.Where(row => row.ParentId is null or "other").Select(row => $"{row.Id}={row.Bytes}")));
            }

            // An invalid entry that links to itself must not keep the process suspended.
            Check("Circular large list", "Invalid large block", 0x3000, (NtLarge, NtLarge, 8), (NtLarge + 0x3A, 0, 1));
            Check("NT large block past its allocation", "Invalid large block", 0x3000, (NtLarge + 0x20, 0x300000, 8));
            // The heap never claims this allocation, so it stays an ordinary one.
            Check("Segment large block past its allocation", "Invalid large block", 0, (SegmentHeap + 0x820, 0x100 << 12, 8));
            // Free address space follows both, so no other allocation is reached.
            Check("Segment large block one page too long", "Invalid large block", 0, (SegmentHeap + 0x820, 4 << 12, 8));
            Check("NT segment past its allocation", "Invalid heap segment", -1, (NtHeap + 0x48, NtHeap + 0x9000, 8));
            Check("Large block over other blocks", "Overlapping heap ranges", -1,
                (SegmentHeap + 0x818, (PageSegment + 0x2000) | 0x100, 8));
        }

        private static void UnreadableBitmaps(string library)
        {
            // The headers are readable, but the bitmap is on a page of its own that is not, so its blocks are neither live nor free.
            void Check(string name, ulong page, long unknown, Action change)
            {
                Script();
                change();
                unreadable = page;
                var capture = Walk(library);
                unreadable = 0;
                var ledger = Ledger(capture);
                CheckSums(ledger);
                Require(ledger is { Status: MemoryLedger.Partial, HeapDetail: MemoryLedger.Available } && Row(ledger, "unknown").Bytes == unknown &&
                    capture.Heaps.Count(heap => FirstError(heap).StartsWith("Unreadable block bitmap", StringComparison.Ordinal)) == 1,
                    $"{name}: {ledger.Status}, {Row(ledger, "unknown").Bytes} unknown bytes, {string.Join("; ", capture.Heaps.Select(FirstError))}");
            }

            Check("NT heap", NtHeap + 0x1000, 0x90 + 4 * 0x20, () =>
            {
                NtEntry(0x400, 0x1CA0, 9, 8);
                NtEntry(0x20A0, 0x1F20, 0, 0);
                Put(LfhUser + 0x10, 0x1C00 ^ (uint)LfhUser ^ (uint)NtHeap ^ NtKey, 4);
                Put(LfhUser + 0x20, NtHeap + 0x1100);
            });
            // The first page of the bitmap covers 16,320 blocks, so only the last 32 need the unreadable one. They replace the variable-size range.
            Check("Segment heap", PageSegment + 0x5000, 32, () =>
            {
                const ulong lfh = PageSegment + 0x4000;
                Put(PageSegment + 0x100 + 4 * 0x20 + 0x11, 5, 1);
                Put(lfh, 0, 4);
                Put(lfh + 8, 16352, 2);
                Put(lfh + 12, (1 | 0x1020 << 16) ^ unchecked((uint)LfhKey) ^ (uint)(lfh >> 12), 4);
                Put(lfh + 16, 0);
            });
        }

        private static void AbsentStructures(string library)
        {
            // Pages outside the working set are never read. The memory that only they describe is unknown, and the ledger says why.
            (NativeLedgerCapture Capture, MemoryLedger Ledger) Check(string name, ulong page, bool complete, Action? change = null)
            {
                Script();
                change?.Invoke();
                Regions.Sort((left, right) => left.Address.CompareTo(right.Address));
                Regions.Single(region => page >= region.Address && page < region.Address + region.Bytes).Absent.Add(page);
                var capture = Walk(library);
                var ledger = Ledger(capture);
                CheckSums(ledger);
                CheckReleased(name);
                Require(!Snapshot().Contains("read absent"), $"{name}: a page outside the working set was read.");
                var problem = capture.Heaps.Any(heap => FirstError(heap).StartsWith("Heap data outside the working set", StringComparison.Ordinal));
                Require(complete ? !problem && ledger.Status == MemoryLedger.Complete : problem && ledger.Status == MemoryLedger.Partial && capture.Summary.HeapPagesAbsent > 0,
                    $"{name}: {ledger.Status}, {capture.Summary.HeapPagesAbsent} pages, {string.Join("; ", capture.Heaps.Select(FirstError))}");
                return (capture, ledger);
            }
            static long Bytes(MemoryLedger ledger, string id) => ledger.Rows.SingleOrDefault(row => row.Id == id)?.Bytes ?? 0;
            // The process environment block has the other page.
            static void Holds(string name, MemoryLedger ledger, long unknown, params (ulong Address, long Bytes)[] other) =>
                Require(Bytes(ledger, "unknown") == unknown && Bytes(ledger, "other") == 4096 + other.Sum(item => item.Bytes) &&
                    other.All(item => Bytes(ledger, $"other/0x{item.Address:X}") == item.Bytes),
                    $"{name}: {Bytes(ledger, "unknown")} unknown and {Bytes(ledger, "other")} other bytes: {string.Join(", ", ledger.Rows.Where(row => row.Id.StartsWith("other/", StringComparison.Ordinal)).Select(row => $"{row.Id}={row.Bytes}"))}.");

            // Only the header has the link to the large block, so that block can't be told apart from other memory.
            var (capture, ledger) = Check("Heap header", NtHeap, false);
            Holds("Heap header", ledger, 0x3000 + 0x90, (Other, 0x4000), (NtLarge, 0x3000));
            (_, ledger) = Check("Segment heap header", SegmentHeap, false);
            Holds("Segment heap header", ledger, 0, (Other, 0x4000), (PageSegment, 0xB000), (Large, 0x2000));
            // The second page only has range descriptors, which are heap headers.
            (_, ledger) = Check("Page segment header", PageSegment, false);
            Holds("Page segment header", ledger, 0x9000, (Other, 0x4000));

            // The list is damaged at the first large block, so the second one is found from the end of the list.
            const ulong second = 0x2200000, secondLarge = 0x5100000;
            (capture, ledger) = Check("Link of an NT large block", NtLarge, false, () =>
            {
                Add(second, 0x3000);
                Link(NtHeap + 0x88, NtLarge, second);
                Put(second + 0x20, 0x3000);
                Put(second + 0x38, 0x50, 2);
                Put(second + 0x3A, 1, 1);
            });
            Holds("Link of an NT large block", ledger, 0x2000 + 0x90, (Other, 0x4000));
            Require(capture.Blocks.Length == 11 && capture.Blocks.Any(block => block.Address == second + 0x40), "The large block behind the absent link must be found.");
            (capture, ledger) = Check("Node of a large block", Other + 0x1000, false, () =>
            {
                Add(secondLarge, 0x2000);
                Put(SegmentHeap + 0x800, SegmentHeap + 0xA00);
                Put(SegmentHeap + 0x808, Other + 0x1000);
                Put(SegmentHeap + 0xA18, secondLarge);
                Put(SegmentHeap + 0xA20, 2 << 12);
            });
            Holds("Node of a large block", ledger, 0x90, (Other, 0x3000));
            Require(capture.Blocks.Length == 12 && capture.Blocks.Any(block => block.Address == secondLarge), "The rest of the tree must be read.");

            // The size of the block is on its last page.
            (capture, _) = Check("End of a variable-size block", PageSegment + 0x7000, false);
            Require(capture.Blocks.Single(block => block.Address == PageSegment + 0x5040) is { SizeUnknown: 1, RequestedBytes: 0x1FF0, ResidentBytes: 0x1FC0 },
                "A block whose size is on an absent page must count as completely used and say so.");
            Require(capture.Blocks.Count(block => block.SizeUnknown != 0) == 1, "Only that block's size is unknown.");
            Check("Block bitmap", NtHeap + 0x1000, false, () =>
            {
                NtEntry(0x400, 0x1CA0, 9, 8);
                NtEntry(0x20A0, 0x1F20, 0, 0);
                Put(LfhUser + 0x10, 0x1C00 ^ (uint)LfhUser ^ (uint)NtHeap ^ NtKey, 4);
                Put(LfhUser + 0x20, NtHeap + 0x1100);
            });
            Check("Data of a large block", Large + 0x1000, true);

            // Either page of the environment block identifies the stack.
            Script();
            var stack = Bytes(Ledger(Walk(library)), "stack/threads");
            foreach (var page in new[] { Teb, Teb + 0x1000 })
            {
                Script();
                Regions.Single(region => region.Address == Teb).Absent.Add(page);
                ledger = Ledger(Walk(library));
                Require(stack > 0 && ledger.Status == MemoryLedger.Complete && Bytes(ledger, "stack/threads") == stack && !Snapshot().Contains("read absent"),
                    $"A stack must be found without page {page:X}: {ledger.Status}, {Bytes(ledger, "stack/threads")} of {stack}");
            }
            Script();
            Regions.Single(region => region.Address == Teb).Absent.UnionWith([Teb, Teb + 0x1000]);
            capture = Walk(library);
            ledger = Ledger(capture);
            CheckSums(ledger);
            Require(!Snapshot().Contains("read absent") && capture.Heaps.All(heap => heap.Errors == 0) && capture.Summary.HeapPagesAbsent == 0,
                "An absent thread environment block is not heap data.");
            Require(ledger is { Status: MemoryLedger.Partial, HeapDetail: MemoryLedger.Available } && capture.Reason.Contains("environment block", StringComparison.Ordinal) &&
                ledger.Notes.Any(note => note.StartsWith("The environment blocks of 1 threads", StringComparison.Ordinal)) && Bytes(ledger, "stack/threads") == 0,
                $"A stack that can't be identified must make the ledger partial: {ledger.Status} {capture.Reason}");
        }

        private static void MissingSymbols(string library)
        {
            Script();
            var ledger = Ledger(Walk(library, symbols: false));
            CheckSums(ledger);
            Require(ledger is { Status: MemoryLedger.Partial, HeapDetail: MemoryLedger.Unavailable } && Row(ledger, "private").Bytes > 0 &&
                !Snapshot().Contains("layout"), "Without symbols the region ledger must still be produced.");
        }

        private const ulong Tagged = 0x1600000, Tagged2 = 0x1700000, TagBuffer = 0x1800000;

        // A module that exports a tag table at offset 0x1000.
        private static void TagModule(ulong module, uint shards, string export = "AllocationTagTableV1")
        {
            Add(module, 0x3000, protect: 2, type: Image);
            void Text(uint offset, string text) { for (var i = 0; i < text.Length; i++) Put(module + offset + (uint)i, text[i], 1); }
            Put(module, 0x5A4D, 2);
            Put(module + 0x3C, 0x80, 4);
            Put(module + 0x80, 0x4550, 4);
            Put(module + 0x98, 0x20B, 2);
            Put(module + 0xD0, 0x3000, 4); // the image size
            Put(module + 0x108, 0x200, 4); // the export directory
            Put(module + 0x10C, 0x200, 4);
            Put(module + 0x214, 3, 4);
            Put(module + 0x218, 3, 4);
            Put(module + 0x21C, 0x240, 4);
            Put(module + 0x220, 0x260, 4);
            Put(module + 0x224, 0x280, 4);
            Put(module + 0x248, 0x1000, 4); // the third function
            string[] names = ["A", export, "Zero"];
            for (var i = 0u; i < 3; i++)
            {
                Put(module + 0x260 + 4 * i, 0x300 + 0x40 * i, 4);
                Put(module + 0x280 + 2 * i, i == 1 ? 2u : 0, 2);
                Text(0x300 + 0x40 * i, names[i]);
            }

            var table = module + 0x1000;
            Text(0x1000, "ATAGTAB1");
            Put(table + 8, 1, 2);
            Put(table + 12, 128, 4);
            Put(table + 16, 2, 4); // XAML
            Put(table + 24, shards, 4);
            Put(table + 28, 64, 4);
            Put(table + 32, 16, 4);
            Put(table + 36, 128, 4);
            Put(table + 40, module);
            Put(table + 76, 4096, 4);
            Text(0x1000 + 96, "Test module");
        }

        private static void TagShard(ulong module, uint shard, ulong buffer, uint capacity, params (ulong Address, uint Bytes, uint Site)[] entries)
        {
            var at = module + 0x1080 + 64 * shard;
            Put(at + 8, buffer);
            Put(at + 16, capacity, 4);
            for (var i = 0; i < entries.Length; i++)
            {
                Put(buffer + 16 * (ulong)i, entries[i].Address);
                Put(buffer + 16 * (ulong)i + 8, entries[i].Bytes, 4);
                Put(buffer + 16 * (ulong)i + 12, entries[i].Site, 4);
            }
        }

        private static void TagTables(string library)
        {
            static string Problem(LedgerTagTable table) => new string(table.Problem, 0, LedgerTagTable.ProblemLength).TrimEnd('\0');
            NativeTags Tags(Action change)
            {
                Script();
                TagModule(Tagged, 2);
                Add(TagBuffer, 0x4000);
                change();
                Regions.Sort((left, right) => left.Address.CompareTo(right.Address));
                var capture = Walk(library);
                CheckSums(Ledger(capture));
                CheckReleased("tags");
                return capture.Tags;
            }

            Script();
            Require(Walk(library).Tags is { Complete: true, Tables.Length: 0 }, "A process without tag tables is not an error.");
            // The export data is not resident, so the table is found by its header. That page is private once the table is used.
            void Absent(uint protect = 4, bool shared = false, bool absent = false)
            {
                TagModule(Tagged2, 0);
                var whole = Regions.Single(region => region.Address == Tagged2);
                Regions.Remove(whole);
                Add(Tagged2, 0x1000, protect: 2, type: Image).Absent.Add(Tagged2);
                var data = Add(Tagged2 + 0x1000, 0x2000, protect: protect, type: Image, allocation: Tagged2);
                Array.Copy(whole.Data, 0x1000, data.Data, 0, data.Data.Length);
                if (shared) data.Shared.Add(Tagged2 + 0x1000);
                if (absent) data.Absent.Add(Tagged2 + 0x1000);
            }
            Require(Tags(() => Absent()) is { Complete: true, Unsearched: false, Tables: [{ Module: Tagged }, { Module: Tagged2 }] } && !Snapshot().Contains("read absent"),
                "A tag table must be found without its export data.");
            Require(Tags(() => Absent(shared: true)) is { Unsearched: false, Tables: [{ Module: Tagged }] } && !Snapshot().Contains("read absent"), "A header on a shared page was never used.");
            Require(Tags(() => Absent(absent: true)) is { Complete: true, Unsearched: true, Tables: [{ Module: Tagged }] } && !Snapshot().Contains("read absent"),
                "A table that may be on an absent page must be reported.");
            Require(Tags(() => Absent(protect: 8, absent: true)) is { Unsearched: false, Tables: [{ Module: Tagged }] }, "A page that was never written has no table in use.");
            Require(Tags(() => Put(Tagged + 0x341, 'x', 1)).Tables.Length == 0, "Only the exact export name is a tag table.");
            foreach (var (offset, value) in new (uint, uint)[]
                { (0x248, 0x380), (0x248, 0x2FC0), (0x248, 0x600000), (0x214, 2), (0x264, 0x600000), (0x220, 0x2FFC), (0x108, 0x600000) })
                Require(Tags(() => Put(Tagged + offset, value, 4)) is { Complete: true, Tables.Length: 0 }, $"An export outside the image must be ignored ({offset:X}, {value:X}).");

            Require(Tags(() => { Put(Tagged + 0xD0, 0x300000, 4); Put(Tagged + 0x248, (uint)(TagBuffer - Tagged), 4); }) is { Complete: true, Tables.Length: 0 },
                "A header that overstates the image size must not lead into other memory.");

            var tags = Tags(() =>
            {
                Put(Tagged + 0x100A, 7, 2); // a later minor version
                const ulong sites = TagBuffer + 0x2000;
                Put(Tagged + 0x1038, sites);
                Put(Tagged + 0x1040, 2, 4);
                Put(Tagged + 0x1044, 4, 4);
                Put(Tagged + 0x1048, 5, 4); // call sites that didn't fit
                Put(Tagged + 0x1050, TagBuffer + 0x3000);
                Put(Tagged + 0x1058, 0x100);
                Put(sites + 128, TagBuffer + 0x3800);
                for (var i = 0; i < 4; i++) Put(TagBuffer + 0x3800 + (ulong)i, "Pool"[i], 1);
                Put(sites + 128 + 12, 200, 2); // more frames than a record holds
                Put(sites + 128 + 16, Tagged + 0x123);
                TagShard(Tagged, 0, TagBuffer, 16, (NtHeap + 0x210, 0x100, 0x456), (0, 9, 9), (NtHeap + 0x210, 0x100, 0x456),
                    (NtLarge + 0x40 | 1, 0x2FB0, 1), (Large, 0x2F00, 0), (Other | 4, 0x4000, 0x10), (View | 8 | 2, 3, 0x20), (Other + 0x100 | 12, 0x40, 0x30),
                    (PageSegment + 0x4040 | 1, 0x40, 2));
                TagShard(Tagged, 1, TagBuffer + 0x1000, 8, (NtHeap + 0x210, 0x100, 0x789));
                Put(Tagged + 0x1080, 3, 4);                    // stopped while changing the table
                Put(Tagged + 0x1080 + 24, 0x7000000);          // the inactive buffer was freed
                Put(Tagged + 0x1080 + 32, 8, 4);
                Put(Tagged + 0x1080 + 48, uint.MaxValue, 4);   // a damaged live count
                for (var i = 0u; i < 3; i++) Put(Tagged + 0x10C0 + 52 + 4 * i, i + 1, 4);
            });
            var table = tags.Tables.Single();
            Require(tags.Complete && Problem(table).Length == 0 && table is { Module: Tagged, Address: Tagged + 0x1000, Entries: 7, Inner: 1, Repeated: 1,
                Dropped: 1, Replaced: 2, UntrackedFrees: 3, SiteOverflows: 5, BusyShards: 1, Layer: 2, StackThreshold: 4096 } &&
                NativeMemoryLedger.Text(table.Label, LedgerTagTable.LabelLength) == "Test module", $"The table's counts are wrong: {Problem(table)} {table.Entries} entries.");
            (ulong, ulong, ulong, LedgerTagKind, uint)[] expected =
            [
                (NtHeap + 0x210, 0x100, Tagged + 0x456, LedgerTagKind.Heap, LedgerTagEntry.NoSite), (NtLarge + 0x40, 0x2FB0, 0, LedgerTagKind.Heap, 1),
                (Large, 0x2F00, 0, LedgerTagKind.Heap, LedgerTagEntry.NoSite), (Other, 0x4000, Tagged + 0x10, LedgerTagKind.VirtualAlloc, LedgerTagEntry.NoSite),
                (View, 3 << 20, Tagged + 0x20, LedgerTagKind.Mapped, LedgerTagEntry.NoSite), (PageSegment + 0x4040, 0x40, 0, LedgerTagKind.Heap, LedgerTagEntry.NoSite),
                (NtHeap + 0x210, 0x100, Tagged + 0x789, LedgerTagKind.Heap, LedgerTagEntry.NoSite)
            ];
            Require(tags.Entries.Select(entry => (entry.Address, entry.Bytes, entry.Caller, entry.Kind, entry.Site)).SequenceEqual(expected) &&
                tags.Entries.Count(entry => entry.SizeInMib != 0) == 1, "Entries must keep their kind, size, caller and call site.");
            var site = tags.Sites[1];
            Require(tags.Sites.Length == 2 && site.FrameCount == LedgerTagSite.FrameLimit && site.Frames[0] == Tagged + 0x123 &&
                NativeMemoryLedger.Text(site.Name, LedgerTagSite.NameLength) == "Pool", "Call site records must be read within their limits.");
            Require(tags.Memory.Select(item => (item.Address, item.Bytes)).Order().SequenceEqual(new (ulong, ulong)[]
                { (TagBuffer, 0x100), (TagBuffer + 0x1000, 0x80), (TagBuffer + 0x2000, 0x200), (TagBuffer + 0x3000, 0x100), (0x7000000, 0x80) }.Order()),
                "All of the table's memory must be listed, also a buffer that may be gone.");

            tags = Tags(() =>
            {
                TagShard(Tagged, 0, TagBuffer, 16, (Large, 0x2F00, 1));
                TagModule(Tagged2, 1);
                TagShard(Tagged2, 0, TagBuffer + 0x1000, 16, (NtHeap + 0x210, 0x100, 1));
            });
            Require(tags.Tables.Length == 2 && tags.Entries.Select(entry => (entry.Table, entry.Address)).SequenceEqual(new (uint, ulong)[] { (0, Large), (1, NtHeap + 0x210) }),
                "Each module's table must be read.");

            // A buffer has pages that were never used. Only an entry on one of them would be missed.
            foreach (var (page, live, missed) in new (ulong, uint, bool)[] { (0x1000, 1, false), (0x1000, 2, true), (0x2000, 1, true) })
            {
                tags = Tags(() =>
                {
                    TagShard(Tagged, 0, TagBuffer, 512, (Large, 0x2F00, 0));
                    Put(Tagged + 0x1080 + 48, live, 4);
                    Put(Tagged + 0x1038, TagBuffer + 0x2000);
                    Put(Tagged + 0x1040, 1, 4);
                    Put(Tagged + 0x1044, 1, 4);
                    Regions.Single(region => region.Address == TagBuffer).Absent.Add(TagBuffer + page);
                });
                Require(tags.Entries.Single().Address == Large && Problem(tags.Tables.Single()).Contains("outside the working set", StringComparison.Ordinal) == missed &&
                    !Snapshot().Contains("read absent"), $"Absent page {page:X} with {live} live: {Problem(tags.Tables.Single())}");
            }

            tags = Tags(() =>
            {
                const uint count = 2_000_001;
                Add(0x6000000, 0x2000000);
                TagShard(Tagged, 0, 0x6000000, count);
                var data = System.Runtime.InteropServices.MemoryMarshal.Cast<byte, ulong>(Regions.Single(region => region.Address == 0x6000000).Data.AsSpan());
                for (var i = 0; i < count; i++) data[2 * i] = 0x10000000 + 16 * (ulong)i;
            });
            Require(tags is { Complete: true, Entries.Length: 2_000_000 } && Problem(tags.Tables.Single()).Contains("too many", StringComparison.Ordinal),
                "The number of tagged allocations must be limited, and the table must say so.");

            foreach (var (name, change) in new (string, Action)[]
            {
                ("number of sites", () => { Add(0x6000000, 0x2000000); Put(Tagged + 0x1038, 0x6000000); Put(Tagged + 0x1040, 200_001, 4); Put(Tagged + 0x1044, 200_001, 4); }),
                ("magic", () => Put(Tagged + 0x1000, 0)), ("major version", () => Put(Tagged + 0x1008, 2, 2)), ("shard count", () => Put(Tagged + 0x1018, 5000, 4)),
                ("shard count for its module", () => { Add(Tagged + 0x3000, 0x3000); Put(Tagged + 0x1018, 200, 4); }),
                ("entry size", () => Put(Tagged + 0x1020, 8, 4)), ("shard size", () => Put(Tagged + 0x101C, 0, 4)),
                ("active buffer", () => Put(Tagged + 0x1084, 2, 4)), ("buffer address", () => TagShard(Tagged, 0, 0x7000000, 4)),
                ("buffer size", () => TagShard(Tagged, 0, TagBuffer, uint.MaxValue)),
                ("copy size", () => { Add(0x6000000, 0x9000000); TagShard(Tagged, 0, 0x6000000, 0x900000); }),
                ("sites", () => { Put(Tagged + 0x1038, 0x7000000); Put(Tagged + 0x1040, 1, 4); Put(Tagged + 0x1044, 1, 4); })
            })
            {
                tags = Tags(change);
                Require(Problem(tags.Tables.Single()).Length != 0 && tags.Entries.Length == 0, $"A table with a wrong {name} must be reported.");
            }
        }

        private static void AlwaysResumes(string library)
        {
            // Failure, and whether the region ledger survives it.
            foreach (var (failure, partial) in new[]
            {
                ("open", false), ("counter1", false), ("create", false), ("suspend", false), ("counter2", false), ("region", false), ("pages", true),
                ("read", true), ("peb", true), ("layout", true), ("slow", false)
            })
            {
                Script();
                var capture = Walk(library, failure);
                CheckReleased(failure);
                Require(capture.Summary.Status == (partial ? 1u : 2u) && (capture.Reason + capture.HeapReason).Length != 0,
                    $"Failure '{failure}' gave status {capture.Summary.Status}: {capture.Reason} {capture.HeapReason}");
                if (partial) CheckSums(Ledger(capture));
                if (failure == "slow")
                    Require(Snapshot().IndexOf("resume") is >= 0 and var resumed && resumed < Snapshot().IndexOf("slept"),
                        "The time limit must resume the process even while a call is stuck.");
            }

            // The time runs out before the suspend call, which must then not be made.
            Script();
            var late = Walk(library, "late");
            CheckReleased("late");
            Require(late.Summary.Status == 2 && late.Reason.Contains("limit", StringComparison.Ordinal) && !Snapshot().Contains("suspend"),
                $"The process must not be suspended after the time limit: {late.Summary.Status} {late.Reason}");

            Script();
            Throws<TargetNotResumedException>(() => Walk(library, "resume"), "A process that may still be suspended must be reported as such.");
        }

        private static void Cancellation(string library)
        {
            Script();
            using (var before = new CancellationTokenSource())
            {
                before.Cancel();
                Throws<OperationCanceledException>(() => Walk(library, token: before.Token), "Cancellation must be reported.");
                Require(!Snapshot().Contains("create") && !Snapshot().Contains("suspend"), "A cancelled capture must not suspend the process.");
            }
            using (cancel = new CancellationTokenSource())
            {
                Throws<OperationCanceledException>(() => Walk(library, "cancel", token: cancel.Token), "Cancellation during the walk must be reported.");
                CheckReleased("cancel");
            }
            cancel = null;
        }

        private static void CheckReleased(string failure)
        {
            var log = Snapshot();
            Require(log.Count(call => call == "resume") == log.Count(call => call == "created") &&
                log.Count(call => call == "close") == log.Count(call => call == "opened"),
                $"After failure '{failure}' every handle must be closed once, which resumes the process: {string.Join(' ', log.Where(call => call is not "read" and not "region"))}");
        }

        private static string FirstError(LedgerHeap heap) => new string(heap.FirstError, 0, LedgerHeap.ErrorLength).TrimEnd('\0');
        private static List<string> Snapshot() { lock (Gate) return [.. Calls]; }
        private static void Log(string call) { lock (Gate) Calls.Add(call); }
        private static bool Fails(string name) => fault == name;

        // ---- The process's memory ----

        private static Memory Add(ulong address, ulong bytes, uint state = Commit, uint protect = 4, uint type = Private, ulong? allocation = null)
        {
            var memory = new Memory(address, bytes, allocation ?? address, state, state == Commit ? protect : 0, type);
            Regions.Add(memory);
            return memory;
        }

        private static void Put(ulong address, ulong value, int bytes = 8)
        {
            var memory = Regions.Single(region => address >= region.Address && address + (ulong)bytes <= region.Address + (ulong)region.Data.Length);
            for (var i = 0; i < bytes; i++) memory.Data[address - memory.Address + (ulong)i] = (byte)(value >> (8 * i));
        }

        private static void Link(ulong head, params ulong[] items)
        {
            ulong[] ring = [head, .. items];
            for (var i = 0; i < ring.Length; i++)
            {
                Put(ring[i], ring[(i + 1) % ring.Length]);
                Put(ring[i] + 8, ring[(i + ring.Length - 1) % ring.Length]);
            }
        }

        private static void Script(byte rangeFlags = 0x02)
        {
            Regions.Clear();
            Add(Peb, 0x2000);
            Put(Peb + 0x10, 2, 4);
            Put(Peb + 0x20, Peb + 0x1000);
            Put(Peb + 0x1000, NtHeap);
            Put(Peb + 0x1008, SegmentHeap);
            Add(Teb, 0x3000);
            Put(Teb + 0x1478, Stack);
            Put(Teb + 0x10, Stack + 0xC000);
            Add(Stack, 0xB000, Reserve);
            Add(Stack + 0xB000, 0x1000, protect: 0x104, allocation: Stack).Absent.Add(Stack + 0xB000);
            Add(Stack + 0xC000, 0x4000, allocation: Stack);
            Add(App, 0x3000, protect: 2, type: Image).Shared.Add(App + 0x1000);
            Add(View, 0x2000, type: Mapped).Shared.Add(View + 0x1000);
            Add(Other, 0x4000);
            Add(Shadow, 0x1000, protect: 0x102).Absent.Add(Shadow);
            Add(Shadow + 0x1000, 0x1000, protect: 2, allocation: Shadow);
            Add(Ntdll, 0x2000, protect: 2, type: Image).Shared.UnionWith([Ntdll, Ntdll + 0x1000]);
            Put(Ntdll + 0x1000, NtKey, 4);
            Put(Ntdll + 0x1100, HeapKey);
            Put(Ntdll + 0x1108, LfhKey);
            ScriptNtHeap();
            ScriptSegmentHeap(rangeFlags);
            Regions.Sort((left, right) => left.Address.CompareTo(right.Address));
        }

        private static void ScriptNtHeap()
        {
            Add(NtHeap, 0x4000);
            Add(NtHeap + 0x4000, 0x4000, Reserve, allocation: NtHeap);
            Put(NtHeap + 0x10, 0xFFEEFFEE, 4);
            Put(NtHeap + 0x60, 0xEEFFEEFF, 4);
            Put(NtHeap + 0x28, NtHeap);
            Put(NtHeap + 0x30, NtHeap);
            Put(NtHeap + 0x40, NtHeap + 0x200);
            Put(NtHeap + 0x48, NtHeap + 0x8000);
            Link(NtHeap + 0x78, NtHeap + 0x18);
            // One uncommitted range, and one that Windows has emptied but not yet unlinked.
            Link(NtHeap + 0x50, NtHeap + 0x180, NtHeap + 0x1A0);
            Put(NtHeap + 0x190, NtHeap + 0x1000);
            Put(NtHeap + 0x1B0, NtHeap + 0x4000);
            Put(NtHeap + 0x1B8, 0x4000);

            NtEntry(0x200, 0x110, 1, 0x10);
            NtEntry(0x310, 0xF0, 0, 0);
            NtEntry(0x400, 0xD0, 9, 8); // the low-fragmentation container
            NtEntry(0x4D0, 0x3AF0, 0, 0);
            NtEntry(0x3FC0, 0x40, 1, 0x30); // the marker before an uncommitted range
            const ulong subsegment = NtHeap + 0x1C0;
            Put(LfhUser, subsegment);
            Put(LfhUser + 8, 0xF0E0D0C0, 4);
            Put(LfhUser + 0x10, 0x30 ^ (uint)LfhUser ^ (uint)NtHeap ^ NtKey, 4);
            Put(LfhUser + 0x20, LfhUser + 0x28);
            Put(LfhUser + 0x28, 0b0101);
            Put(subsegment, LfhUser);
            Put(subsegment + 8, 2, 2);
            Put(subsegment + 12, 4, 2);
            foreach (var block in new ulong[] { 0, 2 }) Put(LfhUser + 0x30 + block * 0x20 + 15, 0x80 | 8, 1);

            Add(NtLarge, 0x3000);
            Link(NtHeap + 0x88, NtLarge);
            Put(NtLarge + 0x20, 0x3000);
            Put(NtLarge + 0x38, 0x50, 2);
            Put(NtLarge + 0x3A, 1, 1);
        }

        private static void NtEntry(ulong offset, ulong bytes, uint flags, uint unused)
        {
            Put(NtHeap + offset + 8, bytes / 16, 2);
            Put(NtHeap + offset + 10, flags, 1);
            Put(NtHeap + offset + 15, unused, 1);
        }

        private static void ScriptSegmentHeap(byte rangeFlags)
        {
            Add(SegmentHeap, 0x1000);
            Put(SegmentHeap + 0x10, 0xDDEEDDEE, 4);
            Put(SegmentHeap + 0x28, SegmentHeap + 0x1000);
            foreach (var context in new[] { SegmentHeap + 0x100, SegmentHeap + 0x140 })
            {
                Put(context, 12, 1);
                Put(context + 1, 2, 1);
                Link(context + 8);
            }
            Add(PageSegment, 0xB000);
            Add(PageSegment + 0xB000, RangeCount * 0x1000 - 0xB000, Reserve, allocation: PageSegment);
            Link(SegmentHeap + 0x108, PageSegment);

            static void Range(uint index, byte flags, uint units, uint unused = 0)
            {
                var range = PageSegment + 0x100 + index * 0x20;
                Put(range, unused, 4);
                Put(range + 0x10, flags, 1);
                Put(range + 0x11, units, 1);
            }

            Range(2, 0x03, 2, 0x100);
            Range(4, 0x0B, 1);
            Range(5, 0x0F, 4);
            Range(9, 0x07, 1);
            Range(10, rangeFlags, 1);
            Range(11, 0x02, RangeCount - 11);

            // Low fragmentation: 8 blocks of 0x40. 4 are marked busy, of which the last was freed but not yet processed.
            const ulong lfh = PageSegment + 0x4000;
            Put(lfh, 4 | 1 << 16, 4);
            Put(lfh + 8, 8, 2);
            Put(lfh + 12, (0x40 | 0x40 << 16) ^ unchecked((uint)LfhKey) ^ (uint)(lfh >> 12), 4);
            Put(lfh + 16, 0b1111 | 0b0010UL << 32);
            Put(lfh + 0x40 + 2 * 0x40 - 2, 0x10, 2);

            // Variable size: a large block, a small block, a free chunk, a chunk Windows marks to be skipped, and a free chunk.
            const ulong first = PageSegment + 0x5030, limit = 0x3FD0;
            Put(PageSegment + 0x5020, limit / 16, 2);
            static void Chunk(ulong offset, ulong bytes, bool allocated, ulong bits = 0)
            {
                Put(first + offset, (bytes / 16 << 16 | (allocated ? 1UL << 48 : 0)) ^ (first + offset) ^ HeapKey);
                Put(first + offset + 8, bits);
            }
            Chunk(0, 0x2000, true, 1 << 16);
            Put(first + 0x1FFE, 0x20, 2);
            Chunk(0x2000, 0x100, true);
            Chunk(0x2100, 0x200, false);
            Chunk(0x2300, 0x90, true, 1 << 17);
            Chunk(0x2390, limit - 0x2390, false);

            Add(Large, 0x3000).Absent.Add(Large + 0x2000);
            Put(SegmentHeap + 0x30, SegmentHeap + 0x800);
            Put(SegmentHeap + 0x38, SegmentHeap + 0x800);
            Put(SegmentHeap + 0x818, Large | 0x100);
            Put(SegmentHeap + 0x820, 3 << 12);
        }

        // ---- The calls ----

        [UnmanagedCallersOnly]
        private static nint OnOpen(uint pid)
        {
            if (Fails("open")) return 0;
            Log("opened");
            return ProcessHandle;
        }

        [UnmanagedCallersOnly]
        private static int OnClose(nint handle)
        {
            Log(handle == StateHandle ? "resume" : "close");
            return handle == StateHandle && Fails("resume") ? 0 : 1;
        }

        [UnmanagedCallersOnly]
        private static int OnCreateState(nint* state, nint process)
        {
            Log("create");
            if (Fails("create")) return unchecked((int)0xC0000022);
            Log("created");
            if (Fails("late")) Thread.Sleep(2200);
            *state = StateHandle;
            return 0;
        }

        [UnmanagedCallersOnly]
        private static int OnSuspend(nint state, nint process)
        {
            Log("suspend");
            return Fails("suspend") ? unchecked((int)0xC0000022) : 0;
        }

        [UnmanagedCallersOnly]
        private static int OnCounter(nint process, void* identity, ulong* bytes)
        {
            Log("counter");
            if (Fails($"counter{++counters}")) return 0;
            *bytes = 0x8000 + 4096 * (ulong)Regions.Where(region => region.State == Commit)
                .Sum(region => (long)region.Bytes / 4096 - region.Shared.Count - region.Absent.Count);
            return 1;
        }

        [UnmanagedCallersOnly]
        private static nuint OnQueryRegion(nint process, ulong address, BasicInformation* result)
        {
            Log("region");
            if (Fails("region") && address >= Other) return 0;
            *result = default;
            var region = Regions.FirstOrDefault(item => item.Address + item.Bytes > address);
            if (region is null || region.Address > address)
            {
                (result->Base, result->Bytes, result->State) = (address, (region?.Address ?? MaximumAddress) - address, Free);
            }
            else
            {
                (result->Base, result->AllocationBase, result->Bytes) = (region.Address, region.Allocation, region.Bytes);
                (result->State, result->Protect, result->Type) = (region.State, region.Protect, region.Type);
            }
            return (nuint)sizeof(BasicInformation);
        }

        [UnmanagedCallersOnly]
        private static int OnQueryPages(nint process, ulong* pages, uint bytes)
        {
            Log("pages");
            if (Fails("pages")) return 0;
            if (Fails("cancel")) cancel?.Cancel();
            if (Fails("slow") && !slept)
            {
                slept = true;
                Thread.Sleep(3000);
                Log("slept");
            }
            for (var i = 0u; i < bytes / 16; i++)
            {
                var address = pages[2 * i];
                var region = Regions.Single(item => address >= item.Address && address < item.Address + item.Bytes);
                pages[2 * i + 1] = region.Absent.Contains(address) ? 0 : region.Shared.Contains(address) ? 0x8001u : 1u;
            }
            return 1;
        }

        [UnmanagedCallersOnly]
        private static int OnRead(nint process, ulong address, byte* buffer, nuint bytes, nuint* read)
        {
            Log("read");
            *read = 0;
            foreach (var region in Regions)
                foreach (var page in region.Absent)
                    if (address < page + 4096 && address + bytes > page) Log("read absent");
            if (Fails("read") || (unreadable != 0 && address < unreadable + 4096 && address + bytes > unreadable)) return 0;
            while (*read < bytes)
            {
                var at = address + *read;
                if (Regions.FirstOrDefault(item => at >= item.Address && at < item.Address + (ulong)item.Data.Length) is not { } region) return 0;
                var offset = (int)(at - region.Address);
                var part = Math.Min(region.Data.Length - offset, (int)(bytes - *read));
                region.Data.AsSpan(offset, part).CopyTo(new Span<byte>(buffer + *read, part));
                *read += (nuint)part;
            }
            return 1;
        }

        [UnmanagedCallersOnly]
        private static uint OnThreads(uint pid, LedgerThread* threads, uint capacity)
        {
            if (capacity > 0) threads[0] = new() { ThreadId = 7, Teb = Teb, StartAddress = App + 0x10 };
            return 1;
        }

        [UnmanagedCallersOnly]
        private static ulong OnPeb(nint process) => Fails("peb") ? 0 : Peb;

        [UnmanagedCallersOnly]
        private static int OnSameMachine(nint process) => 1;

        [UnmanagedCallersOnly]
        private static int OnMapping(nint process, ulong address, char* path, uint characters)
        {
            Log("mapping");
            var name = address < View ? @"C:\app\app.exe" : address < Other ? @"C:\app\data.bin" : @"C:\Windows\System32\ntdll.dll";
            name.AsSpan().CopyTo(new Span<char>(path, (int)characters));
            path[name.Length] = '\0';
            return 1;
        }

        [UnmanagedCallersOnly]
        private static int OnLayout(char* pdb, uint* layout, char* error, uint characters)
        {
            Log("layout");
            if (Fails("layout"))
            {
                "No layout.\0".AsSpan().CopyTo(new Span<char>(error, (int)characters));
                return 0;
            }
            for (var i = 0; i < Fields.Length; i++) layout[i] = Offsets.GetValueOrDefault(Fields[i]);
            return 1;
        }
    }
}
