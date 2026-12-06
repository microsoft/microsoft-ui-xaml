using System.Text.Json;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Processing;

internal static class RunComparisonTests
{
    internal static void Run()
    {
        RunMetadata Metadata(string id, string build) => new(id, "Page", "Open", "Closed", "Mouse", "Sample",
            build, "Runtime1", "TestMachine", "Default", "HandlerStart", "LayoutComplete", "elapsed", "ms");
        var before = new RunSet(1,
        [
            new(Metadata("old1", "Old"), [10, 20, null], ["Action failed"]),
            new(Metadata("old2", "Old"), [30, 40, 50, 60], [])
        ]);
        var after = new RunSet(1,
        [
            new(Metadata("new1", "New"), [5, 10, 15], []),
            new(Metadata("new2", "New"), [20, 30], [])
        ]);
        var result = RunComparison.Compare(before, after);
        Check(result.Comparable && result.Before.RunMedians.Median == 30 && result.After.RunMedians.Median == 17.5m &&
            result.MedianChange == -12.5m && result.Before.Runs[0] is { Successful: 2, Missing: 1, Excluded: 1 } &&
            result.Before.Runs[1].Measurements.P95 == 60,
            "Compare per-run medians and preserve exclusions; pooled actions would give the wrong result.");
        var unchanged = RunComparison.Compare(before, before);
        Check(unchanged.Comparable && unchanged.MedianChange == 0 &&
            unchanged.Before.RunMedians.Minimum == 15 && unchanged.Before.RunMedians.Maximum == 45,
            "Same-build variation must remain visible without inventing an improvement.");
        var wrongState = after with { Runs = after.Runs.Select(run =>
            run with { Metadata = run.Metadata with { StartingState = "Open" } }).ToArray() };
        var mismatch = RunComparison.Compare(before, wrongState);
        Check(!mismatch.Comparable && mismatch.MedianChange is null && mismatch.Warnings.Any(text => text.Contains("Starting state")),
            "Different starting states must not produce an improvement delta.");
        var unknown = after with { Runs = after.Runs.Select(run =>
            run with { Metadata = run.Metadata with { InputMethod = null } }).ToArray() };
        Check(!RunComparison.Compare(before, unknown).Comparable, "Unknown metadata cannot prove equivalent workloads.");
        var otherMachine = after with { Runs = after.Runs.Select(run =>
            run with { Metadata = run.Metadata with { Machine = "OtherMachine" } }).ToArray() };
        Check(!RunComparison.Compare(before, otherMachine).Comparable, "Runs on different machines must not be aligned.");
        Check(!RunComparison.Compare(before, after with { Runs = [.. after.Runs, after.Runs[0] with
            { Metadata = after.Runs[0].Metadata with { Id = "new3" } }] }).Comparable,
            "Unequal repeated-run counts must be reported rather than silently pooled.");
        var noSamples = after with { Runs = after.Runs.Select(run => run with { Values = new decimal?[] { null } }).ToArray() };
        Check(RunComparison.Compare(before, noSamples) is { Comparable: false, MedianChange: null },
            "Missing successful actions must not become zero measurements.");
        var single = before with { Runs = [before.Runs[0]] };
        Check(!RunComparison.Compare(single, after).Comparable, "Many actions in one run do not establish run-to-run variation.");
        var work = before with { Runs = before.Runs.Select(run => run with
            { Metadata = run.Metadata with { Kind = "work", Unit = "count" } }).ToArray() };
        Check(!RunComparison.Compare(work, after).Comparable, "Work reduction must not be presented as latency improvement.");
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-Compare-{Guid.NewGuid():N}.json");
        var other = path + ".after.json";
        try
        {
            var options = new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };
            File.WriteAllText(path, JsonSerializer.Serialize(before, options));
            File.WriteAllText(other, JsonSerializer.Serialize(after, options));
            using var output = new StringWriter();
            using var error = new StringWriter();
            Check(CliApplication.Run(["compare-runs", path, other, "--json"], output, error, default) == 0,
                $"Comparison CLI failed: {error}");
            using (var json = JsonDocument.Parse(output.ToString()))
                Check(json.RootElement.GetProperty("medianChange").GetDecimal() == -12.5m &&
                    json.RootElement.GetProperty("before").GetProperty("runs")[0].GetProperty("missing").GetInt32() == 1,
                    "Actual CLI JSON must retain measured values and missing counts.");
            File.WriteAllText(other, JsonSerializer.Serialize(wrongState, options));
            output.GetStringBuilder().Clear();
            Check(CliApplication.Run(["compare-runs", path, other, "--json"], output, error, default) == 0 &&
                output.ToString().Contains("\"medianChange\": null"),
                "Mismatched inputs must expose raw summaries without a comparison delta.");
            output.GetStringBuilder().Clear();
            Check(CliApplication.Run(["compare-runs", path, other], output, error, default) == 0 &&
                new[] { "starting state=Closed", "starting state=Open", "scenario=Page", "action=Open", "input=Mouse",
                    "app=Sample", "runtime=Runtime1", "machine=TestMachine", "configuration=Default",
                    "start=HandlerStart", "end=LayoutComplete", "kind=elapsed", "excluded: Action failed" }
                .All(text => output.ToString().Contains(text)),
                "Text output must show both runs' complete metadata and exclusion reasons, not just a mismatch warning.");
            File.WriteAllText(other, "{\"schemaVersion\":1,\"runs\":null}");
            Check(CliApplication.Run(["compare-runs", path, other], output, error, default) == 2,
                "Invalid input shape must not return an empty successful comparison.");
            File.WriteAllText(other, JsonSerializer.Serialize(after with
                { Runs = [after.Runs[0] with { Values = [-1] }] }, options));
            Check(CliApplication.Run(["compare-runs", path, other], output, error, default) == 2,
                "Negative measurements must be rejected.");
            File.WriteAllText(other, JsonSerializer.Serialize(after, options).Replace("[5,10,15]", "[\"NaN\"]"));
            Check(CliApplication.Run(["compare-runs", path, other], output, error, default) == 3,
                "Nonfinite measurements must not enter a distribution.");
            File.WriteAllText(other, JsonSerializer.Serialize(after with
                { Runs = [after.Runs[0], after.Runs[0]] }, options));
            Check(CliApplication.Run(["compare-runs", path, other], output, error, default) == 2,
                "A repeated run ID must not be counted as independent evidence.");
            using var canceled = new CancellationTokenSource();
            canceled.Cancel();
            Check(CliApplication.Run(["compare-runs", path, other], output, error, canceled.Token) == 4,
                "Cancellation must not return an empty successful comparison.");
            Console.WriteLine("Passed: repeated-run grouping, exact distributions, mismatches, unknowns and CLI validation.");
        }
        finally
        {
            File.Delete(path);
            File.Delete(other);
        }
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
