using System.Globalization;
using System.Text;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Storage;

// The latest snapshot of a session file. Ledger is null when memory was not captured with it.
public sealed record SessionMemoryLedger(Guid CaptureId, MemoryLedger? Ledger, string? StoredDetail, long BlocksStored);

public static partial class SessionFile
{
    // Null when the file has no snapshot. An older snapshot's ledger is never substituted for a missing one.
    public static SessionMemoryLedger? ReadLatestMemoryLedger(string path, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        using var connection = Open(path);
        bool HasTable(string name) =>
            Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = $name", null, ("$name", name)) != 0;
        if (!HasTable("TreeSnapshots")) return null;
        var hasLedgers = HasTable("MemoryLedgers");
        using var command = Command(connection, null, $"""
            SELECT s.CaptureId, s.Document, {(hasLedgers ? "l.StoredDetail, l.BlocksStored" : "NULL, NULL")}
            FROM TreeSnapshots s {(hasLedgers ? "LEFT JOIN MemoryLedgers l USING (CaptureId)" : "")}
            ORDER BY s.EndQpc DESC, s.CaptureId DESC LIMIT 1
            """);
        using var reader = command.ExecuteReader();
        if (!reader.Read()) return null;
        var captureId = Guid.Parse(reader.GetString(0));
        var snapshot = TreeSnapshotCodec.DecodeSaved(Encoding.UTF8.GetBytes(reader.GetString(1)), captureId: captureId, token: token);
        SessionQueries.Report(command, 1);
        return new(captureId, snapshot.MemoryLedger, reader.IsDBNull(2) ? null : reader.GetString(2), reader.IsDBNull(3) ? 0 : reader.GetInt64(3));
    }
}

// A memory ledger on its way into a session file, cut down to what fits: first without blocks, then without regions,
// then with only the top rows.
internal sealed record LedgerWrite(MemoryLedger Ledger, string StoredDetail, MemoryLedgerDetail? Detail, long IncomingBytes)
{
    internal const string Summary = "summary";
    internal const int MaximumBlocks = 2_000_000;
    // Regions and blocks may take at most this part of the file, so that they don't push out most of the recording.
    private const int DetailFraction = 4;
    private const int BlockBytes = 64;

    // available is what is left after the snapshot document, which contains the ledger's rows.
    internal static LedgerWrite Choose(MemoryLedger ledger, MemoryLedgerDetail? detail, long available, long limitBytes, long pageSize)
    {
        static long Text(string? value) => value is null ? 0 : Encoding.UTF8.GetByteCount(value);
        // Each table and index can start a page, and the first ledger also adds their definitions. Row ids are also in an index.
        long RowBytes(MemoryLedger value) => 12 * pageSize + 1024 +
            value.Rows.Sum(row => 80L + 2 * (Text(row.Id) + Text(row.ParentId) + Text(row.Name)));
        var rows = RowBytes(ledger);
        if (rows > available)
        {
            var summary = MemoryLedgerCollector.Summarize(ledger);
            return new(summary, Summary, null, RowBytes(summary));
        }

        if (detail is null) return new(ledger, "rows", null, rows);
        var room = Math.Min(available - rows, limitBytes / DetailFraction);
        var regions = detail.Regions.Sum(region => 96L + 2 * Text(detail.Paths.GetValueOrDefault(region.Allocation)));
        regions += detail.Names?.Names.Sum(name => 96L + 2 * (Text(name.Layer) + Text(name.Kind) + Text(name.Name) + Text(name.Site) + Text(name.Source))) ?? 0;
        var blocks = (long)detail.Blocks.Length * BlockBytes;
        return regions > room ? new(ledger, "rows", null, rows)
            : detail.Blocks.Length > MaximumBlocks || detail.Blocks.Length < ledger.BlockCount || regions + blocks > room || Repeats(detail)
                ? new(ledger, "regions", detail with { Blocks = [] }, rows + regions)
                : new(ledger, "blocks", detail, rows + regions + blocks);
    }

    // Two blocks at one address are a reading error, so the list can't be stored as a complete one.
    private static bool Repeats(MemoryLedgerDetail detail)
    {
        var seen = new HashSet<ulong>(detail.Blocks.Length);
        return !detail.Blocks.All(block => seen.Add(block.Address));
    }

    // The next smaller form, for when this one took more space than estimated. Null once only the top rows are left: there are
    // about ten, with short fixed names, so their estimate always covers them.
    internal LedgerWrite? Smaller() => StoredDetail == Summary ? null
        : Detail is null ? new(MemoryLedgerCollector.Summarize(Ledger), Summary, null, 0)
        : Detail.Blocks.Length != 0 ? this with { StoredDetail = "regions", Detail = Detail with { Blocks = [] } }
        : this with { StoredDetail = "rows", Detail = null };

