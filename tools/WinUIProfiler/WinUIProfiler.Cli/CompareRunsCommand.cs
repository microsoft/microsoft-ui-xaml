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
                output.WriteLine("compare-runs <before.ndjson | folder> <after.ndjson | folder> --action NAME [--json]\n" +
                    "Reads results produced by scenario run --out. Each file is one actual recorded run; no manually entered timings.");
                return 0;
            }
            var options = CommandArguments.Parse(args.Skip(1), ["--action"], ["--json"]);
            options.RequirePositionals(2);
            static string[] Paths(string input) => Directory.Exists(input)
                ? Directory.GetFiles(input, "*.ndjson", SearchOption.TopDirectoryOnly).Order(StringComparer.Ordinal).ToArray()
                : [input];
            var result = RunComparison.Compare(Paths(options.Positionals[0]), Paths(options.Positionals[1]),
                options.Required("--action"), token);
            if (options.Has("--json"))
                output.WriteLine(JsonSerializer.Serialize(result, new JsonSerializerOptions
                    { PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true }));
            else
            {
                output.WriteLine($"Recorded action: {result.Action}");
                output.WriteLine(result.Comparable ? "Recorded conditions match." : "Comparison is unverified or mismatched; no delta reported.");
                foreach (var warning in result.Warnings) output.WriteLine($"Warning: {warning}");
                foreach (var (name, side) in new[] { ("Before", result.Before), ("After", result.After) })
                {
                    output.WriteLine($"{name}:");
                    foreach (var run in side.Runs)
                    {
                        var recording = run.Recording;
                        output.WriteLine($"  {recording.Path}: {recording.State}; mode={recording.Mode}; " +
                            $"selected successful={run.Successful}, excluded={run.Excluded}; " +
                            $"all actions completed={recording.Completed}/{recording.Planned}, " +
                            $"unattempted={recording.Planned - recording.Attempted}; " +
                            $"median={Number(run.WorkMilliseconds.Median)}, p95={Number(run.WorkMilliseconds.P95)}, " +
                            $"range={Number(run.WorkMilliseconds.Minimum)}..{Number(run.WorkMilliseconds.Maximum)} ms");
                        output.WriteLine($"    Recorded plan: {recording.Plan.GetRawText()}");
                        output.WriteLine($"    Effective working directory: {recording.WorkingDirectory ?? "not recorded"}");
                        output.WriteLine($"    Recorded provenance: {recording.Provenance?.GetRawText() ?? "not recorded"}");
                        if (recording.ExclusionReason is { } reason) output.WriteLine($"    Excluded run: {reason}");
                    }
                    output.WriteLine($"  Complete-run medians: {Number(side.RunMedians.Median)} ms; " +
                        $"range={Number(side.RunMedians.Minimum)}..{Number(side.RunMedians.Maximum)} ms");
                }
                output.WriteLine($"Median change (after - before): {Number(result.MedianChangeMilliseconds)} ms");
                output.WriteLine(result.Note);
            }
            return 0;
        }
        catch (OperationCanceledException) { error.WriteLine("Canceled."); return 4; }
        catch (ArgumentException failure) { error.WriteLine(failure.Message); return 2; }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or JsonException or InvalidDataException)
        {
            error.WriteLine($"Could not compare recorded runs: {failure.Message}");
            return 3;
        }
    }

    private static string Number(decimal? value) => value?.ToString(CultureInfo.InvariantCulture) ?? "unknown";
}
