// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Storage;

// What one object uses. Own has the bytes that count for it. Shared has the resources it uses, also those with Use oneUser that nothing else
// uses now. They count once for all users, so their bytes are never added to Own. Complete is false when something can be missing: only the largest objects were stored, or not all were read.
public sealed record MemoryObjectUsage(string Id, string? TypeName, string? Name, IReadOnlyList<MemoryObjectItem> Own,
    IReadOnlyList<MemoryObjectItem> Shared, bool Complete);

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

    // Null when the file has no snapshots.
    public static TreeSnapshotDocument? ReadLatestSnapshot(string path, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        using var connection = Open(path);
        if (!HasTable(connection, "TreeSnapshots")) return null;
        using var command = Command(connection, null, "SELECT CaptureId, Document FROM TreeSnapshots ORDER BY EndQpc DESC, CaptureId DESC LIMIT 1");
        using var reader = command.ExecuteReader();
        return reader.Read()
            ? TreeSnapshotCodec.DecodeSaved(Encoding.UTF8.GetBytes(reader.GetString(1)), captureId: Guid.Parse(reader.GetString(0)), token: token) : null;
    }

    // Null when the object is unknown, or when the file does not have the snapshot's objects.
    public static MemoryObjectUsage? ReadMemoryObject(string path, Guid captureId, ulong id, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        using var connection = Open(path);
        if (Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'MemoryObjects'") == 0) return null;
        var items = new List<(ulong Id, MemoryObjectItem Item)>();
        using (var command = Command(connection, null, """
            SELECT o.ObjectId, Use, Layer, Kind, TypeName, Name, ResidentBytes, Bytes, Blocks, UserCount
            FROM MemoryObjects o JOIN MemoryLedgers USING (LedgerId)
            WHERE CaptureId = $capture AND (Use IN ('oneUser', 'shared') OR ObjectId = $id) ORDER BY ResidentBytes DESC, Bytes DESC, ObjectId
            """, ("$capture", captureId.ToString("D")), ("$id", (long)id)))
        using (var reader = command.ExecuteReader())
        {
            string? Text(int column) => reader.IsDBNull(column) ? null : reader.GetString(column);
            while (reader.Read())
            {
                var item = (ulong)reader.GetInt64(0);
                items.Add((item, new(MemoryObjectMapper.Hex(item), reader.GetString(1), reader.GetString(2), reader.GetString(3), Text(4), Text(5),
                    reader.GetInt64(6), reader.GetInt64(7), reader.GetInt64(8), reader.GetInt64(9), [])));
            }
        }

        if (items.FirstOrDefault(item => item.Id == id).Item is not { } self) return null;
        var uses = new Dictionary<ulong, List<ulong>>();
        var ownedBy = new Dictionary<ulong, List<ulong>>();
        using (var command = Command(connection, null, """
            SELECT FromId, ToId, Owns FROM MemoryObjectLinks JOIN MemoryLedgers USING (LedgerId) WHERE CaptureId = $capture
            """, ("$capture", captureId.ToString("D"))))
        using (var reader = command.ExecuteReader())
        {
            while (reader.Read())
            {
                token.ThrowIfCancellationRequested();
                var (from, to) = ((ulong)reader.GetInt64(0), (ulong)reader.GetInt64(1));
                Add(uses, from, to);
                if (reader.GetInt64(2) != 0) Add(ownedBy, to, from);
            }
        }

        // An object can use a part of a shared resource without a link to the resource itself. The part's bytes count for the resource.
        var shared = items.Where(item => item.Id != id && item.Item.Use is MemoryObjectMap.OneUser or MemoryObjectMap.Shared).ToDictionary(item => item.Id, item => item.Item);
        var reached = Follow([id], uses, _ => true);
        var used = Follow(reached.Where(item => item != id), ownedBy, item => !shared.ContainsKey(item));
        return new(self.Id, self.TypeName, self.Name, [.. items.Where(item => item.Id == id && item.Item.Use != "none").Select(item => item.Item)],
            [.. shared.Where(item => used.Contains(item.Key)).Select(item => item.Value)], true);

        static void Add(Dictionary<ulong, List<ulong>> map, ulong key, ulong value)
        {
            if (!map.TryGetValue(key, out var list)) map.Add(key, list = []);
            list.Add(value);
        }

        static HashSet<ulong> Follow(IEnumerable<ulong> start, Dictionary<ulong, List<ulong>> links, Func<ulong, bool> continues)
        {
            var seen = new HashSet<ulong>(start);
            var pending = new Stack<ulong>(seen);
            while (pending.TryPop(out var item))
            {
                if (!continues(item) || !links.TryGetValue(item, out var next)) continue;
                foreach (var target in next)
                {
                    if (seen.Add(target)) pending.Push(target);
                }
            }

            return seen;
        }
    }
}

