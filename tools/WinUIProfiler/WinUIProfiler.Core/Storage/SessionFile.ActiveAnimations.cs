// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Data.Sqlite;
using SQLitePCL;

namespace WinUIProfiler.Engine.Storage;

/// <summary>
/// A storyboard's latest bookkeeping (a row of ActiveStoryboards). IDs are process-local. ActiveSinceMs is the first
/// record of its latest run that saw it Active; ActiveForMs and SinceObservedMs run from it and from LastObservedMs to the
/// end of the recording.
/// </summary>
public sealed record StoryboardState(ulong StoryboardId, string? Name, ulong? Run, string? State, string? Operation,
    double StateMs, bool? IsPaused, bool? HasIndependentAnimation, bool? IsInTimeManager, long? ChildCount, double FirstMs,
    double? ActiveSinceMs, double? LastObservedMs, ulong? ParentTimelineId, ulong? RootTimelineId, long OmittedEvents,
    double? ActiveForMs, double? SinceObservedMs)
{
    public string Label => Name ?? $"Storyboard #{StoryboardId}";
}

/// <summary>A storyboard or timeline in AnimationActivity (a row of AnimationTimelines).</summary>
public sealed record AnimationTimeline(ulong TimelineId, ulong? ParentTimelineId, ulong? RootTimelineId, string? Name,
    string? TargetName, string? PropertyPath, string? AnimationKind, string? LastOperation, double FirstMs, double LastMs,
    long Records, long OmittedEvents)
{
    /// <summary>Its name, else its target and property, else its ID.</summary>
    public string Label => Name ?? (TargetName, PropertyPath) switch
    {
        (null, null) => $"Timeline #{TimelineId}",
        (null, { } property) => property,
        ({ } target, null) => target,
        ({ } target, { } property) => $"{target}.{property}",
    };
}

/// <summary>One StoryboardActivity or AnimationActivity record (a row of AnimationRecords).</summary>
public sealed record AnimationRecord(long Sequence, double Milliseconds, string Source, ulong TimelineId, string? Operation,
    string? State, string? Name);

/// <summary>
/// The storyboards running at the end of a recording, from the runtime's animation bookkeeping. Storyboards and Timelines
/// count all those the recording saw; DestroyedWhileActive the storyboards destroyed without being stopped (their page, or
/// the app, went away while they ran); OmittedEvents the records the runtime's limits dropped. TemporaryViews is true when
/// the file had no animation views, or earlier versions of them, so the read created the current ones as TEMP views.
/// </summary>
public sealed record ActiveAnimationsReport(SessionFileInfo Session, double? EndMs, long Storyboards,
    long DestroyedWhileActive, long Timelines, long OmittedEvents, IReadOnlyList<StoryboardState> Active, bool TemporaryViews);

public static partial class SessionFile
{
    // Times are read as QPC timestamps and converted with ReadSession's frequency, which falls back to this machine's when
    // the recording didn't store one: the views' Ms columns are null then.
    private const string StoryboardColumns = """
        StoryboardId, Name, Run, State, Operation, StateQpc, IsPaused, HasIndependentAnimation, IsInTimeManager, ChildCount,
        FirstQpc, ActiveSinceQpc, LastObservedQpc, ParentTimelineId, RootTimelineId, OmittedEvents
        """;

