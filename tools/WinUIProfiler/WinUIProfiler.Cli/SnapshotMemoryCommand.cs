using System.Globalization;
using System.Text;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

// Prints the memory ledger stored with a snapshot: where the process's private working set went.
internal static class SnapshotMemoryCommand
{
    internal static async Task<int> RunAsync(string file, bool json, TextWriter output, CancellationToken token)
    {
        Guid captureId;
        MemoryLedger? ledger;
        string? stored = null;
        long? blocksStored = null;
        if (await IsSessionAsync(file, token).ConfigureAwait(false))
        {
            var latest = SessionFile.ReadLatestMemoryLedger(file, token)
                ?? throw new InvalidDataException("The session file has no snapshots.");
            (captureId, ledger, stored) = (latest.CaptureId, latest.Ledger, latest.StoredDetail);
            blocksStored = latest.BlocksStored;
        }
        else
        {
            var data = await SnapshotViewerData.LoadAsync(file, token).ConfigureAwait(false);
            (captureId, ledger) = (data.Document.CaptureId, data.Document.MemoryLedger);
        }

        if (json)
        {
            SnapshotCommands.WriteJson(output, new
            {
                schemaVersion = 1, command = "snapshot memory", captureId, status = ledger?.Status ?? "notCaptured",
                note = ledger is null ? MemoryLedger.NotCaptured : NotStored(ledger, stored),
                visibleDifferencePercent = ledger?.VisibleDifferencePercent, storedDetail = stored, blocksStored, ledger
            });
        }
        else
        {
            WriteText(output, captureId, ledger, stored, blocksStored, token);
        }
        return 0;
    }

    // One line for a snapshot that was just taken.
    internal static string Summary(SavedMemorySummary? memory)
    {
        if (memory is null) return MemoryLedger.NotCaptured;
        if (memory.Status == MemoryLedger.Failed) return $"Memory could not be measured: {memory.Reason}";
        var text = $"Memory: {Megabytes(memory.TotalBytes)} private working set; {Megabytes(memory.VisibleBytes)} found by the page walk";
        if (memory.CounterBefore is { } counter) text += $", {Megabytes(counter)} reported by Windows";
        text += $"; app paused {memory.SuspendedMs.ToString("N0", CultureInfo.InvariantCulture)} ms.";
        if (memory.HeapDetail != MemoryLedger.Available) text += $" Heap detail is unavailable: {memory.HeapDetailReason}";
        else if (memory.Status == MemoryLedger.Partial) text += $" Incomplete: {memory.Reason}";
        return NotStored(memory.Stored) is { } missing ? $"{text} {missing}" : text;
    }

    private static async Task<bool> IsSessionAsync(string file, CancellationToken token)
    {
        var header = new byte[16];
        await using var stream = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        var read = await stream.ReadAtLeastAsync(header, header.Length, throwOnEndOfStream: false, token).ConfigureAwait(false);
        return read == header.Length && Encoding.ASCII.GetString(header) == "SQLite format 3\0";
    }

    private static void WriteText(TextWriter output, Guid captureId, MemoryLedger? ledger, string? stored, long? blocksStored,
        CancellationToken token)
    {
        output.WriteLine($"Snapshot {captureId:D}");
        if (ledger is null)
        {
            output.WriteLine(MemoryLedger.NotCaptured);
            return;
        }
        if (ledger.Status == MemoryLedger.Failed)
        {
            output.WriteLine($"Memory could not be measured: {ledger.Reason}");
            return;
        }

        output.WriteLine($"Private working set: {Kilobytes(ledger.TotalBytes)} ({ledger.Status})");
        if (ledger.CounterBefore is { } counter)
            output.WriteLine(string.Create(CultureInfo.InvariantCulture,
                $"  Windows counter before the walk {Kilobytes(counter)}; pages found {Kilobytes(ledger.VisibleBytes)} ({ledger.VisibleDifferencePercent:+0.00;-0.00;0.00}%)"));
        else
            output.WriteLine($"  Windows counter unavailable; pages found {Kilobytes(ledger.VisibleBytes)}");
        output.WriteLine(string.Create(CultureInfo.InvariantCulture,
            $"  Measured {(ledger.Phase == MemoryLedger.BeforeInjection ? "before" : "after")} the profiler loaded into the app; app paused {ledger.SuspendedMs:N0} ms"));
        if (ledger.Reason is { } reason) output.WriteLine($"  {reason}");
        if (ledger.HeapDetail != MemoryLedger.Available) output.WriteLine($"  Heap detail is unavailable: {ledger.HeapDetailReason}");

        output.WriteLine();
        WriteRows(output, ledger.Rows, token);

        output.WriteLine();
        output.WriteLine($"Not counted above: {Kilobytes(ledger.NonResidentLiveBytes)} of live heap blocks on pages outside the working set.");
        if (ledger.UnknownRanges.Count > 0)
        {
            output.WriteLine("Unknown ranges:");
            foreach (var range in ledger.UnknownRanges)
                output.WriteLine($"{Kilobytes(range.Bytes),16}  {range.Address} length {range.Length.ToString("N0", CultureInfo.InvariantCulture)}, allocation {range.Allocation}");
        }
        if (ledger.OmittedUnknownRanges > 0)
            output.WriteLine($"{ledger.OmittedUnknownRanges.ToString("N0", CultureInfo.InvariantCulture)} unknown ranges ({Kilobytes(ledger.OmittedUnknownBytes)}) are not listed.");
        if (blocksStored is { } blocks)
            output.WriteLine($"Heap blocks stored in the session: {blocks.ToString("N0", CultureInfo.InvariantCulture)} of {ledger.BlockCount.ToString("N0", CultureInfo.InvariantCulture)}");
        // A ledger cut to its top rows already says so in its notes.
        if (NotStored(ledger, stored) is { } missing && !ledger.Notes.Contains(missing)) output.WriteLine(missing);
        foreach (var note in ledger.Notes) output.WriteLine(note);
        if (ledger.Attribution is { } attribution) WriteAttribution(output, attribution, token);
        foreach (var binary in ledger.Binaries)
            output.WriteLine($"{binary.Path} version {binary.Version ?? "unknown"} SHA-256 {binary.Sha256 ?? "unavailable"}");
    }

