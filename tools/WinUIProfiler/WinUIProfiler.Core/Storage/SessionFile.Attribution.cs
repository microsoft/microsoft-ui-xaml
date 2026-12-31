// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Storage;

// A tick's or region's boundaries on its UI thread, on the recording's QPC clock, and the Seq of its start and end events.
// ZeroQpc is the recording's time zero.
internal sealed record AttributionInterval(int ThreadId, long StartQpc, long EndQpc, long StartSeq, long EndSeq, long Frequency,
    long ZeroQpc, string? Trigger);

// An event type of a runtime phase: a Start (opcode 1) or Stop (opcode 2) of the XAML or marker providers, or a PerfXamlEvent.
// Provider is the EventTypes.Provider name; ProviderName the ETW provider's, null in files written before it was stored.
internal sealed record PhaseEventType(long TypeId, string Provider, string? ProviderName, string Name, int Opcode)
{
    internal bool PerfXaml => Provider == nameof(XamlProvider.Xaml) && Name == "PerfXamlEvent";
}

// A phase event on the UI thread. IsStart, EventName and Pointer are a PerfXamlEvent's fields.
internal sealed record PhaseEvent(long Seq, long Qpc, long TypeId, bool? IsStart, string? EventName, string? Pointer);

// How many events of a phase event type, of any thread, were stored before a Seq, the first and last of them, and the Seq of
// the latest given number of them (RecentSeq), null when there are fewer.
internal sealed record PhaseTypeCount(long TypeId, long Count, long FirstSeq, long LastSeq, long? RecentSeq);

// How many events of a phase event type, of any thread, were stored from a bound up to a Seq, and the last one before the bound.
internal sealed record PhaseTypeWindow(long TypeId, long Count, long? LastBefore);

public static partial class SessionFile
{
    private const string NoClock = "The recording has no clock for measuring elapsed time.";

    // A tick's boundaries, by its Ticks.TickId. Throws when the tick isn't there or its start or end event isn't stored:
    // Frames keeps a tick's StartQpc after trimming deletes its start event, so the events themselves are checked. Of two
    // events with the same time, the later one is CoreServices_Frame, which the core writes after Frame/Start or Frame/Stop.
    internal static AttributionInterval ReadTickInterval(string path, long id)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var what = string.Create(CultureInfo.InvariantCulture, $"Tick {id}");
        using var command = Command(connection, transaction, """
            SELECT f.ThreadId, f.StartQpc, f.EndQpc, s.QpcFrequency, s.StartQpc,
                (SELECT MAX(e.Seq) FROM Events e JOIN EventTypes t ON t.TypeId = e.TypeId
                    WHERE e.ThreadId = f.ThreadId AND e.Qpc = f.StartQpc AND t.Name IN ('CoreServices_Frame', 'Frame/Start')),
                (SELECT MAX(e.Seq) FROM Events e JOIN EventTypes t ON t.TypeId = e.TypeId
                    WHERE e.ThreadId = f.ThreadId AND e.Qpc = f.EndQpc AND t.Name IN ('CoreServices_Frame', 'Frame/Stop'))
            FROM Frames f CROSS JOIN SessionInfo s
            WHERE f.FrameId = $id AND EXISTS (SELECT 1 FROM FrameEvents r WHERE r.FrameId = f.FrameId)
            """, ("$id", id));
        using var reader = command.ExecuteReader();
        if (!reader.Read())
        {
            SessionQueries.Report(command, 0);
            throw new InvalidDataException($"{what} was not found. Tick IDs are the Ticks view's TickId ('frames').");
        }

        SessionQueries.Report(command, 1);
        var (frequency, zero) = (NullableInt64(reader, 3), NullableInt64(reader, 4));
        if (frequency is not > 0 || zero is null)
        {
            throw new InvalidDataException(NoClock);
        }

        if (NullableInt64(reader, 1) is not { } start || NullableInt64(reader, 2) is not { } end || end <= start)
        {
            throw new InvalidDataException(
                $"{what} has no recorded start or end: it began before the recording, or hadn't ended when it was read.");
        }

        if (NullableInt64(reader, 5) is not { } startSeq || NullableInt64(reader, 6) is not { } endSeq)
        {
            throw new InvalidDataException(
                $"{what} begins before the events the recording kept: it was trimmed to its size limit.");
        }

