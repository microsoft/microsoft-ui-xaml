// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Latency;

namespace WinUIProfiler.Engine.Storage;

public static partial class SessionFile
{
    public static LatencyCatalog ReadLatencyIntervals(string path)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (info, frequency, zero) = ReadSession(connection, transaction);
        var unavailable = WhyNoLatency(info, frequency, zero);
        using var command = Command(connection, transaction, """
            SELECT 'frame:' || FrameId, 'Frame', 'Frame ' || FrameNumber || ' (tick ' || FrameId || ')',
                ThreadId, StartQpc, EndQpc
            FROM Frames
            UNION ALL
            SELECT 'scenario:' || r.RegionId, 'Scenario', COALESCE(r.Trigger, r.Name), r.ThreadId, a.Qpc, b.Qpc
            FROM InterestingRows r
            LEFT JOIN Events a ON a.Seq = r.StartSeq
            LEFT JOIN Events b ON b.Seq = r.StopSeq
            WHERE r.Type = 'Region'
            ORDER BY 5, 1
            """);
        using var reader = command.ExecuteReader();
        var intervals = new List<LatencyInterval>();
        while (reader.Read())
        {
            var start = NullableInt64(reader, 4);
            var end = NullableInt64(reader, 5);
            var thread = reader.GetInt32(3);
            var reason = unavailable ?? (start is null || end is null
                ? "The interval's start or end was not recorded or has been trimmed."
                : end <= start ? "The interval has no positive duration."
                : thread <= 0 ? "The interval has no UI-thread identity." : null);
            double? Relative(long? qpc) => qpc is { } value && zero is { } origin && frequency > 0
                ? (double)((decimal)value - origin) * 1000 / frequency : null;
            intervals.Add(new(reader.GetString(0), Enum.Parse<LatencyIntervalKind>(reader.GetString(1)),
                reader.GetString(2), thread, start, end, frequency, Relative(start), Relative(end), reason));
        }
        SessionQueries.Report(command, intervals.Count);
        return new(Path.GetFullPath(path), info.EtlPath, info.ProcessId, info.ProcessName, intervals, unavailable);
    }

    // One interval of the caller's choice. WinUI reports no event for a click or a timer, so what their handlers do is in no
    // frame and no scenario.
    public static LatencyCatalog ReadLatencyRange(string path, int threadId, double fromMilliseconds, double toMilliseconds)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var (info, frequency, zero) = ReadSession(connection, transaction);
        var unavailable = WhyNoLatency(info, frequency, zero);
        (long Start, long End)? qpc = unavailable is null
            ? new SessionTimeRange(fromMilliseconds, toMilliseconds).ToQpc(zero!.Value, frequency) : null;
        var reason = unavailable ?? (qpc?.End <= qpc?.Start ? "The time range has no positive duration." : null);
        return new(Path.GetFullPath(path), info.EtlPath, info.ProcessId, info.ProcessName,
            [new("range", LatencyIntervalKind.Range, FormattableString.Invariant($"{fromMilliseconds:F3}-{toMilliseconds:F3} ms"),
                threadId, qpc?.Start, qpc?.End, frequency, fromMilliseconds, toMilliseconds, reason)], unavailable);
    }

    private static string? WhyNoLatency(SessionFileInfo info, long frequency, long? zero) =>
        info.Coverage != SessionCoverage.Trace || info.EtlPath is null
            ? "Latency analysis requires a session imported from an existing ETL; live recordings do not retain the ETL."
            : info.EndedUtc is null ? "Wait for the ETL import to finish before analyzing latency."
            : zero is null || frequency <= 0 ? "The recording has no valid trace clock." : null;
}