    /// <summary>
    /// Reads the storyboards whose latest state is Active, longest running first, and counts of what the bookkeeping saw.
    /// Cancelling throws OperationCanceledException, also while a statement runs.
    /// </summary>
    public static ActiveAnimationsReport ReadActiveAnimations(string path, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using var connection = Open(path);
        var created = EnsureAnimationViews(connection);
        using var transaction = connection.BeginTransaction(deferred: true);

        // As ReadGpu: a view's statement does its work before its first row, so SQLite's progress handler checks the token.
        raw.sqlite3_progress_handler(connection.Handle, 1000, _ => cancellationToken.IsCancellationRequested ? 1 : 0, null);
        try
        {
            var (info, frequency, startQpc) = ReadSession(connection, transaction);
            var clock = new AnimationClock(frequency, startQpc.GetValueOrDefault());
            var active = new List<StoryboardState>();
            // Longest running first: every one runs to the end of the recording.
            using (var command = Command(connection, transaction, $"""
                SELECT {StoryboardColumns}, EndQpc FROM ActiveStoryboards ORDER BY ActiveSinceQpc, StoryboardId
                """))
            {
                using var reader = command.ExecuteReader();
                while (reader.Read())
                {
                    active.Add(ReadStoryboard(reader, clock));
                }
                SessionQueries.Report(command, active.Count);
            }

            using (var command = Command(connection, transaction, """
                SELECT (SELECT COUNT(*) FROM StoryboardStates),
                    (SELECT COUNT(*) FROM StoryboardStates WHERE State = 'Destroyed' AND LastLiveState = 'Active'),
                    COUNT(*), COALESCE(SUM(OmittedEvents), 0), (SELECT Qpc FROM Events ORDER BY Seq DESC LIMIT 1)
                FROM AnimationTimelines
                """))
            {
                using var reader = command.ExecuteReader();
                reader.Read();
                SessionQueries.Report(command, 1);
                // A cancel since SQLite last asked would otherwise return the report.
                cancellationToken.ThrowIfCancellationRequested();
                return new(info, clock.Ms(NullableInt64(reader, 4)), reader.GetInt64(0), reader.GetInt64(1),
                    reader.GetInt64(2), reader.GetInt64(3), active, created.Count > 0);
            }
        }
        catch (SqliteException error) when (error.SqliteErrorCode == raw.SQLITE_INTERRUPT &&
            cancellationToken.IsCancellationRequested)
        {
            throw new OperationCanceledException("The operation was canceled.", error, cancellationToken);
        }
        finally
        {
            raw.sqlite3_progress_handler(connection.Handle, 0, null, null);
        }
    }

    /// <summary>
    /// Reads the timelines under a storyboard: its children, and for a root storyboard everything in its tree.
    /// </summary>
    public static IReadOnlyList<AnimationTimeline> ReadStoryboardTimelines(string path, ulong storyboardId)
    {
        using var connection = Open(path);
        EnsureAnimationViews(connection);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (_, frequency, startQpc) = ReadSession(connection, transaction);
        var clock = new AnimationClock(frequency, startQpc.GetValueOrDefault());
        using var command = Command(connection, transaction, """
            SELECT TimelineId, ParentTimelineId, RootTimelineId, Name, TargetName, PropertyPath, AnimationKind, LastOperation,
                FirstQpc, LastQpc, Records, OmittedEvents
            FROM AnimationTimelines
            WHERE TimelineId <> $storyboard AND (ParentTimelineId = $storyboard OR RootTimelineId = $storyboard)
            ORDER BY FirstQpc, TimelineId
            """, ("$storyboard", StoredId(storyboardId)));
        using var reader = command.ExecuteReader();
        var rows = new List<AnimationTimeline>();
        while (reader.Read())
        {
            rows.Add(new(AnimationId(reader, 0), NullableAnimationId(reader, 1), NullableAnimationId(reader, 2), NullableString(reader, 3),
                NullableString(reader, 4), NullableString(reader, 5), NullableString(reader, 6), NullableString(reader, 7),
                clock.Ms(reader.GetInt64(8)), clock.Ms(reader.GetInt64(9)), reader.GetInt64(10), reader.GetInt64(11)));
        }
        SessionQueries.Report(command, rows.Count);
        return rows;
    }

    /// <summary>Reads the latest <paramref name="limit"/> bookkeeping records of a storyboard or timeline, in order.</summary>
    public static IReadOnlyList<AnimationRecord> ReadAnimationRecords(string path, ulong timelineId, int limit = 500)
    {
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(limit);
        using var connection = Open(path);
        EnsureAnimationViews(connection);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (_, frequency, startQpc) = ReadSession(connection, transaction);
        var clock = new AnimationClock(frequency, startQpc.GetValueOrDefault());
        using var command = Command(connection, transaction, """
            SELECT Seq, Qpc, Source, TimelineId, Operation, State, Name FROM AnimationRecords
            WHERE TimelineId = $timeline ORDER BY Seq DESC LIMIT $limit
            """, ("$timeline", StoredId(timelineId)), ("$limit", limit));
        using var reader = command.ExecuteReader();
        var rows = new List<AnimationRecord>();
        while (reader.Read())
        {
            rows.Add(new(reader.GetInt64(0), clock.Ms(reader.GetInt64(1)), reader.GetString(2), AnimationId(reader, 3),
                NullableString(reader, 4), NullableString(reader, 5), NullableString(reader, 6)));
        }
        SessionQueries.Report(command, rows.Count);
        rows.Reverse();
        return rows;
    }

