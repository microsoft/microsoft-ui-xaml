using System.Text.Json;
using System.Text.Json.Nodes;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Processing;

internal static class RunComparisonTests
{
    internal static void Run()
    {
        var directory = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-RecordedCompare-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            var before = Directory.CreateDirectory(Path.Combine(directory, "before")).FullName;
            var after = Directory.CreateDirectory(Path.Combine(directory, "after")).FullName;
            string[] old = [WriteRun(before, "one", [10, 20], "old"), WriteRun(before, "two", [30, 60], "old")];
            string[] current = [WriteRun(after, "one", [5, 15], "new"), WriteRun(after, "two", [20, 30], "new")];
            var comparison = RunComparison.Compare(old, current, "navigate");
            Check(comparison.Comparable && comparison.Before.RunMedians.Median == 30 &&
                comparison.After.RunMedians.Median == 17.5m && comparison.MedianChangeMilliseconds == -12.5m,
                "Read target work from actual producer-shaped records and compare per-run medians, not pooled actions.");
            Check(comparison.Before.Runs[0].Recording.Actions.All(action => action.WorkMilliseconds != action.RoundTripMilliseconds),
                "Protocol waits must remain separate from recorded target work.");
            string[] control = [WriteRun(directory, "control-one", [5, 15], "old"),
                WriteRun(directory, "control-two", [20, 30], "old")];
            var sameBuild = RunComparison.Compare(old, control, "navigate");
            Check(sameBuild.SameBuild is true && sameBuild.Note.Contains("same-build control") &&
                sameBuild.Note.Contains("not evidence of a code-change improvement"),
                "Different times with the same recorded build identities must be labeled as a control, not a fix gain.");
            var observedRuntime = Path.Combine(directory, "observed-runtime.ndjson");
            var runtimeLines = File.ReadAllLines(current[0]);
            var runtimeStart = JsonNode.Parse(runtimeLines[0])!;
            runtimeStart["data"]!["provenance"]!["runtimeIdentity"] = null;
            runtimeLines[0] = runtimeStart.ToJsonString();
            var runtimeEnd = JsonNode.Parse(runtimeLines[^1])!;
            runtimeEnd["data"]!["runtimeIdentity"] = "Runtime1";
            runtimeLines[^1] = runtimeEnd.ToJsonString();
            File.WriteAllLines(observedRuntime, runtimeLines);
            Check(RunComparison.Compare(old, [observedRuntime, current[1]], "navigate").Comparable,
                "Use the target runtime observed after connection and written in the final producer summary.");
            using var output = new StringWriter();
            using var error = new StringWriter();
            Check(CliApplication.Run(["compare-runs", before, after, "--action", "navigate", "--json"], output, error, default) == 0,
                $"Recorded comparison failed: {error}");
            using (var json = JsonDocument.Parse(output.ToString()))
                Check(json.RootElement.GetProperty("medianChangeMilliseconds").GetDecimal() == -12.5m &&
                    json.RootElement.GetProperty("before").GetProperty("runs")[0]
                        .GetProperty("recording").GetProperty("path").GetString() == old[0],
                    "CLI results must link their measurements to the actual input recordings.");
            output.GetStringBuilder().Clear();
            Check(CliApplication.Run(["compare-runs", before, after, "--action", "navigate"], output, error, default) == 0 &&
                output.ToString().Contains("Recorded provenance") && output.ToString().Contains("Closed"),
                "Text output must retain captured conditions, not just numeric summaries.");

            var otherState = WriteRun(directory, "other-state", [5, 15], "new", startingState: "AlreadyOpen");
            var mismatched = RunComparison.Compare(old, [otherState, current[1]], "navigate");
            Check(!mismatched.Comparable && mismatched.MedianChangeMilliseconds is null &&
                mismatched.Warnings.Any(warning => warning.Contains("plans differ")),
                "A different recorded starting state must withhold the improvement delta.");
            var otherHost = WriteRun(directory, "other-host", [5, 15], "new", machine: "Other");
            Check(!RunComparison.Compare(old, [otherHost, current[1]], "navigate").Comparable,
                "Different captured machines must not be treated as aligned.");
            var otherDirectory = WriteRun(directory, "other-directory", [5, 15], "new", workingDirectory: @"C:\OtherInputs");
            Check(!RunComparison.Compare(old, [otherDirectory, current[1]], "navigate").Comparable,
                "Different effective directories must not silently change the relative-input workload.");
            var otherProviders = WriteRun(directory, "other-providers", [5, 15], "new", providers: "other-providers");
            Check(!RunComparison.Compare(old, [otherProviders, current[1]], "navigate").Comparable,
                "Different effective provider configurations must not produce a verified timing delta.");
            var baseline = WriteRun(directory, "baseline", [5, 15], "new", mode: "baseline");
            Check(!RunComparison.Compare(old, [baseline, current[1]], "navigate").Comparable,
                "Profiled and profiler-free recordings must not be mixed into one improvement claim.");
            var legacy = WriteRun(directory, "legacy", [5, 15], "new", provenance: false);
            Check(!RunComparison.Compare(old, [legacy, current[1]], "navigate").Comparable,
                "Older results without provenance must report unverified conditions, not invent them.");
            var failed = WriteRun(directory, "failed", [5, 15], "new", failLast: true);
            var failures = RunComparison.Compare(old, [failed, current[1]], "navigate");
            Check(failures.After.Runs[0] is { Successful: 1, Excluded: 1 } &&
                failures.After.Runs[0].Recording.ExclusionReason!.Contains("Failed action") &&
                failures.After.Runs[0].Recording.Summary!.Value.GetProperty("failed").GetInt32() == 1 &&
                failures.After.RunMedians.Median == 25,
                "An incomplete producer run must not enter the successful-run distribution.");
            var truncated = Path.Combine(directory, "truncated.ndjson");
            File.WriteAllLines(truncated, File.ReadAllLines(current[0]).SkipLast(1));
            Check(RunComparison.ReadScenarioRun(truncated).ExclusionReason is not null,
                "An interrupted recording without summary must stay incomplete.");
            var inFlight = Path.Combine(directory, "in-flight.ndjson");
            File.WriteAllLines(inFlight, File.ReadAllLines(current[0]).Take(3));
            var unfinished = RunComparison.ReadScenarioRun(inFlight);
            Check(unfinished is { Attempted: 1, Completed: 0 } &&
                unfinished.Actions.Single() is { Outcome: "incomplete", WorkMilliseconds: null, RoundTripMilliseconds: null } &&
                RunComparison.Compare(old, [inFlight, current[1]], "navigate").After.Runs[0].Excluded == 1,
                "A flushed attempt without a terminal record is attempted/incomplete, not unattempted or measured zero.");
            foreach (var field in new[] { "schemaVersion", "startingState", "inputMethod", "snapshotPositions" })
            {
                var missing = Path.Combine(directory, "missing-" + field + ".ndjson");
                var missingLines = File.ReadAllLines(current[0]);
                var missingStart = JsonNode.Parse(missingLines[0])!;
                missingStart["data"]!["plan"]!.AsObject().Remove(field);
                missingLines[0] = missingStart.ToJsonString();
                File.WriteAllLines(missing, missingLines);
                Throws(() => RunComparison.ReadScenarioRun(missing));
            }
            var lost = Path.Combine(directory, "lost-events.ndjson");
            var lostLines = File.ReadAllLines(current[0]);
            var lostSummary = JsonNode.Parse(lostLines[^1])!;
            lostSummary["data"]!["etw"]!["lostEvents"] = 1;
            lostLines[^1] = lostSummary.ToJsonString();
            File.WriteAllLines(lost, lostLines);
            Check(RunComparison.ReadScenarioRun(lost).ExclusionReason is not null,
                "A successful-looking summary must not hide lost profiling events.");
            Check(!RunComparison.Compare([old[0]], [current[0]], "navigate").Comparable,
                "Repeated actions in one invocation do not establish between-run variation.");
            error.GetStringBuilder().Clear();
            Check(CliApplication.Run(["compare-runs", before, after, "--action", "missing-action"], output, error, default) == 2 &&
                error.ToString().Contains("Recorded actions: navigate"),
                "A misspelled action must report the recorded choices, not return an empty successful comparison.");
            Throws(() => RunComparison.Compare(old, [old[0]], "navigate"));

            var forged = Path.Combine(directory, "invalid-work.ndjson");
            var lines = File.ReadAllLines(current[0]);
            var actionIndex = Array.FindIndex(lines, line => JsonNode.Parse(line)!["type"]!.GetValue<string>() == "action");
            var action = JsonNode.Parse(lines[actionIndex])!;
            action["data"]!["reply"]!["workEndQpc"] = 1000000000;
            lines[actionIndex] = action.ToJsonString();
            File.WriteAllLines(forged, lines);
            Throws(() => RunComparison.ReadScenarioRun(forged));
            var incorrectCount = Path.Combine(directory, "invalid-count.ndjson");
            lines = File.ReadAllLines(current[0]);
            var summary = JsonNode.Parse(lines[^1])!;
            summary["data"]!["completed"] = 1;
            lines[^1] = summary.ToJsonString();
            File.WriteAllLines(incorrectCount, lines);
            Throws(() => RunComparison.ReadScenarioRun(incorrectCount));
            var manual = Path.Combine(directory, "manual.json");
            File.WriteAllText(manual, "{\"schemaVersion\":1,\"runs\":[{\"values\":[10,20]}]}");
            Check(CliApplication.Run(["compare-runs", manual, current[0], "--action", "navigate"], output, error, default) == 3,
                "The old manually authored measurement format must not be accepted as a producer recording.");
            using var canceled = new CancellationTokenSource();
            canceled.Cancel();
            Check(CliApplication.Run(["compare-runs", before, after, "--action", "navigate"], output, error, canceled.Token) == 4,
                "Cancellation must not return a successful partial comparison.");
            Console.WriteLine("Passed: recorded scenario provenance, real work intervals, per-run statistics, exclusions and CLI input validation.");
        }
        finally
        {
            foreach (var file in Directory.GetFiles(directory, "*", SearchOption.AllDirectories)) File.Delete(file);
            Directory.Delete(Path.Combine(directory, "before"));
            Directory.Delete(Path.Combine(directory, "after"));
            Directory.Delete(directory);
        }
    }

    private static string WriteRun(string directory, string name, int[] milliseconds, string build,
        string startingState = "Closed", string machine = "TestHost", string mode = "profiled",
        bool provenance = true, bool failLast = false, string workingDirectory = @"C:\Inputs", string providers = "same-providers")
    {
        var path = Path.Combine(directory, name + ".ndjson");
        var runId = Guid.NewGuid();
        var process = new { processId = 42, creationTimeFileTime = 100L, instanceId = Guid.NewGuid() };
        var plan = new
        {
            schemaVersion = 1, name = "Navigation", startingState, inputMethod = "cooperative",
            repetitions = 1, iterations = milliseconds.Length, steps = new[] { new { name = "navigate", argument = (string?)null } },
            snapshotPositions = Array.Empty<int>(), timeoutMilliseconds = 5000, startupTimeoutMilliseconds = 15000
        };
        using var output = File.CreateText(path);
        void Emit(string type, object data) => output.WriteLine(JsonSerializer.Serialize(new { type, data }));
        Emit("start", new
        {
            schemaVersion = 1, runId, mode, executable = @"C:\Apps\Sample.exe", workingDirectory, plan, qpcFrequency = 1000L,
            provenance = provenance ? new { machine, os = "TestOS", architecture = "X64", executableSha256 = build,
                entryAssemblySha256 = "assembly-" + build, argumentsSha256 = "same-arguments",
                providerConfigSha256 = providers, runtimeIdentity = "Runtime1" } : null
        });
        Emit("process", process);
        for (var index = 0; index < milliseconds.Length; index++)
        {
            var failed = failLast && index == milliseconds.Length - 1;
            var sent = 100L + index * 1000;
            var from = sent + 10;
            var to = from + milliseconds[index];
            var received = to + 10;
            Emit("attempt", new
            {
                id = (long)index + 2, kind = "step", repetition = 1, iteration = index + 1, stepIndex = 1,
                step = plan.steps[0], sentQpc = sent
            });
            Emit("action", new
            {
                id = (long)index + 2, repetition = 1, iteration = index + 1, stepIndex = 1, step = plan.steps[0],
                outcome = failed ? "failed" : "completed", process, sentQpc = sent, receivedQpc = received,
                roundTripQpc = received - sent, qpcFrequency = 1000L,
                reply = new { version = 1, runId, id = (long)index + 2, kind = "step",
                    status = failed ? "failed" : "completed", processId = 42, creationTimeFileTime = 100L,
                    workStartQpc = from, workEndQpc = to, qpcFrequency = 1000L }
            });
        }
        Emit("summary", new
        {
            runId, state = failLast ? "incomplete" : "completed", exitCode = failLast ? 3 : 0, process,
            planned = milliseconds.Length, attempted = milliseconds.Length, completed = milliseconds.Length - (failLast ? 1 : 0),
            failed = failLast ? 1 : 0, timedOut = 0, canceled = 0, checkpoints = 0, unattempted = 0,
            baseline = mode == "baseline", error = failLast ? "Failed action" : null, cleanupErrors = Array.Empty<string>(),
            recording = mode == "profiled" ? new { path = path + ".sqlite", storedEvents = 10L,
                fileBytes = 100L, limitBytes = 500L, completeFromSeconds = (double?)null } : null,
            etw = mode == "profiled" ? new { fromProcessStart = false, xamlEvents = 10L, profilerEvents = 0L,
                gpuMemoryEvents = 0L, lostEvents = 0, droppedEvents = 0L } : null
        });
        return path;
    }

    private static void Throws(Action action)
    {
        try { action(); }
        catch (InvalidDataException) { return; }
        throw new InvalidOperationException("Invalid recorded evidence must be rejected.");
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
