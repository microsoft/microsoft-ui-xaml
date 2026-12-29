using System.Diagnostics;
using System.Globalization;
using System.Security.Cryptography;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Symbols;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

namespace WinUIProfiler.Engine.Target;

// The full lists behind a ledger. They go only into the session recording. Paths are by allocation address.
internal sealed record MemoryLedgerDetail(LedgerRegion[] Regions, LedgerHeap[] Heaps, LedgerBlock[] Blocks,
    IReadOnlyDictionary<ulong, string> Paths, MemoryNameList? Names = null, MemoryObjectDetail? Objects = null);

internal sealed record MemoryLedgerCapture(MemoryLedger Ledger, MemoryLedgerDetail? Detail);

// The PDB of this computer's ntdll.dll, which describes the heap structures.
internal sealed record NtdllSymbols(string? Path, string? Identity, string? Problem);

// What one walk of the target measured. Building the rows happens later, without holding up the target.
internal sealed record MemoryMeasurement(ProcessInstanceKey Target, string Phase, NtdllSymbols Symbols, DateTime StartUtc,
    long StartQpc, NativeLedgerCapture? Native, string? Problem, HeapStackSnapshot? Stacks = null, string? NoStacksReason = null,
    MemoryObjectCapture? Objects = null, string? NoObjectsReason = null, IReadOnlyList<WarpRegion>? Warp = null)
{
    // A walk that failed early has no end time.
    internal TimeSpan Age => Stopwatch.GetElapsedTime(Native?.Summary.EndQpc is > 0 and var end ? (long)end : StartQpc);
}

// The walk made before the TAP was injected. Only the first snapshot can use it, and only while it is recent.
internal sealed class PendingMemory
{
    internal static readonly TimeSpan MaximumAge = TimeSpan.FromSeconds(15);
    private MemoryMeasurement? value;
    internal void Set(MemoryMeasurement measurement) => Volatile.Write(ref value, measurement);
    internal MemoryMeasurement? Take() => Interlocked.Exchange(ref value, null) is { } taken && taken.Age <= MaximumAge ? taken : null;
    internal void DropStale()
    {
        if (Volatile.Read(ref value) is { } held && held.Age > MaximumAge) Interlocked.CompareExchange(ref value, null, held);
    }
}

internal static class MemoryLedgerCollector
{
    private const int MaximumChildren = 256;
    private const long Page = 4096;
    private const string NotStoredForSize = "Not stored: size limit.";
    // The DLLs whose identity decides whether a capture came from known WinUI and compositor builds.
    private static readonly string[] BinaryPrefixes =
        ["Microsoft.UI.Xaml", "Microsoft.UI.Composition", "Microsoft.UI.Input", "Microsoft.DirectUI", "dcompi", "dwmcorei", "CoreMessagingXP"];

    internal static string DefaultSymbolPath => $"srv*{SymbolPaths.DefaultCache}*https://msdl.microsoft.com/download/symbols";

    internal static Task<NtdllSymbols> FindSymbolsAsync(CancellationToken token) => Task.Run(() =>
    {
        try
        {
            if (PeIdentity.Read(Path.Combine(Environment.SystemDirectory, "ntdll.dll")) is not { } identity)
            {
                return new NtdllSymbols(null, null, "ntdll.dll has no PDB identity.");
            }

            using var resolver = new SymbolResolver(DefaultSymbolPath, cancellationToken: token);
            var path = resolver.Locate(identity, token);
            return new NtdllSymbols(path, identity.Key, path is null ? $"The symbols for {identity.Key} were not found." : null);
        }
        catch (Exception error) when (error is not OperationCanceledException and not OutOfMemoryException)
        {
            return new NtdllSymbols(null, null, Shorten($"The ntdll symbols could not be loaded: {error.Message}"));
        }
    }, token);

    // Suspends the target. Returns or throws only after it was resumed; TargetNotResumedException is the exception.
    // Any other failure becomes a measurement without data, so it never fails a connection or a tree snapshot.
    internal static MemoryMeasurement Measure(string libraryPath, ProcessInstanceKey target, NtdllSymbols symbols, string phase,
        CancellationToken token)
    {
        var utc = DateTime.UtcNow;
        var qpc = Stopwatch.GetTimestamp();
        try
        {
            var native = NativeMemoryLedger.Capture(libraryPath, target, symbols.Path, token);
            return new(target, phase, symbols, utc, qpc, native, native.Summary.Status == 2 ? native.Reason : null);
        }
        catch (Exception error) when (error is not OperationCanceledException and not OutOfMemoryException and not TargetNotResumedException)
        {
            return new(target, phase, symbols, utc, qpc, null, error.Message);
        }
    }

