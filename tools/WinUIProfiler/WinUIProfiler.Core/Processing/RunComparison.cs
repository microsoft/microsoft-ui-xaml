// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Engine.Processing;

public enum ComparisonScope { Region, Tick }

public sealed record RecordingSelection(string Path, ComparisonScope Scope, IReadOnlyList<long> Ids);
public sealed record MeasurementDistribution(int Count, double Minimum, double Median, double P95, double Maximum);
public sealed record RecordedEventCounts(long Total, long Xaml, long Composition, long Other);
public sealed record RecordedScopeObservation(long Id, SessionFrame? Tick, InterestingRow? Region,
    double ElapsedMilliseconds, RecordedEventCounts Events);
public sealed record RecordingScopeCatalog(string Path, string SessionId, SessionFileInfo Session,
    IReadOnlyList<InterestingRow> Regions, IReadOnlyList<SessionFrame> Ticks, IReadOnlyList<string> Warnings);
public sealed record RecordedRunSummary(string Path, string SessionId, SessionFileInfo Session,
    IReadOnlyList<RecordedScopeObservation> Observations, MeasurementDistribution ElapsedMilliseconds,
    MeasurementDistribution RecordedEvents, IReadOnlyList<string> Warnings);
public sealed record RecordedRunSide(IReadOnlyList<RecordedRunSummary> Runs,
    MeasurementDistribution ElapsedRunMedians, MeasurementDistribution EventCountRunMedians);
public sealed record RunComparisonResult(ComparisonScope Scope, IReadOnlyList<string> Warnings,
    RecordedRunSide Before, RecordedRunSide After, double MedianChangeMilliseconds, double MedianChangeRecordedEvents,
    string Note);

public static class RunComparison
{
    private const string ObservationNote =
        "Observed differences only, not proof of an improvement. The developer selects corresponding actions; " +
        "equivalent actions, inputs, starting state, builds, machines and provider settings are not established by these files. " +
        "Regions end at the next tick's stop, not necessarily when an action completes or is presented. " +
        "Tick event counts include events attributed from between ticks. Counts are recorded event observations, " +
        "not control rebuilds, allocations or leaks. Runs remain separate; overall statistics use run medians, " +
        "not pooled observations. P95 uses nearest rank.";

    public static RecordingScopeCatalog List(string path, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        path = Path.GetFullPath(path);
        var (id, info) = SessionFile.ReadComparisonInfo(path);
        var regions = SessionFile.ReadInterestingRows(path).Where(row => row.Type == InterestingRowType.Region).ToArray();
        var ticks = SessionFile.ReadFrames(path);
        token.ThrowIfCancellationRequested();
        return new(path, id, info, regions, ticks, HealthWarnings(info));
    }

