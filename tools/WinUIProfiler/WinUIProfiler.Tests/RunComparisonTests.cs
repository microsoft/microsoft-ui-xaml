// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Security.Cryptography;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Processing;
using WinUIProfiler.Engine.Storage;

internal static class RunComparisonTests
{
    private sealed record Recording(string Path, long[] Regions, long[] Ticks);

    internal static void Run()
    {
        var directory = Path.GetFullPath(Path.Combine("artifacts", $"RunComparison-{Guid.NewGuid():N}"));
        Directory.CreateDirectory(directory);
        try
        {
            var before1 = WriteRecording(directory, "before1", 0, [10, 20], [1, 3]);
            var before2 = WriteRecording(directory, "before2", 2, [30, 60, 90], [2, 4, 6]);
            var after1 = WriteRecording(directory, "after1", 4, [5, 15], [1, 1]);
            var after2 = WriteRecording(directory, "after2", 1, [20, 30], [2, 2]);
            var originals = new[] { before1, before2, after1, after2 };
            var hashes = originals.ToDictionary(item => item.Path, item => Hash(item.Path));

            var comparison = RunComparison.Compare([Select(before1), Select(before2)], [Select(after1), Select(after2)]);
            Check(before1.Regions[0] != after1.Regions[0] && before1.Ticks[0] != after1.Ticks[0],
                "The SQLite fixtures must use different local IDs for corresponding actions.");
            Check(comparison.Before.Runs[0].ElapsedMilliseconds is { Count: 2, Minimum: 10, Median: 15, P95: 20, Maximum: 20 } &&
                comparison.Before.ElapsedRunMedians.Median == 37.5 &&
                comparison.After.ElapsedRunMedians.Median == 17.5 && comparison.MedianChangeMilliseconds == -20,
                "Read native region elapsed time and compare run medians without pooling unequal repetition counts.");
            Check(comparison.Before.Runs[0].Observations[0] is
                { ElapsedMilliseconds: 10, Events: { Total: 6, Xaml: 1, Composition: 1, Other: 4 } } &&
                comparison.Before.Runs[0].RecordedEvents.Median == 7 &&
                comparison.Before.EventCountRunMedians.Median == 8 && comparison.MedianChangeRecordedEvents == -1.5,
                "Region counts must exclude earlier/later events, other threads and out-of-order kernel events, not count the whole capture.");
            Check(comparison.Note.Contains("not proof") && comparison.Note.Contains("not control rebuilds") &&
                comparison.Warnings.Any(warning => warning.Contains("different numbers of selected")),
                "Observed deltas must remain available without inventing equivalent actions, rebuild counts or confidence.");

            var ticks = RunComparison.Compare([Select(before1, ComparisonScope.Tick)], [Select(after1, ComparisonScope.Tick)]);
            Check(ticks.Before.Runs[0].ElapsedMilliseconds.Median == 13 &&
                ticks.Before.Runs[0].Observations[0].Events.Total == 7 &&
                ticks.Before.Runs[0].Observations[0].Tick!.FrameId == before1.Ticks[0] &&
                ticks.Before.Runs[0].Observations[0].Region is null,
                "Ticks use Ticks timing and attributed events, including held events; they are not region or wall-clock event windows.");
            Check(ticks.Warnings.Any(warning => warning.Contains("between-run variation is unknown")) &&
                ticks.MedianChangeMilliseconds == -5,
                "One recording per side still shows an observed difference, not fabricated between-run confidence.");
            var older = WriteRecording(directory, "older-runtime", 2, [10, 20], [1, 3], coreFrames: false);
            foreach (var scope in new[] { ComparisonScope.Region, ComparisonScope.Tick })
                Check(RunComparison.Compare([Select(before1, scope)], [Select(older, scope)]) is
                    { MedianChangeMilliseconds: 0, MedianChangeRecordedEvents: 1 },
                    $"A {scope} of a runtime without CoreServices_Frame must compare like others; it has one more event, Frame.");

            var single = Invoke(["compare-runs", before1.Path, after1.Path, "--before-region", Ids(before1.Regions),
                "--after-region", Ids(after1.Regions), "--json"], 0);
            using (var json = JsonDocument.Parse(single))
            {
                var root = json.RootElement;
                var run = root.GetProperty("before").GetProperty("runs")[0];
                Check(root.GetProperty("scope").GetString() == "Region" &&
                    root.GetProperty("medianChangeMilliseconds").GetDouble() == -5 &&
                    run.GetProperty("path").GetString() == before1.Path &&
                    run.GetProperty("observations")[0].GetProperty("region").GetProperty("startSeq").GetInt64() == before1.Regions[0],
                    "The actual CLI must retain each original SQLite path, local selector and native scope endpoints.");
            }
            var repeated = Invoke(["compare-runs",
                "--before", before1.Path, "--before-region", Ids(before1.Regions),
                "--before", before2.Path, "--before-region", Ids(before2.Regions),
                "--after", after1.Path, "--after-region", Ids(after1.Regions),
                "--after", after2.Path, "--after-region", Ids(after2.Regions), "--json"], 0);
            using (var json = JsonDocument.Parse(repeated))
                Check(json.RootElement.GetProperty("before").GetProperty("runs").GetArrayLength() == 2 &&
                    json.RootElement.GetProperty("medianChangeMilliseconds").GetDouble() == -20,
                    "Repeated file options must associate each file with its own local IDs.");
            var text = Invoke(["compare-runs", before1.Path, after1.Path, "--before-tick", Ids(before1.Ticks),
                "--after-tick", Ids(after1.Ticks)], 0);
            Check(text.Contains("Selected scope: Tick") && text.Contains("recorded events=7") &&
                text.Contains("Run-median elapsed") && text.Contains("Observed median change"),
                "Text output must show per-observation work and per-run variation, not only an aggregate.");
            using (var json = JsonDocument.Parse(Invoke(["compare-runs", before1.Path, "--list", "--json"], 0)))
                Check(json.RootElement.GetProperty("regions").GetArrayLength() == 2 &&
                    json.RootElement.GetProperty("ticks").GetArrayLength() == 2 &&
                    json.RootElement.GetProperty("regions")[0].GetProperty("trigger").GetString() == "Frame::Navigating",
                    "Discovery must read the profiler's existing regions and ticks, including recorded triggers.");
            Check(Invoke(["compare-runs", before1.Path, "--list"], 0).Contains($"region {before1.Regions[0]}") &&
                Invoke(["compare-runs", "--help"], 0).Contains("--before-tick"),
                "Developers must be able to discover and select scopes without another artifact.");

            var lost = WriteRecording(directory, "loss", 0, [10], [0], lost: 3, dropped: 2);
            var loss = RunComparison.Compare([Select(before1)], [Select(lost)]);
            Check(loss.After.Runs[0].Warnings.Any(warning => warning.Contains("lost 3")) &&
                loss.After.Runs[0].Warnings.Any(warning => warning.Contains("dropped 2")) &&
                loss.After.Runs[0].Observations[0].Events.Xaml == 0 && loss.MedianChangeMilliseconds == -5,
                "Loss must stay explicit alongside observed deltas, and a recorded zero bucket must stay zero.");
            var unknown = WriteRecording(directory, "unknown-loss", 0, [10], [1], lost: null, dropped: null);
            Check(RunComparison.Compare([Select(before1)], [Select(unknown)]).After.Runs[0].Warnings.Count == 2,
                "Unknown loss and drops are not reported as zero.");

            var trimmed = WriteTrimmed(directory);
            var retained = RunComparison.Compare([Select(before1)], [Select(trimmed)]);
            Check(retained.After.Runs[0].Session is { CompleteFromSeq: > 1, LimitBytes: 1048576 } &&
                retained.After.Runs[0].Warnings.Any(warning => warning.Contains("trimmed to its size limit")) &&
                retained.After.Runs[0].Observations.Single().ElapsedMilliseconds == 10,
                "An actually size-limited SessionWriter file must report trimming while retaining valid later scopes.");
            Check(SessionFile.ReadFrames(trimmed.Path, 1).Single() is { StartMilliseconds: not null, EndMilliseconds: not null },
                "The trimmed tick fixture must retain index times even though its actual start event was deleted.");
            Update(trimmed.Path, "UPDATE SessionInfo SET CompleteFromQpc = 0");
            ExpectFailure(() => RunComparison.Compare([Select(before1, ComparisonScope.Tick)],
                [new(trimmed.Path, ComparisonScope.Tick, [1])]));
            Check(RunComparison.Compare([Select(before1, ComparisonScope.Tick)],
                [Select(trimmed, ComparisonScope.Tick)]).After.Runs[0].Observations.Single().ElapsedMilliseconds == 8,
                "A later tick with retained endpoints must remain selectable after trimming.");
            Check(Invoke(["compare-runs", trimmed.Path, "--list"], 0).Contains("trimmed to its size limit"),
                "Discovery must expose retained capture limits too.");
            var partialNavigation = WriteTrimmed(directory, navigationInsideTick: true);
            var reconstructed = SessionFile.ReadInterestingRows(partialNavigation.Path)
                .Single(row => row.Type == InterestingRowType.Region);
            Check(reconstructed.StartSeq > SessionFile.ReadInfo(partialNavigation.Path).CompleteFromSeq &&
                reconstructed.DurationMilliseconds == 108,
                "The region fixture must start after the trim boundary and cross an unmatched stop to the following complete tick.");
            Invoke(["compare-runs", before1.Path, partialNavigation.Path, "--before-region", Ids(before1.Regions),
                "--after-region", reconstructed.RegionId!.Value.ToString()], 3);
            var boundary = Copy(directory, before1.Path, "trimmed-boundary");
            Update(boundary, $"UPDATE SessionInfo SET CompleteFromSeq = {before1.Regions[0]}, CompleteFromQpc = 100");
            ExpectFailure(() => RunComparison.Compare([Select(after1)], [new(boundary, ComparisonScope.Region, [before1.Regions[0]])]));

            var incomplete = WriteIncomplete(directory);
            var list = Invoke(["compare-runs", incomplete, "--list", "--json"], 0);
            using (var json = JsonDocument.Parse(list))
                Check(json.RootElement.GetProperty("regions").GetArrayLength() == 0 &&
                    json.RootElement.GetProperty("ticks")[0].GetProperty("startMilliseconds").ValueKind == JsonValueKind.Null &&
                    json.RootElement.GetProperty("ticks")[1].GetProperty("endMilliseconds").ValueKind == JsonValueKind.Null,
                    "Missing tick endpoints must remain null and unclosed regions must not become complete actions.");
            foreach (var id in new[] { "1", "2" })
                Invoke(["compare-runs", before1.Path, incomplete, "--before-tick", Ids(before1.Ticks), "--after-tick", id], 3);
            Invoke(["compare-runs", before1.Path, incomplete, "--before-region", Ids(before1.Regions), "--after-region", "2"], 3);

            var empty = Path.Combine(directory, "empty.sqlite");
            using (var writer = SessionWriter.Create(empty, new(42, "ComparisonTests", null, 1000, 0, SessionCoverage.Trace)))
                writer.Close("Test", 0, 0);
            using (var json = JsonDocument.Parse(Invoke(["compare-runs", empty, "--list", "--json"], 0)))
                Check(json.RootElement.GetProperty("ticks").GetArrayLength() == 0 &&
                    json.RootElement.GetProperty("regions").GetArrayLength() == 0, "Empty captures have no observations, not zero-duration actions.");
            Invoke(["compare-runs", before1.Path, empty, "--before-region", Ids(before1.Regions), "--after-region", "1"], 3);

            foreach (var (name, sql) in new[]
            {
                ("unknown-clock", "UPDATE SessionInfo SET QpcFrequency = NULL"),
                ("zero-clock", "UPDATE SessionInfo SET QpcFrequency = 0"),
                ("unfinished", "UPDATE SessionInfo SET EndedUtc = NULL"),
                ("unsupported", "PRAGMA user_version = 999")
            })
            {
                var path = Copy(directory, after1.Path, name);
                Update(path, sql);
                Invoke(["compare-runs", before1.Path, path, "--before-region", Ids(before1.Regions),
                    "--after-region", Ids(after1.Regions)], 3);
            }
            var duplicate = Copy(directory, before1.Path, "duplicate-session");
            ExpectFailure(() => RunComparison.Compare([Select(before1)],
                [new(duplicate, ComparisonScope.Region, before1.Regions)]));
            var withoutCpu = Copy(directory, after1.Path, "optional-cpu");
            Update(withoutCpu, "UPDATE SessionInfo SET CpuDatabaseVersion = 999");
            Invoke(["compare-runs", before1.Path, withoutCpu, "--before-region", Ids(before1.Regions),
                "--after-region", Ids(after1.Regions)], 0);
            Invoke(["compare-runs", before1.Path, after1.Path, "--before-region", "999999", "--after-region", Ids(after1.Regions)], 3);
            Invoke(["compare-runs", before1.Path, after1.Path, "--before-region", Ids(before1.Regions),
                "--after-tick", Ids(after1.Ticks)], 2);
            foreach (var ids in new[] { "", "0", "-1", "1,", "1,,2", "1, 2", "+1", "1.0", "9223372036854775808", "1,1" })
                Invoke(["compare-runs", before1.Path, after1.Path, "--before-region", ids, "--after-region", Ids(after1.Regions)], 2);
            foreach (string[] args in new[]
            {
                new[] { "--before", before1.Path, "--after", after1.Path, "--after-region", Ids(after1.Regions) },
                ["--before", before1.Path, "--before", before2.Path],
                ["--before-region", "1", "--before", before1.Path],
                [before1.Path, after1.Path, "--before-region", "1", "--before-region", "2"],
                [before1.Path, after1.Path, "--action", "navigate"],
                [before1.Path, after1.Path, "--before-region", "1", "--after-region"],
                [before1.Path, after1.Path, "--before", before2.Path],
                [before1.Path, "--list", "--before-region", "1"],
                [before1.Path, "--list", "--json", "--json"]
            })
                Invoke(["compare-runs", .. args], 2);
            var wrongInput = Path.Combine(directory, "not-a-session.json");
            File.WriteAllText(wrongInput, "{\"values\":[10,20]}");
            Invoke(["compare-runs", before1.Path, wrongInput, "--before-region", Ids(before1.Regions), "--after-region", "1"], 3);
            Invoke(["compare-runs", before1.Path, "--list"], 4, new(canceled: true));

            foreach (var recording in originals)
                Check(Hash(recording.Path) == hashes[recording.Path], "Discovery and comparison must leave all input SQLite bytes unchanged.");
            Console.WriteLine("Passed: native SQLite region/tick selection, per-recording variation, event boundaries, capture health, read-only CLI and validation.");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static RecordingSelection Select(Recording recording, ComparisonScope scope = ComparisonScope.Region) =>
        new(recording.Path, scope, scope == ComparisonScope.Region ? recording.Regions : recording.Ticks);

    private static Recording WriteRecording(string directory, string name, int prefixTicks, int[] durations, int[] work,
        int? lost = 0, long? dropped = 0, bool coreFrames = true)
    {
        var path = Path.Combine(directory, name + ".sqlite");
        var regions = new List<long>();
        var ticks = new List<long>();
        using var writer = SessionWriter.Create(path, new(42, "ComparisonTests", null, 1000, 0, SessionCoverage.Trace));
        long sequence = 0;
        void Store(long time, string eventName, EventField[]? fields = null, int thread = 7, XamlProvider provider = XamlProvider.Xaml) =>
            writer.Process(++sequence, new(time, time, 42, thread, provider, true, eventName, 0, fields ?? []));
        void Frame(long time, int number, bool starts)
        {
            if (coreFrames)
            {
                Store(time, "CoreServices_Frame", [new("FrameNumber", (uint)number), new("IsStart", starts)]);
                return;
            }
            if (!starts) Store(time, "Frame", [new("Value", true)]);
            Store(time, starts ? "Frame/Start" : "Frame/Stop");
        }
        for (var index = 0; index < prefixTicks; index++)
        {
            Frame(index * 2 + 1, index, starts: true);
            Frame(index * 2 + 2, index, starts: false);
        }
        for (var index = 0; index < durations.Length; index++)
        {
            var start = 100 + index * 200;
            Store(start - 1, "OutsideBefore");
            regions.Add(sequence + 1);
            Store(start, "FrameNavigating");
            Store(start + 1, "OtherThread", thread: 70);
            Store(start + 1, "KernelObservation", provider: XamlProvider.KernelImage);
            Frame(start + 2, prefixTicks + index, starts: true);
            ticks.Add(prefixTicks + index + 1);
            for (var item = 0; item < work[index]; item++)
                Store(start + 3, "ElementEnteredTree", [new("ElementId", (long)(1000 * prefixTicks + item + 1))]);
            Store(start + 3, "CompNodeTest");
            Store(start + durations[index] - 1, "FrameNavigated");
            Frame(start + durations[index], prefixTicks + index, starts: false);
        }
        Store(1000, "OutsideAfter");
        writer.Close("Test", lost, dropped);
        Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");
        return new(path, regions.ToArray(), ticks.ToArray());
    }

    private static Recording WriteTrimmed(string directory, bool navigationInsideTick = false)
    {
        var path = Path.Combine(directory, navigationInsideTick ? "trimmed-navigation.sqlite" : "trimmed.sqlite");
        using var writer = SessionWriter.Create(path, new(42, "ComparisonTests", null, 1000, 0, SessionCoverage.Trace), 1024 * 1024);
        long sequence = 0;
        void Store(long time, string name, params EventField[] fields) =>
            writer.Process(++sequence, new(time, time, 42, 7, XamlProvider.Xaml, true, name, 0, fields));
        Store(1, "CoreServices_Frame", new("FrameNumber", 1U), new("IsStart", true));
        var payload = new string('x', 16000);
        for (var index = 0; index < 200; index++)
        {
            Store(2 + index, "Payload", new EventField("Text", payload));
            if (index % 25 == 24)
                Check(SpinWait.SpinUntil(() => writer.Status.StoredEvents > 0 &&
                    SessionFile.ReadFrames(path).Any(tick => tick.LastSeq == sequence), TimeSpan.FromSeconds(10)),
                    "The size-limited fixture must commit batches before more events are added.");
        }
        long? navigation = null;
        if (navigationInsideTick)
        {
            navigation = sequence + 1;
            Store(202, "FrameNavigating");
        }
        Store(203, "CoreServices_Frame", new("FrameNumber", 1U), new("IsStart", false));
        var region = navigation ?? sequence + 1;
        Store(300, "FrameNavigating");
        Store(302, "CoreServices_Frame", new("FrameNumber", 2U), new("IsStart", true));
        Store(310, "CoreServices_Frame", new("FrameNumber", 2U), new("IsStart", false));
        writer.Close("Test", 0, 0);
        Check(writer.Failure is null, $"Size-limited fixture writing failed: {writer.Failure}");
        return new(path, [region], [2]);
    }

    private static string WriteIncomplete(string directory)
    {
        var path = Path.Combine(directory, "incomplete.sqlite");
        using var writer = SessionWriter.Create(path, new(42, "ComparisonTests", null, 1000, 0, SessionCoverage.Trace));
        writer.Process(1, new(10, 10, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
            [new("FrameNumber", 1U), new("IsStart", false)]));
        writer.Process(2, new(20, 20, 42, 7, XamlProvider.Xaml, true, "FrameNavigating", 0, []));
        writer.Process(3, new(30, 30, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
            [new("FrameNumber", 2U), new("IsStart", true)]));
        writer.Close("Test", 0, 0);
        return path;
    }

    private static string Copy(string directory, string source, string name)
    {
        var path = Path.Combine(directory, name + ".sqlite");
        File.Copy(source, path);
        return path;
    }

    private static void Update(string path, string sql)
    {
        using var connection = new SqliteConnection($"Data Source={path};Pooling=False");
        connection.Open();
        using var command = connection.CreateCommand();
        command.CommandText = sql;
        command.ExecuteNonQuery();
    }

    private static string Invoke(string[] args, int expected, CancellationToken token = default)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var code = CliApplication.Run(args, output, error, token);
        Check(code == expected, $"Expected exit {expected}, got {code}: {string.Join(' ', args)}\n{error}");
        if (expected != 0) Check(output.ToString().Length == 0, "Invalid comparisons must not emit successful partial results.");
        return output.ToString();
    }

    private static void ExpectFailure(Action action)
    {
        try { action(); }
        catch (InvalidDataException) { return; }
        throw new InvalidOperationException("Incomplete, trimmed or duplicate observations must be rejected.");
    }

    private static string Ids(IEnumerable<long> ids) => string.Join(',', ids);
    private static string Hash(string path) => Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(path)));
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