    private static void WriteRows(TextWriter output, IReadOnlyList<MemoryLedgerRow> rows, CancellationToken token, int maximum = int.MaxValue)
    {
        var children = rows.ToLookup(row => row.ParentId ?? "");
        void Write(string parent, int depth)
        {
            var ordered = children[parent].OrderByDescending(row => row.Bytes).ToArray();
            foreach (var row in ordered.Take(maximum))
            {
                token.ThrowIfCancellationRequested();
                output.WriteLine($"{Kilobytes(row.Bytes),16}  {new string(' ', 2 * depth)}{row.Name}{(row.Heuristic ? " (estimated)" : "")}");
                Write(row.Id, depth + 1);
            }
            if (ordered.Length > maximum)
                output.WriteLine($"{Kilobytes(ordered.Skip(maximum).Sum(row => row.Bytes)),16}  {new string(' ', 2 * depth)}{(ordered.Length - maximum).ToString("N0", CultureInfo.InvariantCulture)} more rows (use --json to list them)");
        }
        Write("", 0);
    }

    private static void WriteAttribution(TextWriter output, MemoryAttribution attribution, CancellationToken token)
    {
        static string Percent(double value) => value.ToString("N1", CultureInfo.InvariantCulture) + "%";
        static string Count(long value) => value.ToString("N0", CultureInfo.InvariantCulture);
        var coverage = attribution.Coverage;
        output.WriteLine();
        output.WriteLine("By layer, type and call site:");
        WriteRows(output, attribution.Rows, token, 15);
        output.WriteLine();
        output.WriteLine($"Belongs to one layer: {Percent(coverage.LayerPercent)}; with memory shared by all layers: {Percent(coverage.LayerOrSharedPercent)}");
        output.WriteLine($"Has a type, call site or category: {Percent(coverage.DetailPercent)} (types {Kilobytes(coverage.TypeBytes)}, functions {Kilobytes(coverage.FunctionBytes)}, " +
            $"addresses only {Kilobytes(coverage.CallSiteBytes)}, categories {Kilobytes(coverage.CategoryBytes)}, unnamed {Kilobytes(coverage.UnnamedBytes)})");
        if (attribution.Unnamed.Count > 0) output.WriteLine("Largest parts without a layer or a name:");
        foreach (var part in attribution.Unnamed)
            output.WriteLine($"{Kilobytes(part.Bytes),16}  {part.What}{(part.Where is null ? "" : $" ({part.Where})")}");
        foreach (var table in attribution.TagTables)
        {
            output.WriteLine($"Tags of {table.Module}: {Count(table.Matched)} of {Count(table.HeapEntries)} heap entries matched, {Count(table.SizeMismatches)} with another size, " +
                $"{Count(table.WithoutBlock)} without a block; {Count(table.RegionEntries)} other entries hold {Kilobytes(table.RegionBytes)}; " +
                $"tables use {Kilobytes(table.TrackingBytes)}");
            if (table.Problem is { } problem) output.WriteLine($"  {problem}");
            if (table.Dropped + table.Replaced + table.UntrackedFrees + table.SiteOverflows > 0)
                output.WriteLine($"  Incomplete: {Count(table.Dropped)} dropped, {Count(table.Replaced)} replaced, {Count(table.UntrackedFrees)} untracked frees, {Count(table.SiteOverflows)} without a site");
        }
        var stacks = attribution.HeapStacks;
        output.WriteLine(stacks.Available
            ? $"Call stacks: {Count(stacks.BlocksMatched)} blocks named from one, {Count(stacks.BlocksWithoutStack)} had none, {Count(stacks.SizeMismatches)} had another size"
            : $"Call stacks: {stacks.Reason}");
        if (attribution.MissingSymbols.Count > 0) output.WriteLine($"No symbols for: {string.Join(", ", attribution.MissingSymbols.Select(Path.GetFileName))}");
        foreach (var note in attribution.Notes) output.WriteLine(note);
    }

    private static string? NotStored(MemoryLedger ledger, string? stored) =>
        NotStored(ledger.Detail == MemoryLedger.SummaryDetail ? "summary" : ledger.Status == MemoryLedger.Failed ? null : stored);

    private static string? NotStored(string? stored) => stored switch
    {
        "regions" => "Heap blocks: Not stored: size limit.",
        "rows" => "Regions and heap blocks: Not stored: size limit.",
        "summary" => "Rows below the top level, regions and blocks: Not stored: size limit.",
        _ => null
    };

    private static string Kilobytes(long bytes) => $"{(bytes / 1024.0).ToString("N1", CultureInfo.InvariantCulture)} KB";
    private static string Megabytes(long bytes) => $"{(bytes / 1048576.0).ToString("N2", CultureInfo.InvariantCulture)} MB";
}
