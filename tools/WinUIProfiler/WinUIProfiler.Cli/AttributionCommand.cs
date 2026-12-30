// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using System.Text.Json.Serialization;
using WinUIProfiler.Engine.Processing;

namespace WinUIProfiler.Cli;

internal static class AttributionCommand
{
    internal const string Usage = """
        attribution <session.sqlite> (--tick <id> | --region <id>) [--scheduling] [--top <count>] [--group-unnamed] [--json]
        Explains where a slow tick's or region's elapsed time went on its UI thread:
          - Sampled CPU: the UI thread's CPU samples in the interval, the time they stand for, the time it wasn't observed
            running, and the functions with the most samples in it, as the one that ran (self) and anywhere on the stack
            (total). A total function that ran around the whole interval, such as Main or the message loop, is marked.
          - Runtime phases: the runtime's Start/Stop tasks on the UI thread (Measure, ApplyTemplate, ParseXaml, ...) and
            PerfXamlEvent operations, each with its exclusive time (innermost open), its CPU samples and its inclusive time.
            The exclusive times and the time outside every phase add up to the elapsed time. Wait phases are those in which
            the runtime says the UI thread waits (UIThreadWaitGPUWork, BlockOnGPU, ...).
          - --scheduling: CPU Precise from the original ETL of an imported trace: running, ready and waiting time, overall and
            per phase, and the longest waits by reason and by what ended them. Live recordings don't keep an ETL.
        IDs come from 'frames' (tick IDs) and 'frames --list' or 'interesting' (region IDs). --top is how many phases,
        functions and waits are listed (default 10; --json lists every phase). --group-unnamed counts each module's
        functions without a name as one, Module!?.
        """;

    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        WriteIndented = true,
        Converters = { new JsonStringEnumConverter() }
    };

    internal static int Run(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        if (args is ["attribution", "--help"])
        {
            output.WriteLine(Usage);
            return 0;
        }

        string path;
        AttributionScope scope;
        long id;
        bool scheduling, groupUnnamed, json;
        int top;
        try
        {
            var options = CommandArguments.Parse(args.Skip(1), ["--tick", "--region", "--top"], ["--scheduling", "--group-unnamed", "--json"]);
            options.RequirePositionals(1);
            path = options.Positionals[0];
            if (!path.EndsWith(".sqlite", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("attribution reads a session file (.sqlite). Read a trace into one with 'record' first.");
            if (options.Has("--tick") == options.Has("--region"))
                throw new ArgumentException("Select one interval: --tick <id> or --region <id>.");
            scope = options.Has("--tick") ? AttributionScope.Tick : AttributionScope.Region;
            var option = scope == AttributionScope.Tick ? "--tick" : "--region";
            id = long.TryParse(options.Get(option), NumberStyles.None, CultureInfo.InvariantCulture, out var parsed) && parsed > 0
                ? parsed : throw new ArgumentException($"{option} must be a positive ID.");
            top = options.Integer("--top", IntervalAttribution.DefaultTop, min: 1, max: 1000);
            scheduling = options.Has("--scheduling");
            groupUnnamed = options.Has("--group-unnamed");
            json = options.Has("--json");
        }
        catch (ArgumentException failure)
        {
            error.WriteLine(failure.Message);
            error.WriteLine(Usage);
            return 2;
        }

        try
        {
            var result = IntervalAttribution.Analyze(path, scope, id, scheduling, top, token, groupUnnamed);
            if (json) output.WriteLine(JsonSerializer.Serialize(result, JsonOptions));
            else Write(result, top, scheduling, output);
            return 0;
        }
        catch (OperationCanceledException)
        {
            error.WriteLine("Cancelled.");
            return 4;
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or InvalidDataException or
            Microsoft.Data.Sqlite.SqliteException or InvalidOperationException)
        {
            error.WriteLine($"Could not attribute {scope.ToString().ToLowerInvariant()} {id} in '{path}': {failure.Message}");
            return 3;
        }
    }

    internal static void Write(IntervalAttributionResult result, int top, bool scheduling, TextWriter output)
    {
        output.WriteLine($"{result.Scope} {result.Id}{(result.Trigger is { } trigger ? $" ({trigger})" : "")} on UI thread " +
            $"{result.ThreadId}: {Ms(result.StartMilliseconds)}..{Ms(result.EndMilliseconds)} ms, elapsed {Ms(result.ElapsedMilliseconds)} ms");

        var cpu = result.Cpu;
        output.WriteLine(cpu.OnCpuMilliseconds is { } onCpu
            ? $"Sampled CPU ({cpu.Availability}): {cpu.Samples} samples = {Ms(onCpu)} ms on CPU " +
                $"({Percent(onCpu, result.ElapsedMilliseconds)}); {Ms(cpu.NotObservedRunningMilliseconds!.Value)} ms not observed running."
            : cpu.Samples is { } count ? $"Sampled CPU ({cpu.Availability}): {count} samples."
            : $"Sampled CPU ({cpu.Availability}): unknown.");
        if (cpu.Note is { } cpuNote) output.WriteLine($"  {cpuNote}");

        output.WriteLine($"Runtime phases ({result.Phases.Count}; exclusive time is the time each was innermost):");
        foreach (var phase in result.Phases.Take(top))
        {
            output.WriteLine($"  {phase.Name} [{phase.Provider}{(phase.Kind == RuntimePhaseKind.Wait ? ", wait" : "")}]: " +
                $"exclusive {Ms(phase.ExclusiveMilliseconds)} ms ({Percent(phase.ExclusiveMilliseconds, result.ElapsedMilliseconds)})" +
                $"{Cpu(phase.Samples, phase.SampledCpuMilliseconds)}{Scheduled(phase.Scheduling)}, " +
                $"inclusive {Ms(phase.InclusiveMilliseconds)} ms, {phase.Occurrences}x" +
                (phase.Clipped > 0 ? $" ({phase.Clipped} cut at the interval's boundaries)" : "") +
                (phase.Unpaired > 0 ? $", {phase.Unpaired} without a recorded start or stop" : ""));
        }

        if (result.Phases.Count > top)
        {
            var rest = result.Phases.Skip(top).ToList();
            output.WriteLine($"  ... {rest.Count} more phases: exclusive {Ms(rest.Sum(phase => phase.ExclusiveMilliseconds))} ms " +
                "(--json lists them all)");
        }

        var unphased = result.Unphased;
        output.WriteLine($"  Outside every phase: {Ms(unphased.Milliseconds)} ms " +
            $"({Percent(unphased.Milliseconds, result.ElapsedMilliseconds)}){Cpu(unphased.Samples, unphased.SampledCpuMilliseconds)}" +
            Scheduled(unphased.Scheduling));
        output.WriteLine($"Runtime-reported waits: {Ms(result.RuntimeWaitMilliseconds)} ms");

        foreach (var (title, frames) in new[] { ("self", cpu.Exclusive), ("total", cpu.Inclusive) })
        {
            if (frames.Count == 0) continue;
            output.WriteLine($"Functions with the most samples in this interval ({title}):");
            foreach (var frame in frames)
                output.WriteLine($"  {frame.Samples,6} {(frame.Ms is { } ms ? $"{Ms(ms),10} ms" : "")}  {frame.Frame ?? frame.Module + "!?"}" +
                    (frame.Enclosing == true ? "  (ran around the interval)" : ""));
        }

        if (result.Scheduling is { } precise)
        {
            output.WriteLine(precise.Time is { } time
                ? $"Scheduling (CPU Precise, {precise.Availability}): running {Ms(time.RunningMilliseconds)} ms, ready " +
                    $"{Ms(time.ReadyMilliseconds)} ms, waiting {Ms(time.WaitingMilliseconds)} ms, unknown {Ms(time.UnknownMilliseconds)} ms."
                : $"Scheduling (CPU Precise, {precise.Availability}).");
            if (precise.Note is { } preciseNote) output.WriteLine($"  {preciseNote}");
            foreach (var wait in precise.Waits)
                output.WriteLine($"  Waiting {Ms(wait.Milliseconds)} ms ({wait.Count}x): {wait.Reason ?? "unknown reason"}, readied by " +
                    (wait.ReadyingByInterrupt == true ? "a timer or device"
                        : wait.ReadyingThreadId is { } thread
                            ? $"PID {wait.ReadyingProcessId?.ToString(CultureInfo.InvariantCulture) ?? "?"} TID {thread}" +
                                (wait.ReadyingProcessName is { } process ? $" ({process})" : "")
                            : "an unknown thread"));
        }

        output.WriteLine("Notes:");
        foreach (var note in result.Notes) output.WriteLine($"  {note}");
        if (!scheduling && result.SchedulingIntervalId is not null)
            output.WriteLine("  Add --scheduling to read running, ready and waiting time with wait reasons from the original ETL.");
        foreach (var warning in result.CaptureWarnings) output.WriteLine($"Warning: {warning}");
    }

    private static string Cpu(long? samples, double? milliseconds) => samples is not { } count ? ""
        : milliseconds is { } ms ? $", sampled CPU {Ms(ms)} ms ({count} sample{(count == 1 ? "" : "s")})"
        : $", {count} CPU sample{(count == 1 ? "" : "s")}";

    private static string Scheduled(ScheduledTime? time) => time is null ? ""
        : $", running {Ms(time.RunningMilliseconds)}/ready {Ms(time.ReadyMilliseconds)}/waiting {Ms(time.WaitingMilliseconds)}" +
            $"/unknown {Ms(time.UnknownMilliseconds)} ms";

    private static string Ms(double value) => value.ToString("F3", CultureInfo.InvariantCulture);

    private static string Percent(double value, double total) =>
        Math.Round(total > 0 ? value / total * 100 : 0, MidpointRounding.AwayFromZero).ToString("0", CultureInfo.InvariantCulture) + "%";
}