    // injected holds the full paths of the DLLs the profiler loads into the target. Without names, code is shown as addresses.
    // tree has the elements of the snapshot taken with it, to group memory by.
    internal static MemoryLedgerCapture Build(MemoryMeasurement measurement, IReadOnlyCollection<string> injected, CancellationToken token,
        ICodeNames? names = null, IReadOnlyList<XamlSnapshotNode>? tree = null)
    {
        if (measurement.Problem is { } problem)
        {
            return new(Failed(measurement, problem), null);
        }

        try
        {
            return new Builder(measurement, injected, names ?? new AddressNames(), tree).Build(token);
        }
        catch (Exception error) when (error is not OperationCanceledException and not OutOfMemoryException)
        {
            return new(Failed(measurement, error.Message), null);
        }
    }

    // Keeps only the top rows, for a recording too small for the rest. They still sum to the total.
    internal static MemoryLedger Summarize(MemoryLedger ledger) => ledger with
    {
        Detail = MemoryLedger.SummaryDetail,
        Rows = [.. ledger.Rows.Where(row => row.ParentId is null)],
        UnknownRanges = [],
        OmittedUnknownRanges = ledger.OmittedUnknownRanges + ledger.UnknownRanges.Count,
        OmittedUnknownBytes = ledger.OmittedUnknownBytes + ledger.UnknownRanges.Sum(range => range.Bytes),
        Breakdown = null,
        Attribution = ledger.Attribution is { } attribution ? attribution with
        {
            Rows = [.. attribution.Rows.Where(row => row.ParentId is null)],
            TagTables = [],
            Unnamed = [],
            Notes = [$"Names below the layers, tag tables and unnamed parts: {NotStoredForSize}", .. attribution.Notes.Take(63)]
        } : null,
        Objects = ledger.Objects is { } objects ? objects with
        {
            Items = [],
            Mismatches = [],
            Textures = [],
            Totals = objects.Totals with
            {
                Elements = WithoutItems(objects.Totals.Elements),
                Shared = WithoutItems(objects.Totals.Shared),
                NoUser = WithoutItems(objects.Totals.NoUser),
                OneUser = objects.Totals.OneUser is { } oneUser ? WithoutItems(oneUser) : null
            },
            Notes = [$"Objects, mismatches and textures: {NotStoredForSize}", .. objects.Notes.Take(63)]
        } : null,
        Notes = [$"Rows below the top level, regions, blocks and objects: {NotStoredForSize}", .. ledger.Notes.Take(63)]
    };

    private static MemoryObjectPart WithoutItems(MemoryObjectPart part) =>
        part with { OmittedObjects = part.Objects, OmittedResidentBytes = part.ResidentBytes };

    private static MemoryLedger Failed(MemoryMeasurement measurement, string problem)
    {
        var summary = measurement.Native?.Summary;
        var start = (long)(summary?.StartQpc ?? 0);
        start = start > 0 ? start : measurement.StartQpc;
        return new(MemoryLedger.CurrentVersion, "cpu", MemoryLedger.Failed,
            Shorten(string.IsNullOrWhiteSpace(problem) ? "The memory could not be measured." : problem),
            MemoryLedger.Unavailable, null, MemoryLedger.FullDetail, measurement.Phase, measurement.StartUtc, Stopwatch.Frequency, start,
            Math.Max(start, (long)(summary?.EndQpc ?? 0)), Age(measurement.StartUtc, measurement.Target),
            Milliseconds(summary?.SuspendedQpc ?? 0), Known(summary?.CounterBefore), Known(summary?.CounterAfter),
            0, 0, null, 0, 0, 0, measurement.Symbols.Identity, [], [], [], 0, 0, 0, 0, []);
    }

