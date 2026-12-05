using Microsoft.Data.Sqlite;
using SQLitePCL;

namespace WinUIProfiler.Engine.Storage;

public sealed record SnapshotOverlap(Guid CaptureId, long StartQpc, long EndQpc);
public sealed record SnapshotOverlapResult(string Status, long? StartQpc, long? EndQpc, long QpcFrequency,
    double? OverlapMilliseconds, IReadOnlyList<SnapshotOverlap> Captures, string Note);

public static partial class SessionFile
{
    public static SnapshotOverlapResult ReadSnapshotOverlap(string path, long? frameId = null, long? regionId = null,
        CancellationToken token = default)
    {
        if ((frameId is null) == (regionId is null) || frameId <= 0 || regionId <= 0)
            throw new ArgumentException("Select exactly one positive frame or region ID.");
        token.ThrowIfCancellationRequested();
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        raw.sqlite3_progress_handler(connection.Handle, 1000, _ => token.IsCancellationRequested ? 1 : 0, null);
        try
        {
            long frequency;
            bool live;
            using (var metadata = Command(connection, transaction, "SELECT Source, QpcFrequency FROM SessionInfo"))
            {
                using var reader = metadata.ExecuteReader();
                if (!reader.Read()) throw new InvalidDataException("The session has no metadata.");
                live = reader.GetString(0) == "Live";
                frequency = reader.IsDBNull(1) ? 0 : reader.GetInt64(1);
                SessionQueries.Report(metadata, 1);
            }
            long? start;
            long? end;
            using (var interval = Command(connection, transaction, frameId.HasValue
                ? "SELECT StartQpc, EndQpc FROM Frames WHERE FrameId = $id"
                : """
                  SELECT a.Qpc, b.Qpc FROM InterestingRows r
                  LEFT JOIN Events a ON a.Seq = r.StartSeq
                  LEFT JOIN Events b ON b.Seq = r.StopSeq
                  WHERE r.Type = 'Region' AND r.RegionId = $id
                  """, ("$id", frameId ?? regionId)))
            {
                using var reader = interval.ExecuteReader();
                if (!reader.Read()) throw new InvalidDataException("The selected interval was not found.");
                start = NullableInt64(reader, 0);
                end = NullableInt64(reader, 1);
                SessionQueries.Report(interval, 1);
            }
            SnapshotOverlapResult Missing(string status, string note) => new(status, start, end, frequency, null, [], note);
            if (!live || frequency <= 0)
                return Missing("unavailable", "Snapshot overlap requires a live recording on the capture's QPC clock.");
            if (start is null || end is null || end <= start)
                return Missing("unavailable", "The interval has incomplete or invalid boundaries.");
            if (Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'TreeSnapshots'",
                transaction) == 0 || Sql.Scalar(connection, "SELECT COUNT(*) FROM TreeSnapshots", transaction) == 0)
                return Missing("notRecorded", "No retained snapshot timing evidence. This does not establish zero capture overhead.");
            var captures = new List<SnapshotOverlap>();
            using (var command = Command(connection, transaction, """
                SELECT CaptureId, MAX(StartQpc, $start), MIN(EndQpc, $end)
                FROM TreeSnapshots WHERE StartQpc < $end AND EndQpc > $start AND EndQpc > StartQpc
                ORDER BY StartQpc, EndQpc, CaptureId
                """, ("$start", start.Value), ("$end", end.Value)))
            {
                using var reader = command.ExecuteReader();
                while (reader.Read())
                {
                    token.ThrowIfCancellationRequested();
                    captures.Add(new(Guid.Parse(reader.GetString(0)), reader.GetInt64(1), reader.GetInt64(2)));
                }
                SessionQueries.Report(command, captures.Count);
            }
            decimal qpc = 0;
            long? from = null;
            long to = 0;
            foreach (var capture in captures)
            {
                if (from is null) { from = capture.StartQpc; to = capture.EndQpc; }
                else if (capture.StartQpc <= to) to = Math.Max(to, capture.EndQpc);
                else { qpc += (decimal)to - from.Value; from = capture.StartQpc; to = capture.EndQpc; }
            }
            if (from is not null) qpc += (decimal)to - from.Value;
            token.ThrowIfCancellationRequested();
            return new("available", start, end, frequency, (double)(qpc * 1000 / frequency), captures,
                "Overlap uses retained captures only and does not prove causality. Raw timings are unchanged; failed or trimmed captures and delayed capture effects may be absent.");
        }
        catch (SqliteException error) when (error.SqliteErrorCode == raw.SQLITE_INTERRUPT && token.IsCancellationRequested)
        {
            throw new OperationCanceledException("Snapshot overlap reading was canceled.", error, token);
        }
        finally
        {
            raw.sqlite3_progress_handler(connection.Handle, 0, null, null);
        }
    }
}