    internal void Insert(SqliteConnection connection, Guid captureId, SqliteTransaction transaction)
    {
        var blocks = Detail?.Blocks.Select((block, index) => (Block: block, Name: Detail.Names?.BlockNames[index] ?? -1))
            .OrderBy(item => item.Block.Address).ToArray() ?? [];
        Sql.Execute(connection, """
            INSERT INTO MemoryLedgers (CaptureId, StoredDetail, Status, Reason, HeapDetail, HeapDetailReason, Phase, StartUtc, StartQpc,
                EndQpc, SuspendedMs, CounterBefore, CounterAfter, VisibleBytes, TotalBytes, DifferenceBytes, NonResidentLiveBytes,
                PagesFaultedByRead, RegionCount, BlockCount, BlocksStored)
            VALUES ($capture, $stored, $status, $reason, $heap, $heapReason, $phase, $utc, $start, $end, $suspended, $before, $after,
                $visible, $total, $difference, $nonResident, $faulted, $regions, $blocks, $blocksStored)
            """, transaction, ("$capture", captureId.ToString("D")), ("$stored", StoredDetail), ("$status", Ledger.Status),
            ("$reason", Ledger.Reason), ("$heap", Ledger.HeapDetail), ("$heapReason", Ledger.HeapDetailReason), ("$phase", Ledger.Phase),
            ("$utc", Ledger.StartUtc.ToString("O", CultureInfo.InvariantCulture)), ("$start", Ledger.StartQpc), ("$end", Ledger.EndQpc),
            ("$suspended", Ledger.SuspendedMs), ("$before", Ledger.CounterBefore), ("$after", Ledger.CounterAfter),
            ("$visible", Ledger.VisibleBytes), ("$total", Ledger.TotalBytes), ("$difference", Ledger.DifferenceBytes),
            ("$nonResident", Ledger.NonResidentLiveBytes), ("$faulted", Ledger.PagesFaultedByRead), ("$regions", Ledger.RegionCount),
            ("$blocks", Ledger.BlockCount), ("$blocksStored", blocks.LongLength));
        var id = Sql.Scalar(connection, "SELECT last_insert_rowid()", transaction);

        using (var insert = new SqliteCommand("""
            INSERT INTO MemoryLedgerRows (LedgerId, RowId, ParentId, Position, Level, Kind, Name, Bytes, Heuristic)
            VALUES ($ledger, $row, $parent, $position, $level, $kind, $name, $bytes, $heuristic)
            """, connection, transaction))
        {
            var set = Prepare(insert, "$ledger", "$row", "$parent", "$position", "$level", "$kind", "$name", "$bytes", "$heuristic");
            for (var position = 0; position < Ledger.Rows.Count; position++)
            {
                var row = Ledger.Rows[position];
                set(id, row.Id, row.ParentId, position, row.Level, row.Kind, row.Name, row.Bytes, row.Heuristic ? 1 : 0);
            }
        }

        if (Detail is null) return;
        if (Detail.Names is { } list)
        {
            using var insert = new SqliteCommand("""
                INSERT INTO MemoryNames VALUES ($ledger, $id, $layer, $kind, $name, $site, $source, $heuristic, $bytes, $blocks)
                """, connection, transaction);
            var set = Prepare(insert, "$ledger", "$id", "$layer", "$kind", "$name", "$site", "$source", "$heuristic", "$bytes", "$blocks");
            for (var index = 0; index < list.Names.Length; index++)
            {
                var name = list.Names[index];
                set(id, index, name.Layer, name.Kind, name.Name, name.Site, name.Source, name.Heuristic ? 1 : 0, name.Bytes, name.Blocks);
            }
        }

        using (var insert = new SqliteCommand("""
            INSERT INTO MemoryRegions VALUES ($ledger, $address, $bytes, $allocation, $owner, $private, $resident, $protection, $type,
                $category, $path)
            """, connection, transaction))
        {
            var set = Prepare(insert, "$ledger", "$address", "$bytes", "$allocation", "$owner", "$private", "$resident", "$protection",
                "$type", "$category", "$path");
            foreach (var region in Detail.Regions)
            {
                set(id, (long)region.Address, (long)region.Bytes, (long)region.Allocation, (long)region.Owner,
                    (long)region.PrivateResidentBytes, (long)region.ResidentBytes, (long)region.Protection, (long)region.Type,
                    Category(region.Category), Detail.Paths.GetValueOrDefault(region.Allocation));
            }
        }

        using (var insert = new SqliteCommand("""
            INSERT INTO MemoryBlocks (LedgerId, Address, RequestedBytes, ResidentBytes, Heap, Backend, TagId)
            VALUES ($ledger, $address, $requested, $resident, $heap, $backend, $name)
            """, connection, transaction))
        {
            var set = Prepare(insert, "$ledger", "$address", "$requested", "$resident", "$heap", "$backend", "$name");
            foreach (var (block, name) in blocks)
            {
                set(id, (long)block.Address, (long)block.RequestedBytes, (long)block.ResidentBytes,
                    (long)Detail.Heaps[(int)block.HeapIndex].Address, Backend((uint)block.Backend), name < 0 ? null : name);
            }
        }
    }

    private delegate void Row(params object?[] values);

    private static Row Prepare(SqliteCommand command, params string[] names)
    {
        var parameters = names.Select(name => command.Parameters.Add(new SqliteParameter { ParameterName = name })).ToArray();
        return values =>
        {
            for (var i = 0; i < values.Length; i++) parameters[i].Value = values[i] ?? DBNull.Value;
            command.ExecuteNonQuery();
        };
    }

    private static string Category(NativeMetricAbi.LedgerCategory category) => category switch
    {
        NativeMetricAbi.LedgerCategory.Heap => "heap",
        NativeMetricAbi.LedgerCategory.Stack => "stack",
        NativeMetricAbi.LedgerCategory.ShadowStack => "shadowStack",
        NativeMetricAbi.LedgerCategory.Image => "image",
        NativeMetricAbi.LedgerCategory.Mapped => "mapped",
        NativeMetricAbi.LedgerCategory.Managed => "managed",
        NativeMetricAbi.LedgerCategory.Teb => "environment",
        NativeMetricAbi.LedgerCategory.Private => "private",
        _ => "other"
    };

    private static string Backend(uint backend) => backend switch
    {
        1 => "NT",
        2 => "NT low-fragmentation",
        3 => "NT large",
        4 => "Page range",
        5 => "Low-fragmentation",
        6 => "Variable size",
        7 => "Large",
        _ => "Unknown"
    };
}
