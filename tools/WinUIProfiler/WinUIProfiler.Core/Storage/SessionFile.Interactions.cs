using System.Text.Json;
using System.Text.Json.Serialization;
using Microsoft.Data.Sqlite;
using SQLitePCL;
using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Storage;

public sealed record InteractionConfig(
    [property: JsonRequired] int SchemaVersion,
    [property: JsonRequired] Guid ProviderId,
    [property: JsonRequired] string StartEvent,
    [property: JsonRequired] string StopEvent,
    [property: JsonRequired] string CorrelationField,
    [property: JsonRequired] string? StageField)
{
    public IReadOnlyList<string> DetailFields { get; init; } = [];
}
public sealed record InteractionMarker(long Sequence, long Qpc, int ThreadId, JsonElement? Correlation,
    string? Stage, IReadOnlyDictionary<string, JsonElement> Details);
public sealed record InteractionInterval(string Status, InteractionMarker? Start, InteractionMarker? Stop,
    double? ElapsedMilliseconds, long? NextTickId, long? NextTickEndQpc, double? StartToNextTickEndMilliseconds);
public sealed record InteractionRecording(SessionFileInfo Session, long QpcFrequency,
    IReadOnlyList<InteractionInterval> Intervals, string Note);

public static partial class SessionFile
{
    public static InteractionRecording ReadInteractions(string path, InteractionConfig config, CancellationToken token = default)
    {
        ArgumentNullException.ThrowIfNull(config);
        if (config.SchemaVersion != 1 || config.ProviderId == Guid.Empty || string.IsNullOrWhiteSpace(config.StartEvent) ||
            string.IsNullOrWhiteSpace(config.StopEvent) || string.IsNullOrWhiteSpace(config.CorrelationField) ||
            string.Equals(config.StartEvent, config.StopEvent, StringComparison.OrdinalIgnoreCase) ||
            config.StageField is { } stage && string.IsNullOrWhiteSpace(stage) ||
            config.DetailFields is null || config.DetailFields.Any(string.IsNullOrWhiteSpace))
            throw new ArgumentException("Interaction configuration needs schemaVersion 1, a provider, distinct start/stop events and named fields.");
        token.ThrowIfCancellationRequested();
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        raw.sqlite3_progress_handler(connection.Handle, 1000, _ => token.IsCancellationRequested ? 1 : 0, null);
        try
        {
            var (info, readFrequency, zero) = ReadSession(connection, transaction);
            long frequency;
            using (var metadata = Command(connection, transaction, "SELECT QpcFrequency FROM SessionInfo"))
            {
                var value = metadata.ExecuteScalar();
                frequency = value is long qpc ? qpc : 0;
                SessionQueries.Report(metadata, 1);
            }
            var open = new Dictionary<(string Correlation, string Stage), List<InteractionMarker>>();
            var intervals = new List<InteractionInterval>();
            double? Duration(long start, long end) => frequency > 0 ? (double)(((decimal)end - start) * 1000 / frequency) : null;
            ReadEvents(connection, transaction, info, readFrequency, zero, (_, _, types) =>
            {
                var ids = types.Where(pair => !pair.Value.Launcher && pair.Value.ProviderId == config.ProviderId &&
                    (string.Equals(pair.Value.Name, config.StartEvent, StringComparison.OrdinalIgnoreCase) ||
                     string.Equals(pair.Value.Name, config.StopEvent, StringComparison.OrdinalIgnoreCase)))
                    .Select(pair => pair.Key.ToString(System.Globalization.CultureInfo.InvariantCulture)).ToArray();
                return $"SELECT Qpc, ThreadId, TypeId, Payload, Seq FROM Events WHERE " +
                    (ids.Length == 0 ? "0" : $"TypeId IN ({string.Join(',', ids)})") + " ORDER BY Qpc, Seq";
            }, [], (evt, reader) =>
            {
                var starts = string.Equals(evt.Name, config.StartEvent, StringComparison.OrdinalIgnoreCase);
                var identity = Correlation(Field(evt, config.CorrelationField));
                var name = config.StageField is null ? "Action" : Field(evt, config.StageField) as string;
                var details = evt.Fields.Where(field => config.DetailFields.Contains(field.Name, StringComparer.Ordinal))
                    .ToDictionary(field => field.Name, field => JsonSerializer.SerializeToElement(field.Value,
                        new JsonSerializerOptions { NumberHandling = JsonNumberHandling.AllowNamedFloatingPointLiterals }));
                var marker = new InteractionMarker(reader.GetInt64(4), evt.TimestampQpc, evt.ThreadId, identity, name, details);
                if (identity is null || string.IsNullOrWhiteSpace(name))
                {
                    intervals.Add(new(identity is null ? "missingCorrelation" : "missingStage",
                        starts ? marker : null, starts ? null : marker, null, null, null, null));
                    return;
                }
                var key = (identity.Value.GetRawText(), name);
                if (starts)
                {
                    if (!open.TryGetValue(key, out var pending)) open[key] = pending = [];
                    pending.Add(marker);
                }
                else if (!open.Remove(key, out var pending))
                    intervals.Add(new("missingStart", null, marker, null, null, null, null));
                else if (pending.Count == 1)
                    intervals.Add(new("complete", pending[0], marker, Duration(pending[0].Qpc, marker.Qpc), null, null, null));
                else
                    intervals.AddRange(pending.Select(start => new InteractionInterval("ambiguous", start, marker, null, null, null, null)));
            }, token);
            foreach (var pending in open.Values)
                intervals.AddRange(pending.Select(start => new InteractionInterval(
                    pending.Count > 1 ? "ambiguous" : "missingStop", start, null, null, null, null, null)));

            var threads = intervals.Where(item => item.Status == "complete").Select(item => item.Start!.ThreadId).Distinct().ToArray();
            var ticks = new Dictionary<int, List<(long Id, long End)>>();
            if (threads.Length > 0)
            {
                using var command = Command(connection, transaction, $"""
                    SELECT FrameId, ThreadId, EndQpc FROM Frames
                    WHERE ThreadId IN ({string.Join(',', threads.Select(id => id.ToString(System.Globalization.CultureInfo.InvariantCulture)))})
                        AND StartQpc IS NOT NULL AND EndQpc >= StartQpc
                    ORDER BY ThreadId, EndQpc, FrameId
                    """);
                using var reader = command.ExecuteReader();
                long read = 0;
                while (reader.Read())
                {
                    token.ThrowIfCancellationRequested();
                    var thread = reader.GetInt32(1);
                    if (!ticks.TryGetValue(thread, out var list)) ticks[thread] = list = [];
                    list.Add((reader.GetInt64(0), reader.GetInt64(2)));
                    read++;
                }
                SessionQueries.Report(command, read);
            }
            for (var i = 0; i < intervals.Count; i++)
            {
                token.ThrowIfCancellationRequested();
                var item = intervals[i];
                if (item.Status != "complete" || !ticks.TryGetValue(item.Start!.ThreadId, out var list)) continue;
                var low = 0;
                var high = list.Count;
                while (low < high)
                {
                    var middle = low + (high - low) / 2;
                    if (list[middle].End < item.Stop!.Qpc) low = middle + 1;
                    else high = middle;
                }
                if (low < list.Count)
                    intervals[i] = item with { NextTickId = list[low].Id, NextTickEndQpc = list[low].End,
                        StartToNextTickEndMilliseconds = Duration(item.Start.Qpc, list[low].End) };
            }
            return new(info, frequency, intervals.OrderBy(item => item.Start?.Qpc ?? item.Stop!.Qpc)
                .ThenBy(item => item.Start?.Sequence ?? item.Stop!.Sequence).ToArray(),
                (intervals.Count == 0 ? "No matching interaction markers were observed. " : "") +
                (frequency <= 0 ? "The recording's QPC frequency was not recorded; durations are unknown. " : "") +
                "Marker-paired elapsed time and elapsed time to the next completed tick on the starting thread are separate measurements, not CPU work or proof of presentation or causality. Stages may overlap and must not be summed. Missing/ambiguous pairs, lost events, trimmed history or a recording in progress limit conclusions; provider events not recorded cannot be recovered.");
        }
        catch (SqliteException failure) when (failure.SqliteErrorCode == raw.SQLITE_INTERRUPT && token.IsCancellationRequested)
        {
            throw new OperationCanceledException("Interaction reading was canceled.", failure, token);
        }
        finally
        {
            raw.sqlite3_progress_handler(connection.Handle, 0, null, null);
        }
    }

    private static object? Field(ProfilerEvent evt, string name) =>
        evt.Fields.SingleOrDefault(field => field.Name == name).Value;
    private static JsonElement? Correlation(object? value) => value switch
    {
        string text when !string.IsNullOrWhiteSpace(text) => JsonSerializer.SerializeToElement(text),
        byte or sbyte or short or ushort or int or uint or long or ulong or Guid => JsonSerializer.SerializeToElement(value),
        _ => null
    };
}