        return new(reader.GetInt32(0), start, end, startSeq, endSeq, frequency.Value, zero.Value, null);
    }

    // A completed region's boundaries, from its InterestingRows row, checked against the stored events rather than by
    // reading the view again: its start and stop events must be stored, the stop must end a tick on its thread, and no
    // other tick may end inside it. A tick whose start wasn't recorded or was trimmed isn't paired, so a trigger in it
    // closes at the next complete tick, and the region would hold both.
    internal static AttributionInterval ReadRegionInterval(string path, InterestingRow region)
    {
        ArgumentNullException.ThrowIfNull(region);
        if (region.Type != InterestingRowType.Region)
        {
            throw new ArgumentException("Only a region of interest can be attributed, not another interesting row.", nameof(region));
        }

        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var what = string.Create(CultureInfo.InvariantCulture, $"Region {region.RegionId ?? region.StartSeq}");
        using var command = Command(connection, transaction, """
            WITH Ticks AS MATERIALIZED (
                SELECT t.TypeId,
                    (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'IsStart') AS IsStartAt
                FROM EventTypes t WHERE t.Provider = 'Xaml' AND (t.Name = 'CoreServices_Frame'
                    OR (t.Name = 'Frame/Stop' AND NOT EXISTS (
                        SELECT 1 FROM EventTypes c WHERE c.Provider = 'Xaml' AND c.Name = 'CoreServices_Frame'))))
            SELECT s.QpcFrequency, s.StartQpc, s.CompleteFromSeq IS NULL OR $start > s.CompleteFromSeq, a.Qpc, b.Qpc, b.ThreadId,
                (SELECT COALESCE(json_extract(b.Payload, '$[' || y.IsStartAt || ']'), 0) = 0 FROM Ticks y WHERE y.TypeId = b.TypeId),
                (SELECT COUNT(*) FROM Events e JOIN Ticks y ON y.TypeId = e.TypeId
                    WHERE e.Seq > $start AND e.Seq < $stop AND e.ThreadId = $thread
                        AND COALESCE(json_extract(e.Payload, '$[' || y.IsStartAt || ']'), 0) = 0)
            FROM SessionInfo s LEFT JOIN Events a ON a.Seq = $start LEFT JOIN Events b ON b.Seq = $stop
            """, ("$start", region.StartSeq), ("$stop", region.StopSeq), ("$thread", region.ThreadId));
        using var reader = command.ExecuteReader();
        reader.Read();
        SessionQueries.Report(command, 1);
        var (frequency, zero) = (NullableInt64(reader, 0), NullableInt64(reader, 1));
        if (frequency is not > 0 || zero is null)
        {
            throw new InvalidDataException(NoClock);
        }

        if (!reader.GetBoolean(2) || reader.IsDBNull(3) || reader.IsDBNull(4))
        {
            throw new InvalidDataException(
                $"{what} begins before the events the recording kept: it was trimmed to its size limit.");
        }

        if (reader.GetInt32(5) != region.ThreadId || reader.IsDBNull(6) || !reader.GetBoolean(6))
        {
            throw new InvalidDataException($"{what} doesn't end with a tick on UI thread {region.ThreadId} in this recording.");
        }

        if (reader.GetInt64(7) > 0)
        {
            throw new InvalidDataException($"{what} crosses a tick whose start wasn't recorded or was trimmed, so it would " +
                "also hold that tick's time. It can't be attributed.");
        }

        var (start, end) = (reader.GetInt64(3), reader.GetInt64(4));
        if (end <= start)
        {
            throw new InvalidDataException($"{what} has no positive duration.");
        }

        return new(region.ThreadId, start, end, region.StartSeq, region.StopSeq, frequency.Value, zero.Value, region.Trigger);
    }

    internal static PhaseReader OpenPhases(string path) => new(path);

    // Reads a thread's phase events in one snapshot of the file, also of one still being written.
    internal sealed class PhaseReader : IDisposable
    {
        private const int Batch = 256;

        private readonly SqliteConnection connection;
        private readonly SqliteTransaction transaction;
        private readonly string ids;
        private readonly string fields;

        internal PhaseReader(string path)
        {
            connection = Open(path);
            try
            {
                transaction = connection.BeginTransaction(deferred: true);
                // Files written before marker and launcher events were stored have neither.
                var providerName = HasColumn(connection, transaction, "EventTypes", "ProviderName") ? "t.ProviderName" : "NULL";
                var launcher = HasColumn(connection, transaction, "EventTypes", "Launcher") ? "t.Launcher" : "0";
                using var command = Command(connection, transaction, $"""
                    SELECT t.TypeId, t.Provider, {providerName}, t.Name, t.Opcode,
                        (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'IsStart'),
                        (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'EventName'),
                        (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'ObjectPointer')
                    FROM EventTypes t
                    WHERE t.Provider IN ('Xaml', 'XamlDiagnostics', 'XamlProfiler', 'MicrosoftUIXaml', 'MicrosoftUIXamlControls', 'Marker')
                        AND {launcher} = 0
                        AND ((t.Opcode IN (1, 2) AND NOT (t.Provider = 'Xaml' AND t.Name IN ('Frame/Start', 'Frame/Stop')))
                            OR (t.Provider = 'Xaml' AND t.Name = 'PerfXamlEvent'))
                    ORDER BY t.TypeId
                    """);
                using var reader = command.ExecuteReader();
                var types = new Dictionary<long, PhaseEventType>();
                var isStart = new List<string>();
                var eventName = new List<string>();
                var pointer = new List<string>();
                while (reader.Read())
                {
                    var type = new PhaseEventType(reader.GetInt64(0), reader.GetString(1), NullableString(reader, 2),
                        reader.GetString(3), reader.GetInt32(4));
                    types.Add(type.TypeId, type);
                    if (type.PerfXaml)
                    {
                        void When(List<string> cases, int ordinal)
                        {
                            if (!reader.IsDBNull(ordinal))
                            {
                                cases.Add(string.Create(CultureInfo.InvariantCulture,
                                    $"WHEN {type.TypeId} THEN json_extract(e.Payload, '$[{reader.GetInt64(ordinal)}]')"));
                            }
                        }

                        When(isStart, 5);
                        When(eventName, 6);
                        When(pointer, 7);
                    }
                }

                SessionQueries.Report(command, types.Count);
                Types = types;
                ids = string.Join(",", types.Keys.Select(id => id.ToString(CultureInfo.InvariantCulture)));
                static string Case(List<string> cases) => cases.Count == 0 ? "NULL" : $"CASE e.TypeId {string.Join(" ", cases)} END";
                fields = $"{Case(isStart)}, {Case(eventName)}, {Case(pointer)}";
            }
            catch
            {
                connection.Dispose();
                throw;
            }
        }

        internal IReadOnlyDictionary<long, PhaseEventType> Types { get; }

        // The thread's phase events from startQpc to endQpc, both included, in time order. Read through the thread's time
        // index: a unary + keeps the type list from choosing the type index instead.
        internal List<PhaseEvent> Between(int threadId, long startQpc, long endQpc, CancellationToken cancellationToken) =>
            Types.Count == 0 ? [] : Read($"""
                SELECT e.Seq, e.Qpc, e.TypeId, {fields}
                FROM Events e
                WHERE e.ThreadId = $thread AND e.Qpc BETWEEN $start AND $end AND +e.TypeId IN ({ids})
                ORDER BY e.Qpc, e.Seq
                """, cancellationToken, ("$thread", threadId), ("$start", startQpc), ("$end", endQpc));

        // How many events of each phase event type, of any thread, were stored before seq, and the Seq of the latest recent
        // of them, from the type index alone.
        internal List<PhaseTypeCount> CountBefore(long seq, int recent)
        {
            var counts = new List<PhaseTypeCount>();
            if (Types.Count == 0)
            {
                return counts;
            }

            using var command = Command(connection, transaction, string.Create(CultureInfo.InvariantCulture, $"""
                SELECT g.TypeId, g.Count, g.FirstSeq, g.LastSeq,
                    (SELECT x.Seq FROM Events x WHERE x.TypeId = g.TypeId AND x.Seq < $seq ORDER BY x.Seq DESC LIMIT 1 OFFSET {recent - 1})
                FROM (SELECT e.TypeId, COUNT(*) AS Count, MIN(e.Seq) AS FirstSeq, MAX(e.Seq) AS LastSeq FROM Events e
                    WHERE e.TypeId IN ({ids}) AND e.Seq < $seq
                    GROUP BY e.TypeId) g
                """), ("$seq", seq));
            using var reader = command.ExecuteReader();
            while (reader.Read())
            {
                counts.Add(new(reader.GetInt64(0), reader.GetInt64(1), reader.GetInt64(2), reader.GetInt64(3),
                    NullableInt64(reader, 4)));
            }

            SessionQueries.Report(command, counts.Count);
            return counts;
        }

        // For each phase event type and bound, how many of its events, of any thread, were stored from the bound up to seq,
        // and the Seq of its last event before the bound, from the type index alone.
        internal List<PhaseTypeWindow> Window(IReadOnlyList<(long TypeId, long Bound)> types, long seq)
        {
            var windows = new List<PhaseTypeWindow>();
            if (types.Count == 0)
            {
                return windows;
            }

            var values = string.Join(", ", types.Select(type =>
                string.Create(CultureInfo.InvariantCulture, $"({type.TypeId}, {type.Bound})")));
            using var command = Command(connection, transaction, $"""
                SELECT v.column1,
                    (SELECT COUNT(*) FROM Events x WHERE x.TypeId = v.column1 AND x.Seq >= v.column2 AND x.Seq < $seq),
                    (SELECT MAX(x.Seq) FROM Events x WHERE x.TypeId = v.column1 AND x.Seq < v.column2)
                FROM (VALUES {values}) v
                """, ("$seq", seq));
            using var reader = command.ExecuteReader();
            while (reader.Read())
            {
                windows.Add(new(reader.GetInt64(0), reader.GetInt64(1), NullableInt64(reader, 2)));
            }

            SessionQueries.Report(command, windows.Count);
            return windows;
        }

        // How many events of some phase event types, of any thread, were stored before seq.
        internal long CountBefore(IReadOnlyCollection<long> typeIds, long seq)
        {
            using var command = Command(connection, transaction, $"""
                SELECT COUNT(*) FROM Events e WHERE e.TypeId IN ({List(typeIds)}) AND e.Seq < $seq
                """, ("$seq", seq));
            var count = (long)command.ExecuteScalar()!;
            SessionQueries.Report(command, 1);
            return count;
        }

        // The thread's events of some phase event types from before qpc, each type's stored from its Seq in from up to
        // maxSeq, in time order. Each type's range is read through the type index: the unary + keeps the thread's time index,
        // which would read every earlier event, from being chosen.
        internal List<PhaseEvent> Before(IReadOnlyDictionary<long, long> from, int threadId, long qpc, long maxSeq,
            CancellationToken cancellationToken)
        {
            if (from.Count == 0)
            {
                return [];
            }

            var ranges = string.Join(" OR ", from.GroupBy(pair => pair.Value).OrderBy(group => group.Key).Select(group =>
                string.Create(CultureInfo.InvariantCulture,
                    $"(e.TypeId IN ({List(group.Select(pair => pair.Key))}) AND e.Seq BETWEEN {group.Key} AND $max)")));
            return Read($"""
                SELECT e.Seq, e.Qpc, e.TypeId, {fields}
                FROM Events e
                WHERE ({ranges}) AND +e.ThreadId = $thread AND +e.Qpc < $qpc
                ORDER BY e.Qpc, e.Seq
                """, cancellationToken, ("$max", maxSeq), ("$thread", threadId), ("$qpc", qpc));
        }

        // The thread's events of some phase event types stored after afterSeq, in Seq order, read a batch of each type at a
        // time and merged, so a caller that stops early reads little. Each batch is read whole, so it reruns as reported.
        internal IEnumerable<PhaseEvent> After(IReadOnlyCollection<long> typeIds, int threadId, long afterSeq,
            CancellationToken cancellationToken)
        {
            var streams = typeIds.Distinct().Select(typeId => new Stream(typeId, afterSeq)).ToList();
            while (true)
            {
                cancellationToken.ThrowIfCancellationRequested();
                Stream? next = null;
                foreach (var stream in streams)
                {
                    if (stream.Pending.Count == 0 && !stream.Done)
                    {
                        var batch = Read($"""
                            SELECT e.Seq, e.Qpc, e.TypeId, {fields}
                            FROM Events e
                            WHERE e.TypeId = $type AND e.Seq > $after AND +e.ThreadId = $thread
                            ORDER BY e.Seq
                            LIMIT {Batch}
                            """, cancellationToken, ("$type", stream.TypeId), ("$after", stream.After), ("$thread", threadId));
                        batch.ForEach(stream.Pending.Enqueue);
                        stream.Done = batch.Count < Batch;
                        stream.After = batch.Count > 0 ? batch[^1].Seq : stream.After;
                    }

                    if (stream.Pending.Count > 0 && (next is null || stream.Pending.Peek().Seq < next.Pending.Peek().Seq))
                    {
                        next = stream;
                    }
                }

                if (next is null)
                {
                    yield break;
                }

                yield return next.Pending.Dequeue();
            }
        }

        public void Dispose()
        {
            transaction.Dispose();
            connection.Dispose();
        }

        private List<PhaseEvent> Read(string text, CancellationToken cancellationToken, params (string Name, object? Value)[] parameters)
        {
            using var command = Command(connection, transaction, text, parameters);
            using var reader = command.ExecuteReader();
            var events = new List<PhaseEvent>();
            while (reader.Read())
            {
                cancellationToken.ThrowIfCancellationRequested();
                bool? isStart = reader.IsDBNull(3) ? null : reader.GetValue(3) is long flag ? flag != 0 : null;
                events.Add(new(reader.GetInt64(0), reader.GetInt64(1), reader.GetInt64(2), isStart, Text(4), Text(5)));
            }

            SessionQueries.Report(command, events.Count);
            return events;

            string? Text(int ordinal) =>
                reader.IsDBNull(ordinal) ? null : Convert.ToString(reader.GetValue(ordinal), CultureInfo.InvariantCulture);
        }

        private static string List(IEnumerable<long> typeIds) =>
            string.Join(",", typeIds.Order().Select(id => id.ToString(CultureInfo.InvariantCulture)));

        private sealed class Stream(long typeId, long after)
        {
            internal long TypeId { get; } = typeId;
            internal long After { get; set; } = after;
            internal bool Done { get; set; }
            internal Queue<PhaseEvent> Pending { get; } = new();
        }
    }
}
