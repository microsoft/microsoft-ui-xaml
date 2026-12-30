// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using System.Text.Json;
using System.Text.Json.Serialization;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Storage;

// ProcessStartMilliseconds is when the process was created, in milliseconds from the start of the recording; negative
// when it was created earlier (attach, or a recorded trace, whose recording starts at the process's first stored event),
// null when unknown (a recorded trace without the kernel's process start event for it, and no creation time given).
// LauncherProcessId is the process that launched it, when known (SessionStart); the stored events of that process have
// its ID. ProcessCreatedUtc is the process's exact creation time; for a recorded trace, only when it was given. StartQpc
// is the start of the recording on the events' clock, whose frequency is QpcFrequency, and CompleteFromQpc the time of
// the first event left in a trimmed file. HardFaultsRecorded is whether the recording has the process's hard page faults.
// TraceStartMilliseconds is when a recorded trace itself started, which is before its first event of the process, and
// TraceEndMilliseconds when it ended, null when that isn't known or the session doesn't have all of the trace.
public sealed record SessionFileInfo(int ProcessId, string? ProcessName, string Source, string? EtlPath,
    SessionCoverage Coverage, DateTime StartedUtc, DateTime? EndedUtc, string? EndReason, long StoredEvents,
    long? CompleteFromSeq, int? LostByEtw, long? DroppedByProfiler, long LimitBytes, long UIElements, long Visuals, long Frames,
    double? ProcessStartMilliseconds, int? LauncherProcessId = null, string? LauncherName = null,
    DateTime? ProcessCreatedUtc = null, long? StartQpc = null, long QpcFrequency = 0, long? CompleteFromQpc = null,
    bool HardFaultsRecorded = false, [property: JsonIgnore] double? TraceStartMilliseconds = null,
    [property: JsonIgnore] double? TraceEndMilliseconds = null)
{
    // The process was running already when the recording started, so its launch wasn't recorded.
    [JsonIgnore]
    public bool Attached => Coverage == SessionCoverage.Connection || ProcessStartMilliseconds < TraceStartMilliseconds;
}

// The kinds of objects the session file indexes (SessionSchema's Objects.Kind).
public enum ObjectKind
{
    Element,
    Visual
}

// A UI element or composition visual and when its stored events were first and last, in milliseconds from the start of the
// recording. A visual's name is its owner element's label.
public sealed record SessionObject(long ObjectId, ObjectKind Kind, long Address, string? Type, string? Name, long Events,
    double FirstMilliseconds, double LastMilliseconds);

// An object an event mentions: the field that holds its address, and the object's type and name when known. For a visual
// whose parent's children were cleared, the field is "child of" the parent's field.
public sealed record ObjectMention(long ObjectId, ObjectKind Kind, string Field, string? Type, string? Name);

// A tick on a UI thread and its stored events by bucket: a row of the Ticks view. Drawn is whether the tick drew: whether
// the thread's next tick has a higher frame number; null for the thread's latest tick. Times are milliseconds from the
// start of the recording; null when not stored (see SessionSchema). LastSeq is the tick's latest event: its stop, once it
// ended. Slow is whether it took more than a 60 Hz frame.
public sealed record SessionFrame(long FrameId, int ThreadId, long FrameNumber, bool? Drawn, double? StartMilliseconds,
    double? EndMilliseconds, long Events, long Xaml, long Composition, long Other, long LastSeq, bool Slow)
{
    public double? TickMilliseconds => EndMilliseconds - StartMilliseconds;
}

// The kinds of items in the Frames tab's list (the FrameList view's ItemType): a tick, a region of interest, or another
// interesting row outside every region.
public enum FrameListItemType
{
    Tick,
    Region,
    Row
}

// One item of the FrameList view, in list order: a tick (Tick), or a region or another interesting row (Row). RegionId is
// the region a tick ends; a region's own. InInteresting and InSlow say whether the Show filter's Interesting and Slow
// choices keep the item.
public sealed record FrameListItem(long ListIndex, FrameListItemType ItemType, SessionFrame? Tick, InterestingRow? Row,
    long? RegionId, bool InInteresting, bool InSlow);

// One of the first ticks that drew (the LaunchSummary view): its frame number and when it ended, from the process's start
// or from the start of the recording.
public sealed record LaunchFrame(long FrameNumber, double Milliseconds, bool FromProcessStart);

// The first tick that drew on the first UI thread (the LaunchSummary view's first row): its ID, its thread, and when it
// ended, in milliseconds from the start of the recording.
public sealed record DrawnFrame(long TickId, int ThreadId, double EndMilliseconds);

// Reads a session file written by SessionWriter, also while it is still being written. Each statement a read runs is
// reported to SessionQueries once its rows are read.
public static partial class SessionFile
{
    public static string CpuDatabasePath(string path) => CpuSchema.PathFor(path);