    /// <summary>
    /// Gives a file written before the animation views were added, or with an earlier version of them, the current views
    /// as TEMP views that last as long as the connection (they take precedence over the stored ones). Returns the views it
    /// created.
    /// </summary>
    internal static IReadOnlyList<string> EnsureAnimationViews(SqliteConnection connection)
    {
        var created = new List<string>();
        bool? launcher = null;
        // A stored view that differs from its current definition (ignoring whitespace, which SQLite normalizes) is an
        // earlier version: then all of them are replaced, so the views read each other's current versions.
        var stale = SessionSchema.AnimationViews.Any(view =>
            StoredViewSql(connection, view.Name) is { } stored && Squeeze(stored) != Squeeze(view.Sql));
        foreach (var (name, sql) in SessionSchema.AnimationViews)
        {
            if (!stale && HasView(connection, null, name))
            {
                continue;
            }

            // Files written before EventTypes.Launcher was added have no launcher events.
            launcher ??= HasColumn(connection, null, "EventTypes", "Launcher");
            var text = "CREATE TEMP VIEW" + sql["CREATE VIEW".Length..];
            Sql.Execute(connection, launcher.Value ? text : text.Replace("NOT t.Launcher", "NOT 0", StringComparison.Ordinal));
            created.Add(name);
        }

        return created;
    }

    private static string? StoredViewSql(SqliteConnection connection, string name)
    {
        using var command = connection.CreateCommand();
        command.CommandText = "SELECT sql FROM sqlite_master WHERE type = 'view' AND name = $name";
        command.Parameters.AddWithValue("$name", name);
        return command.ExecuteScalar() as string;
    }

    private static string Squeeze(string sql) => string.Concat(sql.Where(character => !char.IsWhiteSpace(character)));

    // The animation views store a UInt64 ID above long.MaxValue as its two's-complement INTEGER (SessionSchema.ExactId).
    private static long StoredId(ulong id) => unchecked((long)id);

    private static ulong AnimationId(SqliteDataReader reader, int ordinal) => unchecked((ulong)reader.GetInt64(ordinal));

    private static ulong? NullableAnimationId(SqliteDataReader reader, int ordinal) =>
        reader.IsDBNull(ordinal) ? null : AnimationId(reader, ordinal);

    // Milliseconds from the start of the recording, as ReadObjects computes them.
    private readonly record struct AnimationClock(long Frequency, long StartQpc)
    {
        public double Ms(long qpc) => (qpc - StartQpc) * 1000.0 / Frequency;

        public double? Ms(long? qpc) => qpc is { } value ? Ms(value) : null;

        public double? Span(long? from, long? to) => from is { } start && to is { } end ? (end - start) * 1000.0 / Frequency : null;
    }

    private static StoryboardState ReadStoryboard(SqliteDataReader reader, AnimationClock clock)
    {
        var activeSince = NullableInt64(reader, 11);
        var lastObserved = NullableInt64(reader, 12);
        var end = NullableInt64(reader, 16);
        return new(AnimationId(reader, 0), NullableString(reader, 1), NullableAnimationId(reader, 2), NullableString(reader, 3),
            NullableString(reader, 4), clock.Ms(reader.GetInt64(5)), NullableBoolean(reader, 6), NullableBoolean(reader, 7),
            NullableBoolean(reader, 8), NullableInt64(reader, 9), clock.Ms(reader.GetInt64(10)), clock.Ms(activeSince),
            clock.Ms(lastObserved), NullableAnimationId(reader, 13), NullableAnimationId(reader, 14), reader.GetInt64(15),
            clock.Span(activeSince, end), clock.Span(lastObserved, end));
    }
}
