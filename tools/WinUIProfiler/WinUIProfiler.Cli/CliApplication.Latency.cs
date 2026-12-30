// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Latency;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Symbols;

namespace WinUIProfiler.Cli;

internal static partial class CliApplication
{
    // A CPA dependency level contains both a node object and its children array.
    private static readonly JsonSerializerOptions LatencyJsonOptions = new(JsonOptions) { MaxDepth = 264 };

    internal static string SerializeLatencyResult(LatencyResult result) =>
        JsonSerializer.Serialize(result, LatencyJsonOptions);

    internal static string Describe(LatencySegment segment) =>
        $"{segment.StartMilliseconds:F3}-{segment.EndMilliseconds:F3} ms | {segment.State} | {segment.WaitReason} | " +
        (segment.ReadyingByInterrupt == true ? "readied by a timer or device"
            : $"readying PID {segment.ReadyingProcessId} TID {segment.ReadyingThreadId}" +
                (segment.ReadyingProcessName is { } process ? $" ({process})" : ""));

    private const string LatencyUsage = """
        WinUIProfiler.Cli latency <trace.etl | session.sqlite> [--pid <pid>]
                                 [--interval <id> | --thread <tid> --from-ms <ms> --to-ms <ms>]
                                 [--markers <file>] [--symbol-path <path>] [--json]
        Without --interval, lists the existing frames and scenarios, including their UI threads.
        Use an ID from that list to analyze CPU Precise and, in internal builds, CPA.
        --thread, --from-ms and --to-ms analyze a part of the recording instead, in milliseconds from its start,
        for what is in no frame or scenario, such as a click handler.
        ETLs require --pid. Session files must have been imported from the original ETL.
        Times in analysis results are relative to the selected interval.
        """;

