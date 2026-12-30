// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using SQLitePCL;

namespace WinUIProfiler.Engine.Storage;

public sealed record GpuAllocationRow(long Id, string Handle, string Adapter, ulong? Bytes,
    string Textures, string Elements, long TextureCount, long ElementCount, bool Trimmed, bool Ambiguous);

public sealed record GpuAllocationReport(bool Available, IReadOnlyList<GpuAllocationRow> Rows,
    ulong TextureBytes, ulong OtherBytes, long UnknownSizeCount, bool Limited);

public sealed record GpuOverview(GpuMemoryReport Memory, double? AtMilliseconds, ulong? UsageBytes,
    ulong ObservedUsageBytes, ulong LocalBytes, ulong NonLocalBytes, ulong OtherSegmentBytes,
    int MissingUsageSeries, IReadOnlyList<GpuMemoryPoint> Usage, GpuAllocationReport Allocations);

public static partial class SessionFile
{
    // The overview and allocation inventory share a SQLite read transaction. Usage is carried forward
    // on each adapter/physical-GPU/segment stream, never summed from independent historical peaks.
    public static GpuOverview ReadGpuOverview(string path, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using var connection = Open(path);
        EnsureGpuViews(connection);
        using var transaction = connection.BeginTransaction(deferred: true);
        var memory = ReadGpuMemory(connection, transaction, 20_000, cancellationToken);
        var (_, frequency, start) = ReadSession(connection, transaction);
        long? qpc = null;
        long sequence = 0;
        var launcher = HasColumn(connection, transaction, "EventTypes", "Launcher") ? "WHERE NOT t.Launcher" : "";
        using (var command = Command(connection, transaction, $"""
            SELECT e.Qpc, e.Seq FROM Events e JOIN EventTypes t ON t.TypeId = e.TypeId
            {launcher} ORDER BY e.Qpc DESC, e.Seq DESC LIMIT 1
            """))
        {
            using var reader = command.ExecuteReader();
            if (reader.Read()) { qpc = reader.GetInt64(0); sequence = reader.GetInt64(1); }
            SessionQueries.Report(command, qpc is null ? 0 : 1);
        }
        var expected = memory.Series.Select(series => (series.Adapter, series.PhysicalAdapterIndex, series.MemorySegmentGroup))
            .ToHashSet();
        foreach (var series in memory.Series)
        {
            expected.Add((series.Adapter, series.PhysicalAdapterIndex, 0));
            expected.Add((series.Adapter, series.PhysicalAdapterIndex, 1));
        }
        var states = new Dictionary<int, ulong>();
        var usage = new List<GpuMemoryPoint>();
        foreach (var entry in memory.Series.SelectMany((series, index) =>
            series.Usage.Select(point => (Index: index, Point: point)))
            .OrderBy(entry => entry.Point.TimestampQpc).ThenBy(entry => entry.Point.Sequence))
        {
            cancellationToken.ThrowIfCancellationRequested();
            states[entry.Index] = entry.Point.Bytes;
            if (states.Count == expected.Count)
                usage.Add(new(entry.Point.Sequence, entry.Point.Milliseconds, SumBytes(states.Values))
                    { TimestampQpc = entry.Point.TimestampQpc });
        }
        var last = memory.Series.Select(series => (series.MemorySegmentGroup, Point: series.Usage.LastOrDefault())).ToArray();
        var missing = expected.Count - last.Count(value => value.Point is not null);
        var observed = SumBytes(last.Where(value => value.Point is not null).Select(value => value.Point!.Bytes));
        ulong Segment(uint segment) => SumBytes(last.Where(value => value.MemorySegmentGroup == segment &&
            value.Point is not null).Select(value => value.Point!.Bytes));
        var allocations = ReadGpuAllocations(connection, transaction, qpc, sequence, cancellationToken);
        return new(memory, qpc is { } at && start is { } origin ? (at - origin) * 1000.0 / frequency : null,
            last.Length == 0 || missing > 0 ? null : observed, observed, Segment(0), Segment(1),
            SumBytes(last.Where(value => value.MemorySegmentGroup > 1 && value.Point is not null).Select(value => value.Point!.Bytes)),
            missing, usage, allocations);
    }

    private static ulong SumBytes(IEnumerable<ulong> values)
    {
        ulong total = 0;
        foreach (var value in values)
        {
            if (ulong.MaxValue - total < value)
                throw new InvalidDataException("The GPU byte total exceeds the supported unsigned 64-bit range.");
            total += value;
        }
        return total;
    }

