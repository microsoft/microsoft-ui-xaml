// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;

namespace WinUIProfiler.Engine.Storage;

// A tick's or region's boundaries on its UI thread, on the recording's QPC clock. ZeroQpc is the recording's time zero.
internal sealed record AttributionInterval(int ThreadId, long StartQpc, long EndQpc, long Frequency, long ZeroQpc,
    string? Trigger);

// A Start or Stop event of a runtime phase on the UI thread. Provider is the EventTypes.Provider name; ProviderName the ETW
// provider's, null in files written before it was stored. IsStart, EventName and Pointer are a PerfXamlEvent's fields.
internal sealed record PhaseEvent(long Qpc, string Provider, string? ProviderName, string Name, int Opcode, bool? IsStart,
    string? EventName, string? Pointer);

public static partial class SessionFile
{
    // A tick's QPC boundaries (by its Ticks.TickId), or a completed region's (by its RegionId). Throws when the interval
    // isn't there, has no recorded start or end, or begins before the events the file kept.
    internal static AttributionInterval ReadAttributionInterval(string path, bool region, long id)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        var what = string.Create(CultureInfo.InvariantCulture, $"{(region ? "Region" : "Tick")} {id}");
        // A tick's start event can be trimmed while Frames keeps its StartQpc, so check the event itself.
        using var command = Command(connection, transaction, region ? """
            SELECT r.ThreadId, a.Qpc, b.Qpc, s.QpcFrequency, s.StartQpc, r.Trigger,
                s.CompleteFromSeq IS NULL OR r.StartSeq > s.CompleteFromSeq
            FROM InterestingRows r CROSS JOIN SessionInfo s
            LEFT JOIN Events a ON a.Seq = r.StartSeq LEFT JOIN Events b ON b.Seq = r.StopSeq
            WHERE r.Type = 'Region' AND r.RegionId = $id
            """ : """
            SELECT f.ThreadId, f.StartQpc, f.EndQpc, s.QpcFrequency, s.StartQpc, NULL,
                EXISTS (SELECT 1 FROM Events e JOIN EventTypes t ON t.TypeId = e.TypeId
                    WHERE e.ThreadId = f.ThreadId AND e.Qpc = f.StartQpc AND t.Name = 'CoreServices_Frame')
            FROM Frames f CROSS JOIN SessionInfo s
            WHERE f.FrameId = $id AND EXISTS (SELECT 1 FROM FrameEvents r WHERE r.FrameId = f.FrameId)
            """, ("$id", id));
        using var reader = command.ExecuteReader();
        if (!reader.Read())
        {
            SessionQueries.Report(command, 0);
            throw new InvalidDataException(region
                ? $"{what} was not found. Region IDs are the completed regions' RegionId ('frames --list' or 'interesting')."
                : $"{what} was not found. Tick IDs are the Ticks view's TickId ('frames').");
        }

        SessionQueries.Report(command, 1);
        var start = NullableInt64(reader, 1);
        var end = NullableInt64(reader, 2);
        var frequency = NullableInt64(reader, 3);
        var zero = NullableInt64(reader, 4);
        if (frequency is not > 0 || zero is null)
        {
            throw new InvalidDataException("The recording has no clock for measuring elapsed time.");
        }

        if (start is null || end is null || end <= start)
        {
            throw new InvalidDataException(
                $"{what} has no recorded start or end: it began before the recording, or hadn't ended when it was read.");
        }

        if (!reader.GetBoolean(6))
        {
            throw new InvalidDataException(
                $"{what} begins before the events the recording kept: it was trimmed to its size limit.");
        }

        return new(reader.GetInt32(0), start.Value, end.Value, frequency.Value, zero.Value, NullableString(reader, 5));
    }

    // The Start and Stop events (opcodes 1 and 2) of the XAML and marker providers on one thread from startQpc to endQpc,
    // both included, and its PerfXamlEvent operations, in time order. Not XAML's Frame task, whose Start and Stop wrap a
    // tick, nor launcher events, nor the graphics and kernel providers, whose opcodes 1 and 2 begin and end lifetimes.
    internal static IReadOnlyList<PhaseEvent> ReadPhaseEvents(string path, int threadId, long startQpc, long endQpc,
        CancellationToken cancellationToken)
    {
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        // Files written before marker and launcher events were stored have neither.
        var providerName = HasColumn(connection, transaction, "EventTypes", "ProviderName") ? "t.ProviderName" : "NULL";
        var launcher = HasColumn(connection, transaction, "EventTypes", "Launcher") ? "t.Launcher" : "0";
        using var command = Command(connection, transaction, $"""
            WITH Types AS MATERIALIZED (
                SELECT t.TypeId, t.Provider, {providerName} AS ProviderName, t.Name, t.Opcode,
                    (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'IsStart') AS IsStartAt,
                    (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'EventName') AS EventNameAt,
                    (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'ObjectPointer') AS PointerAt
                FROM EventTypes t
                WHERE t.Provider IN ('Xaml', 'XamlDiagnostics', 'XamlProfiler', 'MicrosoftUIXaml', 'MicrosoftUIXamlControls', 'Marker')
                    AND {launcher} = 0
                    AND ((t.Opcode IN (1, 2) AND NOT (t.Provider = 'Xaml' AND t.Name IN ('Frame/Start', 'Frame/Stop')))
                        OR (t.Provider = 'Xaml' AND t.Name = 'PerfXamlEvent')))
            SELECT e.Qpc, y.Provider, y.ProviderName, y.Name, y.Opcode,
                json_extract(e.Payload, '$[' || y.IsStartAt || ']'),
                json_extract(e.Payload, '$[' || y.EventNameAt || ']'),
                json_extract(e.Payload, '$[' || y.PointerAt || ']')
            FROM Events e JOIN Types y ON y.TypeId = e.TypeId
            WHERE e.ThreadId = $thread AND e.Qpc BETWEEN $start AND $end
            ORDER BY e.Qpc, e.Seq
            """, ("$thread", threadId), ("$start", startQpc), ("$end", endQpc));
        using var reader = command.ExecuteReader();
        var events = new List<PhaseEvent>();
        while (reader.Read())
        {
            cancellationToken.ThrowIfCancellationRequested();
            bool? isStart = reader.IsDBNull(5) ? null : reader.GetValue(5) is long flag ? flag != 0 : null;
            events.Add(new(reader.GetInt64(0), reader.GetString(1), NullableString(reader, 2), reader.GetString(3),
                reader.GetInt32(4), isStart, Text(6), Text(7)));
        }

        SessionQueries.Report(command, events.Count);
        return events;

        string? Text(int ordinal) =>
            reader.IsDBNull(ordinal) ? null : Convert.ToString(reader.GetValue(ordinal), CultureInfo.InvariantCulture);
    }
}