    private static async Task<int> LatencyCommandAsync(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        CommandArguments options;
        string input;
        string? symbolPath;
        int? processId;
        (int Thread, double From, double To)? range = null;
        try
        {
            if (args is ["latency", "--help"])
            {
                output.WriteLine(LatencyUsage);
                return 0;
            }
            options = CommandArguments.Parse(args.Skip(1),
                ["--pid", "--interval", "--thread", "--from-ms", "--to-ms", "--markers", "--symbol-path"], ["--json"]);
            options.RequirePositionals(1);
            if (options.Has("--thread") || options.Has("--from-ms") || options.Has("--to-ms"))
            {
                if (options.Has("--interval")) throw new ArgumentException("--interval already selects a thread and a time.");
                range = options.TimeRange() is { FromMilliseconds: { } from, ToMilliseconds: { } to } && options.Has("--thread")
                    ? (options.Integer("--thread", 0, min: 1), from, to)
                    : throw new ArgumentException("A part of the recording needs --thread, --from-ms and --to-ms.");
            }
            input = Path.GetFullPath(options.Positionals[0]);
            var etl = input.EndsWith(".etl", StringComparison.OrdinalIgnoreCase);
            if (!etl && !input.EndsWith(".sqlite", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("latency requires an ETL or imported SQLite session.");
            if (etl != options.Has("--pid"))
                throw new ArgumentException("An ETL requires --pid; a session file already identifies its process.");
            if (!etl && options.Has("--markers"))
                throw new ArgumentException("--markers applies only when importing an ETL.");
            processId = etl ? options.Integer("--pid", 0, min: 1) : null;
            symbolPath = options.Get("--symbol-path");
            if (symbolPath is not null) _ = SymbolPaths.Normalize(symbolPath);
        }
        catch (ArgumentException exception)
        {
            error.WriteLine(exception.Message);
            error.WriteLine(LatencyUsage);
            return 2;
        }
        string? temporaryDirectory = null;
        try
        {
            token.ThrowIfCancellationRequested();
            var sessionPath = input;
            if (processId is { } pid)
            {
                var markers = LoadMarkers(options.Get("--markers"), error);
                temporaryDirectory = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-Latency-{Guid.NewGuid():N}");
                await using var replay = TraceReplay.Start(input, pid, null, temporaryDirectory, markers: markers.Providers);
                sessionPath = replay.Recording.Path;
                await replay.Completion.WaitAsync(token);
                if (replay.State != TraceReplayState.Finished)
                    throw new InvalidDataException("The ETL import did not finish.", replay.Failure);
            }
            var catalog = range is { } part
                ? SessionFile.ReadLatencyRange(sessionPath, part.Thread, part.From, part.To)
                : SessionFile.ReadLatencyIntervals(sessionPath);
            if ((range is null ? options.Get("--interval") : catalog.Intervals[0].Id) is not { } intervalId)
            {
                if (options.Has("--json")) WriteJson(catalog, output);
                else
                {
                    output.WriteLine($"PID {catalog.ProcessId}: {catalog.ProcessName ?? "unknown"}");
                    foreach (var interval in catalog.Intervals)
                        output.WriteLine($"{interval.Id} | {interval.Name} | UI thread {interval.ThreadId} | " +
                            $"{interval.DurationMilliseconds:F3} ms | {interval.UnavailableReason ?? "available"}");
                    if (catalog.UnavailableReason is { } note) error.WriteLine(note);
                    if (catalog.Intervals.Count == 0) error.WriteLine("The trace has no recorded WinUI frame/scenario intervals.");
                }
                return catalog.UnavailableReason is null && catalog.Intervals.Count > 0 ? 0 : 3;
            }
            var result = LatencyAnalysis.Analyze(catalog, intervalId, symbolPath, token);
            if (options.Has("--json")) output.WriteLine(SerializeLatencyResult(result));
            else
            {
                output.WriteLine($"{result.Interval.Name} | {(range is null ? "UI thread" : "thread")} {result.Interval.ThreadId} | " +
                    $"{result.Interval.DurationMilliseconds:F3} ms");
                var cpu = result.CpuPrecise;
                output.WriteLine($"CPU Precise: {cpu.Availability}; running {cpu.RunningMilliseconds:F3} ms; " +
                    $"ready {cpu.ReadyMilliseconds:F3} ms; waiting {cpu.WaitingMilliseconds:F3} ms; unknown {cpu.UnknownMilliseconds:F3} ms.");
                if (cpu.Note is { } note) output.WriteLine(note);
                foreach (var segment in cpu.Segments) output.WriteLine($"  {Describe(segment)}");
                output.WriteLine($"CPA: {result.CriticalPath.Availability}. {result.CriticalPath.Note}");
                foreach (var node in result.CriticalPath.Nodes) WriteNode(node, 0);
            }
            if (result.CpuPrecise.Availability != LatencyAvailability.Unavailable) return 0;
            if (options.Has("--json")) error.WriteLine(result.CpuPrecise.Note);
            return 3;

            void WriteNode(CriticalPathNode node, int depth)
            {
                output.WriteLine($"{new string(' ', depth * 2)}{node.Kind}: {node.Description} | " +
                    $"{node.StartMilliseconds:F3}-{node.EndMilliseconds:F3} ms | PID {node.ProcessId} TID {node.ThreadId}");
                foreach (var frame in node.Stack) output.WriteLine($"{new string(' ', depth * 2 + 2)}{frame}");
                foreach (var child in node.Children) WriteNode(child, depth + 1);
            }
        }
        catch (OperationCanceledException)
        {
            error.WriteLine("Cancelled.");
            return 4;
        }
        catch (Exception exception) when (exception is not OutOfMemoryException)
        {
            error.WriteLine($"Could not analyze latency in '{input}': {exception.Message}");
            return 3;
        }
        finally
        {
            if (temporaryDirectory is not null && Directory.Exists(temporaryDirectory))
            {
                // Start can leave a closed partial recording before returning its path.
                foreach (var recording in Directory.EnumerateFiles(temporaryDirectory, "*.sqlite"))
                    foreach (var database in new[] { recording, SessionFile.CpuDatabasePath(recording) })
                        foreach (var file in new[] { database, database + "-wal", database + "-shm", database + "-journal" })
                            File.Delete(file);
                Directory.Delete(temporaryDirectory);
            }
        }
    }
}