    public static (uint ProcessId, long? CreationTimeFileTime) ReadProcessIdentity(string path)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, "SELECT ProcessId, ProcessCreatedUtc FROM SessionInfo");
        using var reader = command.ExecuteReader();
        if (!reader.Read()) throw new InvalidDataException("The session has no process identity.");
        return (checked((uint)reader.GetInt64(0)), reader.IsDBNull(1) ? null :
            DateTime.Parse(reader.GetString(1), CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind).ToFileTimeUtc());
    }

    public static SessionFileInfo ReadInfo(string path)
    {
        using var connection = Open(path);
        return ReadSession(connection, null).Info;
    }

    internal static (string Id, SessionFileInfo Info) ReadComparisonInfo(string path)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (info, _, _) = ReadSession(connection, transaction);
        if (info.EndedUtc is null)
            throw new InvalidDataException($"'{path}' has no recorded end. Stop and save the recording before comparing it.");
        using var command = Command(connection, transaction,
            "SELECT SessionId, QpcFrequency, StartQpc FROM SessionInfo");
        using var reader = command.ExecuteReader();
        if (!reader.Read() || string.IsNullOrWhiteSpace(reader.GetString(0)))
            throw new InvalidDataException($"'{path}' has no saved session identity.");
        if (info.StoredEvents != 0 && (reader.IsDBNull(1) || reader.GetInt64(1) <= 0 || reader.IsDBNull(2)))
            throw new InvalidDataException($"'{path}' has no recorded clock for measuring elapsed time.");
        SessionQueries.Report(command, 1);
        return (reader.GetString(0), info);
    }

    // The recorded process's name, without the counts ReadInfo computes, which scan a large file.
    public static string? ReadProcessName(string path)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, "SELECT ProcessName FROM SessionInfo");
        var name = command.ExecuteScalar();
        SessionQueries.Report(command, name is null ? 0 : 1);
        return name as string;
    }

    // Delivers the stored events in Seq order. RelativeMilliseconds is measured from the start of the recording.
    public static long Read(string path, Action<ProfilerEvent> sink, CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(sink);
        return ReadEvents(path, "SELECT Qpc, ThreadId, TypeId, Payload FROM Events ORDER BY Seq", [],
            (profilerEvent, _) => sink(profilerEvent), cancellationToken);
    }

    // Opens one consistent snapshot of the session file, also of one that is still being written.
    public static Snapshot OpenSnapshot(string path) => new(path);

    // What a session file held at one moment: its info, events and frames, and the clock its events are timed by, which
    // for a recorded trace whose frequency was not given changes once the events span a second (SessionWriter). Dispose it
    // once read, so the file's write-ahead log can be checkpointed.
    public sealed partial class Snapshot : IDisposable
    {
        private readonly string recordingPath;
        private readonly SqliteConnection connection;
        private readonly SqliteTransaction transaction;
        private readonly long frequency;
        private readonly long? startQpc;

        internal Snapshot(string path)
        {
            recordingPath = Path.GetFullPath(path);
            connection = Open(path);
            try
            {
                transaction = connection.BeginTransaction(deferred: true);
                (Info, frequency, startQpc) = ReadSession(connection, transaction);
            }
            catch
            {
                connection.Dispose();
                throw;
            }
        }

        public SessionFileInfo Info { get; }

        // A QPC timestamp of the events' clock, read from this snapshot or an earlier one of the file (whose start never
        // changes), in milliseconds from the start of the recording, as this snapshot's events are timed.
        public double Milliseconds(long qpc) => startQpc is { } start
            ? (qpc - start) * 1000.0 / frequency
            : throw new InvalidDataException("The session file has no start time.");

        // Delivers the stored events of some types after a Seq (null for all), in Seq order, and returns the last Seq
        // stored (null when there is none), to pass next time. When Info.CompleteFromSeq is more than one after the Seq
        // passed, events after that Seq were deleted, to stay within the size limit, before they were read. A type is a
        // provider's ETW ID and an event name, which matches case-insensitively.
        public long? ReadEvents(IReadOnlyCollection<(Guid ProviderId, string Name)> eventTypes, long? afterSeq,
            Action<ProfilerEvent> sink, CancellationToken cancellationToken = default)
        {
            ArgumentNullException.ThrowIfNull(sink);
            return ReadEventsWithSequence(eventTypes, afterSeq, (profilerEvent, _) => sink(profilerEvent), cancellationToken);
        }

        private long? ReadEventsWithSequence(IReadOnlyCollection<(Guid ProviderId, string Name)> eventTypes, long? afterSeq,
            Action<ProfilerEvent, long> sink, CancellationToken cancellationToken)
        {
            ArgumentNullException.ThrowIfNull(eventTypes);
            long? lastSeq;
            using (var command = Command(connection, transaction, "SELECT MAX(Seq) FROM Events"))
            {
                var value = command.ExecuteScalar();
                lastSeq = value is null or DBNull ? null : Convert.ToInt64(value, CultureInfo.InvariantCulture);
                SessionQueries.Report(command, 1);
            }

            SessionFile.ReadEvents(connection, transaction, Info, frequency, startQpc, (_, _, types) =>
                {
                    var ids = types.Where(type => eventTypes.Any(wanted => wanted.ProviderId == type.Value.ProviderId &&
                            string.Equals(wanted.Name, type.Value.Name, StringComparison.OrdinalIgnoreCase)))
                        .Select(type => type.Key.ToString(CultureInfo.InvariantCulture)).ToArray();
                    return $"""
                        SELECT Qpc, ThreadId, TypeId, Payload, Seq FROM Events
                        WHERE {(ids.Length == 0 ? "0" : $"TypeId IN ({string.Join(',', ids)})")} AND Seq > $after
                        ORDER BY Seq
                        """;
                }, [("$after", afterSeq ?? 0)], (profilerEvent, reader) => sink(profilerEvent, reader.GetInt64(4)), cancellationToken);
            return lastSeq;
        }

        // The first of the ticks the Frames tab's launch line gives (the LaunchSummary view's first row). Null while
        // there is none, while the file's start or frequency is not known, and once the file has deleted its oldest
        // events to stay within its size limit, since the first ticks may have been among them.
        public DrawnFrame? ReadFirstDrawnFrame()
        {
            using var command = Command(connection, transaction,
                "SELECT TickId, ThreadId, EndMs FROM LaunchSummary ORDER BY Position LIMIT 1");
            using var reader = command.ExecuteReader();
            DrawnFrame? frame = reader.Read() ? new(reader.GetInt64(0), reader.GetInt32(1), reader.GetDouble(2)) : null;
            SessionQueries.Report(command, frame is null ? 0 : 1);
            return frame;
        }

        public void Dispose()
        {
            transaction.Dispose();
            connection.Dispose();
        }
    }

    // The objects with stored events, in the order they were first seen: all, those of one kind, or the one with an ID or
    // address.
    public static IReadOnlyList<SessionObject> ReadObjects(string path, ObjectKind? kind = null, long? objectId = null, long? address = null)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (_, frequency, startQpc) = ReadSession(connection, transaction);
        var start = startQpc.GetValueOrDefault();
        using var command = Command(connection, transaction, """
            WITH Spans AS (
                SELECT o.ObjectId, o.Kind, o.Address, o.Type, o.Name, COUNT(DISTINCT r.Seq) AS Events,
                    MIN(r.Seq) AS FirstSeq, MAX(r.Seq) AS LastSeq
                FROM Objects o JOIN ObjectEvents r ON r.ObjectId = o.ObjectId
                WHERE ($kind IS NULL OR o.Kind = $kind) AND ($id IS NULL OR o.ObjectId = $id)
                    AND ($address IS NULL OR o.Address = $address)
                GROUP BY o.ObjectId)
            SELECT s.ObjectId, s.Kind, s.Address, s.Type, s.Name, s.Events, f.Qpc, l.Qpc
            FROM Spans s JOIN Events f ON f.Seq = s.FirstSeq JOIN Events l ON l.Seq = s.LastSeq
            ORDER BY s.FirstSeq, s.ObjectId
            """, ("$kind", kind?.ToString()), ("$id", objectId), ("$address", address));
        using var reader = command.ExecuteReader();
        var objects = new List<SessionObject>();
        while (reader.Read())
        {
            objects.Add(new(reader.GetInt64(0), Enum.Parse<ObjectKind>(reader.GetString(1)), reader.GetInt64(2), NullableString(reader, 3),
                NullableString(reader, 4), reader.GetInt64(5), (reader.GetInt64(6) - start) * 1000.0 / frequency,
                (reader.GetInt64(7) - start) * 1000.0 / frequency));
        }

        SessionQueries.Report(command, objects.Count);
        return objects;
    }

    // Delivers a page of the events that mention one object (count -1 for all) in Seq order, with the fields that hold
    // its address and the number of the frame the event belongs to, if any.
    public static long ReadTimeline(string path, long objectId, int offset, int count,
        Action<ProfilerEvent, IReadOnlyList<string>, long?> sink, CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(sink);
        return ReadEvents(path, """
            SELECT e.Qpc, e.ThreadId, e.TypeId, e.Payload, GROUP_CONCAT(r.Field), f.FrameNumber
            FROM ObjectEvents r
                JOIN Events e ON e.Seq = r.Seq
                LEFT JOIN FrameEvents x ON x.Seq = r.Seq
                LEFT JOIN Frames f ON f.FrameId = x.FrameId
            WHERE r.ObjectId = $id
            GROUP BY r.Seq
            ORDER BY r.Seq
            LIMIT $count OFFSET $offset
            """, [("$id", objectId), ("$count", count), ("$offset", offset)],
            (profilerEvent, reader) => sink(profilerEvent,
                [.. reader.GetString(4).Split(',').Select(field => int.Parse(field, CultureInfo.InvariantCulture)).Order()
                    .Select(field => FieldName(profilerEvent, field))],
                reader.IsDBNull(5) ? null : reader.GetInt64(5)),
            cancellationToken);
    }

    // How many events mention one object.
    public static long CountTimeline(string path, long objectId)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, "SELECT COUNT(DISTINCT Seq) FROM ObjectEvents WHERE ObjectId = $id",
            ("$id", objectId));
        var count = (long)command.ExecuteScalar()!;
        SessionQueries.Report(command, 1);
        return count;
    }

    // The UI element a tree snapshot node was when the snapshot was taken, from the WinRT object addresses the snapshot
    // recorded (its IUnknown and its XAML diagnostics handle). Events that carry both an element's address and its WinRT
    // object's map one to the other: the latest at or before the snapshot's QPC time, or else the first after it. The
    // element is then the one at that address at that time. Null when no stored event maps the addresses, for example when
    // the recording started after the element was created.
    public static long? FindSnapshotElement(string path, IReadOnlyCollection<long> addresses, long qpc)
    {
        ArgumentNullException.ThrowIfNull(addresses);
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        (string Event, string Element, string Peer)[] pairs =
        [
            ("PeerAssociated", "ElementId", "PeerHandle"), ("ElementEnteredTree", "ElementId", "PeerHandle"),
            ("ChildAdded", "ChildId", "ChildPeerHandle"), ("ChildInserted", "ChildId", "ChildPeerHandle")
        ];
        var shapes = new List<(long TypeId, int Element, int Peer)>();
        // A marker provider's fields mean what its app makes them mean, whatever its events are named.
        using (var command = Command(connection, transaction,
            $"SELECT TypeId, Name, FieldNames FROM EventTypes WHERE Provider <> '{XamlProvider.Marker}'"))
        {
            using var reader = command.ExecuteReader();
            long read = 0;
            while (reader.Read())
            {
                read++;
                var names = reader.GetString(2).Split(',');
                foreach (var pair in pairs.Where(pair => pair.Event == reader.GetString(1)))
                {
                    var element = Array.IndexOf(names, pair.Element);
                    var peer = Array.IndexOf(names, pair.Peer);
                    if (element >= 0 && peer >= 0)
                    {
                        shapes.Add((reader.GetInt64(0), element, peer));
                    }
                }
            }

            SessionQueries.Report(command, read);
        }

        if (shapes.Count == 0 || addresses.Count == 0)
        {
            return null;
        }

        string Field(Func<(long TypeId, int Element, int Peer), int> index) => "CASE TypeId " +
            string.Join(" ", shapes.Select(shape => $"WHEN {shape.TypeId} THEN json_extract(Payload, '$[{index(shape)}]')")) + " END";
        long? before = null;
        long? after = null;
        using (var command = Command(connection, transaction, $"""
            SELECT Qpc, Element
            FROM (SELECT Seq, Qpc, {Field(shape => shape.Element)} AS Element, {Field(shape => shape.Peer)} AS Peer
                FROM Events
                WHERE TypeId IN ({string.Join(", ", shapes.Select(shape => shape.TypeId))}))
            WHERE Peer IN (SELECT value FROM json_each($addresses))
            ORDER BY Seq
            """, ("$addresses", $"[{string.Join(",", addresses.Select(address => address.ToString(CultureInfo.InvariantCulture)))}]")))
        {
            using var reader = command.ExecuteReader();
            long read = 0;
            while (reader.Read())
            {
                read++;
                if (reader.GetInt64(0) <= qpc)
                {
                    before = reader.GetInt64(1);
                }
                else
                {
                    after = reader.GetInt64(1);
                    break;
                }
            }

            // The rows read, up to the first after the snapshot.
            SessionQueries.Report(command, read);
        }

        if ((before ?? after) is not { } elementAddress)
        {
            return null;
        }

        return ObjectAt(connection, transaction, ObjectKind.Element, elementAddress, qpc);
    }

    // The visual a composition snapshot node was when the snapshot was taken. The snapshot records the visual's IVisual
    // pointer, the same address the visual events carry. Null when no stored event mentions it, for example when the
    // recording started after the visual was inserted.
    public static long? FindSnapshotVisual(string path, long address, long qpc)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        return ObjectAt(connection, transaction, ObjectKind.Visual, address, qpc);
    }

    // The object of a kind at an address at a QPC time: of those stored there, the last first seen at or before that
    // time, or else the first.
    private static long? ObjectAt(SqliteConnection connection, SqliteTransaction transaction, ObjectKind kind, long address, long qpc)
    {
        using var objects = Command(connection, transaction, """
            SELECT o.ObjectId, MIN(e.Qpc)
            FROM Objects o JOIN ObjectEvents r ON r.ObjectId = o.ObjectId JOIN Events e ON e.Seq = r.Seq
            WHERE o.Address = $address AND o.Kind = $kind
            GROUP BY o.ObjectId
            ORDER BY MIN(r.Seq)
            """, ("$address", address), ("$kind", kind.ToString()));
        using var rows = objects.ExecuteReader();
        long? found = null;
        long read = 0;
        while (rows.Read())
        {
            read++;
            if (found is null || rows.GetInt64(1) <= qpc)
            {
                found = rows.GetInt64(0);
            }
        }

        SessionQueries.Report(objects, read);
        return found;
    }

    // The ticks with stored events (the Ticks view), in the order they were first seen: all, or the one with an ID.
    public static IReadOnlyList<SessionFrame> ReadFrames(string path, long? frameId = null)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, """
            SELECT TickId, ThreadId, FrameNumber, Drew, StartMs, EndMs, Events, Xaml, Composition, Other, LastSeq, Slow
            FROM Ticks
            WHERE $id IS NULL OR TickId = $id
            ORDER BY TickId
            """, ("$id", frameId));
        using var reader = command.ExecuteReader();
        var frames = new List<SessionFrame>();
        while (reader.Read())
        {
            frames.Add(new(reader.GetInt64(0), reader.GetInt32(1), reader.GetInt64(2), NullableBoolean(reader, 3), NullableDouble(reader, 4),
                NullableDouble(reader, 5), reader.GetInt64(6), reader.GetInt64(7), reader.GetInt64(8), reader.GetInt64(9),
                reader.GetInt64(10), reader.GetBoolean(11)));
        }

        SessionQueries.Report(command, frames.Count);
        return frames;
    }

    // The Frames tab's list (the FrameList view), in order.
    public static IReadOnlyList<FrameListItem> ReadFrameList(string path)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, """
            SELECT ListIndex, ItemType, TickId, RegionId, RowType, Name, Trigger, ThreadId, FrameNumber, StartSeq, StopSeq,
                StartMs, StopMs, Drew, Slow, Events, Xaml, Composition, Other, InInteresting, InSlow
            FROM FrameList
            ORDER BY ListIndex
            """);
        using var reader = command.ExecuteReader();
        var items = new List<FrameListItem>();
        while (reader.Read())
        {
            var type = Enum.Parse<FrameListItemType>(reader.GetString(1));
            var tick = type == FrameListItemType.Tick
                ? new SessionFrame(reader.GetInt64(2), reader.GetInt32(7), reader.GetInt64(8), NullableBoolean(reader, 13),
                    NullableDouble(reader, 11), NullableDouble(reader, 12), reader.GetInt64(15), reader.GetInt64(16), reader.GetInt64(17),
                    reader.GetInt64(18), reader.GetInt64(10), reader.GetBoolean(14))
                : null;
            var row = type == FrameListItemType.Tick ? null
                : new InterestingRow(Enum.Parse<InterestingRowType>(reader.GetString(4)), reader.GetString(5), reader.GetInt32(7),
                    reader.GetInt64(9), reader.GetInt64(10), reader.GetDouble(11), reader.GetDouble(12), NullableInt64(reader, 8),
                    NullableString(reader, 6), NullableInt64(reader, 3), NullableInt64(reader, 2));
            items.Add(new(reader.GetInt64(0), type, tick, row, NullableInt64(reader, 3), reader.GetBoolean(19), reader.GetBoolean(20)));
        }

        SessionQueries.Report(command, items.Count);
        return items;
    }

    // The regions of interest and the interesting rows (the InterestingRows view) in file order, a region before the rows
    // that start with it: all, or those that start in one region (by its RegionId), the region first.
    public static IReadOnlyList<InterestingRow> ReadInterestingRows(string path, long? regionId = null)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, """
            SELECT Type, Name, Trigger, ThreadId, StartSeq, StopSeq, StartMs, StopMs, FrameNumber, RegionId, TickId
            FROM InterestingRows
            WHERE $region IS NULL OR RegionId = $region
            ORDER BY StartSeq, Type <> 'Region'
            """, ("$region", regionId));
        using var reader = command.ExecuteReader();
        var rows = new List<InterestingRow>();
        while (reader.Read())
        {
            rows.Add(new(Enum.Parse<InterestingRowType>(reader.GetString(0)), reader.GetString(1), reader.GetInt32(3), reader.GetInt64(4),
                reader.GetInt64(5), reader.GetDouble(6), reader.GetDouble(7), NullableInt64(reader, 8), NullableString(reader, 2),
                NullableInt64(reader, 9), NullableInt64(reader, 10)));
        }

        SessionQueries.Report(command, rows.Count);
        return rows;
    }

    // When the first ticks that drew ended (the LaunchSummary view); empty for a trimmed file.
    public static IReadOnlyList<LaunchFrame> ReadLaunchSummary(string path)
    {
        using var connection = Open(path);
        using var command = Command(connection, null, "SELECT FrameNumber, Ms, MeasuredFrom FROM LaunchSummary ORDER BY Position");
        using var reader = command.ExecuteReader();
        var frames = new List<LaunchFrame>();
        while (reader.Read())
        {
            frames.Add(new(reader.GetInt64(0), reader.GetDouble(1), reader.GetString(2) == "ProcessStart"));
        }

        SessionQueries.Report(command, frames.Count);
        return frames;
    }

    // Delivers a tick's events in Seq order with each event's bucket and the objects it mentions: optionally one
    // bucket's, those matching a filter (see EventsQuery), and a page of them (count -1 for all).
    public static long ReadFrameEvents(string path, long frameId, string? bucket, string? filter, int offset, int count,
        Action<ProfilerEvent, string, IReadOnlyList<ObjectMention>> sink, CancellationToken cancellationToken = default) =>
        ReadScopedEvents(path, (_, _) => FrameScope(frameId), bucket, filter, offset, count, sink, cancellationToken);

    // How many of a tick's events ReadFrameEvents would deliver without a page.
    public static long CountFrameEvents(string path, long frameId, string? bucket, string? filter) =>
        CountScopedEvents(path, FrameScope(frameId), bucket, filter);

    // Delivers one thread's events from firstSeq to lastSeq, as ReadFrameEvents does a tick's: the events of an
    // InterestingRow. An event that belongs to no tick, such as one on a thread that never ticks, is in bucket Other.
    public static long ReadSpanEvents(string path, int threadId, long firstSeq, long lastSeq, string? bucket, string? filter,
        int offset, int count, Action<ProfilerEvent, string, IReadOnlyList<ObjectMention>> sink,
        CancellationToken cancellationToken = default) =>
        ReadScopedEvents(path, (_, _) => SpanScope(threadId, firstSeq, lastSeq), bucket, filter, offset, count, sink, cancellationToken);

    // How many events ReadSpanEvents would deliver without a page.
    public static long CountSpanEvents(string path, int threadId, long firstSeq, long lastSeq, string? bucket, string? filter) =>
        CountScopedEvents(path, SpanScope(threadId, firstSeq, lastSeq), bucket, filter);

    // Where a query's events come from and which of them it keeps. Every scope names a view with EventDetails' columns d.
    private sealed record EventScope(string From, string Where, (string Name, object? Value)[] Parameters);

    private static EventScope FrameScope(long frameId) => new("TickEvents d", "d.TickId = $id", [("$id", frameId)]);

    // Kernel DLL events come from a separate reader and can be stored after later regions' events; see DllLoads.
    private const string NoDllEvents = "d.Provider NOT IN ('KernelProcess', 'KernelImage', 'KernelMemory')";

    private static EventScope SpanScope(int threadId, long firstSeq, long lastSeq) =>
        new("EventDetails d", $"d.Seq BETWEEN $first AND $last AND d.ThreadId = $thread AND {NoDllEvents}",
            [("$first", firstSeq), ("$last", lastSeq), ("$thread", threadId)]);

    // The scope is made from the session's clock: the time zero of its events, and the ticks per second.
    private static long ReadScopedEvents(string path, Func<long, long, EventScope> scope, string? bucket, string? filter,
        int offset, int count, Action<ProfilerEvent, string, IReadOnlyList<ObjectMention>> sink, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(sink);
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (info, frequency, startQpc) = ReadSession(connection, transaction);
        var (where, parameters) = EventsQuery(scope(startQpc.GetValueOrDefault(), frequency), bucket, filter);
        return ReadEvents(connection, transaction, info, frequency, startQpc, (_, _, _) => $"""
            SELECT d.Qpc, d.ThreadId, d.TypeId, d.Payload, d.Bucket, d.Mentions
            {where}
            ORDER BY d.Seq
            LIMIT $count OFFSET $offset
            """, [.. parameters, ("$count", count), ("$offset", offset)],
            (profilerEvent, reader) => sink(profilerEvent, reader.GetString(4), Mentions(reader.GetString(5))), cancellationToken);
    }

    private static long CountScopedEvents(string path, EventScope scope, string? bucket, string? filter)
    {
        using var connection = Open(path);
        var (where, parameters) = EventsQuery(scope, bucket, filter);
        using var command = Command(connection, null, $"SELECT COUNT(*) {where}", parameters);
        var count = (long)command.ExecuteScalar()!;
        SessionQueries.Report(command, 1);
        return count;
    }

    // A filter keeps the events whose name contains its text, case-insensitively. Text also matches string field values
    // that contain it; a number (decimal, or hex with 0x) matches numeric fields with exactly that value instead.
    private static (string Where, (string Name, object? Value)[] Parameters) EventsQuery(EventScope scope, string? bucket,
        string? filter)
    {
        filter = string.IsNullOrWhiteSpace(filter) ? null : filter.Trim();
        var isHex = filter?.StartsWith("0x", StringComparison.OrdinalIgnoreCase) == true;
        ulong? unsigned = filter is null ? null
            : ulong.TryParse(isHex ? filter.AsSpan(2) : filter.AsSpan(),
                isHex ? NumberStyles.AllowHexSpecifier : NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var handle)
                ? handle : null;
        long? number = isHex ? unsigned is { } hex ? unchecked((long)hex) : null
            : filter is null ? null
                : long.TryParse(filter, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var value) ? value : null;
        // json_each rounds large unsigned integers to REAL; compare their original JSON tokens instead.
        return ($"""
            FROM {scope.From}
            WHERE {scope.Where} AND ($bucket IS NULL OR d.Bucket = $bucket)
                AND ($like IS NULL OR d.Name LIKE $like ESCAPE '\' OR EXISTS (
                    SELECT 1 FROM json_each(d.Payload) v
                    WHERE ($number IS NULL AND $unsigned IS NULL AND v.type = 'text' AND v.value LIKE $like ESCAPE '\')
                        OR (v.type IN ('integer', 'real') AND v.value = $number)
                        OR ($unsigned IS NOT NULL AND v.type = 'integer' AND (d.Payload -> v.key) = $unsigned)))
            """, [.. scope.Parameters, ("$bucket", bucket),
                ("$like", ContainsPattern(filter)), ("$number", number),
                ("$unsigned", unsigned is > long.MaxValue ? unsigned.Value.ToString(CultureInfo.InvariantCulture) : null)]);
    }

    // The LIKE pattern (with ESCAPE '\') of the texts that contain a text. Null when there is none.
    private static string? ContainsPattern(string? text) => string.IsNullOrWhiteSpace(text) ? null
        : $"%{text.Trim().Replace(@"\", @"\\").Replace("%", @"\%").Replace("_", @"\_")}%";

    // Runs a query whose columns are Qpc, ThreadId, TypeId, Payload and then any others, which the sink reads from the
    // reader along with each event.
    private static long ReadEvents(string path, string query, (string Name, object? Value)[] parameters,
        Action<ProfilerEvent, SqliteDataReader> sink, CancellationToken cancellationToken) =>
        ReadEvents(path, (_, _, _) => query, parameters, sink, cancellationToken);

    // The same, with a query that depends on the file's event types, read in the same snapshot as the events.
    private static long ReadEvents(string path,
        Func<SqliteConnection, SqliteTransaction, IReadOnlyDictionary<long, StoredType>, string> query,
        (string Name, object? Value)[] parameters, Action<ProfilerEvent, SqliteDataReader> sink, CancellationToken cancellationToken)
    {
        using var connection = Open(path);
        // One read transaction, so a file still being written is read as one consistent snapshot: every stored event's
        // type is among the types read.
        using var transaction = connection.BeginTransaction(deferred: true);
        var (info, frequency, startQpc) = ReadSession(connection, transaction);
        return ReadEvents(connection, transaction, info, frequency, startQpc, query, parameters, sink, cancellationToken);
    }

    // The same, in a read transaction that has read the session.
    private static long ReadEvents(SqliteConnection connection, SqliteTransaction transaction, SessionFileInfo info,
        long frequency, long? startQpc, Func<SqliteConnection, SqliteTransaction, IReadOnlyDictionary<long, StoredType>, string> query,
        (string Name, object? Value)[] parameters, Action<ProfilerEvent, SqliteDataReader> sink, CancellationToken cancellationToken)
    {
        // Files written before marker providers were added have no events from them.
        var marker = HasColumn(connection, transaction, "EventTypes", "ProviderId") ? "ProviderName, ProviderId" : "NULL, NULL";
        // Files written before launcher events were added have none.
        var launcher = HasColumn(connection, transaction, "EventTypes", "Launcher") ? "Launcher" : "0";
        var identity = HasColumn(connection, transaction, "EventTypes", "EventId") ? "EventId, Version" : "NULL, NULL";
        var types = new Dictionary<long, StoredType>();
        using (var command = Command(connection, transaction,
            $"SELECT TypeId, Provider, Name, Opcode, FieldNames, FieldTypes, TraceLogging, {marker}, {launcher}, {identity} FROM EventTypes"))
        {
            using var reader = command.ExecuteReader();
            long read = 0;
            while (reader.Read())
            {
                read++;
                var names = reader.GetString(4).Split(',', StringSplitOptions.RemoveEmptyEntries);
                var fieldTypes = reader.GetString(5).Split(',', StringSplitOptions.RemoveEmptyEntries)
                    .Select(EventPayload.ParseType).ToArray();
                if (fieldTypes.Length != names.Length)
                {
                    throw new InvalidDataException("An event type's field names and types do not match.");
                }

                var provider = Enum.Parse<XamlProvider>(reader.GetString(1));
                var markerProvider = provider == XamlProvider.Marker
                    ? new MarkerProvider(reader.GetString(7), Guid.Parse(reader.GetString(8)))
                    : null;
                types[reader.GetInt64(0)] = new(provider, markerProvider, reader.GetBoolean(6), reader.GetString(2),
                    reader.GetInt32(3), names, fieldTypes, reader.GetBoolean(9),
                    reader.IsDBNull(10) ? null : reader.GetInt32(10), reader.IsDBNull(11) ? null : reader.GetInt32(11));
            }

            SessionQueries.Report(command, read);
        }

        // A launcher event in a file that doesn't name the launcher has process ID 0, which is never the target's.
        var launcherProcessId = info.LauncherProcessId ?? 0;
        long delivered = 0;
        using (var command = Command(connection, transaction, query(connection, transaction, types), parameters))
        {
            using var reader = command.ExecuteReader();
            while (reader.Read())
            {
                cancellationToken.ThrowIfCancellationRequested();
                var qpc = reader.GetInt64(0);
                startQpc ??= qpc;
                var type = types[reader.GetInt64(2)];
                sink(new(qpc, (qpc - startQpc.Value) * 1000.0 / frequency, type.Launcher ? launcherProcessId : info.ProcessId,
                    reader.GetInt32(1), type.Provider, type.TraceLogging, type.Name, type.Opcode,
                    EventPayload.Read(reader.GetFieldValue<byte[]>(3), type.Names, type.Types), type.Marker, type.EventId, type.Version), reader);
                delivered++;
            }

            SessionQueries.Report(command, delivered);
        }

        return delivered;
    }

    // An EventTypes row.
    private sealed record StoredType(XamlProvider Provider, MarkerProvider? Marker, bool TraceLogging, string Name, int Opcode,
        string[] Names, FieldType[] Types, bool Launcher, int? EventId, int? Version)
    {
        public Guid ProviderId => Marker?.Id ?? XamlProviders.IdOf(Provider);
    }

    internal static bool HasColumn(SqliteConnection connection, SqliteTransaction? transaction, string table, string column) =>
        Sql.Scalar(connection, $"SELECT COUNT(*) FROM pragma_table_info('{table}') WHERE name = $column", transaction,
            ("$column", column)) > 0;

    // The mentions column of EventDetails: one object per mention, with the name of the field that holds the address.
    private static IReadOnlyList<ObjectMention> Mentions(string json)
    {
        if (json == "[]")
        {
            return [];
        }

        static string? Text(JsonElement value) => value.ValueKind == JsonValueKind.Null ? null : value.GetString();
        using var document = JsonDocument.Parse(json);
        return [.. document.RootElement.EnumerateArray().Select(mention => new ObjectMention(mention.GetProperty("ObjectId").GetInt64(),
            Enum.Parse<ObjectKind>(mention.GetProperty("Kind").GetString()!), mention.GetProperty("Field").GetString()!,
            Text(mention.GetProperty("Type")), Text(mention.GetProperty("Name"))))];
    }

    // The name of the field a mention is in (ObjectEvents.Field): -1 - i for a child whose parent is in field i.
    private static string FieldName(ProfilerEvent profilerEvent, int field) =>
        field >= 0 ? profilerEvent.Fields[field].Name : $"child of {profilerEvent.Fields[-1 - field].Name}";

    private static SqliteCommand Command(SqliteConnection connection, SqliteTransaction? transaction, string text,
        params (string Name, object? Value)[] parameters)
    {
        var command = connection.CreateCommand();
        command.Transaction = transaction;
        command.CommandText = text;
        foreach (var (name, value) in parameters)
        {
            command.Parameters.AddWithValue(name, value ?? DBNull.Value);
        }

        return command;
    }

    // Event reads do not open the potentially large CPU database. CPU reads attach it on demand.
    internal static SqliteConnection Open(string path, bool includeCpu = false, SqliteOpenMode mode = SqliteOpenMode.ReadOnly)
    {
        ArgumentException.ThrowIfNullOrEmpty(path);
        if (!File.Exists(path))
        {
            throw new FileNotFoundException("The session file was not found.", path);
        }

        var connection = new SqliteConnection(new SqliteConnectionStringBuilder
        {
            DataSource = path,
            Mode = mode,
            Pooling = false
        }.ToString());
        try
        {
            connection.Open();
            var version = Sql.Scalar(connection, "PRAGMA user_version");
            if (version != SessionSchema.Version && version != SessionSchema.LegacyVersion)
            {
                throw new InvalidDataException(
                    $"'{path}' is not a WinUI Profiler session file of version {SessionSchema.Version} (found version {version}).");
            }

            // Files written before the shared views were added are not read.
            if (Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'view' AND name = 'FrameList'") == 0)
            {
                throw new InvalidDataException(
                    $"'{path}' was written by an earlier WinUI Profiler, without the shared views. Record it again.");
            }

            if (includeCpu && version == SessionSchema.Version &&
                Sql.Scalar(connection, "SELECT COUNT(*) FROM SessionInfo WHERE CpuDatabaseVersion IS NOT NULL") != 0)
            {
                var cpuVersion = Sql.Scalar(connection, "SELECT CpuDatabaseVersion FROM SessionInfo");
                if (cpuVersion != CpuSchema.Version)
                {
                    throw new InvalidDataException($"'{path}' requires an unsupported CPU database version: {cpuVersion}.");
                }

                var cpuPath = CpuSchema.PathFor(path);
                if (!File.Exists(cpuPath))
                {
                    throw new FileNotFoundException($"The session's CPU database was not found: {cpuPath}", cpuPath);
                }

                CpuSchema.Attach(connection, cpuPath);
                if (Sql.Scalar(connection, "PRAGMA cpu.user_version") != cpuVersion ||
                    Sql.Scalar(connection, """
                        SELECT COUNT(*) FROM cpu.CpuSessionInfo c JOIN main.SessionInfo s ON c.SessionId = s.SessionId
                        """) != 1)
                {
                    throw new InvalidDataException($"'{cpuPath}' is not the CPU database for session '{path}' or has an unsupported version.");
                }

                Sql.Execute(connection, CpuSchema.ReadViews);
            }

            return connection;
        }
        catch
        {
            connection.Dispose();
            throw;
        }
    }

    // A recording that stopped before its frequency was known falls back to this machine's QPC frequency.
    private static (SessionFileInfo Info, long Frequency, long? StartQpc) ReadSession(SqliteConnection connection,
        SqliteTransaction? transaction)
    {
        // Files written before these columns were added are otherwise the same.
        var processStartQpc = HasColumn(connection, transaction, "SessionInfo", "ProcessStartQpc") ? "ProcessStartQpc" : "NULL";
        var launcher = HasColumn(connection, transaction, "SessionInfo", "LauncherProcessId") ? "LauncherProcessId, LauncherName" : "NULL, NULL";
        var traceStartQpc = HasColumn(connection, transaction, "SessionInfo", "TraceStartQpc") ? "TraceStartQpc" : "NULL";
        var traceEndQpc = HasColumn(connection, transaction, "SessionInfo", "TraceEndQpc") ? "TraceEndQpc" : "NULL";
        // A fault is proof too, as in the DllLoads view: a trace can have them without saying so.
        var hardFaults = HasColumn(connection, transaction, "SessionInfo", "HardFaultCaptureEnabled")
            ? "HardFaultCaptureEnabled OR EXISTS (SELECT 1 FROM HardFaults)" : "0";
        using var command = Command(connection, transaction, $"""
            SELECT ProcessId, ProcessName, Source, EtlPath, Coverage, StartedUtc, EndedUtc, EndReason, CompleteFromSeq,
                LostByEtw, DroppedByProfiler, LimitBytes, QpcFrequency, StartQpc,
                (SELECT COALESCE(MAX(Seq) - MIN(Seq) + 1, 0) FROM Events), (SELECT COUNT(*) FROM Objects WHERE Kind = 'Element'),
                (SELECT COUNT(*) FROM Frames), ProcessCreatedUtc, StartedQpc, (SELECT COUNT(*) FROM Objects WHERE Kind = 'Visual'),
                {processStartQpc}, {launcher}, CompleteFromQpc, {traceStartQpc}, {hardFaults}, {traceEndQpc}
            FROM SessionInfo
            """);
        using var reader = command.ExecuteReader();
        if (!reader.Read())
        {
            throw new InvalidDataException("The session file has no session record.");
        }

        var frequency = reader.IsDBNull(12) ? Stopwatch.Frequency : reader.GetInt64(12);
        long? startQpc = reader.IsDBNull(13) ? null : reader.GetInt64(13);
        var startedUtc = ParseUtc(reader.GetString(5));
        // A recorded trace has the process start on the events' clock. For a live session, StartedQpc was read with
        // StartedUtc, so the process creation time maps onto the events' QPC clock.
        double? processStart = startQpc is not { } start ? null
            : !reader.IsDBNull(20) ? (reader.GetInt64(20) - start) * 1000.0 / frequency
            : !reader.IsDBNull(17) && !reader.IsDBNull(18)
                ? (reader.GetInt64(18) - start) * 1000.0 / frequency - (startedUtc - ParseUtc(reader.GetString(17))).TotalMilliseconds
                : null;
        var info = new SessionFileInfo(reader.GetInt32(0), NullableString(reader, 1), reader.GetString(2), NullableString(reader, 3),
            Enum.Parse<SessionCoverage>(reader.GetString(4)), startedUtc,
            reader.IsDBNull(6) ? null : ParseUtc(reader.GetString(6)), NullableString(reader, 7),
            reader.GetInt64(14), reader.IsDBNull(8) ? null : reader.GetInt64(8), reader.IsDBNull(9) ? null : reader.GetInt32(9),
            reader.IsDBNull(10) ? null : reader.GetInt64(10), reader.GetInt64(11), reader.GetInt64(15), reader.GetInt64(19),
            reader.GetInt64(16), processStart, reader.IsDBNull(21) ? null : reader.GetInt32(21), NullableString(reader, 22),
            reader.IsDBNull(17) ? null : ParseUtc(reader.GetString(17)), startQpc, frequency, NullableInt64(reader, 23),
            reader.GetBoolean(25), (NullableInt64(reader, 24) - startQpc) * 1000.0 / frequency,
            (NullableInt64(reader, 26) - startQpc) * 1000.0 / frequency);

        // The one row read; SessionInfo has no other.
        SessionQueries.Report(command, 1);
        return (info, frequency, startQpc);
    }

    private static string? NullableString(SqliteDataReader reader, int ordinal) => reader.IsDBNull(ordinal) ? null : reader.GetString(ordinal);

    private static long? NullableInt64(SqliteDataReader reader, int ordinal) => reader.IsDBNull(ordinal) ? null : reader.GetInt64(ordinal);

    private static double? NullableDouble(SqliteDataReader reader, int ordinal) => reader.IsDBNull(ordinal) ? null : reader.GetDouble(ordinal);

    private static bool? NullableBoolean(SqliteDataReader reader, int ordinal) => reader.IsDBNull(ordinal) ? null : reader.GetBoolean(ordinal);

    private static DateTime ParseUtc(string text) => DateTime.Parse(text, CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind);
}
