using System.Globalization;
using WinUIProfiler.Contracts;

namespace WinUIProfiler.Engine.Target;

// Checks a memory ledger read from a file or about to be saved: above all, that every level of rows sums exactly.
internal static class MemoryLedgerCodec
{
    internal const int MaximumRows = 16384;
    internal const int MaximumUnknownRanges = 256;
    internal const int MaximumTagTables = 64;
    internal const int MaximumUnnamed = 32;
    private const int MaximumText = 2048;

    internal static MemoryLedger Validate(MemoryLedger ledger)
    {
        Check(ledger.Version == MemoryLedger.CurrentVersion && ledger.Domain == "cpu", "version is not supported");
        Check(ledger.Status is MemoryLedger.Complete or MemoryLedger.Partial or MemoryLedger.Failed, "status is unknown");
        Check(ledger.HeapDetail is MemoryLedger.Available or MemoryLedger.Unavailable, "heap detail is unknown");
        Check(ledger.Detail is MemoryLedger.FullDetail or MemoryLedger.SummaryDetail, "detail is unknown");
        Check(ledger.Phase is MemoryLedger.BeforeInjection or MemoryLedger.AfterInjection, "phase is unknown");
        Check(ledger.QpcFrequency > 0 && ledger.StartQpc >= 0 && ledger.EndQpc >= ledger.StartQpc && ledger.ProcessAgeMs >= 0 &&
            double.IsFinite(ledger.SuspendedMs) && ledger.SuspendedMs >= 0, "times are invalid");
        Check(ledger.CounterBefore is null or >= 0 && ledger.CounterAfter is null or >= 0 && ledger.VisibleBytes >= 0 &&
            ledger.TotalBytes >= 0 && ledger.NonResidentLiveBytes >= 0 && ledger.PagesFaultedByRead >= 0 && ledger.FailedPages >= 0 &&
            ledger.OmittedUnknownRanges >= 0 && ledger.OmittedUnknownBytes >= 0 && ledger.RegionCount >= 0 && ledger.BlockCount >= 0,
            "sizes are negative");
        Check(ledger.Rows is { Count: <= MaximumRows } && ledger.Rows.All(row => row is not null) &&
            ledger.UnknownRanges is { Count: <= MaximumUnknownRanges } && ledger.UnknownRanges.All(range => range is not null) &&
            ledger.Binaries is { Count: <= 256 } && ledger.Binaries.All(binary => binary is not null) &&
            ledger.Notes is { Count: <= 64 } && ledger.Notes.All(note => note is not null), "lists are missing or too long");
        Text(ledger.Reason, optional: true);
        Text(ledger.HeapDetailReason, optional: true);
        Text(ledger.Symbols, optional: true);
        foreach (var note in ledger.Notes!) Text(note);
        foreach (var binary in ledger.Binaries!)
        {
            Text(binary.Path);
            Text(binary.Version, optional: true);
            Check(binary.Sha256 is null || binary.Sha256.Length == 64 && binary.Sha256.All(char.IsAsciiHexDigit), "a file hash is invalid");
        }

        if (ledger.Status == MemoryLedger.Failed)
        {
            Check(!string.IsNullOrEmpty(ledger.Reason) && ledger.Rows!.Count == 0 && ledger.TotalBytes == 0 && ledger.VisibleBytes == 0 &&
                ledger.UnknownRanges!.Count == 0 && ledger.Attribution is null, "failure has no reason or has rows");
            return ledger;
        }

        Check(ledger.Rows!.Count > 0 && ledger.CounterBefore is { } counter && ledger.DifferenceBytes == ledger.TotalBytes - counter,
            "totals disagree with the Windows counter");
        CheckRows(ledger.Rows, ledger.TotalBytes);
        long unknown = ledger.OmittedUnknownBytes;
        foreach (var range in ledger.UnknownRanges!)
        {
            Address(range.Address);
            Address(range.Allocation);
            Check(range.Length > 0 && range.Bytes > 0 && range.Bytes <= range.Length, "an unknown range is invalid");
            unknown = Add(unknown, range.Bytes);
        }

        Check(unknown == ledger.Rows.Where(row => row is { Kind: "unknown", ParentId: null }).Sum(row => row.Bytes),
            "unknown ranges disagree with their row");
        if (ledger.Attribution is { } attribution) CheckAttribution(attribution, ledger.TotalBytes);
        return ledger;
    }

