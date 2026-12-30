// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Data.Sqlite;

namespace WinUIProfiler.Engine.Storage;

// Where a tree snapshot's time lies in a recording.
internal enum SnapshotTime
{
    Recorded,
    DifferentProcess,
    DifferentClock,
    BeforeRecording,
    AfterRecording,
    HistoryTrimmed
}

public static partial class SessionFile
{
    internal static SnapshotTime ReadSnapshotTime(string path, uint processId, long creationTime, long qpcFrequency, long qpc)
    {
        using var connection = Open(path);
        return ReadSnapshotTime(connection, null, processId, creationTime, qpcFrequency, qpc);
    }

    // Where the QPC time of a snapshot lies in the recording, for the process with this ID and creation time (FILETIME).
    // The ID alone isn't enough, because Windows uses it again. The creation time also rules out another start of the
    // computer, where the QPC begins again. A live session's events always have QPC times; a recorded trace's only when its
    // header says so. A trace's end isn't known in an older file, or when a part of the trace is missing.
    private static SnapshotTime ReadSnapshotTime(SqliteConnection connection, SqliteTransaction? transaction, uint processId,
        long creationTime, long qpcFrequency, long qpc)
    {
        string Optional(string column) => HasColumn(connection, transaction, "SessionInfo", column) ? column : "NULL";
        // A trace's recording can have started long before the process's first event in it.
        using var command = Command(connection, transaction, $"""
            SELECT ProcessId, ProcessCreatedUtc, Source, QpcFrequency, COALESCE({Optional("TraceStartQpc")}, StartQpc),
                CompleteFromQpc, {Optional("TraceClockIsQpc")}, {Optional("TraceEndQpc")}
            FROM SessionInfo
            """);
        using var reader = command.ExecuteReader();
        if (!reader.Read()) throw new InvalidDataException("The session file has no session record.");
        var isLive = reader.GetString(2) == "Live";
        var (started, completeFrom, ended) = (NullableInt64(reader, 4), NullableInt64(reader, 5), NullableInt64(reader, 7));
        var time = reader.GetInt64(0) != processId || reader.IsDBNull(1) ||
                ParseUtc(reader.GetString(1)).ToFileTimeUtc() != creationTime ? SnapshotTime.DifferentProcess
            : NullableInt64(reader, 3) != qpcFrequency || !(isLive || NullableBoolean(reader, 6) == true) ? SnapshotTime.DifferentClock
            : started is null || qpc < started ? SnapshotTime.BeforeRecording
            : !isLive && (ended is null || qpc > ended) ? SnapshotTime.AfterRecording
            : qpc < completeFrom ? SnapshotTime.HistoryTrimmed : SnapshotTime.Recorded;
        SessionQueries.Report(command, 1);
        return time;
    }
}
