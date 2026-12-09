using System.Text.Json;
using System.Text.Json.Serialization;

namespace WinUIProfiler.Engine.Processing;

public sealed record MeasurementDistribution(decimal? Minimum, decimal? Median, decimal? P95, decimal? Maximum);
public sealed record RecordedActionTiming(long Id, int Repetition, int Iteration, int StepIndex, string Name,
    string Outcome, decimal? WorkMilliseconds, decimal? RoundTripMilliseconds);
public sealed record RecordedScenarioRun(string Path, Guid RunId, string Mode, string Executable,
    JsonElement Plan, JsonElement? Provenance, string State, long Planned, long Attempted, long Completed,
    string? ExclusionReason, [property: JsonIgnore] IReadOnlyList<RecordedActionTiming> Actions)
{
    public JsonElement? Summary { get; init; }
    public string? WorkingDirectory { get; init; }
}
public sealed record RecordedRunSummary(RecordedScenarioRun Recording, int Successful, int Excluded,
    MeasurementDistribution WorkMilliseconds);
public sealed record RecordedRunSide(IReadOnlyList<RecordedRunSummary> Runs, MeasurementDistribution RunMedians);
public sealed record RunComparisonResult(int SchemaVersion, string Action, bool Comparable,
    IReadOnlyList<string> Warnings, RecordedRunSide Before, RecordedRunSide After, decimal? MedianChangeMilliseconds,
    string Note)
{
    public bool? SameBuild { get; init; }
}

public static class RunComparison
{
    public static RunComparisonResult Compare(IReadOnlyList<string> beforePaths, IReadOnlyList<string> afterPaths,
        string action, CancellationToken token = default)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(action);
        var before = ReadSide(beforePaths);
        var after = ReadSide(afterPaths);
        var all = before.Runs.Concat(after.Runs).Select(run => run.Recording).ToArray();
        var names = all.SelectMany(run => run.Plan.GetProperty("steps").EnumerateArray())
            .Select(step => step.GetProperty("name").GetString()!).Distinct(StringComparer.Ordinal).Order(StringComparer.Ordinal).ToArray();
        if (!names.Contains(action, StringComparer.Ordinal))
            throw new ArgumentException($"No recorded plan contains action '{action}'. Recorded actions: {string.Join(", ", names)}.");
        if (all.Select(run => run.RunId).Distinct().Count() != all.Length)
            throw new InvalidDataException("The same recorded run cannot be counted twice or appear on both sides.");
        var warnings = new List<string>();
        var reference = all[0];
        if (all.Any(run => !JsonElement.DeepEquals(run.Plan, reference.Plan)))
            warnings.Add("The recorded plans differ; starting state, actions, repetitions or checkpoint positions are not aligned.");
        if (all.Any(run => run.Mode != reference.Mode))
            warnings.Add("Baseline and profiled recordings cannot be treated as the same measurement setup.");
        if (all.Any(run => !string.Equals(System.IO.Path.GetFileName(run.Executable),
            System.IO.Path.GetFileName(reference.Executable), StringComparison.OrdinalIgnoreCase)))
            warnings.Add("The recorded executable names differ.");
        if (all.Any(run => run.WorkingDirectory is null))
            warnings.Add("The effective working directory was not recorded; relative-input equivalence is unverified.");
        else if (all.Select(run => run.WorkingDirectory!.TrimEnd('\\', '/'))
            .Distinct(StringComparer.OrdinalIgnoreCase).Skip(1).Any())
            warnings.Add("Recorded working directories differ; relative inputs may resolve to different workloads.");
        foreach (var field in new[] { "machine", "os", "architecture", "argumentsSha256", "providerConfigSha256" })
        {
            var values = all.Select(run => Property(run.Provenance, field)).ToArray();
            if (values.Any(value => value is null))
                warnings.Add($"The producer did not record {field} for every run; equivalence is unverified.");
            else if (values.Distinct(StringComparer.Ordinal).Skip(1).Any())
                warnings.Add($"Recorded {field} differs between runs.");
        }
        foreach (var (name, side) in new[] { ("Before", before), ("After", after) })
        {
            var included = side.Runs.Where(run => run.Recording.ExclusionReason is null && run.Successful > 0).ToArray();
            if (included.Length < 2)
                warnings.Add($"{name} has fewer than two complete recorded runs with this action; repeatability is unverified.");
            if (included.Length != side.Runs.Count)
                warnings.Add($"{name} contains incomplete runs or runs without the selected action; these are excluded from the run-median distribution.");
            foreach (var field in new[] { "executableSha256", "runtimeIdentity" })
            {
                var values = included.Select(run => field == "runtimeIdentity"
                    ? RuntimeIdentity(run.Recording)
                    : Property(run.Recording.Provenance, field)).ToArray();
                if (values.Any(value => string.IsNullOrWhiteSpace(value)))
                    warnings.Add($"{name} has unknown {field}; build consistency is unverified.");
                else if (values.Distinct(StringComparer.Ordinal).Skip(1).Any())
                    warnings.Add($"{name} contains different {field} values; these are not repeats of one build.");
            }
            var assemblies = included.Select(run => run.Recording.Provenance is { ValueKind: JsonValueKind.Object } provenance &&
                provenance.TryGetProperty("entryAssemblySha256", out var assembly) &&
                assembly.ValueKind is JsonValueKind.String or JsonValueKind.Null ? assembly.GetRawText() : null).ToArray();
            if (assemblies.Any(value => value is null))
                warnings.Add($"{name} did not record managed entry-assembly identity; build consistency is unverified.");
            else if (assemblies.Distinct(StringComparer.Ordinal).Skip(1).Any())
                warnings.Add($"{name} contains different entry-assembly identities; these are not repeats of one build.");
        }
        if (before.Runs.Count != after.Runs.Count) warnings.Add("Before and after contain different numbers of recorded runs.");
        token.ThrowIfCancellationRequested();
        var comparable = warnings.Count == 0;
        var oldBuild = before.Runs[0].Recording;
        var newBuild = after.Runs[0].Recording;
        bool? sameBuild = comparable ? Property(oldBuild.Provenance, "executableSha256") ==
            Property(newBuild.Provenance, "executableSha256") &&
            Property(oldBuild.Provenance, "entryAssemblySha256") == Property(newBuild.Provenance, "entryAssemblySha256") &&
            RuntimeIdentity(oldBuild) == RuntimeIdentity(newBuild) : null;
        return new(1, action, comparable, warnings, before, after,
            comparable ? after.RunMedians.Median - before.RunMedians.Median : null,
            "All timings come from scenario-runner action records, not user-entered measurements. Work time is the target's validated work interval, not protocol round-trip time or presentation. Runs remain separate; P95 uses nearest rank. Metadata matches do not establish statistical significance. Different before/after build identities are intentional; each side must be internally consistent." +
            (sameBuild == true ? " This is a same-build control: recorded app/runtime identities match across both sides, so the timing difference is not evidence of a code-change improvement." : ""))
            { SameBuild = sameBuild };

