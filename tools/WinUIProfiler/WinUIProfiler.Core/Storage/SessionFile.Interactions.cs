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
    string? StageField = null)
{
    public IReadOnlyList<string> DetailFields { get; init; } = [];
}
public sealed record InteractionMarker(long Sequence, long Qpc, int ThreadId, JsonElement? Correlation,
    string? Stage, IReadOnlyDictionary<string, JsonElement> Details)
{
    public JsonElement? StageValue { get; init; }
    public string? CorrelationType { get; init; }
    public string? StageType { get; init; }
}
public sealed record InteractionInterval(string Status, InteractionMarker? Start, InteractionMarker? Stop,
    double? ElapsedMilliseconds, long? NextTickId, long? NextTickEndQpc, double? StartToNextTickEndMilliseconds);
public sealed record InteractionRecording(SessionFileInfo Session, long QpcFrequency,
    IReadOnlyList<InteractionInterval> Intervals, string Note);

public static partial class SessionFile
{
    private static readonly JsonSerializerOptions InteractionDetailOptions = new()
    {
        NumberHandling = JsonNumberHandling.AllowNamedFloatingPointLiterals
    };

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
            var open = new Dictionary<(string Correlation, string Stage), PendingInteraction>();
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
                var correlationValue = Field(evt, config.CorrelationField);
                var identity = Correlation(correlationValue);
                var stageValue = config.StageField is null ? "Action" : Field(evt, config.StageField);
                var stageIdentity = Correlation(stageValue);
                var name = stageIdentity?.ToString();
                var details = evt.Fields.Where(field => config.DetailFields.Contains(field.Name, StringComparer.Ordinal))
                    .ToDictionary(field => field.Name, field => JsonSerializer.SerializeToElement(field.Value,
                        InteractionDetailOptions));
                var marker = new InteractionMarker(reader.GetInt64(4), evt.TimestampQpc, evt.ThreadId, identity, name, details)
                    { StageValue = stageIdentity, CorrelationType = ScalarType(correlationValue), StageType = ScalarType(stageValue) };
                if (identity is null || string.IsNullOrWhiteSpace(name))
                {
                    intervals.Add(new(identity is null ? "missingCorrelation" : stageValue is null ? "missingStage" : "unsupportedStage",
                        starts ? marker : null, starts ? null : marker, null, null, null, null));
                    return;
                }
                var key = (marker.CorrelationType + ":" + identity.Value.GetRawText(),
                    marker.StageType + ":" + stageIdentity!.Value.GetRawText());
                if (starts)
                {
                    if (!open.TryGetValue(key, out var pending)) open[key] = pending = new();
                    if (pending.Starts.Count > pending.Stops.Count) pending.Ambiguous = true;
                    pending.Starts.Add(marker);
                }
                else if (!open.TryGetValue(key, out var pending))
                    intervals.Add(new("missingStart", null, marker, null, null, null, null));
                else
                {
                    pending.Stops.Add(marker);
                    if (pending.Starts.Count != pending.Stops.Count) return;
                    open.Remove(key);
                    if (!pending.Ambiguous)
                        intervals.Add(new("complete", pending.Starts[0], marker, Duration(pending.Starts[0].Qpc, marker.Qpc), null, null, null));
                    else AddAmbiguous(pending);
                }
            }, token);
            foreach (var pending in open.Values)
                if (pending.Ambiguous) AddAmbiguous(pending);
                else intervals.Add(new("missingStop", pending.Starts[0], null, null, null, null, null));

            var threads = intervals.Where(item => item.Status == "complete").Select(item => item.Start!.ThreadId).Distinct().ToArray();
            var ticks = new Dictionary<int, List<(long Id, long End, long EndSeq)>>();
            if (threads.Length > 0)
            {
                using var command = Command(connection, transaction, $"""
                    SELECT f.FrameId, f.ThreadId, f.EndQpc, MAX(e.Seq) AS EndSeq
                    FROM Frames f JOIN FrameEvents e ON e.FrameId = f.FrameId
                    WHERE f.ThreadId IN ({string.Join(',', threads.Select(id => id.ToString(System.Globalization.CultureInfo.InvariantCulture)))})
                        AND f.EndQpc IS NOT NULL AND (f.StartQpc IS NULL OR f.EndQpc >= f.StartQpc)
                    GROUP BY f.FrameId, f.ThreadId, f.EndQpc
                    ORDER BY f.ThreadId, f.EndQpc, EndSeq, f.FrameId
                    """);
                using var reader = command.ExecuteReader();
                long read = 0;
                while (reader.Read())
                {
                    token.ThrowIfCancellationRequested();
                    var thread = reader.GetInt32(1);
                    if (!ticks.TryGetValue(thread, out var list)) ticks[thread] = list = [];
                    // FrameIndex attributes the stop last and sets EndQpc on that same event.
                    list.Add((reader.GetInt64(0), reader.GetInt64(2), reader.GetInt64(3)));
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
                    if (list[middle].End < item.Stop!.Qpc ||
                        list[middle].End == item.Stop.Qpc && list[middle].EndSeq < item.Stop.Sequence) low = middle + 1;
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

            void AddAmbiguous(PendingInteraction pending)
            {
                intervals.AddRange(pending.Starts.Select(start =>
                    new InteractionInterval("ambiguous", start, null, null, null, null, null)));
                intervals.AddRange(pending.Stops.Select(stop =>
                    new InteractionInterval("ambiguous", null, stop, null, null, null, null)));
            }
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

    private sealed class PendingInteraction
    {
        public List<InteractionMarker> Starts { get; } = [];
        public List<InteractionMarker> Stops { get; } = [];
        public bool Ambiguous { get; set; }
    }
    private static JsonElement? Correlation(object? value) => value switch
    {
        string text when !string.IsNullOrWhiteSpace(text) => JsonSerializer.SerializeToElement(text),
        byte or sbyte or short or ushort or int or uint or long or ulong or Guid => JsonSerializer.SerializeToElement(value),
        _ => null
    };

    private static string? ScalarType(object? value) => value switch
    {
        Guid => "guid",
        string => "string",
        byte or sbyte or short or ushort or int or uint or long or ulong => "integer",
        _ => null
    };
}