// A memory ledger on its way into a session file, cut down to what fits: first without blocks, then without regions
// and objects, then with only the top rows.
internal sealed record LedgerWrite(MemoryLedger Ledger, string StoredDetail, MemoryLedgerDetail? Detail, long IncomingBytes)
{
    internal const string Summary = "summary";
    internal const int MaximumBlocks = 2_000_000;
    // Regions, objects and blocks may take at most this part of the file, so that they don't push out most of the recording.
    private const int DetailFraction = 4;
    private const int BlockBytes = 72;

    // available is what is left after the snapshot document, which contains the ledger's rows.
    internal static LedgerWrite Choose(MemoryLedger ledger, MemoryLedgerDetail? detail, long available, long limitBytes, long pageSize)
    {
        static long Text(string? value) => value is null ? 0 : Encoding.UTF8.GetByteCount(value);
        // Each table and index can start a page, and the first ledger also adds their definitions. Row ids are also in an index.
        long RowBytes(MemoryLedger value) => 15 * pageSize + 2048 +
            value.Rows.Sum(row => 80L + 2 * (Text(row.Id) + Text(row.ParentId) + Text(row.Name))) +
            (value.Breakdown?.Groupings.Sum(grouping => grouping.Rows.Sum(row => 112L + 2 * (Text(grouping.Id) + Text(row.Id)) + Text(row.ParentId) +
                Text(row.Name) + (row.Nearby?.Sum(Text) ?? 0))) ?? 0);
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
        if (detail.Objects is { } objects)
        {
            // An item can be an object that was not described, or have two uses, so count the items as well.
            regions += objects.Graph.Objects.Values.Sum(item => 112L + 2 * (Text(item.Object.TypeName) + Text(item.Object.Name))) +
                160L * objects.Use.Items.Count + 72L * objects.Graph.Links.Count;
        }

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
        var blocks = Detail?.Blocks.Select((block, index) => (Block: block, Name: Detail.Names?.BlockNames[index] ?? -1,
                Object: Detail.Objects?.BlockObjects[index]))
            .OrderBy(item => item.Block.Address).ToArray() ?? [];
        Sql.Execute(connection, """
            INSERT INTO MemoryLedgers (CaptureId, StoredDetail, Status, Reason, HeapDetail, HeapDetailReason, Phase, StartUtc, StartQpc,
                EndQpc, SuspendedMs, CounterBefore, CounterAfter, VisibleBytes, TotalBytes, DifferenceBytes, NonResidentLiveBytes,
                PagesFaultedByRead, RegionCount, BlockCount, BlocksStored, ObjectStatus)
            VALUES ($capture, $stored, $status, $reason, $heap, $heapReason, $phase, $utc, $start, $end, $suspended, $before, $after,
                $visible, $total, $difference, $nonResident, $faulted, $regions, $blocks, $blocksStored, $objects)
            """, transaction, ("$capture", captureId.ToString("D")), ("$stored", StoredDetail), ("$status", Ledger.Status),
            ("$reason", Ledger.Reason), ("$heap", Ledger.HeapDetail), ("$heapReason", Ledger.HeapDetailReason), ("$phase", Ledger.Phase),
            ("$utc", Ledger.StartUtc.ToString("O", CultureInfo.InvariantCulture)), ("$start", Ledger.StartQpc), ("$end", Ledger.EndQpc),
            ("$suspended", Ledger.SuspendedMs), ("$before", Ledger.CounterBefore), ("$after", Ledger.CounterAfter),
            ("$visible", Ledger.VisibleBytes), ("$total", Ledger.TotalBytes), ("$difference", Ledger.DifferenceBytes),
            ("$nonResident", Ledger.NonResidentLiveBytes), ("$faulted", Ledger.PagesFaultedByRead), ("$regions", Ledger.RegionCount),
            ("$blocks", Ledger.BlockCount), ("$blocksStored", blocks.LongLength), ("$objects", Ledger.Objects?.Status));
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

        if (Ledger.Breakdown is { } breakdown) InsertBreakdown(connection, transaction, id, breakdown);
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

        if (Detail.Objects is { } objects) InsertObjects(connection, transaction, id, objects);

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
            INSERT INTO MemoryBlocks (LedgerId, Address, RequestedBytes, ResidentBytes, Heap, Backend, TagId, ObjectId, ObjectUse)
            VALUES ($ledger, $address, $requested, $resident, $heap, $backend, $name, $object, $use)
            """, connection, transaction))
        {
            var set = Prepare(insert, "$ledger", "$address", "$requested", "$resident", "$heap", "$backend", "$name", "$object", "$use");
            foreach (var (block, name, item) in blocks)
            {
                set(id, (long)block.Address, (long)block.RequestedBytes, (long)block.ResidentBytes,
                    (long)Detail.Heaps[(int)block.HeapIndex].Address, Backend((uint)block.Backend), name < 0 ? null : name,
                    item is null ? null : (long)item.Id, item is null ? null : MemoryObjectMapper.UseOf(item));
            }
        }
    }

    private static void InsertBreakdown(SqliteConnection connection, SqliteTransaction transaction, long ledger, MemoryBreakdown breakdown)
    {
        static long? Number(string? address) => address is null ? null : (long)ulong.Parse(address.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture);
        using var insert = new SqliteCommand("""
            INSERT INTO MemoryBreakdownRows VALUES ($ledger, $grouping, $row, $parent, $position, $kind, $name, $bytes, $count, $inferred, $object,
                $address, $length, $nearby, $node, $source)
            """, connection, transaction);
        var set = Prepare(insert, "$ledger", "$grouping", "$row", "$parent", "$position", "$kind", "$name", "$bytes", "$count", "$inferred", "$object",
            "$address", "$length", "$nearby", "$node", "$source");
        foreach (var grouping in breakdown.Groupings)
        {
            for (var position = 0; position < grouping.Rows.Count; position++)
            {
                var row = grouping.Rows[position];
                set(ledger, grouping.Id, row.Id, row.ParentId, position, row.Kind, row.Name, row.Bytes, row.Count, row.Inferred ? 1 : 0, Number(row.ObjectId),
                    Number(row.Address), row.Length, row.Nearby is { } nearby ? string.Join(", ", nearby) : null, (long?)row.TreeNode, row.Source);
            }
        }
    }

    private static void InsertObjects(SqliteConnection connection, SqliteTransaction transaction, long ledger, MemoryObjectDetail detail)
    {
        using (var insert = new SqliteCommand("""
            INSERT INTO MemoryObjects VALUES ($ledger, $id, $use, $layer, $kind, $type, $name, $resident, $bytes, $blocks, $users)
            """, connection, transaction))
        {
            var set = Prepare(insert, "$ledger", "$id", "$use", "$layer", "$kind", "$type", "$name", "$resident", "$bytes", "$blocks", "$users");
            var items = detail.Use.Items.ToLookup(item => item.Id);
            foreach (var id in detail.Graph.Objects.Keys.Union(detail.Use.Items.Select(item => item.Id)).Order())
            {
                var item = MemoryObjectMapper.Describe(detail.Graph, id);
                void Add(string use, ObjectMemory? memory) => set(ledger, (long)id, use, item.Layer, item.Kind, item.TypeName, item.Name,
                    memory?.Resident ?? 0, memory?.Bytes ?? 0, memory?.Blocks ?? 0, memory?.Users.Length ?? 0);
                foreach (var memory in items[id]) Add(MemoryObjectMapper.UseOf(memory), memory);
                if (!items.Contains(id)) Add("none", null);
            }
        }

        using var link = new SqliteCommand("INSERT INTO MemoryObjectLinks VALUES ($ledger, $to, $from, $kind, $owns)", connection, transaction);
        var setLink = Prepare(link, "$ledger", "$to", "$from", "$kind", "$owns");
        foreach (var (from, to, kind, owns) in detail.Graph.Links.OrderBy(item => item.To))
        {
            setLink(ledger, (long)to, (long)from, MemoryMap.LinkName(kind), owns ? 1 : 0);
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
