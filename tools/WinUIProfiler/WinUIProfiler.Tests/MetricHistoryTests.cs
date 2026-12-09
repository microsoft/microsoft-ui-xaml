// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Data.Sqlite;
using System.Xml.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Storage;

internal static class MetricHistoryTests
{
    private const long Frequency = 1000, StartQpc = 10_000;
    private static readonly DateTime Created = new(2026, 12, 1, 0, 0, 0, DateTimeKind.Utc);
    private static ProcessInstanceKey Process(uint pid = 42) => new(pid, Created.ToFileTimeUtc(), Guid.NewGuid());
    private static SessionStart Start(ProcessInstanceKey process) =>
        new((int)process.ProcessId, "MetricTests", process.CreationTimeFileTime is { } created ? DateTime.FromFileTimeUtc(created) : null,
            Frequency, StartQpc, SessionCoverage.Connection);

    internal static async Task RunAsync()
    {
        var directory = Path.GetFullPath($".metric-history-tests-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            var process = Process();
            await MalformedRecordingAsync(directory, process);
            FailedNearBudgetBatch(directory, process);
            var path = Path.Combine(directory, "history.sqlite");
            var readings = Enumerable.Range(0, 1201).Select(index =>
                Reading(process, StartQpc + index * 250L + (index >= 10 ? 2000 : 0), index)).ToArray();
            var live = new MetricHistory(process, Frequency);
            using (var writer = SessionWriter.Create(path, Start(process)))
            {
                foreach (var reading in readings)
                {
                    live.Add(reading);
                    writer.PostMetric(reading);
                }
                Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == readings.Length);
                Check(SessionFile.ReadMetricWindow(path)!.HasPrevious, "Earlier readings are already readable while recording.");
                writer.Close("Test complete");
                Check(writer.Failure is null, "Metric recording completes without an error.");
            }
            Check(live.TotalSamples == readings.Length && live.FirstTimestampQpc == StartQpc &&
                live.Snapshot().All(series => series.Points.Count <= MetricHistory.MaximumPoints &&
                    series.Points[0].TimestampQpc > StartQpc), "Only the live ring expires, not the recording.");
            RoundTrip(path, process, readings);
            await SourceRoutingAsync(path, directory);
            await EmptyStatesAsync(path, directory);
            await PayloadCompatibilityAsync(directory, process);
            await PresentationAsync(path, directory);
            await ExpiredCursorAsync(Path.Combine(directory, "expired-cursor.sqlite"), process);
            DuplicateTimes(Path.Combine(directory, "duplicate.sqlite"), process);
            IdentitiesAndGroups(Path.Combine(directory, "group"));
            Budget(Path.Combine(directory, "budget.sqlite"), process);
            MixedRetention(Path.Combine(directory, "mixed.sqlite"), process);
            FailedBatch(Path.Combine(directory, "failed.sqlite"), process);
            Console.WriteLine("Passed: persisted five-series metrics, bounded navigable windows, gaps/zeros/units/identity, old recordings, retention, atomic failures and stale-target presentation.");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static MetricReading Reading(ProcessInstanceKey process, long qpc, int index = 1)
    {
        var gap = index == 2;
        var values = Enum.GetValues<ProcessMetric>().Select(metric =>
            new MetricValue(metric, gap ? null : index == 0 ? 0 : metric <= ProcessMetric.Gpu ? 2.5 : 64.5 + (int)metric,
                $"source \"{metric}\" \u03bc", gap ? "Warm-up / counter unavailable" : null)).ToArray();
        return new(process, qpc, values);
    }

    private static void RoundTrip(string path, ProcessInstanceKey process, IReadOnlyList<MetricReading> expected)
    {
        var window = SessionFile.ReadMetricWindow(path)!;
        Check(window.Info.Process == process && window.Info.QpcFrequency == Frequency &&
            window.Info.FirstTimestampQpc == StartQpc && window.Info.TotalSamples == expected.Count &&
            !window.Info.Trimmed && window.Info.PercentUnit == "Percent" && window.Info.MemoryUnit == "MiB",
            "Reopening preserves the full process identity, acquisition origin, recorded clock and graph units.");
        while (window.HasPrevious)
            window = SessionFile.ReadMetricWindow(path, beforeSampleId: window.FirstSampleId)!;

        var actual = new List<MetricReading>();
        do
        {
            Check(window.Series.Count == 5 && window.Series.All(series => series.Points.Count <= MetricHistory.MaximumPoints),
                "Every saved window is bounded by 481 acquisitions for all five metrics.");
            var presentation = MetricChartData.FromWindow(window);
            Check(presentation.ForChart(true).Count == 2 && presentation.ForChart(false).Count == 3 &&
                presentation.Layout(true).Maximum == 25 && presentation.Layout(false).Maximum == 128,
                "Saved charts use the same percent/MiB split and visible-data scales as live charts.");
            var times = window.Series[0].Points.Select(point => point.TimestampQpc).ToArray();
            Check(times.Length > 0 && times[^1] - times[0] <= Frequency * MetricHistory.WindowSeconds &&
                presentation.Layout(true).GetX(times[0], 1) is >= 0 and <= 1 &&
                presentation.Layout(true).GetX(times[^1], 1) is >= 0 and <= 1,
                "Saved chart points occupy a bounded two-minute QPC window.");
            for (var index = 0; index < times.Length; index++)
                actual.Add(new(process, times[index], window.Series.Select(series =>
                {
                    var point = series.Points[index];
                    return new MetricValue(series.Metric, point.Value, point.Source, point.UnavailableReason);
                }).ToArray()));
            if (!window.HasNext) break;
            window = SessionFile.ReadMetricWindow(path, afterSampleId: window.LastSampleId)!;
        } while (true);
        Check(actual.Count == expected.Count && actual.Zip(expected).All(pair =>
            pair.First.Process == pair.Second.Process && pair.First.TimestampQpc == pair.Second.TimestampQpc &&
            pair.First.Values.SequenceEqual(pair.Second.Values)), "All retained acquisitions round-trip with no decimation or boundary loss.");
        var cpu = actual.Take(11).Select(reading => new MetricPoint(reading.TimestampQpc,
            reading.Values[0].Value, reading.Values[0].Source, reading.Values[0].UnavailableReason)).ToArray();
        Check(cpu[0].Value == 0 && cpu[2].Value is null && cpu[2].UnavailableReason == "Warm-up / counter unavailable" &&
            !MetricChartData.StartsSegment(cpu[1], cpu[0], Frequency) &&
            MetricChartData.StartsSegment(cpu[3], cpu[2], Frequency) &&
            MetricChartData.StartsSegment(cpu[10], cpu[9], Frequency),
            "The actual chart segment rule keeps zero values, explicit missing gaps and skipped-acquisition gaps.");
    }

    private static async Task PresentationAsync(string path, string directory)
    {
        var viewer = new MetricHistoryViewModel();
        await viewer.OpenAsync(path);
        Check(viewer.IsSaved && viewer.Data is not null && viewer.CanPrevious && !viewer.CanNext, "Opening a recording shows its latest retained chart.");
        await viewer.PreviousAsync();
        var previousId = viewer.Window!.FirstSampleId;
        Check(viewer.CanNext && viewer.Data!.WindowStartQpc == viewer.Window.StartQpc, "Earlier navigation uses the saved page's QPC origin.");
        await viewer.NextAsync();
        Check(viewer.Window!.FirstSampleId > previousId, "Later navigation returns to retained later readings.");
        await viewer.LatestAsync();
        Check(!viewer.CanNext, "Latest navigation reaches the end.");

        var oldPath = Path.Combine(directory, "older.sqlite");
        using (var writer = SessionWriter.Create(oldPath, Start(Process()))) writer.Close("No metrics");
        var oldRead = viewer.OpenAsync(oldPath);
        Check(viewer.Data is null, "Changing files immediately clears the previous target's charts.");
        await oldRead;
        Check(viewer.Window is null && viewer.Data is null && viewer.Error is null, "A session without acquisitions reports not recorded, never zero metrics.");
        using (var connection = SessionFile.Open(oldPath, mode: SqliteOpenMode.ReadWrite))
        {
            Sql.Execute(connection, "DROP TABLE ProcessMetricReadings; DROP TABLE ProcessMetricInfo; PRAGMA user_version = 1;");
        }
        await viewer.OpenAsync(oldPath);
        Check(viewer.Window is null && viewer.Data is null && viewer.Error is null, "Older version-1 files without metric tables remain readable as not recorded.");
        await viewer.OpenAsync(Path.Combine(directory, "missing.sqlite"));
        Check(viewer.Error is not null && viewer.Data is null, "A read failure is surfaced instead of leaving stale chart data.");

        var next = Process(43);
        var history = new MetricHistory(next, Frequency);
        history.Add(Reading(next, StartQpc, 0));
        using (var connection = SessionFile.Open(path, mode: SqliteOpenMode.ReadWrite))
        using (var held = connection.BeginTransaction(deferred: false))
        {
            // Closed recordings use DELETE journaling: this write lock delays the real saved-file reader.
            Sql.Execute(connection, "UPDATE ProcessMetricInfo SET TotalSamples = TotalSamples", held);
            var pending = viewer.OpenAsync(path);
            viewer.ShowLive(history, Frequency);
            held.Commit();
            await pending;
        }
        Check(!viewer.IsSaved && viewer.Error is null && !viewer.IsLoading &&
            viewer.Data!.Series[0].Points.Single().Value == 0 && viewer.Data.TotalSamples == 1,
            "A previous saved read cannot overwrite a new live target after completing.");
        viewer.ShowLive(null, Frequency);
        Check(viewer.Data is null && viewer.Window is null && !viewer.CanPrevious && !viewer.CanNext, "Starting another target clears metric presentation and navigation.");
    }

    private static async Task SourceRoutingAsync(string path, string directory)
    {
        var source = new SessionSource();
        MetricHistory? live = null;
        var viewer = new MetricHistoryViewModel();
        viewer.SetSource(source, () => live, Frequency);
        source.BeginRecording();
        source.Open(path);
        await WaitAsync(() => !viewer.IsLoading);
        Check(viewer.IsSaved && viewer.Data?.TotalSamples == 1201, "The selected source opens saved metric history while a connection is pending.");
        var next = Process(43);
        var recording = Path.Combine(directory, "source-live.sqlite");
        using (var writer = SessionWriter.Create(recording, Start(next)))
            writer.PostMetric(Reading(next, StartQpc, 0));
        live = new(next, Frequency);
        live.Add(Reading(next, StartQpc, 0));
        source.ShowRecording(recording, connected: true);
        Check(source.Path == recording && source.Live && !viewer.IsSaved &&
            viewer.Data?.TotalSamples == 1 && viewer.Data.Series[0].Points.Single().Value == 0,
            "The actual SessionSource automatic transition must replace the saved chart with the newly connected target.");
        source.Open(path);
        await WaitAsync(() => !viewer.IsLoading);
        source.ShowRecording(recording, connected: true);
        Check(source.Path == path && viewer.IsSaved && viewer.Data?.TotalSamples == 1201,
            "Re-publishing the active recording must preserve a deliberate saved-file selection.");
        source.BeginRecording();
        Check(!viewer.IsSaved && viewer.Window is null && viewer.Data is null, "A new connection's source event clears saved windows and the previous target's charts.");
        live = null;
        source.ShowRecording(recording, connected: false);
        await WaitAsync(() => !viewer.IsLoading);
        Check(viewer.IsSaved && viewer.Data?.TotalSamples == 1,
            "Automatic source selection of an already-ended recording reopens its metrics.");
        Console.WriteLine("Passed: SessionSource automatic live/stopped transitions, connection-wait saved file and deliberate active-recording selection.");
    }

    private static async Task WaitAsync(Func<bool> condition)
    {
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(10));
        while (!condition()) await Task.Delay(10, timeout.Token);
    }

