// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using SQLitePCL;
using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Storage;

public sealed record GpuMemoryPoint(long Sequence, double Milliseconds, ulong Bytes)
{
    public long TimestampQpc { get; init; }
}

public sealed record GpuMemorySeries(string Adapter, uint PhysicalAdapterIndex, uint MemorySegmentGroup,
    IReadOnlyList<GpuMemoryPoint> Usage, IReadOnlyList<GpuMemoryPoint> Budget);

public sealed record GpuMemoryReport(SessionFileInfo Session, IReadOnlyList<GpuMemorySeries> Series,
    double? StartMilliseconds, double? EndMilliseconds, long InvalidEvents, bool Limited);

public static partial class SessionFile
{
    // Changes, not periodic samples. Each independent series starts at its first observed value; a budget event
    // cannot establish usage, or the absence of an event establish zero. Keep the newest observations bounded.
    public static GpuMemoryReport ReadGpuMemory(string path, int maxEvents = 20_000,
        CancellationToken cancellationToken = default)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(maxEvents, 1);
        ArgumentOutOfRangeException.ThrowIfGreaterThan(maxEvents, 100_000);
        cancellationToken.ThrowIfCancellationRequested();
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        return ReadGpuMemory(connection, transaction, maxEvents, cancellationToken);
    }

    private static GpuMemoryReport ReadGpuMemory(SqliteConnection connection, SqliteTransaction transaction,
        int maxEvents, CancellationToken cancellationToken)
    {
        var (info, frequency, start) = ReadSession(connection, transaction);
        var series = new Dictionary<(string Adapter, uint Physical, uint Segment),
            (List<GpuMemoryPoint> Usage, List<GpuMemoryPoint> Budget)>();
        long invalid = 0;
        var observations = new List<(ProfilerEvent Data, long Sequence)>();
        double? first = null, last = null;
        raw.sqlite3_progress_handler(connection.Handle, 1000, _ => cancellationToken.IsCancellationRequested ? 1 : 0, null);
        try
        {
            ReadEvents(connection, transaction, info, frequency, start, (_, _, types) =>
            {
                var ids = types.Where(pair => pair.Value.Provider == XamlProvider.DxgKrnl && !pair.Value.Launcher &&
                    (pair.Value.EventId is 366 or 367 || pair.Value.EventId is null &&
                        pair.Value.Name is "VidMmProcessBudgetChange" or "VidMmProcessUsageChange"))
                    .Select(pair => pair.Key.ToString(CultureInfo.InvariantCulture)).ToArray();
                return $"""
                    SELECT Qpc, ThreadId, TypeId, Payload, Seq FROM (
                        SELECT Qpc, ThreadId, TypeId, Payload, Seq FROM Events
                        WHERE TypeId IN ({(ids.Length == 0 ? "NULL" : string.Join(',', ids))})
                        ORDER BY Qpc DESC, Seq DESC LIMIT {maxEvents + 1})
                    ORDER BY Qpc, Seq
                    """;
            }, [], (data, reader) => observations.Add((data, reader.GetInt64(4))), cancellationToken);
            var limited = observations.Count > maxEvents;
            foreach (var (data, sequence) in observations.Skip(limited ? 1 : 0))
            {
                cancellationToken.ThrowIfCancellationRequested();
                var adapter = Unsigned(data, "pDxgAdapter");
                var physical = Unsigned(data, "PhysicalAdapterIndex");
                var segment = Unsigned(data, "MemorySegmentGroup");
                var budget = data.EventId == 366 || data.EventId is null && data.Name == "VidMmProcessBudgetChange";
                var bytes = Unsigned(data, budget ? "NewBudget" : "NewUsage");
                if (adapter is null or 0 || physical is null or > uint.MaxValue ||
                    segment is null or > uint.MaxValue || bytes is null)
                {
                    invalid++;
                    continue;
                }
                var key = ($"0x{adapter.Value:x16}", (uint)physical.Value, (uint)segment.Value);
                if (!series.TryGetValue(key, out var values))
                {
                    values = ([], []);
                    series.Add(key, values);
                }
                (budget ? values.Budget : values.Usage).Add(new(sequence, data.RelativeMilliseconds, bytes.Value)
                    { TimestampQpc = data.TimestampQpc });
                first = first is null ? data.RelativeMilliseconds : Math.Min(first.Value, data.RelativeMilliseconds);
                last = last is null ? data.RelativeMilliseconds : Math.Max(last.Value, data.RelativeMilliseconds);
            }
            cancellationToken.ThrowIfCancellationRequested();
            return new(info, series.OrderBy(pair => pair.Key.Adapter, StringComparer.Ordinal)
                .ThenBy(pair => pair.Key.Physical).ThenBy(pair => pair.Key.Segment)
                .Select(pair => new GpuMemorySeries(pair.Key.Adapter, pair.Key.Physical, pair.Key.Segment,
                    pair.Value.Usage, pair.Value.Budget)).ToArray(), first, last, invalid, limited);
        }
        catch (SqliteException error) when (error.SqliteErrorCode == raw.SQLITE_INTERRUPT &&
            cancellationToken.IsCancellationRequested)
        {
            throw new OperationCanceledException("The GPU memory read was canceled.", error, cancellationToken);
        }
        finally
        {
            raw.sqlite3_progress_handler(connection.Handle, 0, null, null);
        }
    }

    private static ulong? Unsigned(ProfilerEvent data, string name) =>
        data.Fields.FirstOrDefault(field => field.Name == name).Value switch
        {
            ulong value => value,
            uint value => value,
            ushort value => value,
            byte value => value,
            long value when value >= 0 => (ulong)value,
            int value when value >= 0 => (ulong)value,
            _ => null
        };
}
