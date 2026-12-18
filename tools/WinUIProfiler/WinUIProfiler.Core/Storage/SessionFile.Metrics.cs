// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Metrics;

namespace WinUIProfiler.Engine.Storage;

public sealed record SessionMetricInfo(ProcessInstanceKey Process, long QpcFrequency, long FirstTimestampQpc,
    long TotalSamples, bool Trimmed, long? FirstRetainedQpc, string PercentUnit, string MemoryUnit);

public sealed record SessionMetricWindow(SessionMetricInfo Info, long? FirstSampleId, long? LastSampleId,
    bool HasPrevious, bool HasNext, long StartQpc, IReadOnlyList<MetricSeries> Series);

public static partial class SessionFile
{
    // A saved chart is at most two minutes AND 481 acquisitions. Keyset navigation exposes every retained reading,
    // including equal-QPC readings or a window with more points than the usual polling cadence. Null cursors open
    // the latest window. An absent metric record means this session did not record process metrics.
    public static SessionMetricWindow? ReadMetricWindow(string path, long? afterSampleId = null, long? beforeSampleId = null)
    {
        if (afterSampleId is not null && beforeSampleId is not null)
            throw new ArgumentException("Choose one metric window direction.");
        if (afterSampleId is <= 0)
            throw new ArgumentOutOfRangeException(nameof(afterSampleId));
        if (beforeSampleId is <= 0)
            throw new ArgumentOutOfRangeException(nameof(beforeSampleId));
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        if (Sql.Scalar(connection,
            "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'ProcessMetricInfo'", transaction) == 0)
            return null;

        SessionMetricInfo info;
        using (var command = Command(connection, transaction, """
            SELECT m.ProcessId, m.CreationTimeFileTime, m.InstanceId, m.QpcFrequency, m.FirstQpc, m.TotalSamples,
                m.Trimmed, (SELECT Qpc FROM ProcessMetricReadings ORDER BY SampleId LIMIT 1),
                m.PercentUnit, m.MemoryUnit, s.ProcessId, s.ProcessCreatedUtc, s.QpcFrequency, s.Source, s.StartQpc
            FROM ProcessMetricInfo m CROSS JOIN SessionInfo s
            """))
        using (var reader = command.ExecuteReader())
        {
            if (!reader.Read()) return null;
            if (!Guid.TryParse(reader.GetString(2), out var instance) || instance == Guid.Empty ||
                reader.GetInt64(0) is <= 0 or > uint.MaxValue ||
                reader.GetInt64(3) is <= 0 or > long.MaxValue / MetricHistory.WindowSeconds ||
                reader.GetInt64(4) < 0 || reader.GetInt64(5) <= 0 ||
                reader.GetString(8) != "Percent" || reader.GetString(9) != "MiB" ||
                reader.GetInt64(0) != reader.GetInt64(10) ||
                NullableInt64(reader, 1) != (reader.IsDBNull(11) ? null : ParseUtc(reader.GetString(11)).ToFileTimeUtc()) ||
                reader.GetInt64(3) != NullableInt64(reader, 12) || reader.GetString(13) != "Live" ||
                NullableInt64(reader, 14) is not { } start || reader.GetInt64(4) < start)
                throw new InvalidDataException("The saved metrics have an invalid process identity, clock or unit.");
            var process = new ProcessInstanceKey((uint)reader.GetInt64(0), NullableInt64(reader, 1), instance);
            info = new(process, reader.GetInt64(3), reader.GetInt64(4), reader.GetInt64(5), reader.GetBoolean(6),
                NullableInt64(reader, 7), reader.GetString(8), reader.GetString(9));
        }

        var forward = afterSampleId is not null;
        var cursor = afterSampleId ?? beforeSampleId;
        var predicate = forward ? "SampleId > $cursor" : "($cursor IS NULL OR SampleId < $cursor)";
        long anchorQpc;
        using (var command = Command(connection, transaction,
            $"SELECT Qpc FROM ProcessMetricReadings WHERE {predicate} ORDER BY SampleId {(forward ? "ASC" : "DESC")} LIMIT 1",
            ("$cursor", cursor)))
        {
            if (command.ExecuteScalar() is long qpc)
            {
                anchorQpc = qpc;
            }
            else
            {
                if (info.FirstRetainedQpc is null)
                    return new(info, null, null, false, false, info.FirstTimestampQpc, []);
                // A recording may trim a displayed page before the user navigates. Keep the remaining data
                // reachable by reopening its latest window on this same consistent snapshot.
                forward = false;
                cursor = null;
                predicate = "($cursor IS NULL OR SampleId < $cursor)";
                anchorQpc = Sql.Scalar(connection,
                    "SELECT Qpc FROM ProcessMetricReadings ORDER BY SampleId DESC LIMIT 1", transaction);
            }
        }
        if (anchorQpc < info.FirstTimestampQpc)
            throw new InvalidDataException("A saved metric reading precedes the first acquisition.");
        var duration = info.QpcFrequency * MetricHistory.WindowSeconds;
        var startQpc = forward ? anchorQpc : Math.Max(info.FirstTimestampQpc, anchorQpc - duration);
        var endQpc = forward ? anchorQpc + Math.Min(duration, long.MaxValue - anchorQpc) : anchorQpc;
        var readings = new List<(long Id, MetricReading Reading)>();
        using (var command = Command(connection, transaction, $"""
            SELECT SampleId, Qpc, Payload FROM ProcessMetricReadings
            WHERE {predicate} AND Qpc >= $start AND Qpc <= $end
            ORDER BY SampleId {(forward ? "ASC" : "DESC")} LIMIT $count
            """, ("$cursor", cursor), ("$start", startQpc), ("$end", endQpc),
            ("$count", MetricHistory.MaximumPoints)))
        using (var reader = command.ExecuteReader())
        {
            while (reader.Read())
            {
                try
                {
                    var values = MetricPayload.Decode(reader.GetString(2));
                    var reading = new MetricReading(info.Process, reader.GetInt64(1), values);
                    MetricHistory.ValidateReading(reading);
                    readings.Add((reader.GetInt64(0), reading));
                }
                catch (Exception error) when (error is JsonException or ArgumentException)
                {
                    throw new InvalidDataException("A saved metric reading is invalid.", error);
                }
            }
        }
        if (!forward) readings.Reverse();
        var history = new MetricHistory(info.Process, info.QpcFrequency);
        foreach (var (_, reading) in readings) history.Add(reading);
        var firstId = readings[0].Id;
        var lastId = readings[^1].Id;
        var hasPrevious = Sql.Scalar(connection,
            "SELECT EXISTS(SELECT 1 FROM ProcessMetricReadings WHERE SampleId < $id)", transaction, ("$id", firstId)) != 0;
        var hasNext = Sql.Scalar(connection,
            "SELECT EXISTS(SELECT 1 FROM ProcessMetricReadings WHERE SampleId > $id)", transaction, ("$id", lastId)) != 0;
        return new(info, firstId, lastId, hasPrevious, hasNext, startQpc, history.Snapshot());
    }
}