    private static async Task ExpiredCursorAsync(string path, ProcessInstanceKey process)
    {
        using var writer = SessionWriter.Create(path, Start(process), 1024 * 1024);
        for (var index = 0; index < 1201; index++)
            writer.PostMetric(Reading(process, StartQpc + index * 250L));
        Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == 1201);
        var viewer = new MetricHistoryViewModel();
        await viewer.OpenAsync(path);
        var previous = viewer.Window!;
        Check(viewer.CanPrevious, "The saved chart initially has an earlier retained page.");
        // The same recording keeps writing while the user is looking at this saved page.
        for (var index = 1201; index < 6201; index++)
            writer.PostMetric(Reading(process, StartQpc + index * 250L));
        Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == 6201);
        var retained = SessionFile.ReadMetricWindow(path)!;
        Check(retained.Info.Trimmed && retained.FirstSampleId > previous.LastSampleId &&
            retained.Info.FirstRetainedQpc > previous.Series[0].Points[^1].TimestampQpc,
            "Actual session-budget retention expired the entire displayed page and every older cursor match.");
        await viewer.PreviousAsync();
        Check(viewer.Error is null && viewer.Window is { } current && current.LastSampleId == retained.LastSampleId &&
            current.FirstSampleId == retained.FirstSampleId && viewer.Data?.TotalSamples == 6201 &&
            viewer.CanPrevious == retained.HasPrevious && !viewer.CanNext,
            "An expired earlier-page cursor must reopen the latest retained window, not report that all readings are gone.");
        var boundary = SessionFile.ReadMetricWindow(path, afterSampleId: retained.LastSampleId)!;
        Check(boundary.LastSampleId == retained.LastSampleId && boundary.Series.Count == 5,
            "A cursor beyond the current retained range also preserves access to the existing readings.");
        using (var connection = SessionFile.Open(path, mode: SqliteOpenMode.ReadWrite))
            Sql.Execute(connection, "DELETE FROM ProcessMetricReadings; UPDATE ProcessMetricInfo SET Trimmed = 1;");
        await viewer.LatestAsync();
        Check(viewer.Error is null && viewer.Window is { FirstSampleId: null, Info.Trimmed: true } empty &&
            empty.Series.Count == 0 && !viewer.CanPrevious && !viewer.CanNext &&
            viewer.EmptyStateResourceKey == "MetricsNoRetainedSamples",
            "A genuinely empty retained recording still reports no readings and disables paging.");
        Console.WriteLine("Passed: budget retention between saved pages recovers expired cursors without masking genuinely empty recordings.");
    }

    private static async Task EmptyStatesAsync(string path, string directory)
    {
        var resources = XDocument.Load(Path.Combine(AppContext.BaseDirectory, "MetricResources.resw")).Root!
            .Elements("data").ToDictionary(item => item.Attribute("name")!.Value, item => item.Element("value")!.Value);
        var viewer = new MetricHistoryViewModel();
        void CheckSavedEmpty(string expected)
        {
            Check(viewer.EmptyStateResourceKey == expected && !resources[viewer.EmptyStateResourceKey].Contains("TAP", StringComparison.Ordinal),
                "The chart's real localized empty-state selection must describe the saved state, not wait for live TAP authentication.");
        }
        var opening = viewer.OpenAsync(path);
        try { CheckSavedEmpty("MetricsLoading"); }
        finally { await opening; }
        var empty = Path.Combine(directory, "empty-metrics.sqlite");
        using (var writer = SessionWriter.Create(empty, Start(Process()))) writer.Close("No metrics");
        await viewer.OpenAsync(empty);
        CheckSavedEmpty("MetricsNotRecorded");
        await viewer.OpenAsync(Path.Combine(directory, "missing-metrics.sqlite"));
        CheckSavedEmpty("MetricsReadFailed");
        var trimmed = Path.Combine(directory, "trimmed-empty.sqlite");
        var process = Process();
        using (var writer = SessionWriter.Create(trimmed, Start(process)))
            writer.PostMetric(Reading(process, StartQpc));
        using (var connection = SessionFile.Open(trimmed, mode: SqliteOpenMode.ReadWrite))
            Sql.Execute(connection, "DELETE FROM ProcessMetricReadings; UPDATE ProcessMetricInfo SET Trimmed = 1;");
        await viewer.OpenAsync(trimmed);
        CheckSavedEmpty("MetricsNoRetainedSamples");
        Check(viewer.Window?.Info.Trimmed is true && viewer.Window.FirstSampleId is null &&
            viewer.Data!.ForChart(true).Count == 0 && viewer.Data.ForChart(false).Count == 0,
            "A trimmed-empty file reaches the same no-points rendering path in both charts.");
        viewer.ShowLive(null, Frequency);
        Check(viewer.EmptyStateResourceKey == "Waiting", "Live authentication waiting is used only for the live chart state.");
        Console.WriteLine("Passed: localized saved loading/not-recorded/error/trimmed-empty chart states do not prompt for live TAP authentication.");
    }

    private static async Task PayloadCompatibilityAsync(string directory, ProcessInstanceKey process)
    {
        var path = Path.Combine(directory, "payload-contract.sqlite");
        var original = Reading(process, StartQpc, 2);
        using (var writer = SessionWriter.Create(path, Start(process))) writer.PostMetric(original);
        string payload;
        using (var connection = SessionFile.Open(path))
        using (var command = connection.CreateCommand())
        {
            command.CommandText = "SELECT Payload FROM ProcessMetricReadings";
            payload = (string)command.ExecuteScalar()!;
        }
        var stored = JsonNode.Parse(payload)!;
        Check(stored["Version"]!.GetValue<int>() == 1 &&
            stored["Values"]!.AsArray().Select(value => value!["Metric"]!.GetValue<string>()).SequenceEqual(
                ["Cpu", "Gpu", "WorkingSet", "PrivateWorkingSet", "PrivateCommit"]),
            "The actual writer persists an explicit payload version and stable metric names, not runtime enum ordinals.");
        void WritePayload(string text)
        {
            using var connection = SessionFile.Open(path, mode: SqliteOpenMode.ReadWrite);
            Sql.Execute(connection, "UPDATE ProcessMetricReadings SET Payload = $payload", null, ("$payload", text));
        }
        // Literal legacy payloads pin the initial-preview ordinal contract independently of today's enum.
        WritePayload("""
            [{"Metric":0,"Value":0,"Source":"legacy CPU","UnavailableReason":null},
             {"Metric":1,"Value":null,"Source":"legacy GPU","UnavailableReason":"warming up"},
             {"Metric":2,"Value":32,"Source":"legacy memory","UnavailableReason":null},
             {"Metric":3,"Value":16,"Source":"legacy memory","UnavailableReason":null},
             {"Metric":4,"Value":64,"Source":"legacy memory","UnavailableReason":null}]
            """);
        var legacy = SessionFile.ReadMetricWindow(path)!;
        Check(legacy.Series.Single(series => series.Metric == ProcessMetric.Cpu).Points[0].Value == 0 &&
            legacy.Series.Single(series => series.Metric == ProcessMetric.Gpu).Points[0].UnavailableReason == "warming up" &&
            legacy.Series.Single(series => series.Metric == ProcessMetric.PrivateCommit).Points[0].Value == 64,
            "Existing unversioned recordings keep their original ordinal meanings, zeros, gaps and units.");
        stored["Values"] = new JsonArray(stored["Values"]!.AsArray().Reverse().Select(value => value!.DeepClone()).ToArray());
        stored["AdditionalMetadata"] = "ignored";
        WritePayload(stored.ToJsonString());
        var named = SessionFile.ReadMetricWindow(path)!;
        Check(named.Series.All(series => series.Points[0].Source == original.Values.Single(value => value.Metric == series.Metric).Source &&
            series.Points[0].UnavailableReason == original.Values.Single(value => value.Metric == series.Metric).UnavailableReason),
            "Version-1 named values decode independently of order and additive JSON metadata.");
        stored["Version"] = 2;
        WritePayload(stored.ToJsonString());
        var viewer = new MetricHistoryViewModel();
        await viewer.OpenAsync(path);
        Check(viewer.Error?.Contains("version: 2", StringComparison.Ordinal) is true && viewer.Data is null,
            "An unsupported payload version is explicitly unavailable rather than misinterpreted as today's metrics.");
        WritePayload("""{"Version":1,"Values":[null]}""");
        await viewer.OpenAsync(path);
        Check(viewer.Error is not null && viewer.Data is null, "A malformed versioned value reports an error through chart presentation.");
        Throws<ArgumentOutOfRangeException>(() => SessionFile.ReadMetricWindow(path, beforeSampleId: 0));
        Console.WriteLine("Passed: named/versioned metric payload, initial-preview ordinal compatibility, order independence and explicit unsupported-version errors.");
    }

    private static void DuplicateTimes(string path, ProcessInstanceKey process)
    {
        using (var writer = SessionWriter.Create(path, Start(process)))
        {
            for (var index = 0; index < 600; index++) writer.PostMetric(Reading(process, StartQpc, index));
            writer.Close("Duplicate QPCs");
            Check(writer.Failure is null, "Equal-QPC acquisitions are valid.");
        }
        var latest = SessionFile.ReadMetricWindow(path)!;
        Check(latest.Series[0].Points.Count == MetricHistory.MaximumPoints && latest.HasPrevious, "Burst acquisitions are bounded without discarding earlier equal-QPC readings.");
        var earlier = SessionFile.ReadMetricWindow(path, beforeSampleId: latest.FirstSampleId)!;
        Check(earlier.FirstSampleId == 1 && earlier.Series[0].Points.Count + latest.Series[0].Points.Count == 600,
            "Keyset paging exposes every equal-QPC reading exactly once.");
    }

    private static void IdentitiesAndGroups(string directory)
    {
        var first = Process();
        var second = new ProcessInstanceKey(43, null, Guid.NewGuid());
        using var group = new ProcessRecordingGroup([Start(first), Start(second)], (int)first.ProcessId, null, directory);
        group.PostMetric(Reading(first, StartQpc));
        group.PostMetric(Reading(second, StartQpc));
        group.PostMetric(Reading(Process(99), StartQpc));
        Throws<InvalidDataException>(() => group.PostMetric(Reading(
            new(first.ProcessId, first.CreationTimeFileTime + 1, first.InstanceId), StartQpc)));
        var paths = group.RecordingPaths;
        group.Close("Test complete");
        Check(paths.Count == 2 && SessionFile.ReadMetricWindow(paths[0])!.Info.Process == first &&
            SessionFile.ReadMetricWindow(paths[1])!.Info.Process == second &&
            paths.All(path => SessionFile.ReadMetricWindow(path)!.Info.TotalSamples == 1),
            "Recording groups route metrics by target identity; unknown creation remains unknown and reused PIDs are rejected.");

        var badPath = Path.Combine(directory, "changed-instance.sqlite");
        using (var writer = SessionWriter.Create(badPath, Start(first)))
        {
            writer.PostMetric(Reading(first, StartQpc));
            Wait(() => SessionFile.ReadMetricWindow(badPath)?.Info.TotalSamples == 1);
            writer.PostMetric(Reading(new(first.ProcessId, first.CreationTimeFileTime, Guid.NewGuid()), StartQpc + 250));
            writer.Close("Changed identity");
            Check(writer.Failure is InvalidDataException && SessionFile.ReadMetricWindow(badPath)!.Info.Process == first,
                "A changed instance GUID cannot contaminate an existing metric scope.");
        }
        var memory = ProcessMetricSession.ToValue(ProcessMetric.WorkingSet,
            new(ValueKind.Integer, ValueUnit.Bytes, 1024 * 1024, null, null, null, DataQuality.Complete), "NT memory");
        Check(memory.Value == 1, "The persisted metric path uses the existing bytes-to-MiB conversion.");
    }

    private static void Budget(string path, ProcessInstanceKey process)
    {
        using var writer = SessionWriter.Create(path, Start(process), 1024 * 1024);
        for (var index = 0; index < 5000; index++) writer.PostMetric(Reading(process, StartQpc + index * 250L));
        writer.Close("Budget test");
        var window = SessionFile.ReadMetricWindow(path)!;
        Check(writer.Failure is null && writer.Status.FileBytes <= writer.LimitBytes && new FileInfo(path).Length <= writer.LimitBytes &&
            window.Info.TotalSamples == 5000 && window.Info.Trimmed && window.Info.FirstRetainedQpc > StartQpc &&
            window.Series.All(series => series.Points[^1].TimestampQpc == StartQpc + 4999 * 250L),
            "Metric-only sessions trim oldest readings under the existing budget, preserving the latest readings and original origin.");
        var previous = SessionFile.ReadMetricWindow(path, beforeSampleId: window.FirstSampleId);
        Check(previous is not null && previous.HasNext && previous.Series[0].Points.Count <= MetricHistory.MaximumPoints,
            "Earlier retained data stays navigable after budget trimming.");
    }

    private static void MixedRetention(string path, ProcessInstanceKey process)
    {
        using var writer = SessionWriter.Create(path, Start(process), 1024 * 1024);
        for (var index = 0; index < 1000; index++) writer.PostMetric(Reading(process, StartQpc + index * 250L));
        Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == 1000);
        var padding = new string('x', 1500);
        for (var batch = 0; batch < 4; batch++)
        {
            for (var index = batch * 200 + 1; index <= (batch + 1) * 200; index++)
                writer.Process(index, new(StartQpc + 250_000 + index * 250L, 0, (int)process.ProcessId, 1,
                    XamlProvider.Xaml, true, "MetricRetention", 0, [new("Padding", padding)]));
            Wait(() =>
            {
                using var connection = SessionFile.Open(path);
                return Sql.Scalar(connection, "SELECT MAX(Seq) FROM Events") == (batch + 1) * 200 || writer.Failure is not null;
            });
        }
        var retainedEvents = writer.Status.StoredEvents;
        for (var index = 0; index < 400; index++) writer.PostMetric(Reading(process, StartQpc + 250_000));
        Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == 1400);
        Check(writer.Status.StoredEvents == retainedEvents,
            "Queued metrics older than the committed boundary do not evict newer events to reserve unused space.");
        writer.Close("Mixed budget");
        using var connection = SessionFile.Open(path);
        var cutoff = Sql.Scalar(connection, "SELECT CompleteFromQpc FROM SessionInfo");
        Check(writer.Failure is null && writer.Status.FileBytes <= writer.LimitBytes && cutoff > StartQpc &&
            Sql.Scalar(connection, "SELECT COUNT(*) FROM ProcessMetricReadings WHERE Qpc < $cutoff", null, ("$cutoff", cutoff)) == 0 &&
            SessionFile.ReadMetricWindow(path)!.Info.Trimmed, "Event and metric retention share the same budget and committed event coverage boundary.");
    }

    private static void FailedBatch(string path, ProcessInstanceKey process)
    {
        using var writer = SessionWriter.Create(path, Start(process));
        var mutable = Reading(process, StartQpc);
        writer.PostMetric(mutable);
        ((MetricValue[])mutable.Values)[0] = new(ProcessMetric.Cpu, 99, "Changed after enqueue", null);
        Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == 1);
        Check(SessionFile.ReadMetricWindow(path)!.Series[0].Points[0].Value == 2.5, "Queued readings freeze the caller's values.");
        using (var connection = SessionFile.Open(path, mode: SqliteOpenMode.ReadWrite))
            Sql.Execute(connection, """
                CREATE TRIGGER RejectMetrics BEFORE INSERT ON ProcessMetricReadings BEGIN
                    SELECT RAISE(ABORT, 'Test metric write failure');
                END
                """);
        writer.PostMetric(Reading(process, StartQpc + 250));
        writer.PostMetric(Reading(process, StartQpc + 500));
        writer.Close("Injected failure");
        var saved = SessionFile.ReadMetricWindow(path)!;
        Check(writer.Failure is SqliteException && saved.Info.TotalSamples == 1 &&
            saved.Series.All(series => series.Points.Count == 1), "Failed transactions do not advertise or partially store metric acquisitions.");
    }

    private static void FailedNearBudgetBatch(string directory, ProcessInstanceKey process)
    {
        foreach (var eventsAndCpu in new[] { false, true })
        foreach (var reject in new[] { false, true })
        {
            var path = Path.Combine(directory, $"near-budget-{eventsAndCpu}-{reject}.sqlite");
            using var writer = SessionWriter.Create(path, Start(process), 1024 * 1024);
            var initialMetrics = eventsAndCpu ? 1 : 900;
            if (eventsAndCpu)
            {
                for (var sequence = 1; sequence <= 600; sequence++)
                    writer.Process(sequence, new(StartQpc + sequence * 250L, 0, (int)process.ProcessId, 1,
                        XamlProvider.Xaml, true, "MetricReviewRetention", 0, [new("Padding", new string('x', 1000))]));
                Wait(() => writer.Status.StoredEvents == 600);
                writer.PostSample(new(StartQpc + 1000, (int)process.ProcessId, 1, [new(null, 0xABC0)]), wait: true);
                Wait(() =>
                {
                    using var connection = SessionFile.Open(path);
                    if (Sql.Scalar(connection, "SELECT COUNT(*) FROM SessionInfo WHERE CpuDatabaseVersion IS NOT NULL") == 0) return false;
                    CpuSchema.Attach(connection, CpuSchema.PathFor(path));
                    return Sql.Scalar(connection, "SELECT COUNT(*) FROM cpu.CpuSamples") == 1;
                });
            }
            for (var index = 0; index < initialMetrics; index++)
                writer.PostMetric(Reading(process, StartQpc + (eventsAndCpu ? 200_000 : index * 250L)));
            Wait(() => SessionFile.ReadMetricWindow(path)?.Info.TotalSamples == initialMetrics);
            var originalStatus = writer.Status;
            using (var connection = SessionFile.Open(path, includeCpu: eventsAndCpu, mode: SqliteOpenMode.ReadWrite))
            {
                var pageSize = Sql.Scalar(connection, "PRAGMA page_size");
                var usedPages = Sql.Scalar(connection, "PRAGMA page_count") - Sql.Scalar(connection, "PRAGMA freelist_count");
                if (eventsAndCpu)
                    usedPages += Sql.Scalar(connection, "PRAGMA cpu.page_count") - Sql.Scalar(connection, "PRAGMA cpu.freelist_count");
                Check(usedPages * pageSize + 400_000 > writer.LimitBytes * 0.9, "This metric insert requires retention before it can fit.");
                if (reject)
                    Sql.Execute(connection, """
                        CREATE TRIGGER RejectMetrics BEFORE INSERT ON ProcessMetricReadings BEGIN
                            SELECT RAISE(ABORT, 'Test near-budget metric failure');
                        END
                        """);
            }
            var reading = Reading(process, StartQpc + 300_000);
            var values = reading.Values.ToArray();
            values[0] = values[0] with { Source = new string('x', 400_000) };
            writer.PostMetric(reading with { Values = values });
            writer.Close("Near-budget metric insertion");

            using var saved = SessionFile.Open(path, includeCpu: eventsAndCpu);
            var metricCount = Sql.Scalar(saved, "SELECT COUNT(*) FROM ProcessMetricReadings");
            var eventCount = Sql.Scalar(saved, "SELECT COUNT(*) FROM Events");
            Console.WriteLine($"Near-budget metric insert: events/CPU={eventsAndCpu}, reject={reject}, retained metrics={metricCount}, events={eventCount}.");
            if (reject)
            {
                Check(writer.Failure is SqliteException && metricCount == initialMetrics &&
                    Sql.Scalar(saved, "SELECT TotalSamples FROM ProcessMetricInfo") == initialMetrics &&
                    Sql.Scalar(saved, "SELECT Trimmed FROM ProcessMetricInfo") == 0 &&
                    writer.Status.StoredEvents == originalStatus.StoredEvents &&
                    writer.Status.CompleteFromSeconds == originalStatus.CompleteFromSeconds &&
                    Sql.Scalar(saved, "SELECT COUNT(*) FROM SessionInfo WHERE CompleteFromSeq IS NOT NULL OR CompleteFromQpc IS NOT NULL") == 0,
                    "A rejected metric insert after required retention must preserve saved history, metadata and cached coverage.");
                if (eventsAndCpu)
                    Check(eventCount == 600 && Sql.Scalar(saved, "SELECT COUNT(*) FROM cpu.CpuSamples") == 1 &&
                        Sql.Scalar(saved, "SELECT COUNT(*) FROM cpu.CallStacks") == 1 &&
                        Sql.Scalar(saved, "SELECT COUNT(*) FROM cpu.CodeAddresses") == 1 &&
                        Sql.Scalar(saved, "SELECT Trimmed FROM cpu.CpuSessionInfo") == 0,
                        "Failed metric retention must roll back the staged CPU samples, stacks, addresses and loss marker too.");
            }
            else
            {
                Check(writer.Failure is null && Sql.Scalar(saved, "SELECT TotalSamples FROM ProcessMetricInfo") == initialMetrics + 1 &&
                    writer.Status.FileBytes <= writer.LimitBytes, "A successful near-budget metric batch stays within the shared limit.");
                if (eventsAndCpu)
                    Check(eventCount < 600 && writer.Status.CompleteFromSeconds is not null &&
                        Sql.Scalar(saved, "SELECT COUNT(*) FROM cpu.CpuSamples") == 0,
                        "The control metric insert really trims events and their older CPU samples.");
                else
                    Check(metricCount < initialMetrics && Sql.Scalar(saved, "SELECT Trimmed FROM ProcessMetricInfo") == 1,
                        "The control metric insert really trims prior metric history.");
            }
        }
    }

    private static async Task MalformedRecordingAsync(string directory, ProcessInstanceKey process)
    {
        var identityPath = Path.Combine(directory, "malformed-identity.sqlite");
        using (var writer = SessionWriter.Create(identityPath, Start(process))) writer.PostMetric(Reading(process, StartQpc));
        using (var connection = SessionFile.Open(identityPath, mode: SqliteOpenMode.ReadWrite))
            Sql.Execute(connection, "UPDATE ProcessMetricInfo SET InstanceId = ''");
        Throws<InvalidDataException>(() => SessionFile.ReadMetricWindow(identityPath));
        var viewer = new MetricHistoryViewModel();
        await viewer.OpenAsync(identityPath);
        Check(viewer.Error is not null && viewer.Data is null && viewer.Window is null && !viewer.IsLoading,
            "Malformed saved identity is reported by the actual presentation path instead of escaping its task.");

        var payloadPath = Path.Combine(directory, "malformed-payload.sqlite");
        using (var writer = SessionWriter.Create(payloadPath, Start(process)))
            for (var index = 0; index < 600; index++) writer.PostMetric(Reading(process, StartQpc + index * 250L));
        await viewer.OpenAsync(payloadPath);
        Check(viewer.Error is null && viewer.CanPrevious && viewer.Data is not null, "The latest uncorrupted window opens normally.");
        using (var connection = SessionFile.Open(payloadPath, mode: SqliteOpenMode.ReadWrite))
            Sql.Execute(connection, "UPDATE ProcessMetricReadings SET Payload = 'invalid JSON' WHERE SampleId = 1");
        Throws<InvalidDataException>(() => SessionFile.ReadMetricWindow(payloadPath, beforeSampleId: viewer.Window!.FirstSampleId));
        await viewer.PreviousAsync();
        Check(viewer.Error is not null && viewer.Data is null && viewer.Window is null && !viewer.IsLoading &&
            !viewer.CanPrevious && !viewer.CanNext, "Malformed payload during chart navigation reports an error and clears stale charts.");
        Console.WriteLine("Passed: malformed metric identity on open and malformed payload during navigation report presentation errors.");
    }

    private static void Wait(Func<bool> condition) =>
        Check(SpinWait.SpinUntil(condition, TimeSpan.FromSeconds(10)), "The actual writer committed the expected readings.");
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
    private static void Throws<T>(Action action) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected {typeof(T).Name}.");
    }
}
