// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using System.Text.Json.Serialization;
using WinUIProfiler.Engine.Processing;

namespace WinUIProfiler.Cli;

internal static class CompareRunsCommand
{
    private const string Usage = """
        compare-runs <session.sqlite> --list [--json]
        compare-runs <before.sqlite> <after.sqlite> --before-region ID[,ID...] --after-region ID[,ID...] [--json]
        compare-runs --before <one.sqlite> --before-region ID[,ID...] --before <two.sqlite> --before-region ID[,ID...]
                     --after <three.sqlite> --after-region ID[,ID...] [--json]
        Use --before-tick and --after-tick instead to compare ticks, not regions.
        For repeated captures, each --before/--after adds one file; give its selector before adding the next file on that side.
        IDs are local to each SQLite recording. --list shows the profiler's existing regions and ticks.
        No automatic action matching or verification of equivalent recording conditions is performed.
        """;

    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true,
        Converters = { new JsonStringEnumConverter() }
    };

    internal static int Run(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        try
        {
            token.ThrowIfCancellationRequested();
            if (args is ["compare-runs", "--help"])
            {
                output.WriteLine(Usage);
                return 0;
            }
            if (args.Contains("--list", StringComparer.Ordinal))
            {
                var options = CommandArguments.Parse(args.Skip(1), [], ["--list", "--json"]);
                options.RequirePositionals(1);
                var catalog = RunComparison.List(options.Positionals[0], token);
                if (options.Has("--json")) WriteJson(catalog);
                else
                {
                    output.WriteLine($"Session: {catalog.Path} ({catalog.SessionId})");
                    foreach (var warning in catalog.Warnings) output.WriteLine($"Warning: {warning}");
                    output.WriteLine($"Regions ({catalog.Regions.Count}; reconstructed from retained events, validated when selected):");
                    foreach (var region in catalog.Regions)
                        output.WriteLine($"  region {region.RegionId}, thread {region.ThreadId}, trigger={region.Trigger}: " +
                            $"{Number(region.StartMilliseconds)}..{Number(region.StopMilliseconds)} ms, " +
                            $"elapsed={Number(region.DurationMilliseconds)} ms, Seq={region.StartSeq}..{region.StopSeq}");
                    output.WriteLine($"Ticks ({catalog.Ticks.Count}; missing endpoints are unknown, not zero):");
                    foreach (var tick in catalog.Ticks)
                        output.WriteLine($"  tick {tick.FrameId}, thread {tick.ThreadId}, frame {tick.FrameNumber}: " +
                            $"{Number(tick.StartMilliseconds)}..{Number(tick.EndMilliseconds)} ms, " +
                            $"elapsed={Number(tick.TickMilliseconds)} ms, recorded events={tick.Events}");
                }
                return 0;
            }

            var (before, after, json) = Parse(args.Skip(1).ToArray());
            var result = RunComparison.Compare(before, after, token);
            if (json) WriteJson(result);
            else
            {
                output.WriteLine($"Selected scope: {result.Scope}");
                foreach (var warning in result.Warnings) output.WriteLine($"Warning: {warning}");
                foreach (var (name, side) in new[] { ("Before", result.Before), ("After", result.After) })
                {
                    output.WriteLine($"{name}:");
                    foreach (var run in side.Runs)
                    {
                        output.WriteLine($"  {run.Path} (session {run.SessionId}):");
                        output.WriteLine($"    Capture: {run.Session.Source}/{run.Session.Coverage}; ended={run.Session.EndReason}; " +
                            $"limit={run.Session.LimitBytes} bytes; complete-from-seq={run.Session.CompleteFromSeq?.ToString(CultureInfo.InvariantCulture) ?? "untrimmed"}");
                        foreach (var warning in run.Warnings) output.WriteLine($"    Warning: {warning}");
                        foreach (var item in run.Observations)
                            output.WriteLine($"    {result.Scope} {item.Id}, thread {item.Tick?.ThreadId ?? item.Region!.ThreadId}" +
                                $"{(item.Region is { } row ? $", trigger={row.Trigger}" : "")}: " +
                                $"elapsed={Number(item.ElapsedMilliseconds)} ms, recorded events={item.Events.Total} " +
                                $"(Xaml={item.Events.Xaml}, Composition={item.Events.Composition}, Other={item.Events.Other})");
                        output.WriteLine($"    Elapsed ms: {Summary(run.ElapsedMilliseconds)}");
                        output.WriteLine($"    Recorded events: {Summary(run.RecordedEvents)}");
                    }
                    output.WriteLine($"  Run-median elapsed ms: {Summary(side.ElapsedRunMedians)}");
                    output.WriteLine($"  Run-median recorded events: {Summary(side.EventCountRunMedians)}");
                }
                output.WriteLine($"Observed median change (after - before): {Number(result.MedianChangeMilliseconds)} ms; " +
                    $"{Number(result.MedianChangeRecordedEvents)} recorded events.");
                output.WriteLine(result.Note);
            }
            return 0;

            void WriteJson<T>(T value) => output.WriteLine(JsonSerializer.Serialize(value, JsonOptions));
        }
        catch (OperationCanceledException) { error.WriteLine("Canceled."); return 4; }
        catch (ArgumentException failure) { error.WriteLine(failure.Message); error.WriteLine(Usage); return 2; }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or InvalidDataException or
            Microsoft.Data.Sqlite.SqliteException or InvalidOperationException)
        {
            error.WriteLine($"Could not compare saved recordings: {failure.Message}");
            return 3;
        }
    }

    private static (IReadOnlyList<RecordingSelection> Before, IReadOnlyList<RecordingSelection> After, bool Json) Parse(string[] args)
    {
        var before = new List<RecordingSelection>();
        var after = new List<RecordingSelection>();
        var json = false;
        var positional = args.Length > 0 && !args[0].StartsWith("--", StringComparison.Ordinal);
        var index = 0;
        if (positional)
        {
            if (args.Length < 2 || args[1].StartsWith("--", StringComparison.Ordinal))
                throw new ArgumentException("Supply both before and after SQLite paths.");
            before.Add(new(args[0], ComparisonScope.Region, []));
            after.Add(new(args[1], ComparisonScope.Region, []));
            index = 2;
        }
        for (; index < args.Length; index++)
        {
            var option = args[index];
            if (option == "--json")
            {
                if (json) throw new ArgumentException("--json was specified more than once.");
                json = true;
                continue;
            }
            var side = option switch
            {
                "--before" or "--before-region" or "--before-tick" => before,
                "--after" or "--after-region" or "--after-tick" => after,
                _ => throw new ArgumentException($"Unknown option {option}.")
            };
            if (++index == args.Length || args[index].StartsWith("--", StringComparison.Ordinal) || string.IsNullOrWhiteSpace(args[index]))
                throw new ArgumentException($"Missing value for {option}.");
            var value = args[index];
            if (option is "--before" or "--after")
            {
                if (positional) throw new ArgumentException("Do not mix positional paths with --before or --after.");
                if (side.Count > 0 && side[^1].Ids.Count == 0)
                    throw new ArgumentException($"Select IDs for '{side[^1].Path}' before adding another recording on that side.");
                side.Add(new(value, ComparisonScope.Region, []));
            }
            else
            {
                if (side.Count == 0 || side[^1].Ids.Count != 0)
                    throw new ArgumentException($"{option} requires one preceding file on its side without a selector.");
                var ids = value.Split(',').Select(text => long.TryParse(text, NumberStyles.None,
                    CultureInfo.InvariantCulture, out var id) && id > 0 ? id
                    : throw new ArgumentException($"{option} requires comma-separated positive decimal IDs.")).ToArray();
                side[^1] = side[^1] with { Scope = option.EndsWith("-tick", StringComparison.Ordinal)
                    ? ComparisonScope.Tick : ComparisonScope.Region, Ids = ids };
            }
        }
        return (before, after, json);
    }

    private static string Number(double? value) => value?.ToString("R", CultureInfo.InvariantCulture) ?? "unknown";
    private static string Summary(MeasurementDistribution value) =>
        $"count={value.Count}, median={Number(value.Median)}, p95={Number(value.P95)}, range={Number(value.Minimum)}..{Number(value.Maximum)}";
}
