// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

internal static class AnimationTests
{
    private const ulong TimelineId = ulong.MaxValue - 1;
    private const ulong RootId = ulong.MaxValue;
    private static readonly DateTime Created = new(2026, 1, 1, 0, 0, 0, DateTimeKind.Utc);

    internal static void Run()
    {
        var directory = Path.GetFullPath($".animation-tests-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            PreservesLateStartAndFailedRestart(Path.Combine(directory, "late.sqlite"));
            LeavesUnknownAndLegacyEventsAlone(Path.Combine(directory, "unknown.sqlite"));
            ScopesSnapshotsAndProcesses(directory);
            ListsActiveStoryboards(Path.Combine(directory, "active.sqlite"));
            KeepsExactIdsAndLatestTimelineContext(Path.Combine(directory, "exact.sqlite"));
            ReadsTimesWithoutAStoredFrequency(Path.Combine(directory, "frequency.sqlite"));
            SeparatesRunsAndHeldStoryboards(Path.Combine(directory, "runs.sqlite"));
            FindsHoldersAtAnyDepth(Path.Combine(directory, "depth.sqlite"));
            FlagsUnconfirmedStoryboards(Path.Combine(directory, "unconfirmed.sqlite"));
            ReportsRecordingsWithoutBookkeeping(Path.Combine(directory, "none.sqlite"));
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static void PreservesLateStartAndFailedRestart(string path)
    {
        // No WucStarted event exists in this recording: these rows must suffice on their own.
        Write(path,
            Activity("ObservedActive"),
            Activity("BeginFailed", run: 5),
            Activity("WucResourcesReleased", run: 5, active: false));

        var rows = SessionFile.ReadAnimationActivities(path);
        Expect(rows.Count == 3 && rows.Select(row => row.Sequence).SequenceEqual([1L, 2L, 3L]),
            "Stored animation observations must be read in sequence order.");
        var observed = rows[0];
        Expect(observed.CurrentAttempt is { RunGeneration: 4, TimelineRunGeneration: 8 } &&
            observed.SuccessfulStart is { RunGeneration: 3, TimelineRunGeneration: 7 } &&
            observed.SuccessfulStart.RootTimeline.TimelineId == RootId - 10,
            "A late-only observation must retain start run 3 independently of current run 4.");
        Expect(rows[1].CurrentAttempt?.RunGeneration == 5 && rows[1].SuccessfulStart == observed.SuccessfulStart &&
            rows[1].HandoffId == 17 && rows[1].IsHandoffActive == true &&
            rows[1].Result == unchecked((int)0x80004005),
            "A failed restart must preserve the successful start/handoff and signed HRESULT.");
        Expect(rows[2].IsHandoffActive == false && rows[2].SuccessfulStart == observed.SuccessfulStart,
            "Resource release must retain historical start identity without claiming an active handoff.");
        Expect(observed.Timeline.TimelineId == TimelineId && observed.RootTimeline?.TimelineId == RootId &&
            observed.ParentTimeline?.TimelineId == 123 && observed.RootTimeline.Process == observed.Timeline.Process &&
            observed.BaseTimeline?.TimelineId == 456 && observed.ServiceId == ulong.MaxValue - 2,
            "Unsigned identities and parent/root/base links must survive storage without signed narrowing.");
        Expect(observed is { Name: "Fade", TargetName: "Content", SourceName: "Origin", DestinationName: "Destination",
                PropertyPath: "Opacity",
                SourceUri: "MainPage.xaml",
                TimelineType: 2, Flags: 13, OmittedEvents: 19, AnimationKind: "ConnectedAnimation",
                RequestedDelay: 250, ThreadId: 7, Milliseconds: 0 } &&
            observed.SourceLocation == ((12UL << 32) | 34UL) && observed.ObjectAddress == ulong.MaxValue - 3,
            "Connected key, effective target, source, destination and property must remain distinct alongside metadata.");
        Expect(SessionFile.ReadObjects(path).Count == 0,
            "Animation IDs and addresses must not become UI elements or composition visuals.");
        Console.WriteLine("Passed: late-only starts, failed restarts, released handoffs and animation metadata round-trip.");
    }

    private static void LeavesUnknownAndLegacyEventsAlone(string path)
    {
        var unknown = Activity("ObservedActive", known: false);
        var optional = new ProfilerEvent(2_000, 2, 42, 7, XamlProvider.XamlProfiler, true,
            "AnimationActivity", 0,
            [
                new("TimelineId", 99L), new("Operation", "Prepared"), new("ElementId", 0x1234UL),
                new("ParentId", 0x5678UL), new("VisualId", 0x9abcUL)
            ]);
        var negativeId = optional with { Fields = [new("TimelineId", -1L), new("Operation", "Prepared")] };
        var incomplete = optional with
        {
            Fields = [new("TimelineId", (ushort)100), new("Operation", "ObservedActive"),
                new("IsStartKnown", (byte)1), new("StartedRunGeneration", (byte)3), new("Result", 0x80070005U)]
        };
        Write(path, unknown, Activity("WucStarted", run: 5), optional, incomplete,
            optional with { Name = "StoryboardActivity" },
            optional with { Provider = XamlProvider.Xaml },
            optional with { Provider = XamlProvider.XamlDiagnostics },
            optional with { TraceLogging = false }, negativeId,
            optional with { Name = "ElementEnteredTree", Fields = [new("ElementId", 0x1234UL)] });

        var rows = SessionFile.ReadAnimationActivities(path);
        Expect(rows.Count == 4 && rows[0].IsStartKnown == false && rows[0].StartedRunGeneration == 0 &&
            rows[0].SuccessfulStart is null && rows[1].SuccessfulStart is not null,
            "Unknown ownership must remain unknown even if a later row reports a successful start.");
        Expect(rows[2].Timeline.TimelineId == 99 && rows[2].IsStartKnown is null &&
            rows[2].CurrentAttempt is null && rows[2].SuccessfulStart is null && rows[2].Result is null &&
            rows[2].SourceName == "" && rows[2].DestinationName == "" &&
            rows[2].AnimationKind is null && rows[3].SuccessfulStart is null && rows[3].IsStartKnown == true &&
            rows[3].Result == unchecked((int)0x80070005),
            "Absent extension fields or incomplete successful-start identities must not be fabricated.");
        var generic = new List<ProfilerEvent>();
        SessionFile.Read(path, generic.Add);
        Expect(generic.Count == 10 && generic.Any(row => row.Name == "StoryboardActivity") &&
            generic.Any(row => row.Fields.Any(field => field.Name == "TimelineId" && field.Value is long id && id == -1)),
            "Legacy, unsupported and malformed observations must remain available through generic storage.");
        var element = SessionFile.ReadObjects(path).Single();
        Expect(element.Kind == ObjectKind.Element && element.Address == 0x1234 && element.Events == 1,
            "Animation events must not add mentions or objects, while real UI element events must still be indexed.");
        using var snapshot = SessionFile.OpenSnapshot(path);
        var page = new List<AnimationActivity>();
        Expect(snapshot.ReadAnimationActivities(2, page.Add) == 10 && page.Count == 2 && page[0].Sequence == 3,
            "The typed cursor must advance over all stored events, including ignored event types.");
        var originalApi = new List<ProfilerEvent>();
        Expect(snapshot.ReadEvents([(XamlProviders.XamlProfiler, "AnimationActivity")], 2, originalApi.Add) == 10 &&
            originalApi.Count == 4,
            "The original generic snapshot reader must retain its event selection and cursor behavior.");
        using var canceled = new CancellationTokenSource();
        canceled.Cancel();
        try
        {
            snapshot.ReadAnimationActivities(null, _ => throw new InvalidOperationException("Canceled read delivered a row."),
                canceled.Token);
            throw new InvalidOperationException("The read did not honor cancellation.");
        }
        catch (OperationCanceledException) { }
        Console.WriteLine("Passed: unknown/optional ownership, provider discrimination, generic legacy storage and cursors.");
    }

    private static void ScopesSnapshotsAndProcesses(string directory)
    {
        var path = Path.Combine(directory, "live.sqlite");
        using var writer = SessionWriter.Create(path, new(42, "AnimationTests", Created, 1_000_000, 0, SessionCoverage.Trace));
        writer.Process(1, Activity("ObservedActive"));
        WaitForRows(writer, 1);
        AnimationActivity first;
        using (var snapshot = SessionFile.OpenSnapshot(path))
        {
            writer.Process(2, Activity("BeginFailed", run: 5));
            WaitForRows(writer, 2);
            var rows = new List<AnimationActivity>();
            Expect(snapshot.ReadAnimationActivities(null, rows.Add) == 1 && rows.Count == 1,
                "A live snapshot must not include events committed after it was opened.");
            first = rows[0];
        }
        using (var snapshot = SessionFile.OpenSnapshot(path))
        {
            var rows = new List<AnimationActivity>();
            Expect(snapshot.ReadAnimationActivities(1, rows.Add) == 2 && rows.Count == 1 &&
                rows[0].SuccessfulStart == first.SuccessfulStart,
                "A fresh incremental snapshot must preserve start context without rereading the earlier observation.");
        }

        var otherPath = Path.Combine(directory, "other.sqlite");
        Write(otherPath, Activity("ObservedActive"));
        var other = SessionFile.ReadAnimationActivities(otherPath).Single();
        Expect(first.Timeline != other.Timeline && first.Timeline.Process.CreationTimeFileTime == Created.ToFileTimeUtc(),
            "Identical numeric IDs in different recordings must have distinct keys.");
        File.Delete(otherPath);
        using (var restarted = SessionWriter.Create(otherPath,
            new(42, "AnimationTests", Created.AddSeconds(1), 1_000_000, 0, SessionCoverage.Trace)))
        {
            restarted.Process(1, Activity("ObservedActive"));
        }
        var reused = SessionFile.ReadAnimationActivities(otherPath).Single();
        Expect(other.Timeline != reused.Timeline &&
            reused.Timeline.Process.CreationTimeFileTime == Created.AddSeconds(1).ToFileTimeUtc(),
            "Reusing a recording path and PID must not merge different known process lifetimes.");
        File.Delete(otherPath);
        using (var different = SessionWriter.Create(otherPath,
            new(43, "AnimationTests", null, 1_000_000, 0, SessionCoverage.Trace)))
        {
            different.Process(1, Activity("ObservedActive") with { ProcessId = 43 });
        }
        var differentProcess = SessionFile.ReadAnimationActivities(otherPath).Single();
        Expect(differentProcess.Timeline != reused.Timeline && differentProcess.Timeline.Process.ProcessId == 43 &&
            differentProcess.Timeline.Process.CreationTimeFileTime is null,
            "The stored PID must scope identities and missing process creation identity must remain unknown.");
        Console.WriteLine("Passed: live snapshot consistency, incremental reads and recording/process-scoped identities.");
    }

    private static void ListsActiveStoryboards(string path)
    {
        var events = new List<ProfilerEvent>();
        void Storyboard(double ms, ulong id, ulong run, string operation, string state, string name, bool independent = false) =>
            events.Add(StoryboardRecord(ms, id, run, operation, state, name, independent));
        void Timeline(double ms, ulong id, ulong parent, ulong root, string operation, string name = "", string target = "",
            string property = "", uint omitted = 0) =>
            events.Add(TimelineRecord(ms, id, parent, root, operation, name, target, property, omitted));

        // LoadingPulse (10) runs to the end, with an animation (11) and a nested storyboard Inner (12) whose animation (13)
        // reports no parent once destroyed. The recording's times start at its first event, here at 100 ms.
        Storyboard(100, 10, 1, "Begin", "NotStarted", "LoadingPulse", independent: true);
        Timeline(100, 11, 10, 10, "Registered", target: "Dot", property: "Opacity");
        Timeline(300, 12, 10, 10, "Registered", name: "Inner");
        Timeline(350, 13, 12, 10, "Registered", target: "Bar", property: "Width");
        foreach (var ms in new[] { 200.0, 1200, 2200, 3200 }) Storyboard(ms, 10, 1, "Observed", "Active", "LoadingPulse", true);
        Storyboard(300, 12, 1, "Observed", "Active", "Inner");
        Storyboard(1300, 12, 1, "Observed", "Active", "Inner");
        Timeline(3000, 11, 10, 10, "WucCreated", target: "Dot", property: "Opacity", omitted: 3);
        Timeline(3300, 13, 0, 0, "Destroyed", target: "Bar", property: "Width");
        // FadeIn (20) finished; Highlight (30) was stopped, then began a second run; Busy (40) was destroyed while running.
        Storyboard(150, 20, 1, "Observed", "Active", "FadeIn");
        Storyboard(700, 20, 1, "Observed", "Filling", "FadeIn");
        Storyboard(400, 30, 1, "Observed", "Active", "Highlight");
        Storyboard(900, 30, 1, "StopRequested", "Stopped", "Highlight");
        Storyboard(2500, 30, 2, "Begin", "NotStarted", "Highlight");
        Storyboard(2600, 30, 2, "Observed", "Active", "Highlight");
        Storyboard(3100, 30, 2, "Observed", "Active", "Highlight");
        Storyboard(500, 40, 1, "Observed", "Active", "Busy");
        Storyboard(2900, 40, 1, "Unregistered", "Active", "Busy");
        Storyboard(2900, 40, 1, "Destroyed", "Destroyed", "Busy");

        Write(path, [.. events.OrderBy(value => value.TimestampQpc)]);
        var report = SessionFile.ReadActiveAnimations(path);
        Expect(!report.TemporaryViews && report is { Storyboards: 5, DestroyedWhileActive: 1, Timelines: 3, OmittedEvents: 3 } &&
            report.EndMs == 3200 && report.Active.Select(row => row.StoryboardId).SequenceEqual([10UL, 12UL, 30UL]),
            "Storyboards whose latest state is Active are listed, longest running first, with what the bookkeeping saw.");
        var pulse = report.Active[0];
        Expect(pulse is { Name: "LoadingPulse", Run: 1, State: "Active", ActiveSinceMs: 100, LastObservedMs: 3100,
                ActiveForMs: 3100, SinceObservedMs: 100, HasIndependentAnimation: true, ParentTimelineId: null,
                OmittedEvents: 0 } &&
            report.Active[1] is { Name: "Inner", ParentTimelineId: 10, RootTimelineId: 10, ActiveSinceMs: 200 } &&
            report.Active[2] is { Name: "Highlight", Run: 2, ActiveSinceMs: 2500, ActiveForMs: 700 },
            "Activity is timed from the latest run, and a nested storyboard keeps its place in the tree.");

        var timelines = SessionFile.ReadStoryboardTimelines(path, 10);
        Expect(timelines.Select(row => row.TimelineId).SequenceEqual([11UL, 12UL, 13UL]) &&
            timelines[0] is { Label: "Dot.Opacity", OmittedEvents: 3, LastOperation: "WucCreated" } &&
            timelines[2] is { Label: "Bar.Width", ParentTimelineId: 12, RootTimelineId: 10, LastOperation: "Destroyed" } &&
            SessionFile.ReadStoryboardTimelines(path, 12).Single().TimelineId == 13,
            "A storyboard's timelines are its tree, and a destroyed timeline keeps its last parent.");
        Expect(SessionFile.ReadAnimationRecords(path, 30).Select(row => (row.Operation, row.State)).SequenceEqual(
                [("Observed", "Active"), ("StopRequested", "Stopped"), ("Begin", "NotStarted"), ("Observed", "Active"),
                    ("Observed", "Active")]),
            "A storyboard's records are listed in recording order.");
        var batch = SessionFile.ReadAnimationSnapshot(path, null, activeTimelines: true);
        Expect(batch.Timelines.Keys.Order().SequenceEqual([10UL, 12UL, 30UL]) &&
            batch.Timelines.All(entry => entry.Value.SequenceEqual(SessionFile.ReadStoryboardTimelines(path, entry.Key))),
            "One batch must read each running storyboard's timelines as the separate reads do.");

        // A file written before the views were added, or with an earlier version of them, gets the current views as TEMP
        // views: here every view is gone but an earlier ActiveStoryboards.
        using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
        {
            connection.Open();
            using var command = connection.CreateCommand();
            command.CommandText = """
                DROP VIEW ActiveStoryboards; DROP VIEW StoryboardStates; DROP VIEW AnimationTimelines;
                DROP VIEW AnimationRecords; DROP VIEW AnimationRecordFields;
                CREATE VIEW ActiveStoryboards AS SELECT 1 AS StoryboardId;
                """;
            command.ExecuteNonQuery();
        }
        var older = SessionFile.ReadActiveAnimations(path);
        Expect(older.TemporaryViews && older.Active.Select(row => row.StoryboardId).SequenceEqual([10UL, 12UL, 30UL]),
            "An older file must be read through current TEMP views with the same results.");
        Console.WriteLine("Passed: active storyboards, their trees, latest runs and records, and older files.");
    }

    private static void KeepsExactIdsAndLatestTimelineContext(string path)
    {
        // ->> alone reads both of these IDs as the same rounded REAL.
        const ulong Outer = ulong.MaxValue - 1, Nested = ulong.MaxValue;
        Write(path,
            StoryboardRecord(100, Outer, 1, "Observed", "Active", "Outer"),
            TimelineRecord(100, Outer, 0, Outer, "Observed", name: "Outer"),
            StoryboardRecord(110, Nested, 1, "Observed", "Active", "Nested"),
            TimelineRecord(110, Nested, Outer, Outer, "Observed", name: "Nested"),
            TimelineRecord(200, 5, Nested, Outer, "Registered", target: "OldTarget", property: "Opacity"),
            // Retargeted to an unnamed element's Width.
            TimelineRecord(300, 5, Nested, Outer, "WucCreated", property: "Width"),
            // Nested is then started on its own, with no parent.
            StoryboardRecord(500, Nested, 2, "Begin", "NotStarted", "Nested"),
            TimelineRecord(500, Nested, 0, Nested, "Observed", name: "Nested"),
            StoryboardRecord(600, Nested, 2, "Observed", "Active", "Nested"),
            // Teardown reports no parent, root or labels.
            TimelineRecord(700, 5, 0, 0, "Destroyed"));

        var culture = CultureInfo.CurrentCulture;
        // Its negative sign isn't ASCII: IDs above long.MaxValue, stored as negative INTEGERs, must still reach SQLite intact.
        CultureInfo.CurrentCulture = CultureInfo.GetCultureInfo("ar-SA");
        try
        {
            var report = SessionFile.ReadActiveAnimations(path);
            Expect(report is { Storyboards: 2, Timelines: 3 } &&
                report.Active.Select(row => row.StoryboardId).Order().SequenceEqual([Outer, Nested]) &&
                SessionFile.ReadAnimationRecords(path, Nested).Count == 5,
                "IDs above long.MaxValue must stay distinct and exact through the views and readers.");
            Expect(report.Active.Single(row => row.StoryboardId == Nested) is
                    { Run: 2, ParentTimelineId: null, RootTimelineId: Nested } &&
                SessionFile.ReadStoryboardTimelines(path, Outer).Select(row => row.TimelineId).SequenceEqual([5UL]),
                "A nested storyboard started on its own must leave its former parent's tree.");
            Expect(SessionFile.ReadStoryboardTimelines(path, Nested).Single() is
                    { TimelineId: 5, TargetName: null, PropertyPath: "Width", Label: "Width", ParentTimelineId: Nested,
                        RootTimelineId: Outer, LastOperation: "Destroyed" },
                "A cleared target name must stay cleared, and teardown must keep the latest parent, root and labels.");
            var batch = SessionFile.ReadAnimationSnapshot(path, Nested, activeTimelines: true);
            Expect(batch.Timelines.Keys.Order().SequenceEqual([Outer, Nested]) &&
                batch.Timelines[Outer].Select(row => row.TimelineId).SequenceEqual([5UL]) && batch.Records.Count == 5,
                "One batch must read the timelines of storyboards whose IDs are above long.MaxValue.");
        }
        finally
        {
            CultureInfo.CurrentCulture = culture;
        }
        Console.WriteLine("Passed: exact IDs in any culture, latest parents and roots, and cleared target names.");
    }

    private static void ReadsTimesWithoutAStoredFrequency(string path)
    {
        Write(path,
            StoryboardRecord(100, 1, 1, "Observed", "Active", "Pulse"),
            TimelineRecord(100, 2, 1, 1, "Registered", target: "Bar", property: "Width"),
            StoryboardRecord(400, 1, 1, "Observed", "Active", "Pulse"));
        // A short import can end before its QPC frequency is known; readers then use this machine's, as ReadSession does.
        long start;
        using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
        {
            connection.Open();
            using var command = connection.CreateCommand();
            command.CommandText = "UPDATE SessionInfo SET QpcFrequency = NULL; SELECT COALESCE(StartQpc, 0) FROM SessionInfo";
            start = (long)command.ExecuteScalar()!;
        }
        var frequency = System.Diagnostics.Stopwatch.Frequency;
        double Ms(long qpc) => (qpc - start) * 1000.0 / frequency;

        var report = SessionFile.ReadActiveAnimations(path);
        Expect(report.EndMs == Ms(400_000) && report.Active.Single() is var pulse &&
            pulse.StateMs == Ms(400_000) && pulse.FirstMs == Ms(100_000) && pulse.ActiveSinceMs == Ms(100_000) &&
            pulse.LastObservedMs == Ms(400_000) && pulse.ActiveForMs == 300_000 * 1000.0 / frequency &&
            pulse.SinceObservedMs == 0 &&
            SessionFile.ReadStoryboardTimelines(path, 1).Single() is { FirstMs: var first, LastMs: var last } &&
            first == Ms(100_000) && last == Ms(100_000) &&
            SessionFile.ReadAnimationRecords(path, 1).Select(row => row.Milliseconds).SequenceEqual([Ms(100_000), Ms(400_000)]),
            "Without a stored QPC frequency, animation times must use ReadSession's fallback frequency.");
        Console.WriteLine("Passed: animation times without a stored QPC frequency.");
    }

    private static void SeparatesRunsAndHeldStoryboards(string path)
    {
        Write(path,
            // Carousel (70) runs Slide (71) and Fade (72), then restarts without Fade.
            StoryboardRecord(100, 70, 1, "Begin", "NotStarted", "Carousel"),
            TimelineRecord(100, 70, 0, 70, "Begin", name: "Carousel", run: 1),
            TimelineRecord(100, 71, 70, 70, "Registered", target: "Slide", property: "Offset", run: 1),
            TimelineRecord(100, 72, 70, 70, "Registered", target: "Fade", property: "Opacity", run: 1),
            // Outer (80) holds Inner (81), then pauses: Inner's own state stays Active.
            StoryboardRecord(200, 80, 1, "Observed", "Active", "Outer"),
            TimelineRecord(200, 80, 0, 80, "Observed", name: "Outer"),
            StoryboardRecord(200, 81, 1, "Observed", "Active", "Inner"),
            TimelineRecord(200, 81, 80, 80, "Observed", name: "Inner"),
            StoryboardRecord(1000, 70, 2, "Begin", "NotStarted", "Carousel"),
            TimelineRecord(1000, 70, 0, 70, "Begin", name: "Carousel", run: 2),
            TimelineRecord(1000, 71, 70, 70, "Registered", target: "Slide", property: "Offset", run: 2),
            StoryboardRecord(1100, 70, 2, "Observed", "Active", "Carousel"),
            StoryboardRecord(1200, 80, 1, "PauseRequested", "Paused", "Outer"),
            // Panel (92) runs under root 90 with Item (93) and Badge (94), then moves under root 91, whose run number is also
            // 1, without Badge.
            TimelineRecord(1300, 92, 90, 90, "BeginRequested", name: "Panel", run: 1),
            TimelineRecord(1300, 93, 92, 90, "Registered", target: "Item", property: "Opacity", run: 1),
            TimelineRecord(1300, 94, 92, 90, "Registered", target: "Badge", property: "Opacity", run: 1),
            TimelineRecord(1400, 92, 91, 91, "BeginRequested", name: "Panel", run: 1),
            TimelineRecord(1400, 93, 92, 91, "Registered", target: "Item", property: "Opacity", run: 1));

        var snapshot = SessionFile.ReadAnimationSnapshot(path, 70);
        Expect(snapshot.Report.Active.Select(row => row.StoryboardId).SequenceEqual([70UL]),
            "A storyboard held by a paused ancestor must not be listed as running.");
        using (var connection = new SqliteConnection($"Data Source={path};Pooling=False;Mode=ReadOnly"))
        {
            connection.Open();
            using var command = connection.CreateCommand();
            command.CommandText = "SELECT HeldByStoryboardId, InheritedState FROM StoryboardStates WHERE StoryboardId = 81";
            using var reader = command.ExecuteReader();
            Expect(reader.Read() && reader.GetInt64(0) == 80 && reader.GetString(1) == "Paused",
                "StoryboardStates must name the ancestor holding a nested storyboard and its state.");
        }
        Expect(snapshot.Timelines[70].Select(row => (row.TimelineId, row.InCurrentRun)).SequenceEqual([(71UL, true), (72UL, false)]),
            "A child removed before its storyboard restarted must be marked as from an earlier run, after the current ones.");
        Expect(SessionFile.ReadStoryboardTimelines(path, 92).Select(row => (row.TimelineId, row.InCurrentRun))
                .SequenceEqual([(93UL, true), (94UL, false)]),
            "A child left behind when its storyboard moved to another root with the same run number is from an earlier run.");
        Expect(snapshot.Timelines.Keys.SequenceEqual([70UL]) &&
            snapshot.Timelines[70].SequenceEqual(SessionFile.ReadStoryboardTimelines(path, 70)) &&
            snapshot.Records.SequenceEqual(SessionFile.ReadAnimationRecords(path, 70)) &&
            SessionFile.ReadAnimationSnapshot(path, null, activeTimelines: true).Timelines.Keys.SequenceEqual([70UL]),
            "A snapshot must read the same rows as the separate readers.");
        Console.WriteLine("Passed: current-run timelines, storyboards held by an ancestor, and snapshots.");
    }

    private static void FindsHoldersAtAnyDepth(string path)
    {
        // A chain of 70 nested storyboards whose root (200) then pauses, and two storyboards (300, 301) whose latest records
        // make each the other's parent.
        const int Depth = 70;
        var events = new List<ProfilerEvent>();
        for (var level = 0; level < Depth; level++)
        {
            var id = 200UL + (ulong)level;
            events.Add(StoryboardRecord(100 + level, id, 1, "Observed", "Active", $"Level{level}"));
            events.Add(TimelineRecord(100 + level, id, level == 0 ? 0 : id - 1, 200, "Observed", name: $"Level{level}"));
        }
        events.Add(StoryboardRecord(300, 300, 1, "Observed", "Active", "Left"));
        events.Add(TimelineRecord(300, 300, 301, 300, "Observed", name: "Left"));
        events.Add(StoryboardRecord(310, 301, 1, "Observed", "Active", "Right"));
        events.Add(TimelineRecord(310, 301, 300, 301, "Observed", name: "Right"));
        events.Add(StoryboardRecord(400, 200, 1, "PauseRequested", "Paused", "Level0"));
        Write(path, [.. events]);

        var report = SessionFile.ReadActiveAnimations(path);
        Expect(report.Active.Select(row => row.StoryboardId).Order().SequenceEqual([300UL, 301UL]),
            "Every storyboard under a paused root, at any depth, must not be listed, and a parent cycle must end.");
        using var connection = new SqliteConnection($"Data Source={path};Pooling=False;Mode=ReadOnly");
        connection.Open();
        using var command = connection.CreateCommand();
        command.CommandText = $"SELECT HeldByStoryboardId, InheritedState FROM StoryboardStates WHERE StoryboardId = {200 + Depth - 1}";
        using var reader = command.ExecuteReader();
        Expect(reader.Read() && reader.GetInt64(0) == 200 && reader.GetString(1) == "Paused",
            "The deepest storyboard must name its paused root as its holder.");
        Console.WriteLine("Passed: holders at any depth, and parent cycles.");
    }

    private static void FlagsUnconfirmedStoryboards(string path)
    {
        // Ticking (110) is observed every second to the end; Dropped (111) was last observed at 1100 ms, as when its Stop and
        // Unregistered records were omitted; Recent (112) began 2 s before the end and was observed once, 1.5 s before it.
        var events = new List<ProfilerEvent>();
        foreach (var ms in new[] { 100.0, 1100, 2100, 3100, 4100, 5100 })
        {
            events.Add(StoryboardRecord(ms, 110, 1, "Observed", "Active", "Ticking"));
        }
        events.Add(StoryboardRecord(100, 111, 1, "Observed", "Active", "Dropped"));
        events.Add(StoryboardRecord(1100, 111, 1, "Observed", "Active", "Dropped"));
        events.Add(StoryboardRecord(3600, 112, 1, "Observed", "Active", "Recent"));
        Write(path, [.. events.OrderBy(value => value.TimestampQpc)]);

        var report = SessionFile.ReadActiveAnimations(path);
        Expect(report.UnconfirmedStoryboards == 1 &&
            report.Active.Where(row => row.Unconfirmed).Select(row => row.StoryboardId).SequenceEqual([111UL]) &&
            report.Active.Single(row => row.StoryboardId == 111) is { SinceObservedMs: 4000 },
            "An active storyboard not observed for over 3 s before the end must be unconfirmed, and only that one.");
        using var connection = new SqliteConnection($"Data Source={path};Pooling=False;Mode=ReadOnly");
        connection.Open();
        using var command = connection.CreateCommand();
        command.CommandText = "SELECT StoryboardId, Unconfirmed FROM ActiveStoryboards ORDER BY StoryboardId";
        using var reader = command.ExecuteReader();
        var flags = new List<(long, long)>();
        while (reader.Read()) flags.Add((reader.GetInt64(0), reader.GetInt64(1)));
        Expect(flags.SequenceEqual([(110L, 0L), (111L, 1L), (112L, 0L)]),
            "ActiveStoryboards.Unconfirmed must flag the same storyboards as the reader.");
        Console.WriteLine("Passed: unconfirmed active storyboards.");
    }

    private static void ReportsRecordingsWithoutBookkeeping(string path)
    {
        Write(path, new ProfilerEvent(1_000, 1, 42, 7, XamlProvider.Xaml, true, "SomethingElse", 0, []));
        var report = SessionFile.ReadActiveAnimations(path);
        Expect(report is { Storyboards: 0, Timelines: 0, OmittedEvents: 0, Active.Count: 0 } && report.EndMs == 0,
            "A recording without bookkeeping records has no active storyboards.");
        Console.WriteLine("Passed: recordings without animation bookkeeping.");
    }

    private static ProfilerEvent Record(double ms, string name, params EventField[] fields) =>
        new((long)Math.Round(ms * 1000), ms, 42, 7, XamlProvider.XamlProfiler, true, name, 0, fields);

    private static ProfilerEvent StoryboardRecord(double ms, ulong id, ulong run, string operation, string state, string name,
        bool independent = false) =>
        Record(ms, "StoryboardActivity", new("StoryboardId", id), new("ObjectAddress", 0x1000UL + id), new("RunId", run),
            new("Operation", operation), new("Name", operation == "Destroyed" ? "" : name), new("State", state),
            new("IsPaused", false), new("HasIndependentAnimation", independent), new("IsInTimeManager", true),
            new("ChildCount", 1U));

    private static ProfilerEvent TimelineRecord(double ms, ulong id, ulong parent, ulong root, string operation,
        string name = "", string target = "", string property = "", uint omitted = 0, ulong run = 1) =>
        Record(ms, "AnimationActivity", new("TimelineId", id), new("ParentTimelineId", parent), new("RootTimelineId", root),
            new("RunGeneration", run), new("Operation", operation), new("OmittedEvents", omitted), new("Name", name),
            new("TargetName", target), new("PropertyPath", property), new("AnimationKind", "Timeline"));

    private static ProfilerEvent Activity(string operation, ulong run = 4, bool known = true, bool active = true) =>
        new(1_000, 1, 42, 7, XamlProvider.XamlProfiler, true, "AnimationActivity", 0,
        [
            new("TimelineId", TimelineId), new("ParentTimelineId", 123UL), new("RootTimelineId", RootId),
            new("RunGeneration", run), new("TimelineRunGeneration", 8UL), new("HandoffId", 17UL),
            new("StartedRootTimelineId", known ? RootId - 10 : 0UL), new("StartedRunGeneration", known ? 3UL : 0UL),
            new("StartedTimelineRunGeneration", known ? 7UL : 0UL), new("IsHandoffActive", active),
            new("IsStartKnown", known), new("ServiceId", ulong.MaxValue - 2), new("BaseTimelineId", 456UL),
            new("Operation", operation), new("Result", operation == "BeginFailed" ? unchecked((int)0x80004005) : 0),
            new("OmittedEvents", 19U), new("ObjectAddress", ulong.MaxValue - 3), new("Name", "Fade"),
            new("TargetName", "Content"), new("PropertyPath", "Opacity"), new("SourceUri", "MainPage.xaml"),
            new("SourceLocation", (12UL << 32) | 34UL), new("TimelineType", 2U), new("Flags", 13U),
            new("AnimationKind", "ConnectedAnimation"), new("RequestedDelay", 250UL),
            new("SourceName", "Origin"), new("DestinationName", "Destination")
        ]);

    private static void Write(string path, params ProfilerEvent[] events)
    {
        using var writer = SessionWriter.Create(path, new(42, "AnimationTests", Created, 1_000_000, 0, SessionCoverage.Trace));
        for (var index = 0; index < events.Length; index++) writer.Process(index + 1, events[index]);
    }

    private static void WaitForRows(SessionWriter writer, int count) =>
        Expect(SpinWait.SpinUntil(() => writer.Failure is not null || writer.Status.StoredEvents >= count, TimeSpan.FromSeconds(10)) &&
            writer.Failure is null && writer.Status.StoredEvents >= count, "The live writer must commit the test events.");

    private static void Expect(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