        RecordedRunSide ReadSide(IReadOnlyList<string> paths)
        {
            ArgumentNullException.ThrowIfNull(paths);
            if (paths.Count == 0) throw new ArgumentException("Supply at least one recording per side.");
            var summaries = new List<RecordedRunSummary>();
            foreach (var path in paths)
            {
                token.ThrowIfCancellationRequested();
                var run = ReadScenarioRun(path, token);
                var selected = run.Actions.Where(item => item.Name == action).ToArray();
                var values = selected.Where(item => item.Outcome == "completed")
                    .Select(item => item.WorkMilliseconds!.Value).Order().ToArray();
                summaries.Add(new(run, values.Length, selected.Length - values.Length, Distribution(values)));
            }
            return new(summaries, Distribution(summaries.Where(run => run.Recording.ExclusionReason is null)
                .Select(run => run.WorkMilliseconds.Median).Where(value => value.HasValue)
                .Select(value => value!.Value).Order().ToArray()));
        }
    }

    public static RecordedScenarioRun ReadScenarioRun(string path, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        using var file = File.OpenRead(path);
        if (file.Length > 512L * 1024 * 1024) throw new InvalidDataException("A scenario result exceeds the 512 MiB input limit.");
        using var reader = new StreamReader(file);
        JsonElement? start = null;
        JsonElement? summary = null;
        JsonElement? process = null;
        var actions = new List<RecordedActionTiming>();
        var terminalIds = new HashSet<long>();
        var attempts = new Dictionary<long, (int Repetition, int Iteration, int StepIndex, string Name, long SentQpc)>();
        var positions = new HashSet<(int, int, int)>();
        long planned = 0;
        var line = 0;
        try
        {
            while (reader.ReadLine() is { } text)
            {
                token.ThrowIfCancellationRequested();
                line++;
                if (string.IsNullOrWhiteSpace(text)) continue;
                if (text.Length > 1024 * 1024) throw new InvalidDataException("A scenario result line exceeds 1 MiB.");
                using var document = JsonDocument.Parse(text);
                var root = document.RootElement;
                var type = root.GetProperty("type").GetString();
                var data = root.GetProperty("data");
                if (summary is not null) throw new InvalidDataException("Records after the final summary are invalid.");
                if (start is null && type != "start") throw new InvalidDataException("Expected a scenario-runner start record.");
                if (type == "start")
                {
                    if (start is not null || data.GetProperty("schemaVersion").GetInt32() != 1 ||
                        data.GetProperty("runId").GetGuid() == Guid.Empty ||
                        data.GetProperty("mode").GetString() is not ("baseline" or "profiled") ||
                        string.IsNullOrWhiteSpace(data.GetProperty("executable").GetString()) ||
                        data.GetProperty("qpcFrequency").GetInt64() <= 0)
                        throw new InvalidDataException("Invalid scenario-runner identity, mode or clock.");
                    var plan = data.GetProperty("plan");
                    var repetitions = plan.GetProperty("repetitions").GetInt32();
                    var iterations = plan.GetProperty("iterations").GetInt32();
                    var steps = plan.GetProperty("steps").GetArrayLength();
                    if (plan.GetProperty("schemaVersion").GetInt32() != 1 ||
                        string.IsNullOrWhiteSpace(plan.GetProperty("name").GetString()) ||
                        string.IsNullOrWhiteSpace(plan.GetProperty("startingState").GetString()) ||
                        plan.GetProperty("inputMethod").GetString() != "cooperative" ||
                        repetitions <= 0 || iterations <= 0 || steps <= 0 ||
                        plan.GetProperty("steps").EnumerateArray().Any(step => string.IsNullOrWhiteSpace(step.GetProperty("name").GetString())) ||
                        plan.GetProperty("timeoutMilliseconds").GetInt32() is < 1 or > 600000 ||
                        plan.GetProperty("startupTimeoutMilliseconds").GetInt32() is < 1 or > 600000)
                        throw new InvalidDataException("The recording lacks a valid version-1 workload plan.");
                    planned = checked((long)repetitions * iterations * steps);
                    if (planned > 1_000_000) throw new InvalidDataException("The recorded plan exceeds the scenario action limit.");
                    var snapshots = plan.GetProperty("snapshotPositions").EnumerateArray().Select(value => value.GetInt32()).ToArray();
                    if (snapshots.Any(position => position < 0 || position > (long)iterations * steps) ||
                        !snapshots.SequenceEqual(snapshots.Distinct().Order()))
                        throw new InvalidDataException("Recorded checkpoint positions are not a valid ordered set.");
                    start = data.Clone();
                }
                else if (type == "process")
                {
                    if (process is not null) throw new InvalidDataException("A scenario run has more than one process.");
                    if (data.GetProperty("processId").GetUInt32() == 0 ||
                        data.GetProperty("creationTimeFileTime").GetInt64() <= 0)
                        throw new InvalidDataException("Invalid scenario process identity.");
                    process = data.Clone();
                }
                else if (type == "attempt" && data.GetProperty("kind").GetString() == "step")
                {
                    if (process is null) throw new InvalidDataException("A step attempt has no recorded process identity.");
                    var id = data.GetProperty("id").GetInt64();
                    var repetition = data.GetProperty("repetition").GetInt32();
                    var iteration = data.GetProperty("iteration").GetInt32();
                    var stepIndex = data.GetProperty("stepIndex").GetInt32();
                    var sent = data.GetProperty("sentQpc").GetInt64();
                    var plan = start!.Value.GetProperty("plan");
                    if (id <= 0 || attempts.ContainsKey(id) || !positions.Add((repetition, iteration, stepIndex)) ||
                        repetition <= 0 || repetition > plan.GetProperty("repetitions").GetInt32() ||
                        iteration <= 0 || iteration > plan.GetProperty("iterations").GetInt32() ||
                        stepIndex <= 0 || stepIndex > plan.GetProperty("steps").GetArrayLength() || sent < 0 ||
                        !JsonElement.DeepEquals(data.GetProperty("step"), plan.GetProperty("steps")[stepIndex - 1]))
                        throw new InvalidDataException("A step attempt has inconsistent identity or workload positions.");
                    attempts.Add(id, (repetition, iteration, stepIndex, data.GetProperty("step").GetProperty("name").GetString()!, sent));
                }
                else if (type == "action")
                {
                    if (process is null) throw new InvalidDataException("An action has no recorded process identity.");
                    var id = data.GetProperty("id").GetInt64();
                    var repetition = data.GetProperty("repetition").GetInt32();
                    var iteration = data.GetProperty("iteration").GetInt32();
                    var stepIndex = data.GetProperty("stepIndex").GetInt32();
                    var plan = start!.Value.GetProperty("plan");
                    if (id <= 0 || !terminalIds.Add(id) || !attempts.TryGetValue(id, out var attempt) ||
                        attempt.Repetition != repetition || attempt.Iteration != iteration || attempt.StepIndex != stepIndex ||
                        repetition <= 0 || repetition > plan.GetProperty("repetitions").GetInt32() ||
                        iteration <= 0 || iteration > plan.GetProperty("iterations").GetInt32() ||
                        stepIndex <= 0 || stepIndex > plan.GetProperty("steps").GetArrayLength() ||
                        !JsonElement.DeepEquals(data.GetProperty("step"), plan.GetProperty("steps")[stepIndex - 1]) ||
                        !JsonElement.DeepEquals(data.GetProperty("process"), process.Value))
                        throw new InvalidDataException("An action has duplicate or inconsistent identity/plan positions.");
                    var outcome = data.GetProperty("outcome").GetString();
                    if (outcome is not ("completed" or "failed" or "timedOut" or "canceled"))
                        throw new InvalidDataException("An action has no recognized terminal outcome.");
                    var frequency = start.Value.GetProperty("qpcFrequency").GetInt64();
                    var sent = data.GetProperty("sentQpc").GetInt64();
                    var received = data.GetProperty("receivedQpc").GetInt64();
                    if (sent != attempt.SentQpc || received < sent || data.GetProperty("qpcFrequency").GetInt64() != frequency ||
                        data.GetProperty("roundTripQpc").GetInt64() != received - sent)
                        throw new InvalidDataException("An action has inconsistent request/reply timing.");
                    decimal? work = null;
                    if (outcome == "completed")
                    {
                        var reply = data.GetProperty("reply");
                        var from = reply.GetProperty("workStartQpc").GetInt64();
                        var to = reply.GetProperty("workEndQpc").GetInt64();
                        if (reply.GetProperty("version").GetInt32() != 1 ||
                            reply.GetProperty("runId").GetGuid() != start.Value.GetProperty("runId").GetGuid() ||
                            reply.GetProperty("id").GetInt64() != id || reply.GetProperty("kind").GetString() != "step" ||
                            reply.GetProperty("status").GetString() != "completed" ||
                            reply.GetProperty("processId").GetUInt32() != process.Value.GetProperty("processId").GetUInt32() ||
                            reply.GetProperty("creationTimeFileTime").GetInt64() != process.Value.GetProperty("creationTimeFileTime").GetInt64() ||
                            reply.GetProperty("qpcFrequency").GetInt64() != frequency || from < sent || to < from || to > received)
                            throw new InvalidDataException("A completed action has inconsistent target work evidence.");
                        work = ((decimal)to - from) * 1000 / frequency;
                    }
                    actions.Add(new(id, repetition, iteration, stepIndex, data.GetProperty("step").GetProperty("name").GetString()!,
                        outcome, work, ((decimal)received - sent) * 1000 / frequency));
                }
                else if (type == "summary")
                {
                    if (data.GetProperty("runId").GetGuid() != start!.Value.GetProperty("runId").GetGuid())
                        throw new InvalidDataException("The summary belongs to a different run.");
                    summary = data.Clone();
                }
                else if (type is not ("attempt" or "progress" or "setup" or "checkpoint" or "finish"))
                    throw new InvalidDataException("This is not a recognized scenario-runner result.");
            }
            if (start is null) throw new InvalidDataException("The file contains no scenario-runner start record.");
            foreach (var (id, attempt) in attempts.Where(pair => !terminalIds.Contains(pair.Key)))
                actions.Add(new(id, attempt.Repetition, attempt.Iteration, attempt.StepIndex, attempt.Name, "incomplete", null, null));
            var completed = actions.LongCount(item => item.Outcome == "completed");
            string? exclusion = summary is null ? "The producer did not finish writing a summary." :
                summary.Value.GetProperty("state").GetString() != "completed" ||
                summary.Value.GetProperty("exitCode").GetInt32() != 0
                    ? $"The recorded run did not complete successfully: {Property(summary, "error") ?? "see its terminal outcomes"}."
                    : null;
            if (exclusion is null && (summary!.Value.GetProperty("planned").GetInt64() != planned ||
                process is null || !JsonElement.DeepEquals(summary.Value.GetProperty("process"), process.Value) ||
                summary.Value.GetProperty("attempted").GetInt64() != attempts.Count ||
                summary.Value.GetProperty("completed").GetInt64() != completed || completed != planned ||
                summary.Value.GetProperty("unattempted").GetInt64() != 0 ||
                summary.Value.GetProperty("failed").GetInt64() != 0 ||
                summary.Value.GetProperty("timedOut").GetInt64() != 0 ||
                summary.Value.GetProperty("canceled").GetInt64() != 0 ||
                summary.Value.GetProperty("baseline").GetBoolean() != (start.Value.GetProperty("mode").GetString() == "baseline") ||
                summary.Value.GetProperty("cleanupErrors").GetArrayLength() != 0))
                throw new InvalidDataException("A successful summary disagrees with its recorded action outcomes.");
            if (exclusion is null && start.Value.GetProperty("mode").GetString() == "profiled")
            {
                var capture = summary!.Value;
                if (!capture.TryGetProperty("recording", out var recording) || recording.ValueKind != JsonValueKind.Object ||
                    !capture.TryGetProperty("etw", out var etw) || etw.ValueKind != JsonValueKind.Object ||
                    recording.GetProperty("storedEvents").GetInt64() <= 0 ||
                    recording.GetProperty("completeFromSeconds").ValueKind != JsonValueKind.Null ||
                    etw.GetProperty("lostEvents").GetInt64() != 0 || etw.GetProperty("droppedEvents").GetInt64() != 0)
                    exclusion = "The profiled result lacks complete, loss-free recording evidence.";
            }
            var first = start.Value;
            string? workingDirectory = null;
            if (first.TryGetProperty("workingDirectory", out var capturedDirectory))
            {
                var directory = capturedDirectory.ValueKind == JsonValueKind.Null ? null : capturedDirectory.GetString();
                workingDirectory = string.IsNullOrWhiteSpace(directory)
                    ? System.IO.Path.GetDirectoryName(first.GetProperty("executable").GetString()) : directory;
                if (string.IsNullOrWhiteSpace(workingDirectory) || !System.IO.Path.IsPathFullyQualified(workingDirectory))
                    workingDirectory = null;
            }
            return new(System.IO.Path.GetFullPath(path), first.GetProperty("runId").GetGuid(), first.GetProperty("mode").GetString()!,
                first.GetProperty("executable").GetString()!, first.GetProperty("plan").Clone(),
                first.TryGetProperty("provenance", out var provenance) && provenance.ValueKind == JsonValueKind.Object
                    ? provenance.Clone() : null,
                summary?.GetProperty("state").GetString() ?? "unfinished", planned, attempts.Count, completed, exclusion, actions)
                { Summary = summary, WorkingDirectory = workingDirectory };
        }
        catch (Exception error) when (error is JsonException or KeyNotFoundException or InvalidOperationException or
            FormatException or OverflowException)
        {
            throw new InvalidDataException($"Invalid scenario results in '{path}' near line {line}: {error.Message}", error);
        }
    }

    private static string? Property(JsonElement? element, string name) =>
        element is { ValueKind: JsonValueKind.Object } value && value.TryGetProperty(name, out var property) &&
        property.ValueKind == JsonValueKind.String ? property.GetString() : null;

    private static string? RuntimeIdentity(RecordedScenarioRun run) =>
        Property(run.Summary, "runtimeIdentity") ?? Property(run.Provenance, "runtimeIdentity");

    private static MeasurementDistribution Distribution(IReadOnlyList<decimal> values)
    {
        if (values.Count == 0) return new(null, null, null, null);
        var middle = values.Count / 2;
        var median = values.Count % 2 == 1 ? values[middle] : values[middle - 1] + (values[middle] - values[middle - 1]) / 2;
        var p95 = (int)(((long)values.Count * 95 + 99) / 100) - 1;
        return new(values[0], median, values[p95], values[^1]);
    }
}
