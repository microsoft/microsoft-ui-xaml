// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using System.Text.Json;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Launch;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Target;

// `snapshot capture` without a recording, and its series of snapshots.
internal static class SnapshotCaptureTests
{
    internal static async Task RunAsync()
    {
        var directory = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-SnapshotCapture-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            Options(directory);
            if (OperatingSystem.IsWindows()) Connections();
            await FirstSnapshotsAsync();
            await SeriesAsync(directory);
            await EndedSeriesAsync(directory);
        }
        finally
        {
            foreach (var file in Directory.GetFiles(directory)) File.Delete(file);
            Directory.Delete(directory);
        }
        Console.WriteLine("Passed: snapshot capture without a recording, retried first snapshots and series over one connection.");
    }

    private static void Options(string directory)
    {
        var output = Path.Combine(directory, "tree.json");
        LiveCommands.Options Parse(params string[] added) => LiveCommands.Parse(
            ["snapshot", "capture", "--pid", "4", "--creation-time", "100", "--trust-local-binaries", "--out", output, .. added]);

        var single = Parse("--no-recording");
        Require(single is { Capture: true, Series: null } && single.Connection is
            { SnapshotsOnly: true, SessionDirectory: null, MarkerProviders: null, ExpectedCreationTimeFileTime: 100 },
            "--no-recording must ask for neither a session file nor marker events.");
        var series = Parse("--no-recording", "--count", "1000", "--interval", "2.5");
        Require(series.Series == new SnapshotSeries(1000, TimeSpan.FromSeconds(2.5)), "The count and the interval must be read as given.");
        var recorded = Parse("--count", "2", "--interval", "3600");
        Require(recorded is { Series.Count: 2, Connection: { SnapshotsOnly: false, SessionDirectory: not null, MarkerProviders: not null } },
            "Without --no-recording, a series must be recorded as a single snapshot is.");
        Require(Parse("--count", "1").Series is { Count: 1 }, "One snapshot must need no interval.");

        string[][] invalid =
        [
            ["--count", "0", "--interval", "1"],
            ["--count", "1001", "--interval", "1"],
            ["--count", "two", "--interval", "1"],
            ["--count", "2", "--interval", "0.5"],
            ["--count", "2", "--interval", "3601"],
            ["--count", "2", "--interval", "NaN"],
            ["--count", "2"],
            ["--interval", "2"],
            ["--no-recording", "--session-directory", directory],
            ["--no-recording", "--markers", Path.Combine(directory, "markers.json")]
        ];
        foreach (var added in invalid) RequireThrows<ArgumentException>(() => Parse(added), string.Join(' ', added));
        foreach (var added in new string[][] { ["--no-recording"], ["--count", "2", "--interval", "1"] })
            RequireThrows<ArgumentException>(() => LiveCommands.Parse(["live", "--pid", "4", "--trust-local-binaries", .. added]),
                "live " + string.Join(' ', added));

        Require(SnapshotSeries.PathFor(@"C:\a.b\tree.v1.json", 1) == @"C:\a.b\tree.v1.json" &&
            SnapshotSeries.PathFor(@"C:\a.b\tree.v1.json", 12) == @"C:\a.b\tree.v1-12.json", "Only the later files must have a number.");
        File.WriteAllText(Path.Combine(directory, "tree-3.json"), "{}");
        RequireThrows<ArgumentException>(() => Parse("--count", "3", "--interval", "1"), "an existing file of the series");
        Require(Parse("--count", "2", "--interval", "1").Series is { Count: 2 }, "A file that the series does not write must not matter.");
        File.Delete(Path.Combine(directory, "tree-3.json"));
    }

    [SupportedOSPlatform("windows")]
    private static void Connections()
    {
        var options = new TargetConnectionOptions(TargetLaunchKind.Attach, "4", "", null, @"C:\Profiler\ConnectionPayloads", true,
            SnapshotsOnly: true);
        TargetConnection.ValidateOptions(options);
        RequireThrows<ArgumentException>(() => TargetConnection.ValidateOptions(options with { SessionDirectory = @"C:\Sessions" }),
            "a session folder for snapshots only");
        RequireThrows<ArgumentException>(() => TargetConnection.ValidateOptions(
            options with { MarkerProviders = MarkerConfig.Default.Providers }), "marker events for snapshots only");
    }

    private static async Task FirstSnapshotsAsync()
    {
        foreach (var (counts, taken) in new (int[] Counts, int Taken)[] { ([564], 1), ([1, 564], 2), ([1, 0, 564], 3), ([0, 1, 1, 564], 3) })
        {
            var takes = 0;
            var snapshot = await FirstSnapshot.TakeAsync(() => Task.FromResult(Document(counts[takes++])), default);
            Require(takes == taken && snapshot.CompositionNodes.Count == counts[taken - 1],
                $"Snapshots with {string.Join(", ", counts)} composition nodes must need {taken}; got {takes}.");
        }

        using var canceled = new CancellationTokenSource();
        await canceled.CancelAsync();
        try
        {
            await FirstSnapshot.TakeAsync(() => Task.FromResult(Document(1)), canceled.Token);
        }
        catch (OperationCanceledException) { return; }
        throw new InvalidOperationException("Ctrl+C must end the wait for a full tree.");
    }

    private static async Task SeriesAsync(string directory)
    {
        var output = Path.Combine(directory, "tree.json");
        var connection = new Connection();
        var interval = TimeSpan.FromMilliseconds(200);
        var records = await RunAsync(connection, output, new(3, interval), 0);
        string[] expected = [output, Path.Combine(directory, "tree-2.json"), Path.Combine(directory, "tree-3.json")];
        Require(connection.Paths.SequenceEqual(expected), "A series must write tree.json, tree-2.json and tree-3.json over one connection.");
        var snapshots = records.Where(record => Text(record, "type") == "snapshot").Select(record => record.GetProperty("data")).ToArray();
        Require(snapshots.Select(snapshot => Text(snapshot, "path")).SequenceEqual(expected) &&
            snapshots.All(snapshot => snapshot.GetProperty("endQpc").GetInt64() > snapshot.GetProperty("startQpc").GetInt64()),
            "Each snapshot line must have the file and the time of the snapshot.");
        var starts = snapshots.Select(snapshot => snapshot.GetProperty("startQpc").GetInt64()).ToArray();
        // Task.Delay may end a few milliseconds early.
        Require(starts.Zip(starts.Skip(1)).All(pair => Stopwatch.GetElapsedTime(pair.First, pair.Second) >= interval * 0.8),
            "The snapshots must be the interval apart.");

        var single = await RunAsync(new Connection(), output, null, 0);
        var summary = single[^1].GetProperty("data");
        Require(Text(summary, "state") == "completed" && Text(summary, "etwState") == "off" && Text(summary, "recordingState") == "off" &&
            new[] { "recordingPath", "etwError", "recordingError", "error" }.All(name => summary.GetProperty(name).ValueKind == JsonValueKind.Null),
            "Without a recording, a snapshot must be complete and report no recording and no error about it.");
    }

    private static async Task EndedSeriesAsync(string directory)
    {
        var output = Path.Combine(directory, "tree.json");
        using var stop = new CancellationTokenSource();
        var canceled = new Connection { Taken = count => { if (count == 2) stop.Cancel(); } };
        var summary = (await RunAsync(canceled, output, new(50, TimeSpan.FromMilliseconds(10)), 4, stop.Token))[^1].GetProperty("data");
        Require(Text(summary, "state") == "canceled" && summary.GetProperty("snapshotPaths").GetArrayLength() == 2 && canceled.Disposed == 1,
            "Ctrl+C must end a series with the snapshots taken so far.");

        var exited = new Connection();
        exited.Taken = _ => exited.Ended.TrySetResult();
        summary = (await RunAsync(exited, output, new(50, TimeSpan.FromSeconds(30)), 3))[^1].GetProperty("data");
        Require(Text(summary, "error")!.Contains("1 of 50 snapshots") && summary.GetProperty("snapshots").GetInt32() == 1,
            "A target that closes during a series must end it at once, with the snapshots taken so far.");
    }

    private static async Task<JsonElement[]> RunAsync(Connection connection, string path, SnapshotSeries? series, int code,
        CancellationToken token = default)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var options = new LiveCommands.Options(true, true, false, null, null, path, Path.GetTempPath(),
            new(TargetLaunchKind.Attach, "4", "", null, Path.GetTempPath(), true, SnapshotsOnly: true), series);
        var result = await LiveCommands.RunSessionAsync(options, TextReader.Null, output, error, token,
            (_, _, _) => Task.FromResult<LiveCommands.ILiveConnection>(connection)).WaitAsync(TimeSpan.FromSeconds(10));
        var records = output.ToString().Split('\n', StringSplitOptions.RemoveEmptyEntries).Select(line =>
        {
            using var record = JsonDocument.Parse(line);
            return record.RootElement.Clone();
        }).ToArray();
        Require(result == code && records[^1].GetProperty("data").GetProperty("exitCode").GetInt32() == code,
            $"Expected exit {code}, got {result}: {output} {error}");
        return records;
    }

    private static TreeSnapshotDocument Document(int compositionNodes) => new(1, Guid.NewGuid(), 42, 100, 1000, 0, 10, [], [],
        [.. Enumerable.Range(1, compositionNodes).Select(id => new CompositionSnapshotNode((ulong)id, 1, null, 0, "Visual", "0x1", "0x2",
            default))], [], []);

    private static string? Text(JsonElement element, string name) => element.GetProperty(name).GetString();

    private static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    private static void RequireThrows<T>(Action action, string what) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Must reject: {what}");
    }

    // A connection for snapshots only: no metrics, no ETW and no session file.
    private sealed class Connection : LiveCommands.ILiveConnection
    {
        public string State => "Connected";
        public string Detail => "Target exited.";
        public SessionScope? Scope => null;
        public string RuntimePath => "runtime.dll";
        public DateTime? LastHelloUtc => null;
        public TaskCompletionSource Ended { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public Task Completion => Ended.Task;
        public MetricHistory? History => null;
        public EtwStatus? Etw => null;
        public string? EtwError => null;
        public RecordingStatus? Recording => null;
        public string? RecordingError => null;
        public List<string> Paths { get; } = [];
        public Action<int>? Taken { get; set; }
        public int Disposed { get; private set; }

        public Task<SavedTreeSnapshot> TakeSnapshotAsync(string directory, CancellationToken token) => throw new NotSupportedException();

        public Task<SavedTreeSnapshot> TakeSnapshotToFileAsync(string path, CancellationToken token)
        {
            Paths.Add(path);
            Taken?.Invoke(Paths.Count);
            var start = Stopwatch.GetTimestamp();
            return Task.FromResult(new SavedTreeSnapshot(path, Guid.NewGuid(), 1, 2, 2, 1, null, start, start + 1));
        }

        public ValueTask DisposeAsync()
        {
            Disposed++;
            return ValueTask.CompletedTask;
        }
    }
}
