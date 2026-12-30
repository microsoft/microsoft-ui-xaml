// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Storage;

public sealed record SessionDllLoad(long Sequence, double? LoadTimeMilliseconds, long? FaultCount, string DllPath);

public enum DllLoadOrder
{
    Time,
    Faults
}

// A page of the DLL loads a query matches, and how many it matches. Recorded is whether the recording has the process's
// image loads: without them, no loads means nothing is known. Outdated is whether the file predates DLL loads.
public sealed record DllLoadPage(SessionFileInfo Session, bool Recorded, bool Outdated, IReadOnlyList<SessionDllLoad> Loads,
    long Total);

public static partial class SessionFile
{
    // Changes whenever DllLoads can: a DLL event is stored or trimmed, or hard fault capture starts. Null when the
    // recording predates the DLL tables. Reading it costs a few index lookups, so a live view can poll it.
    public static string? ReadDllChangeToken(string path)
    {
        using var connection = Open(path);
        if (Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'HardFaults'") == 0)
        {
            return null;
        }

        using var command = Command(connection, null, """
            SELECT (SELECT MIN(Seq) FROM DllImageEvents), (SELECT MAX(Seq) FROM DllImageEvents),
                (SELECT MIN(Seq) FROM HardFaults), (SELECT MAX(Seq) FROM HardFaults), HardFaultCaptureEnabled,
                StartQpc, QpcFrequency
            FROM SessionInfo
            """);
        using var reader = command.ExecuteReader();
        if (!reader.Read())
        {
            return "";
        }

        return string.Join(',', Enumerable.Range(0, reader.FieldCount)
            .Select(i => Convert.ToString(reader.GetValue(i), System.Globalization.CultureInfo.InvariantCulture)));
    }

    // Null means the recording predates the DLLs view; an empty list means no loads were observed.
    public static IReadOnlyList<SessionDllLoad>? ReadDllLoads(string path)
    {
        using var connection = Open(path);
        if (Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'view' AND name = 'DllLoads'") == 0)
        {
            return null;
        }

        using var command = Command(connection, null, """
            SELECT Seq, LoadTimeMs, FaultCount, DllPath FROM DllLoads ORDER BY FaultCount DESC NULLS LAST, Qpc, Seq
            """);
        using var reader = command.ExecuteReader();
        var loads = new List<SessionDllLoad>();
        while (reader.Read())
        {
            loads.Add(new(reader.GetInt64(0), NullableDouble(reader, 1), reader.IsDBNull(2) ? null : reader.GetInt64(2),
                reader.GetString(3)));
        }

        SessionQueries.Report(command, loads.Count);
        return loads;
    }

    // Reads a page of the DLL loads in a part of the recording (a count of 0 reads them all), by time or with the most hard
    // faults first. A filter keeps the paths that contain its text, case-insensitively.
    public static DllLoadPage ReadDllLoads(string path, SessionTimeRange range, string? filter = null,
        DllLoadOrder order = DllLoadOrder.Time, int offset = 0, int count = 0)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(offset);
        ArgumentOutOfRangeException.ThrowIfNegative(count);
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (info, frequency, startQpc) = ReadSession(connection, transaction);
        if (!HasView(connection, transaction, "DllLoads"))
        {
            return new(info, Recorded: false, Outdated: true, [], 0);
        }

        // An older file doesn't say whether image loads were recorded; one stored shows they were.
        var enabled = HasColumn(connection, transaction, "SessionInfo", "ImageCaptureEnabled")
            ? "(SELECT ImageCaptureEnabled FROM SessionInfo)" : "0";
        if (Sql.Scalar(connection, $"SELECT {enabled} OR EXISTS (SELECT 1 FROM DllImageEvents)", transaction) == 0)
        {
            return new(info, Recorded: false, Outdated: false, [], 0);
        }

        var (first, last) = range.ToQpc(startQpc.GetValueOrDefault(), frequency);
        const string where = @"WHERE Qpc BETWEEN $first AND $last AND ($like IS NULL OR DllPath LIKE $like ESCAPE '\')";
        (string, object?)[] parameters = [("$first", first), ("$last", last), ("$like", ContainsPattern(filter))];
        long total;
        using (var command = Command(connection, transaction, $"SELECT COUNT(*) FROM DllLoads {where}", parameters))
        {
            total = (long)command.ExecuteScalar()!;
            SessionQueries.Report(command, 1);
        }

        var loads = new List<SessionDllLoad>();
        using (var command = Command(connection, transaction, $"""
            SELECT Seq, LoadTimeMs, FaultCount, DllPath FROM DllLoads {where}
            ORDER BY {(order == DllLoadOrder.Faults ? "FaultCount DESC NULLS LAST, " : "")}Qpc, Seq
            LIMIT $count OFFSET $offset
            """, [.. parameters, ("$count", count == 0 ? -1 : count), ("$offset", offset)]))
        {
            using var reader = command.ExecuteReader();
            while (reader.Read())
            {
                loads.Add(new(reader.GetInt64(0), NullableDouble(reader, 1), NullableInt64(reader, 2), reader.GetString(3)));
            }

            SessionQueries.Report(command, loads.Count);
        }

        return new(info, Recorded: true, Outdated: false, loads, total);
    }
}