    private static void CheckAttribution(MemoryAttribution value, long total)
    {
        Check(value.Version == MemoryAttribution.CurrentVersion, "attribution version is not supported");
        Check(value.Rows is { Count: <= MaximumRows } && value.Rows.All(row => row is not null) &&
            value.TagTables is { Count: <= MaximumTagTables } && value.TagTables.All(table => table is not null) &&
            value.Unnamed is { Count: <= MaximumUnnamed } && value.Unnamed.All(item => item is not null) &&
            value.MissingSymbols is { Count: <= 64 } && value.Notes is { Count: <= 64 } && value.Coverage is not null && value.HeapStacks is not null,
            "attribution lists are missing or too long");
        foreach (var text in value.MissingSymbols!.Concat(value.Notes!)) Text(text);
        CheckRows(value.Rows!, total);
        var coverage = value.Coverage!;
        long[] layers = [coverage.LayerBytes, coverage.SharedBytes, coverage.NoLayerBytes];
        long[] names = [coverage.TypeBytes, coverage.FunctionBytes, coverage.CallSiteBytes, coverage.CategoryBytes, coverage.UnnamedBytes];
        Check(layers.Concat(names).All(bytes => bytes >= 0) && coverage.TotalBytes == total && layers.Aggregate(0L, Add) == total &&
            names.Aggregate(0L, Add) == total, "coverage does not sum to the total");
        foreach (var table in value.TagTables!)
        {
            Text(table.Module);
            Text(table.Layer);
            Text(table.Problem, optional: true);
            Check(new[] { table.HeapEntries, table.Matched, table.SizeMismatches, table.WithoutBlock, table.Repeated, table.RegionEntries, table.RegionBytes,
                table.RegionsNotFound, table.InnerEntries, table.Dropped, table.Replaced, table.UntrackedFrees, table.SiteOverflows, table.BusyShards,
                table.TrackingBytes }.All(count => count >= 0), "a tag table is invalid");
        }

        var stacks = value.HeapStacks!;
        Text(stacks.Reason, optional: true);
        Check(stacks.BlocksMatched >= 0 && stacks.BlocksWithoutStack >= 0 && stacks.SizeMismatches >= 0 && stacks.EventsLost >= 0, "call stack counts are invalid");
        foreach (var item in value.Unnamed!)
        {
            Text(item.Layer);
            Text(item.What);
            Text(item.Where, optional: true);
            Check(item.Bytes >= 0 && item.Blocks >= 0, "an unnamed part is invalid");
        }
    }

    private static void CheckRows(IReadOnlyList<MemoryLedgerRow> rows, long total)
    {
        var byId = new Dictionary<string, MemoryLedgerRow>(StringComparer.Ordinal);
        foreach (var row in rows)
        {
            Text(row.Id);
            Text(row.Kind);
            Text(row.Name);
            Check(row.Level is "region" or "layer" or "type" or "object" && row.Bytes >= 0 && byId.TryAdd(row.Id, row),
                "a row is invalid or duplicated");
        }

        var children = new Dictionary<string, long>(StringComparer.Ordinal);
        long roots = 0;
        foreach (var row in rows)
        {
            if (row.ParentId is null)
            {
                roots = Add(roots, row.Bytes);
                continue;
            }

            Check(byId.ContainsKey(row.ParentId), "a row's parent is missing");
            children[row.ParentId] = Add(children.GetValueOrDefault(row.ParentId), row.Bytes);
            var depth = 0;
            for (var parent = row.ParentId; parent is not null; parent = byId.GetValueOrDefault(parent)?.ParentId)
            {
                Check(++depth <= 8, "rows are nested too deeply or in a cycle");
            }
        }

        Check(roots == total, "top rows do not sum to the total");
        foreach (var (id, bytes) in children)
        {
            Check(byId[id].Bytes == bytes, $"rows under '{id}' do not sum to it");
        }
    }

    private static long Add(long left, long right)
    {
        Check(right <= long.MaxValue - left, "sizes overflow");
        return left + right;
    }

    private static void Address(string? value) => Check(value is { Length: > 2 and <= 18 } && value.StartsWith("0x", StringComparison.Ordinal) &&
        ulong.TryParse(value.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out _), "an address is invalid");

    private static void Text(string? value, bool optional = false) =>
        Check(value is null ? optional : value.Length is > 0 and <= MaximumText, "text is missing or too long");

    private static void Check(bool condition, string problem)
    {
        if (!condition) throw new InvalidDataException($"The snapshot's memory ledger is invalid: its {problem}.");
    }
}