    private static GpuAllocationReport ReadGpuAllocations(SqliteConnection connection, SqliteTransaction transaction,
        long? qpc, long sequence, CancellationToken token)
    {
        if (!HasTable(connection, "GraphicsObjects", transaction) || !HasView(connection, transaction, "ElementTextures"))
            return new(false, [], 0, 0, 0, false);
        if (qpc is null) return new(true, [], 0, 0, 0, false);
        const int maximum = 10_000;
        raw.sqlite3_progress_handler(connection.Handle, 1000, _ => token.IsCancellationRequested ? 1 : 0, null);
        try
        {
            using var command = Command(connection, transaction, """
                WITH Active AS MATERIALIZED (
                    SELECT *, COUNT(*) OVER (PARTITION BY Handle, Qualifier) AS Identities
                    FROM GraphicsObjects
                    WHERE Kind = 'AdapterAllocation'
                        AND (KnownFromQpc, KnownFromSeq) <= ($qpc, $seq)
                        AND (EndQpc IS NULL OR ($qpc, $seq) < (EndQpc, EndSeq))),
                Linked AS MATERIALIZED (
                    SELECT e.AdapterAllocationId, group_concat(DISTINCT e.TextureHandle) AS Textures,
                        group_concat(DISTINCT e.ElementType || COALESCE(' ' || e.ElementName, '')) AS Elements,
                        COUNT(DISTINCT json_array(e.TextureGraphicsObjectId, e.TextureHandle)) AS TextureCount,
                        COUNT(DISTINCT e.ElementObjectId) AS ElementCount
                    FROM ElementTextures e JOIN Active a ON a.GraphicsObjectId = e.AdapterAllocationId
                    WHERE (e.ObservationQpc, e.ObservationSeq) <= ($qpc, $seq)
                    GROUP BY e.AdapterAllocationId)
                SELECT a.GraphicsObjectId, a.Handle, a.Qualifier, a.SizeBytes, l.Textures, l.Elements,
                    COALESCE(l.TextureCount, 0), COALESCE(l.ElementCount, 0), a.Trimmed, a.Identities
                FROM Active a LEFT JOIN Linked l ON l.AdapterAllocationId = a.GraphicsObjectId
                ORDER BY a.GraphicsObjectId LIMIT 10001
                """, ("$qpc", qpc), ("$seq", sequence));
            using var reader = command.ExecuteReader();
            var rows = new List<GpuAllocationRow>();
            while (reader.Read())
            {
                token.ThrowIfCancellationRequested();
                ulong? bytes = null;
                if (!reader.IsDBNull(3))
                {
                    if (!ulong.TryParse(reader.GetString(3), NumberStyles.None, CultureInfo.InvariantCulture, out var value))
                        throw new InvalidDataException("A recorded GPU allocation has an invalid unsigned byte size.");
                    bytes = value;
                }
                rows.Add(new(reader.GetInt64(0), reader.GetString(1), reader.GetString(2), bytes,
                    reader.IsDBNull(4) ? "" : reader.GetString(4), reader.IsDBNull(5) ? "" : reader.GetString(5),
                    reader.GetInt64(6), reader.GetInt64(7), reader.GetBoolean(8), reader.GetInt64(9) != 1));
            }
            SessionQueries.Report(command, rows.Count);
            var limited = rows.Count > maximum;
            if (limited) rows.RemoveAt(maximum);
            token.ThrowIfCancellationRequested();
            var sized = rows.Where(row => row.Bytes is not null && !row.Ambiguous).ToArray();
            _ = SumBytes(sized.Select(row => row.Bytes!.Value));
            return new(true, rows, SumBytes(sized.Where(row => row.TextureCount > 0).Select(row => row.Bytes!.Value)),
                SumBytes(sized.Where(row => row.TextureCount == 0).Select(row => row.Bytes!.Value)),
                rows.Count(row => row.Bytes is null || row.Ambiguous), limited);
        }
        catch (SqliteException error) when (error.SqliteErrorCode == raw.SQLITE_INTERRUPT && token.IsCancellationRequested)
        {
            throw new OperationCanceledException("The GPU allocation read was canceled.", error, token);
        }
        finally { raw.sqlite3_progress_handler(connection.Handle, 0, null, null); }
    }
}
