// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static partial class CliApplication
{
    private static int Animations(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        if (args is [_, "--help"])
        {
            output.WriteLine(Usage);
            return 0;
        }

        CommandArguments options;
        string path;
        ulong? storyboard;
        try
        {
            options = CommandArguments.Parse(args.Skip(1), ["--storyboard"], ["--json"]);
            options.RequirePositionals(1);
            path = Path.GetFullPath(options.Positionals[0]);
            if (!path.EndsWith(".sqlite", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("animations reads a session file (.sqlite); use 'record' to import an ETL.");
            // Animation IDs are unsigned 64-bit values.
            storyboard = options.Get("--storyboard") is not { } text ? null
                : ulong.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var id) && id > 0
                    ? id : throw new ArgumentException("--storyboard must be a positive integer.");
        }
        catch (ArgumentException exception)
        {
            error.WriteLine(exception.Message);
            error.WriteLine(Usage);
            return 2;
        }

        try
        {
            // One snapshot, so a live recording's later commits can't make the report, timelines and records disagree.
            var snapshot = SessionFile.ReadAnimationSnapshot(path, storyboard, activeTimelines: storyboard is null,
                cancellationToken: token);
            var report = snapshot.Report;
            if (storyboard is { } id)
            {
                var timelines = snapshot.Timelines[id];
                var records = snapshot.Records;
                if (records.Count == 0) throw new InvalidDataException($"No bookkeeping record names storyboard {id}.");
                var state = report.Active.FirstOrDefault(row => row.StoryboardId == id);
                if (options.Has("--json"))
                {
                    WriteJson(new { Storyboard = state, Timelines = timelines, Records = records }, output);
                    return 0;
                }

                output.WriteLine(state is null ? $"Storyboard {id} is not active at the end of the recording." : Describe(state));
                WriteTimelines(timelines, output, "");
                output.WriteLine("Ms\tSource\tOperation\tState\tName");
                foreach (var record in records)
                {
                    output.WriteLine(string.Join('\t', Number(record.Milliseconds), record.Source, record.Operation,
                        record.State, record.Name));
                }
                return 0;
            }

            if (options.Has("--json"))
            {
                WriteJson(report, output);
                return 0;
            }

            if (report.TemporaryViews)
            {
                output.WriteLine("The file has no animation views, or earlier versions of them, so this read created the current ones as TEMP views.");
            }
            if (report.Storyboards == 0 && report.Timelines == 0)
            {
                output.WriteLine("No StoryboardActivity or AnimationActivity records: the runtime doesn't write them, or the " +
                    "Microsoft-Windows-XAML-Profiler provider was not enabled.");
            }
            output.WriteLine(string.Create(CultureInfo.InvariantCulture,
                $"{report.Active.Count} of {report.Storyboards} storyboards active at {Number(report.EndMs)} ms " +
                $"({report.UnconfirmedStoryboards} unconfirmed: not observed for over {Number(StoryboardState.UnconfirmedAfterMs)} ms; " +
                $"{report.DestroyedWhileActive} destroyed while active, without being stopped); {report.Timelines} timelines; " +
                $"{report.OmittedEvents} records omitted by the runtime's limits."));
            foreach (var row in report.Active)
            {
                token.ThrowIfCancellationRequested();
                output.WriteLine();
                output.WriteLine(Describe(row));
                WriteTimelines(snapshot.Timelines[row.StoryboardId], output, "  ");
            }
            return 0;
        }
        catch (OperationCanceledException)
        {
            error.WriteLine("Cancelled.");
            return 4;
        }
        catch (Exception exception) when (exception is IOException or InvalidDataException or UnauthorizedAccessException or
            Microsoft.Data.Sqlite.SqliteException)
        {
            error.WriteLine($"Could not query '{path}': {exception.Message}");
            return 3;
        }

        static string Number(double? value) => value?.ToString("0.###", CultureInfo.InvariantCulture) ?? "";

        static string Describe(StoryboardState row) => string.Create(CultureInfo.InvariantCulture,
            $"{row.Label} (storyboard {row.StoryboardId}, run {row.Run}{(row.ParentTimelineId is { } parent ? $", in {parent}" : "")}): " +
            $"{row.State}{(row.Unconfirmed ? " (unconfirmed)" : "")} since {Number(row.ActiveSinceMs)} ms, for {Number(row.ActiveForMs)} ms; last observed " +
            $"{Number(row.SinceObservedMs)} ms before the end; {row.ChildCount} children" +
            $"{(row.HasIndependentAnimation == true ? ", independent animation" : "")}; omitted records: {row.OmittedEvents}");

        static void WriteTimelines(IReadOnlyList<AnimationTimeline> timelines, TextWriter output, string indent)
        {
            foreach (var timeline in timelines)
            {
                output.WriteLine(string.Create(CultureInfo.InvariantCulture,
                    $"{indent}{timeline.Label} (timeline {timeline.TimelineId}, parent {timeline.ParentTimelineId}, " +
                    $"{timeline.AnimationKind}{(timeline.InCurrentRun ? "" : ", earlier run")}): last {timeline.LastOperation} " +
                    $"at {Number(timeline.LastMs)} ms; omitted records: {timeline.OmittedEvents}"));
            }
        }
    }
}