    public static RunComparisonResult Compare(IReadOnlyList<RecordingSelection> before,
        IReadOnlyList<RecordingSelection> after, CancellationToken token = default)
    {
        ArgumentNullException.ThrowIfNull(before);
        ArgumentNullException.ThrowIfNull(after);
        if (before.Count == 0 || after.Count == 0)
            throw new ArgumentException("Supply at least one recording and its selected IDs per side.");
        var selections = before.Concat(after).ToArray();
        var scope = selections[0].Scope;
        if (!Enum.IsDefined(scope) || selections.Any(selection => selection.Scope != scope))
            throw new ArgumentException("Select only regions or only ticks across all recordings; these scopes cannot be mixed.");
        foreach (var selection in selections)
        {
            ArgumentNullException.ThrowIfNull(selection.Ids);
            if (selection.Ids.Count == 0 || selection.Ids.Any(id => id <= 0) ||
                selection.Ids.Distinct().Count() != selection.Ids.Count)
                throw new ArgumentException("Each recording requires a nonempty list of distinct positive IDs.");
        }

        var seen = new HashSet<string>(StringComparer.Ordinal);
        var old = ReadSide(before);
        var current = ReadSide(after);
        var warnings = new List<string>();
        if (old.Runs.Count != current.Runs.Count)
            warnings.Add("Before and after contain different numbers of recordings.");
        if (selections.Select(selection => selection.Ids.Count).Distinct().Skip(1).Any())
            warnings.Add("Recordings contain different numbers of selected observations.");
        foreach (var (name, side) in new[] { ("Before", old), ("After", current) })
        {
            if (side.Runs.Count < 2)
                warnings.Add($"{name} has only one recording; between-run variation is unknown.");
        }
        var runs = old.Runs.Concat(current.Runs).ToArray();
        if (runs.Select(run => (run.Session.Source, run.Session.Coverage)).Distinct().Skip(1).Any())
            warnings.Add("Recording source or coverage differs; the capture scopes are not the same.");
        if (runs.Select(run => run.Session.ProcessName).Distinct(StringComparer.OrdinalIgnoreCase).Skip(1).Any())
            warnings.Add("Recorded process names differ.");
        if (scope == ComparisonScope.Region &&
            runs.SelectMany(run => run.Observations).Select(item => item.Region!.Trigger)
                .Distinct(StringComparer.Ordinal).Skip(1).Any())
            warnings.Add("Selected regions have different recorded triggers; verify the action boundaries yourself.");
        token.ThrowIfCancellationRequested();
        return new(scope, warnings, old, current,
            current.ElapsedRunMedians.Median - old.ElapsedRunMedians.Median,
            current.EventCountRunMedians.Median - old.EventCountRunMedians.Median, ObservationNote);

        RecordedRunSide ReadSide(IReadOnlyList<RecordingSelection> side)
        {
            var summaries = new List<RecordedRunSummary>();
            foreach (var selection in side)
            {
                token.ThrowIfCancellationRequested();
                var path = Path.GetFullPath(selection.Path);
                var (id, info) = SessionFile.ReadComparisonInfo(path);
                if (!seen.Add(id))
                    throw new InvalidDataException($"The same saved session was selected more than once: '{path}'.");
                var observations = new List<RecordedScopeObservation>();
                var frames = SessionFile.ReadFrames(path);
                var ticks = scope == ComparisonScope.Tick ? frames.ToDictionary(tick => tick.FrameId) : null;
                var regions = scope == ComparisonScope.Region
                    ? SessionFile.ReadInterestingRows(path).Where(row => row.Type == InterestingRowType.Region)
                        .ToDictionary(row => row.RegionId!.Value)
                    : null;
                foreach (var selectedId in selection.Ids)
                {
                    token.ThrowIfCancellationRequested();
                    if (ticks is not null)
                    {
                        if (!ticks.TryGetValue(selectedId, out var tick))
                            throw new InvalidDataException($"Tick {selectedId} was not found in '{path}'.");
                        if (tick.StartMilliseconds is not { } start || tick.EndMilliseconds is not { } end ||
                            !ValidInterval(start, end) || !HasTickEndpoints(path, tick, token))
                            throw new InvalidDataException($"Tick {selectedId} in '{path}' has missing or trimmed timing endpoints.");
                        observations.Add(new(selectedId, tick, null, end - start,
                            new(tick.Events, tick.Xaml, tick.Composition, tick.Other)));
                    }
                    else
                    {
                        if (!regions!.TryGetValue(selectedId, out var region))
                            throw new InvalidDataException($"Completed region {selectedId} was not found in '{path}'. Use --list to find available IDs.");
                        if (!ValidInterval(region.StartMilliseconds, region.StopMilliseconds) ||
                            info.CompleteFromSeq is { } cutoff && region.StartSeq <= cutoff)
                            throw new InvalidDataException($"Region {selectedId} in '{path}' has missing or trimmed timing endpoints.");
                        if (frames.Any(tick => tick.ThreadId == region.ThreadId && tick.EndMilliseconds is not null &&
                            tick.LastSeq >= region.StartSeq && tick.LastSeq <= region.StopSeq &&
                            !HasTickEndpoints(path, tick, token)))
                            throw new InvalidDataException($"Region {selectedId} in '{path}' crosses a tick with missing or trimmed timing endpoints.");
                        long Count(string? bucket) => SessionFile.CountSpanEvents(path, region.ThreadId,
                            region.StartSeq, region.StopSeq, bucket, null);
                        observations.Add(new(selectedId, null, region, region.DurationMilliseconds,
                            new(Count(null), Count("Xaml"), Count("Composition"), Count("Other"))));
                    }
                }
                summaries.Add(new(path, id, info, observations,
                    Distribution(observations.Select(item => item.ElapsedMilliseconds)),
                    Distribution(observations.Select(item => (double)item.Events.Total)), HealthWarnings(info)));
            }
            return new(summaries, Distribution(summaries.Select(run => run.ElapsedMilliseconds.Median)),
                Distribution(summaries.Select(run => run.RecordedEvents.Median)));
        }
    }

    private static bool ValidInterval(double start, double end) =>
        double.IsFinite(start) && double.IsFinite(end) && end >= start;

    private static bool HasTickEndpoints(string path, SessionFrame tick, CancellationToken token)
    {
        var start = false;
        var stop = false;
        // Frames can retain StartQpc after trimming removes its event. Check the actual indexed endpoints,
        // not CompleteFromQpc: delayed kernel events can make that timestamp earlier than the retained tick.
        // They are CoreServices_Frame, or Frame/Start and Frame/Stop from runtimes without it.
        SessionFile.ReadFrameEvents(path, tick.FrameId, null, "Frame", 0, -1, (item, _, _) =>
        {
            if (item.Provider != XamlProvider.Xaml) return;
            var isStart = item.Name switch
            {
                "CoreServices_Frame" => item.Fields.FirstOrDefault(field => field.Name == "IsStart").Value as bool?,
                "Frame/Start" => true,
                "Frame/Stop" => false,
                _ => null
            };
            start |= isStart is true && item.RelativeMilliseconds == tick.StartMilliseconds;
            stop |= isStart is false && item.RelativeMilliseconds == tick.EndMilliseconds;
        }, token);
        return start && stop;
    }

    internal static IReadOnlyList<string> HealthWarnings(SessionFileInfo info)
    {
        var warnings = new List<string>();
        if (info.LostByEtw is null) warnings.Add("ETW event loss is unknown, not zero.");
        else if (info.LostByEtw != 0) warnings.Add($"ETW lost {info.LostByEtw} events; timings and counts may be incomplete.");
        if (info.DroppedByProfiler is null) warnings.Add("Profiler event drops are unknown, not zero.");
        else if (info.DroppedByProfiler != 0) warnings.Add($"The profiler dropped {info.DroppedByProfiler} events; timings and counts may be incomplete.");
        if (info.CompleteFromSeq is { } cutoff)
            warnings.Add($"The recording was trimmed to its size limit ({info.LimitBytes} bytes); events before Seq {cutoff} are unavailable. Only retained scopes are shown; earlier action boundaries may be missing.");
        return warnings;
    }

    private static MeasurementDistribution Distribution(IEnumerable<double> observations)
    {
        var values = observations.Order().ToArray();
        var middle = values.Length / 2;
        var median = values.Length % 2 == 1 ? values[middle] : values[middle - 1] + (values[middle] - values[middle - 1]) / 2;
        var p95 = (int)(((long)values.Length * 95 + 99) / 100) - 1;
        return new(values.Length, values[0], median, values[p95], values[^1]);
    }
}