    private static long Age(DateTime utc, ProcessInstanceKey target) =>
        Math.Max(0, (utc.ToFileTimeUtc() - target.CreationTimeFileTime.GetValueOrDefault()) / TimeSpan.TicksPerMillisecond);
    private static double Milliseconds(ulong qpc) => Math.Round(1000.0 * qpc / Stopwatch.Frequency, 3);
    private static long? Known(ulong? value) => value is null or 0 or ulong.MaxValue ? null : checked((long)value.Value);
    private static string Hex(ulong value) => "0x" + value.ToString("X", CultureInfo.InvariantCulture);
    private static string Shorten(string text) => text.Length <= 1024 ? text : text[..1024];

    private sealed class Builder(MemoryMeasurement measurement, IReadOnlyCollection<string> injected, ICodeNames names,
        IReadOnlyList<XamlSnapshotNode>? tree)
    {
        private const string UseNote = "may include freed blocks not yet processed";
        private readonly NativeLedgerCapture native = measurement.Native!;
        private readonly List<MemoryLedgerRow> rows = [];
        private readonly HashSet<string> ids = new(StringComparer.Ordinal);
        private readonly Dictionary<ulong, string> paths = [];
        private readonly record struct Child(string Key, string Name, long Bytes);

        internal MemoryLedgerCapture Build(CancellationToken token)
        {
            var dos = NativeMemoryLedger.DosPaths();
            var modules = new List<(ulong Start, ulong End)>(); // the injected DLLs' images
            foreach (var mapping in native.Mappings)
            {
                var path = dos(PathOf(mapping));
                if (path.Length != 0) paths[mapping.Address] = path;
                if (injected.Contains(path, StringComparer.OrdinalIgnoreCase)) modules.Add((mapping.Address, mapping.Address + mapping.Bytes));
            }

            bool Ours(ulong address) => modules.Exists(module => address >= module.Start && address < module.End);
            var ourThreads = native.Threads.Where(thread => Ours(thread.StartAddress)).Select(thread => (ulong)thread.ThreadId).ToHashSet();
            var regions = native.Regions.Where(region => region.PrivateResidentBytes != 0).ToLookup(region =>
                region.Category == LedgerCategory.Image && Ours(region.Allocation) ||
                region.Category == LedgerCategory.Stack && ourThreads.Contains(region.Owner));
            var ours = regions[true].ToArray();
            var byCategory = regions[false].ToLookup(region => region.Category);

            var summary = native.Summary;
            var visible = checked((long)summary.VisibleBytes);
            var counter = Known(summary.CounterBefore) ?? throw new InvalidDataException("The private working set counter is unavailable.");
            var unknown = native.Unknown.Sum(range => checked((long)range.Bytes));
            var heapDetail = summary.HeapDetail != 0;
            var nonResident = heapDetail ? AddHeaps() : 0;
            AddStacks(byCategory);
            Add("image", "Images (private pages of DLLs and EXEs)", "region", "image", Files(byCategory[LedgerCategory.Image], "Image"));
            Add("mapped", "Mapped files and sections (private pages)", "region", "mapped", Files(byCategory[LedgerCategory.Mapped], "Mapped memory"));
            AddRoot("managed", "Managed heap (inferred from address reservations)", "managed", Sum(byCategory[LedgerCategory.Managed]), heuristic: true);
            AddRoot("environment", "Thread and process blocks (TEB, PEB)", "environment", Sum(byCategory[LedgerCategory.Teb]));
            Add("other", "Other VirtualAlloc memory", "region", "other", Allocations(byCategory[LedgerCategory.Other], "Allocation"));
            if (!heapDetail)
            {
                Add("private", "Heaps and other VirtualAlloc memory, not separated", "region", "private",
                    Allocations(byCategory[LedgerCategory.Private], "Allocation"));
            }

            Add("profiler", "The profiler's own DLLs and threads", "region", "profiler",
                ours.GroupBy(region => (region.Category, region.Owner)).Select(group => group.Key.Category == LedgerCategory.Stack
                    ? new Child($"stack/{group.Key.Owner}", $"Stack of thread {group.Key.Owner}", Sum(group))
                    : new Child($"image/{NameOf(group.First().Allocation, "Image")}", NameOf(group.First().Allocation, "Image"), Sum(group))));
            AddRoot("notVisible", "Charged by Windows, not visible from the process", "notVisible", Math.Max(0, counter - visible));
            AddRoot("unknown", "Unknown heap memory", "unknown", unknown);

            var total = rows.Where(row => row.ParentId is null).Sum(row => row.Bytes);
            if (total != visible + Math.Max(0, counter - visible))
            {
                throw new InvalidDataException($"The rows sum to {total:N0} bytes, but the walk found {visible:N0} bytes.");
            }

            var ranges = native.Unknown.OrderByDescending(range => range.Bytes).ThenBy(range => range.Address).ToArray();
            var omitted = ranges.Skip(MemoryLedgerCodec.MaximumUnknownRanges).ToArray();
            var utc = DateTime.FromFileTimeUtc((long)summary.StartFileTime100ns);
            var ledger = new MemoryLedger(MemoryLedger.CurrentVersion, "cpu",
                summary.Status == 0 ? MemoryLedger.Complete : MemoryLedger.Partial, NullIfEmpty(native.Reason),
                heapDetail ? MemoryLedger.Available : MemoryLedger.Unavailable, HeapProblem(), MemoryLedger.FullDetail, measurement.Phase, utc,
                checked((long)summary.QpcFrequency), checked((long)summary.StartQpc), checked((long)summary.EndQpc),
                Age(utc, measurement.Target), Milliseconds(summary.SuspendedQpc), counter, Known(summary.CounterAfter), visible, total,
                total - counter, nonResident, FaultedPages(), checked((long)summary.FailedPages), measurement.Symbols.Identity,
                Binaries(token), rows.ToArray(),
                [.. ranges.Take(MemoryLedgerCodec.MaximumUnknownRanges).Select(range => new MemoryLedgerUnknownRange(Hex(range.Address),
                    checked((long)range.Length), checked((long)range.Bytes), Hex(range.Allocation)))],
                omitted.Length, omitted.Sum(range => (long)range.Bytes), native.Regions.Length, checked((long)summary.BlockCount), Notes(heapDetail));
            var (named, list, objects) = Attribute(MemoryLedgerCodec.Validate(ledger), ours, token);
            named = AddBreakdown(named, list, objects, token);
            return new(named, new(native.Regions, native.Heaps, native.Blocks, paths, list, objects));
        }

        // The ledger stays valid without names, so a failure here only leaves them out.
        private (MemoryLedger, MemoryNameList?, MemoryObjectDetail?) Attribute(MemoryLedger ledger, LedgerRegion[] ours, CancellationToken token)
        {
            try
            {
                var attributor = new MemoryAttributor(native, paths, ours, measurement.Stacks, measurement.NoStacksReason, names, measurement.Warp);
                var (attribution, list) = attributor.Run(ledger.TotalBytes, token);
                var named = MemoryLedgerCodec.Validate(ledger with { Attribution = attribution });
                var (complete, objects) = AddObjects(named, attributor, token);
                return (complete, list, objects);
            }
            catch (Exception error) when (error is not OperationCanceledException and not OutOfMemoryException)
            {
                return (WithNote(ledger, $"The memory could not be named: {error.Message}"), null, null);
            }
        }

        private (MemoryLedger, MemoryObjectDetail?) AddObjects(MemoryLedger ledger, MemoryAttributor attributor, CancellationToken token)
        {
            const string Failure = "The objects that use the memory could not be read:";
            if (measurement.Objects is not { } capture)
            {
                return (measurement.NoObjectsReason is { } reason ? WithNote(ledger, $"{Failure} {reason}") : ledger, null);
            }

            try
            {
                var (map, detail) = MemoryObjectMapper.Build(capture, attributor.Tagged(capture.Changed), native.Blocks.Length, ledger.TotalBytes, token);
                return (MemoryLedgerCodec.Validate(ledger with { Objects = map }), detail);
            }
            catch (Exception error) when (error is not OperationCanceledException and not OutOfMemoryException)
            {
                return (WithNote(ledger, $"{Failure} {error.Message}"), null);
            }
        }

        private MemoryLedger AddBreakdown(MemoryLedger ledger, MemoryNameList? list, MemoryObjectDetail? objects, CancellationToken token)
        {
            if (list is null) return ledger;
            try
            {
                return MemoryLedgerCodec.Validate(ledger with { Breakdown = MemoryBreakdownBuilder.Build(list, objects, tree, token) });
            }
            catch (Exception error) when (error is not OperationCanceledException and not OutOfMemoryException)
            {
                return WithNote(ledger, $"The memory could not be grouped: {error.Message}");
            }
        }

        private static MemoryLedger WithNote(MemoryLedger ledger, string note) => ledger with { Notes = [.. ledger.Notes.Take(63), Shorten(note)] };

        private unsafe long AddHeaps()
        {
            long Resident(int index, int split)
            {
                fixed (LedgerHeap* heap = &native.Heaps[index]) return checked((long)heap->ResidentBytes[split]);
            }

            IEnumerable<Child> Heaps(int split) => native.Heaps.Select((heap, index) =>
                new Child(Hex(heap.Address), $"{(heap.SegmentHeap != 0 ? "Segment" : "NT")} heap {Hex(heap.Address)}", Resident(index, split)));
            long Split(int split) => Heaps(split).Sum(heap => heap.Bytes);

            var live = Split(0) + Split(1) + Split(2);
            AddRoot("heap", "Heaps", "heap", live + Split(3) + Split(4));
            AddRow("heap/live", "heap", "type", "heapLive", $"Blocks in use ({UseNote})", live);
            Add("heap/live/blocks", "Blocks in use", "type", "heapLive", Heaps(0), "heap/live");
            Add("heap/live/vsLarge", "Variable-size allocator chunks of 4 KB or more", "type", "heapLive", Heaps(1), "heap/live");
            Add("heap/live/vsSmall", $"Variable-size allocator chunks under 4 KB ({UseNote})", "type", "heapLive", Heaps(2), "heap/live", heuristic: true);
            Add("heap/overhead", "Heap headers and rounding", "type", "heapOverhead", Heaps(3), "heap");
            Add("heap/free", "Free heap memory in resident pages", "type", "heapFree", Heaps(4), "heap");

            long nonResident = 0;
            foreach (var item in native.Heaps)
            {
                var heap = item;
                nonResident = checked(nonResident + (long)(heap.NonResidentBytes[0] + heap.NonResidentBytes[1] + heap.NonResidentBytes[2]));
            }

            return nonResident;
        }

        private void AddStacks(ILookup<LedgerCategory, LedgerRegion> byCategory)
        {
            var threads = byCategory[LedgerCategory.Stack].GroupBy(region => region.Owner)
                .Select(group => new Child(group.Key.ToString(CultureInfo.InvariantCulture), $"Thread {group.Key}", Sum(group))).ToArray();
            var shadow = Allocations(byCategory[LedgerCategory.ShadowStack], "Shadow stack").ToArray();
            AddRoot("stack", "Stacks", "stack", threads.Sum(child => child.Bytes) + shadow.Sum(child => child.Bytes));
            Add("stack/threads", "Thread stacks", "type", "stack", threads, "stack");
            Add("stack/shadow", "Shadow stacks", "type", "shadowStack", shadow, "stack");
        }

        private IEnumerable<Child> Files(IEnumerable<LedgerRegion> regions, string unnamed) => regions
            .GroupBy(region => paths.GetValueOrDefault(region.Allocation) ?? Hex(region.Allocation), StringComparer.OrdinalIgnoreCase)
            .Select(group => new Child(Key(group.First().Allocation), NameOf(group.First().Allocation, unnamed), Sum(group)));

        private string Key(ulong allocation) => paths.TryGetValue(allocation, out var path) ? Path.GetFileName(path) : Hex(allocation);
        private string NameOf(ulong allocation, string unnamed) =>
            paths.TryGetValue(allocation, out var path) ? Path.GetFileName(path) : $"{unnamed} {Hex(allocation)}";

        private static IEnumerable<Child> Allocations(IEnumerable<LedgerRegion> regions, string name) => regions
            .GroupBy(region => region.Allocation)
            .Select(group => new Child(Hex(group.Key), $"{name} {Hex(group.Key)}", Sum(group)));

        private static long Sum(IEnumerable<LedgerRegion> regions) => regions.Sum(region => checked((long)region.PrivateResidentBytes));

        private void AddRoot(string id, string name, string kind, long bytes, bool heuristic = false) =>
            AddRow(id, null, "region", kind, name, bytes, heuristic);

        // Adds a row and its largest children; the rest share one row, so children always sum to their parent.
        private void Add(string id, string name, string level, string kind, IEnumerable<Child> items, string? parent = null, bool heuristic = false)
        {
            var children = items.Where(child => child.Bytes != 0).OrderByDescending(child => child.Bytes)
                .ThenBy(child => child.Key, StringComparer.Ordinal).ToArray();
            AddRow(id, parent, level, kind, name, children.Sum(child => child.Bytes), heuristic);
            var shown = children.Length > MaximumChildren ? MaximumChildren - 1 : children.Length;
            foreach (var child in children.Take(shown))
            {
                AddRow($"{id}/{child.Key}", id, "object", kind, child.Name, child.Bytes, heuristic);
            }

            if (shown < children.Length)
            {
                AddRow($"{id}/smaller", id, "object", kind, $"{children.Length - shown:N0} smaller items",
                    children.Skip(shown).Sum(child => child.Bytes), heuristic);
            }
        }

        private void AddRow(string id, string? parent, string level, string kind, string name, long bytes, bool heuristic = false)
        {
            var unique = id;
            for (var copy = 2; !ids.Add(unique); copy++) unique = $"{id}#{copy}"; // two DLLs can share a file name
            rows.Add(new(unique, parent, level, kind, name, bytes, heuristic));
        }

        private string? HeapProblem() => native.Summary.HeapDetail == 0 && measurement.Symbols.Path is null
            ? measurement.Symbols.Problem ?? "The ntdll symbols are not available."
            : NullIfEmpty(native.HeapReason);

        private long FaultedPages() => Known(native.Summary.CounterAfterReads) is { } read && Known(native.Summary.CounterAfter) is { } after
            ? Math.Max(0, read - after) / Page : 0;

        private List<string> Notes(bool heapDetail)
        {
            var notes = new List<string>
            {
                "Regions and heap blocks are stored only in a session recording, when one is running and has room.",
                "Live heap blocks outside the working set are commit. They are reported separately and are in no row."
            };
            if (measurement.Phase == MemoryLedger.AfterInjection)
            {
                // The TAP remembers its requests in an 8 MB region (ReplayGuard.h), and each request touches about seven of its pages.
                notes.Add("Memory that the profiler's DLLs allocate cannot be separated from the app's. It includes an 8 MB region under Unknown, " +
                    "of which each snapshot uses some more pages.");
            }
            else
            {
                notes.Add("Measured before this connection loaded its snapshot DLL. The process may still have been starting.");
            }

            if (heapDetail && native.Summary.HeapPagesAbsent is not 0 and var absent)
            {
                notes.Add($"{absent} pages with heap structures were outside the working set and weren't read. Heap memory that only they describe is unknown.");
            }

            if (heapDetail && native.Blocks.Count(block => block.SizeUnknown != 0) is > 0 and var unsized)
            {
                notes.Add($"The exact size of {unsized} heap blocks was outside the working set. They count as completely used.");
            }

            if (native.Threads.Count(thread => thread.TebAbsent != 0) is > 0 and var stackless)
            {
                notes.Add($"The environment blocks of {stackless} threads were outside the working set, so their stacks are in Other.");
            }

            if (FaultedPages() is > 0 and var faulted)
            {
                notes.Add($"The working set grew by {faulted} pages while the heaps were read. They aren't in this snapshot.");
            }

            return notes;
        }

        private List<MemoryLedgerBinary> Binaries(CancellationToken token)
        {
            var images = native.Regions.Where(region => region.Category == LedgerCategory.Image).Select(region => region.Allocation).ToHashSet();
            var result = new List<MemoryLedgerBinary>();
            foreach (var path in paths.Where(item => images.Contains(item.Key)).Select(item => item.Value)
                .Distinct(StringComparer.OrdinalIgnoreCase).Order(StringComparer.OrdinalIgnoreCase))
            {
                var name = Path.GetFileName(path);
                if (!name.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) || result.Count == 256 ||
                    !BinaryPrefixes.Any(prefix => name.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)))
                {
                    continue;
                }

                token.ThrowIfCancellationRequested();
                try
                {
                    using var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                    result.Add(new(path, NullIfEmpty(FileVersionInfo.GetVersionInfo(path).FileVersion), Convert.ToHexString(SHA256.HashData(file))));
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or NotSupportedException)
                {
                    result.Add(new(path, null, null));
                }
            }

            return result;
        }

        private static string? NullIfEmpty(string? text) => string.IsNullOrWhiteSpace(text) ? null : text;
        private static unsafe string PathOf(LedgerMapping mapping) => NativeMemoryLedger.Text(mapping.Path, LedgerMapping.PathLength);
    }
}
