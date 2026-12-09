// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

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
