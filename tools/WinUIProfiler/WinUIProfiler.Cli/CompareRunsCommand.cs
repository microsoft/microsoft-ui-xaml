using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Engine.Processing;

namespace WinUIProfiler.Cli;

internal static class CompareRunsCommand
{
    internal static int Run(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        try
        {
            token.ThrowIfCancellationRequested();
            if (args is ["compare-runs", "--help"])
            {
                output.WriteLine("compare-runs <before.json> <after.json> [--json]\n" +
                    "Compare repeated explicitly matched runs, not pooled actions. See README for schemaVersion 1 inputs.");
                return 0;
            }
            var options = CommandArguments.Parse(args.Skip(1), [], ["--json"]);
            options.RequirePositionals(2);
            var jsonOptions = new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true };
            RunSet Read(string path)
            {
                using var stream = File.OpenRead(path);
                return JsonSerializer.Deserialize<RunSet>(stream, jsonOptions)
                    ?? throw new InvalidDataException("A comparison input cannot be null.");
            }
            var result = RunComparison.Compare(Read(options.Positionals[0]), Read(options.Positionals[1]), token);
            if (options.Has("--json")) output.WriteLine(JsonSerializer.Serialize(result, jsonOptions));
            else
            {
                output.WriteLine(result.Comparable ? "Recorded metadata matches." : "Comparison is unverified or mismatched; no delta reported.");
                foreach (var warning in result.Warnings) output.WriteLine($"Warning: {warning}");
                foreach (var (name, side) in new[] { ("Before", result.Before), ("After", result.After) })
                {
                    output.WriteLine($"{name}:");
                    foreach (var run in side.Runs)
                    {
                        output.WriteLine($"  {run.Metadata.Id} build={run.Metadata.Build ?? "unknown"}: " +
                            $"successful={run.Successful}, excluded={run.Excluded}, missing={run.Missing}; " +
                            $"median={Number(run.Measurements.Median)}, p95={Number(run.Measurements.P95)}, " +
                            $"range={Number(run.Measurements.Minimum)}..{Number(run.Measurements.Maximum)} {run.Metadata.Unit}");
                        var metadata = run.Metadata;
                        output.WriteLine($"    scenario={Text(metadata.Scenario)}; action={Text(metadata.Action)}; " +
                            $"starting state={Text(metadata.StartingState)}; input={Text(metadata.InputMethod)}; " +
                            $"app={Text(metadata.App)}; runtime={Text(metadata.Runtime)}");
                        output.WriteLine($"    machine={Text(metadata.Machine)}; configuration={Text(metadata.Configuration)}; " +
                            $"start={Text(metadata.StartBoundary)}; end={Text(metadata.EndBoundary)}; kind={metadata.Kind}");
                        foreach (var reason in run.ExcludedReasons) output.WriteLine($"    excluded: {reason}");
                    }
                    output.WriteLine($"  Run medians: {Number(side.RunMedians.Median)}; " +
                        $"range={Number(side.RunMedians.Minimum)}..{Number(side.RunMedians.Maximum)}");
                }
                output.WriteLine($"Median change (after - before): {Number(result.MedianChange)}");
                output.WriteLine(result.Note);
            }
            return 0;
        }
        catch (OperationCanceledException) { error.WriteLine("Canceled."); return 4; }
        catch (ArgumentException failure) { error.WriteLine(failure.Message); return 2; }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or JsonException or InvalidDataException)
        {
            error.WriteLine($"Could not compare runs: {failure.Message}");
            return 3;
        }
    }

    private static string Number(decimal? value) => value?.ToString(CultureInfo.InvariantCulture) ?? "unknown";
    private static string Text(string? value) => string.IsNullOrWhiteSpace(value) ? "unknown" : value;
}
