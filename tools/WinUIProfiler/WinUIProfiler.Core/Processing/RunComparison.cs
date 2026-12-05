using System.Text.Json.Serialization;

namespace WinUIProfiler.Engine.Processing;

public sealed record RunMetadata(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string? Scenario,
    [property: JsonRequired] string? Action,
    [property: JsonRequired] string? StartingState,
    [property: JsonRequired] string? InputMethod,
    [property: JsonRequired] string? App,
    [property: JsonRequired] string? Build,
    [property: JsonRequired] string? Runtime,
    [property: JsonRequired] string? Machine,
    [property: JsonRequired] string? Configuration,
    [property: JsonRequired] string? StartBoundary,
    [property: JsonRequired] string? EndBoundary,
    [property: JsonRequired] string Kind,
    [property: JsonRequired] string Unit);
public sealed record RunMeasurements(
    [property: JsonRequired] RunMetadata Metadata,
    [property: JsonRequired] IReadOnlyList<decimal?> Values,
    [property: JsonRequired] IReadOnlyList<string> ExcludedReasons);
public sealed record RunSet(
    [property: JsonRequired] int SchemaVersion,
    [property: JsonRequired] IReadOnlyList<RunMeasurements> Runs);
public sealed record MeasurementDistribution(decimal? Minimum, decimal? Median, decimal? P95, decimal? Maximum);
public sealed record RunSummary(RunMetadata Metadata, int Successful, int Missing, int Excluded,
    IReadOnlyList<string> ExcludedReasons, MeasurementDistribution Measurements);
public sealed record RunSide(IReadOnlyList<RunSummary> Runs, MeasurementDistribution RunMedians);
public sealed record RunComparisonResult(int SchemaVersion, bool Comparable, IReadOnlyList<string> Warnings,
    RunSide Before, RunSide After, decimal? MedianChange, string Note);

public static class RunComparison
{
    public static RunComparisonResult Compare(RunSet before, RunSet after, CancellationToken token = default)
    {
        var old = Summarize(before, token);
        var current = Summarize(after, token);
        var warnings = new List<string>();
        var all = old.Runs.Concat(current.Runs).ToArray();
        void Align(string name, Func<RunMetadata, string?> value)
        {
            var values = all.Select(run => value(run.Metadata)).ToArray();
            if (values.Any(string.IsNullOrWhiteSpace))
                warnings.Add($"{name} is unknown in one or more runs; equivalence is unverified.");
            if (values.Where(text => !string.IsNullOrWhiteSpace(text)).Distinct(StringComparer.Ordinal).Skip(1).Any())
                warnings.Add($"{name} differs between runs.");
        }
        Align("Scenario", metadata => metadata.Scenario);
        Align("Action", metadata => metadata.Action);
        Align("Starting state", metadata => metadata.StartingState);
        Align("Input method", metadata => metadata.InputMethod);
        Align("App", metadata => metadata.App);
        Align("Runtime", metadata => metadata.Runtime);
        Align("Machine", metadata => metadata.Machine);
        Align("Configuration", metadata => metadata.Configuration);
        Align("Start boundary", metadata => metadata.StartBoundary);
        Align("End boundary", metadata => metadata.EndBoundary);
        Align("Measurement kind", metadata => metadata.Kind);
        Align("Unit", metadata => metadata.Unit);
        foreach (var (name, side) in new[] { ("Before", old), ("After", current) })
        {
            if (side.Runs.Any(run => string.IsNullOrWhiteSpace(run.Metadata.Build)))
                warnings.Add($"{name} build identity is unknown.");
            if (side.Runs.Select(run => run.Metadata.Build).Distinct(StringComparer.Ordinal).Skip(1).Any())
                warnings.Add($"{name} contains different builds; do not treat them as repeated runs of one build.");
            if (side.Runs.Any(run => run.Successful == 0))
                warnings.Add($"{name} has a run with no successful measurements.");
            if (side.Runs.Count < 2)
                warnings.Add($"{name} has only one run; run-to-run variation is unavailable.");
        }
        if (old.Runs.Count != current.Runs.Count)
            warnings.Add("Before and after have different run counts.");
        token.ThrowIfCancellationRequested();
        var comparable = warnings.Count == 0;
        return new(1, comparable, warnings, old, current,
            comparable ? current.RunMedians.Median - old.RunMedians.Median : null,
            "Run medians are compared without pooling actions across runs. P95 uses nearest rank. Different before/after builds are intentional; all other equivalence is based only on supplied metadata. A smaller median does not establish statistical significance or prove a fix. Work counts and elapsed time are separate measurements.");
    }

    private static RunSide Summarize(RunSet set, CancellationToken token)
    {
        ArgumentNullException.ThrowIfNull(set);
        if (set.SchemaVersion != 1 || set.Runs is null || set.Runs.Count == 0)
            throw new ArgumentException("A comparison needs schemaVersion 1 and at least one run per side.");
        var ids = new HashSet<string>(StringComparer.Ordinal);
        var summaries = new List<RunSummary>();
        foreach (var run in set.Runs)
        {
            token.ThrowIfCancellationRequested();
            if (run?.Metadata is not { } metadata || string.IsNullOrWhiteSpace(metadata.Id) ||
                !ids.Add(metadata.Id) || run.Values is null || run.ExcludedReasons is null)
                throw new ArgumentException("Each run needs unique identity, metadata, values and exclusion reasons.");
            if (metadata.Kind is not ("elapsed" or "work") ||
                (metadata.Kind == "elapsed" ? metadata.Unit != "ms" : metadata.Unit is not ("count" or "bytes")))
                throw new ArgumentException("Use elapsed/ms or work/count or work/bytes; do not mix their meanings.");
            if (run.Values.Any(value => value < 0) || run.ExcludedReasons.Any(string.IsNullOrWhiteSpace))
                throw new ArgumentException("Measurements cannot be negative and exclusions need explicit reasons.");
            var values = run.Values.Where(value => value.HasValue).Select(value => value!.Value).Order().ToArray();
            if (metadata.Kind == "work" && values.Any(value => decimal.Truncate(value) != value))
                throw new ArgumentException("Work counts and bytes must be whole numbers.");
            summaries.Add(new(metadata, values.Length, run.Values.Count - values.Length, run.ExcludedReasons.Count,
                run.ExcludedReasons, Distribution(values)));
        }
        var medians = summaries.Where(run => run.Measurements.Median.HasValue)
            .Select(run => run.Measurements.Median!.Value).Order().ToArray();
        return new(summaries, Distribution(medians));
    }

    private static MeasurementDistribution Distribution(IReadOnlyList<decimal> values)
    {
        if (values.Count == 0) return new(null, null, null, null);
        var middle = values.Count / 2;
        var median = values.Count % 2 == 1 ? values[middle]
            : values[middle - 1] + (values[middle] - values[middle - 1]) / 2;
        var p95 = (int)(((long)values.Count * 95 + 99) / 100) - 1;
        return new(values[0], median, values[p95], values[^1]);
    }
}
