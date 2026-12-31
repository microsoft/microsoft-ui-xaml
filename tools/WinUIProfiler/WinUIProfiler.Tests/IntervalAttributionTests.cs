// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Security.Cryptography;
using System.Text.Json;
using System.Xml.Linq;
using Microsoft.Data.Sqlite;
using Microsoft.Windows.EventTracing;
using Microsoft.Windows.EventTracing.Cpu;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Latency;
using WinUIProfiler.Engine.Processing;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Mcp.Tools;
using WinUIProfiler.Tests.Mcp;
using static WinUIProfiler.Tests.Mcp.ToolResults;
using McpExpect = WinUIProfiler.Tests.Mcp.Expect;

// Slow UI-thread ticks and regions attributed to sampled CPU, runtime phases and, from an ETL, scheduling.
internal static class IntervalAttributionTests
{
    private enum CpuFixture { Sampled, NotStarted, NoProfile, NoInterval, Lossy, Compressed }

    private const int UiThread = 7;
    private const int OtherThread = 70;
    private const int ProcessId = 42;
    private const long Frequency = 1_000_000;
    private const ulong ModuleBase = 0x7FF0_0000_0000;
    private const string Root = "Test.dll!0x1000";
    private const string Work = "Test.dll!0x1100";
    private const string Spin = "Test.dll!0x1200";
    private static readonly MarkerProvider Contoso = new("Contoso-App", new Guid("6d1a0f0e-6b55-4c2f-9e0b-2f1d3c4b5a69"));

    internal static IEnumerable<McpTestCase> McpTests => [new("frames.attribution", Mcp)];

    internal static void Run()
    {
        var directory = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-Attribution-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            var path = WriteSession(Path.Combine(directory, "slow.sqlite"));
            var hashes = Hashes(path);
            var (tick, boundaryTick, region) = Ids(path);
            Tick(path, tick);
            Region(path, region);
            Boundaries(path, boundaryTick);
            StaleStarts(directory);
            CrossThread(directory);
            LookBehind(directory);
            RegionRows(path);
            CrossedTick(directory);
            OlderRuntime(directory);
            Invalid(path);
            CpuLimits(directory, path, tick, region);
            CpuNotes(directory);
            EnclosingFunctions(directory);
            Provisional(directory);
            SchedulingLimits(directory, path, tick);
            WaitsByCause(path, tick);
            Cli(path, tick, region);
            Presentation(directory, path, tick, boundaryTick);
            Check(Hashes(path).Zip(hashes).All(pair => pair.First.SequenceEqual(pair.Second)),
                "Attribution must leave the session and CPU databases unchanged.");
            using (var context = new McpTestContext()) Mcp(context);
            Console.WriteLine("Passed: slow ticks and regions attribute sampled CPU, runtime phases and runtime waits, " +
                "keep unknowns explicit, and match through the CLI and the MCP frames tool.");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    // Phases nest as layout does: exclusive time is the innermost phase's, and the totals add up to the elapsed time.
    private static void Tick(string path, long tick)
    {
        var result = IntervalAttribution.Analyze(path, AttributionScope.Tick, tick);
        var frame = SessionFile.ReadFrames(path, tick).Single();
        Check(result is { ThreadId: UiThread, ElapsedMilliseconds: 40, Trigger: null } &&
            result.StartMilliseconds == frame.StartMilliseconds && result.EndMilliseconds == frame.EndMilliseconds,
            "A tick's interval is its Ticks row on its own UI thread.");
        Check(Phases(result) == "Microsoft-Windows-XAML UIThreadWaitGPUWork Wait 1x 10/10 1; " +
            "Microsoft-Windows-XAML Measure Work 1x 8/8 5; Microsoft-Windows-XAML ApplyTemplate Work 2x 5/5 0; " +
            "Microsoft-Windows-XAML PerfXamlEvent MenuFlyout::ShowAt Work 1x 4/4 0; Microsoft-Windows-XAML Layout Work 1x 3/13 1; " +
            "Contoso-App LoadData Work 1x 2/2 0; Microsoft-Windows-XAML Arrange Work 1x 2/2 1",
            $"Phases must pair Start/Stop on the UI thread only, nest by innermost phase, count recursion once inclusively " +
            $"and exclude the tick's own Frame task, other threads, graphics lifetimes and events outside the tick: {Phases(result)}");
        Check(result.Unphased is { Milliseconds: 6, Samples: 1, SampledCpuMilliseconds: 1 } && result.RuntimeWaitMilliseconds == 10,
            "Time outside every phase and runtime-reported waits must be explicit.");
        Check(Math.Abs(result.Phases.Sum(phase => phase.ExclusiveMilliseconds) + result.Unphased.Milliseconds -
                result.ElapsedMilliseconds) < 1e-9 &&
            result.Phases.Sum(phase => phase.Samples) + result.Unphased.Samples == result.Cpu.Samples,
            "Exclusive times and samples must add up to the interval's elapsed time and samples.");
        Check(result.Cpu is { Availability: LatencyAvailability.Available, SampleIntervalMilliseconds: 1, Samples: 9,
                OnCpuMilliseconds: 9, NotObservedRunningMilliseconds: 31 } &&
            Frames(result.Cpu.Exclusive) == $"{Work}=6 {Root}=2 {Spin}=1" &&
            Frames(result.Cpu.Inclusive) == $"{Root}=9 {Work}=6 {Spin}=1",
            "Sampled CPU must keep only the UI thread's samples inside the tick, with its own hot functions.");
        Check(result.Cpu.Note!.Contains("waiting, ready to run or between samples", StringComparison.Ordinal) &&
            result.Notes.Any(note => note.Contains("not CPU time", StringComparison.Ordinal)) &&
            result.Notes.Any(note => note.Contains("doesn't name its ETL", StringComparison.Ordinal)) &&
            result.Scheduling is null && result.SchedulingIntervalId is null && result.CaptureWarnings.Count == 0,
            "Notes must separate elapsed, sampled and unknown time and say why wait reasons aren't available.");
    }

    // A region also covers its trigger's work before the tick it ends with.
    private static void Region(string path, long region)
    {
        var result = IntervalAttribution.Analyze(path, AttributionScope.Region, region);
        var row = SessionFile.ReadInterestingRows(path, region).Single(item => item.Type == InterestingRowType.Region);
        Check(result is { ElapsedMilliseconds: 50, Trigger: "Frame::Navigating" } &&
            result.StartMilliseconds == row.StartMilliseconds && result.EndMilliseconds == row.StopMilliseconds &&
            result.Cpu.Samples == 11 && result.Unphased is { Milliseconds: 13, Samples: 2 } &&
            result.Phases.Single(phase => phase.Name == "ParseXaml") is { ExclusiveMilliseconds: 3, Samples: 1 } &&
            result.Phases.Single(phase => phase.Name == "Measure").ExclusiveMilliseconds == 8 &&
            !result.Notes.Any(note => note.Contains("between the previous tick", StringComparison.Ordinal)),
            $"A region's interval runs from its trigger to its tick's end: {result.StartMilliseconds}..{result.EndMilliseconds} " +
            $"({result.ElapsedMilliseconds} ms, {result.Trigger}), {result.Cpu.Samples} samples, unphased {result.Unphased}; {Phases(result)}");
    }

    // Tick 1 lies inside an app marker phase that began before it and ended after it, and has one Arrange that ended after
    // it; those keep their time, cut at the tick's boundaries. A Measure and a GPU wait stop without a recorded start, and a
    // BlockOnGPU starts without a recorded stop: their time isn't known, so they're counted, not timed or added to waits.
    private static void Boundaries(string path, long tick)
    {
        var observed = new List<SessionQuery>();
        IntervalAttributionResult result;
        using (SessionQueries.Observe(observed.Add))
        {
            result = IntervalAttribution.Analyze(path, AttributionScope.Tick, tick);
        }

        Check(result.ElapsedMilliseconds == 10 &&
            Phases(result) == "Contoso-App Session Work 1x 5/10 1 c1; Microsoft-Windows-XAML Arrange Work 1x 5/5 0 c1; " +
                "Microsoft-Windows-XAML BlockOnGPU Wait 0x 0/0 0 u1; Microsoft-Windows-XAML Measure Work 0x 0/0 0 u1; " +
                "Microsoft-Windows-XAML UIThreadWaitGPUWork Wait 0x 0/0 0 u1" &&
            result.Unphased is { Milliseconds: 0, Samples: 0 } && result.RuntimeWaitMilliseconds == 0 &&
            result.Notes.Any(note => note.Contains("2 phase occurrences began before the interval or ended after it", StringComparison.Ordinal)) &&
            result.Notes.Any(note => note.Contains("3 phase occurrences in this interval had no recorded start or stop", StringComparison.Ordinal)),
            $"Phases open across the tick's boundaries must keep their time, and unpaired ones must not be timed: {Phases(result)}");
        // Every phase's events before the tick are within its last 1,024, so they're replayed on the UI thread: the 19 UI-thread
        // events of ParseXaml, Layout, Measure, Arrange, ApplyTemplate, the GPU wait, the flyout operation and both markers.
        var before = observed.Single(query => query.Sql.Contains("+e.Qpc <", StringComparison.Ordinal));
        Check(before.Rows == 19 && observed.Count(query => query.Sql.Contains("LIMIT 256", StringComparison.Ordinal)) >= 3,
            $"Each phase's recent events are read before the tick ({before.Rows} rows), and open ones after it: {before.Sql}");
    }

    // Counts over every thread can't say whether a phase is open on the UI thread. Load starts on the UI thread before the
    // tick and stops there after it, while another thread records a Stop it didn't pair; Sync's Stop without a Start on the
    // UI thread leaves its next Start open across the tick although as many Starts as Stops came before it.
    private static void CrossThread(string directory)
    {
        var path = Path.Combine(directory, "cross-thread.sqlite");
        using (var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace)))
        {
            long sequence = 0;
            void Store(double ms, string name, int opcode, int thread = UiThread, EventField[]? fields = null) =>
                writer.Process(++sequence, new(Q(ms), ms, ProcessId, thread, opcode == 0 ? XamlProvider.Xaml : XamlProvider.Marker,
                    true, name, opcode, fields ?? [], opcode == 0 ? null : Contoso));
            Store(1, "Sync/Start", 1);
            Store(2, "Sync/Stop", 2);
            Store(3, "Sync/Stop", 2);
            Store(4, "Sync/Start", 1);
            Store(5, "Load/Start", 1);
            Store(6, "Sync/Start", 1);
            Store(7, "Sync/Stop", 2);
            Store(8, "Load/Stop", 2, OtherThread);
            Store(10, "CoreServices_Frame", 0, fields: [new("IsStart", true), new("FrameNumber", 0u)]);
            Store(20, "CoreServices_Frame", 0, fields: [new("IsStart", false), new("FrameNumber", 0u)]);
            Store(25, "Load/Stop", 2);
            Store(30, "Sync/Stop", 2);
            writer.Close("End of trace", 0, 0);
            Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");
        }

        var result = IntervalAttribution.Analyze(path, AttributionScope.Tick, SessionFile.ReadFrames(path).Single().FrameId);
        Check(Phases(result) == "Contoso-App Load Work 1x 10/10  c1; Contoso-App Sync Work 1x 0/10  c1" &&
            result.Unphased.Milliseconds == 0,
            $"Phases open on the UI thread across the tick must be found from its own events: {Phases(result)}");
    }

    // A phase's older events are skipped when they balance and end with a Stop: only Layout's last 1,024 Starts, with their
    // Stops, are read before the tick. Arrange's older events don't balance (an Arrange is open around all of them), so its
    // whole history is read, and the outer Arrange is found open across the tick.
    private static void LookBehind(string directory)
    {
        var path = Path.Combine(directory, "look-behind.sqlite");
        const int Pairs = 1500;
        using (var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace)))
        {
            long sequence = 0;
            void Store(double ms, string name, int opcode, EventField[]? fields = null) =>
                writer.Process(++sequence, new(Q(ms), ms, ProcessId, UiThread, XamlProvider.Xaml, opcode == 0, name, opcode, fields ?? []));
            Store(1, "Arrange/Start", 1);
            for (var pair = 0; pair < Pairs; pair++)
            {
                Store(2 + pair * 0.5, "Arrange/Start", 1);
                Store(2.25 + pair * 0.5, "Arrange/Stop", 2);
            }

            for (var pair = 0; pair < Pairs; pair++)
            {
                Store(1000 + pair * 0.5, "Layout/Start", 1);
                Store(1000.25 + pair * 0.5, "Layout/Stop", 2);
            }

            Store(2000, "CoreServices_Frame", 0, [new("IsStart", true), new("FrameNumber", 0u)]);
            Store(2002, "Layout/Start", 1);
            Store(2004, "Layout/Stop", 2);
            Store(2010, "CoreServices_Frame", 0, [new("IsStart", false), new("FrameNumber", 0u)]);
            Store(2020, "Arrange/Stop", 2);
            writer.Close("End of trace", 0, 0);
            Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");
        }

        var observed = new List<SessionQuery>();
        IntervalAttributionResult result;
        using (SessionQueries.Observe(observed.Add))
        {
            result = IntervalAttribution.Analyze(path, AttributionScope.Tick, SessionFile.ReadFrames(path).Single().FrameId);
        }

        // Layout's last 1,024 Starts and their Stops, and all of Arrange's events.
        var before = observed.Single(query => query.Sql.Contains("+e.Qpc <", StringComparison.Ordinal));
        Check(before.Rows == 2 * 1024 + 2 * Pairs + 1 &&
            Phases(result) == "Microsoft-Windows-XAML Arrange Work 1x 8/10  c1; Microsoft-Windows-XAML Layout Work 1x 2/2 " &&
            result.Unphased.Milliseconds == 0,
            $"Only a phase's recent events must be read when its older ones are closed ({before.Rows} rows): {Phases(result)}");
    }

    // A recording that began inside a marker phase has a Stop before every Start, and overlapping occurrences make the last
    // event before the tick a Stop: the phase open across the tick is still found. A Layout Start whose Stop was lost isn't
    // reported in every later tick, and the stops of the phases open at the tick's end are looked for in a bounded number of
    // their later events.
    private static void StaleStarts(string directory)
    {
        var path = Path.Combine(directory, "stale.sqlite");
        using (var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace)))
        {
            long sequence = 0;
            void Store(double ms, string name, int opcode = 0, EventField[]? fields = null, MarkerProvider? marker = null) =>
                writer.Process(++sequence, new(Q(ms), ms, ProcessId, UiThread, marker is null ? XamlProvider.Xaml : XamlProvider.Marker,
                    opcode == 0 || marker is not null, name, opcode, fields ?? [], marker));
            Store(10, "Session/Stop", 2, marker: Contoso);
            Store(11, "Session/Start", 1, marker: Contoso);
            Store(12, "Session/Start", 1, marker: Contoso);
            Store(13, "Session/Stop", 2, marker: Contoso);
            Store(14, "Layout/Start", 1);
            Store(20, "Layout/Start", 1);
            Store(22, "Layout/Stop", 2);
            Store(30, "CoreServices_Frame", fields: [new("IsStart", true), new("FrameNumber", 0u)]);
            Store(32, "Layout/Start", 1);
            Store(34, "Layout/Stop", 2);
            Store(38, "Layout/Start", 1);
            Store(40, "CoreServices_Frame", fields: [new("IsStart", false), new("FrameNumber", 0u)]);
            Store(45, "Session/Stop", 2, marker: Contoso);
            for (var pair = 0; pair < 2000; pair++)
            {
                Store(50 + pair, "Layout/Start", 1);
                Store(50.5 + pair, "Layout/Stop", 2);
            }

            writer.Close("End of trace", 0, 0);
            Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");
        }

        var observed = new List<SessionQuery>();
        IntervalAttributionResult result;
        using (SessionQueries.Observe(observed.Add))
        {
            result = IntervalAttribution.Analyze(path, AttributionScope.Tick, SessionFile.ReadFrames(path).Single().FrameId);
        }

        var lookAheads = observed.Count(query => query.Sql.Contains("LIMIT 256", StringComparison.Ordinal));
        Check(result.Phases.Count == 2 &&
            result.Phases.Single(phase => phase.Name == "Session") is
                { Occurrences: 1, Clipped: 1, Unpaired: 0, ExclusiveMilliseconds: 8, InclusiveMilliseconds: 10 } &&
            result.Phases.Single(phase => phase.Name == "Layout") is
                { Occurrences: 1, Clipped: 0, Unpaired: 1, ExclusiveMilliseconds: 2 } &&
            result.Unphased.Milliseconds == 0 &&
            result.Notes.Any(note => note.Contains("1 phase occurrence in this interval had no recorded start or stop", StringComparison.Ordinal)) &&
            result.Notes.Any(note => note.Contains("looked for in the next 1,024 of their events only", StringComparison.Ordinal)) &&
            lookAheads <= 8,
            $"The marker phase open across the tick must be found, the earlier lost Stop must not be reported, and the look-ahead " +
            $"must be bounded ({lookAheads} batches): {Phases(result)}; {string.Join(" | ", result.Notes)}");
    }

    // The Frames tab attributes the region row it listed, checking its endpoints instead of reading the InterestingRows view.
    private static void RegionRows(string path)
    {
        var row = SessionFile.ReadInterestingRows(path).Where(item => item.Type == InterestingRowType.Region)
            .OrderBy(item => item.StartSeq).Last();
        var observed = new List<SessionQuery>();
        IntervalAttributionResult fromRow;
        using (SessionQueries.Observe(observed.Add))
        {
            fromRow = IntervalAttribution.Analyze(path, row);
        }

        var byId = IntervalAttribution.Analyze(path, AttributionScope.Region, row.RegionId!.Value);
        Check(!observed.Any(query => query.Sql.Contains("InterestingRows", StringComparison.Ordinal)) &&
            fromRow.Id == row.RegionId && fromRow.ElapsedMilliseconds == byId.ElapsedMilliseconds &&
            Phases(fromRow) == Phases(byId) && fromRow.Trigger == "Frame::Navigating" && fromRow.ElapsedMilliseconds == 10,
            "A listed region row must give the same attribution as its ID without reading the InterestingRows view.");
        foreach (var (stale, text) in new[]
        {
            (row with { StopSeq = row.StopSeq - 1 }, "doesn't end with a tick"),
            (row with { ThreadId = OtherThread }, "doesn't end with a tick"),
        })
        {
            ExpectInvalid(() => IntervalAttribution.Analyze(path, stale), text);
        }

        try
        {
            IntervalAttribution.Analyze(path, row with { Type = InterestingRowType.Frame });
            throw new InvalidOperationException("Only a region row can be attributed.");
        }
        catch (ArgumentException)
        {
        }
    }

    // A trigger in a tick whose start wasn't recorded closes its region at the next complete tick. The region would then hold
    // both ticks, so it's rejected, as compare-runs rejects it.
    private static void CrossedTick(string directory)
    {
        var lost = WriteSession(Path.Combine(directory, "lost-tick-start.sqlite"), tickStartLost: true);
        var region = SessionFile.ReadInterestingRows(lost).Where(row => row.Type == InterestingRowType.Region)
            .OrderBy(row => row.StartSeq).Last();
        Check(region.StopMilliseconds - region.StartMilliseconds > 50,
            $"The fixture's region must reach the next complete tick: {region}");
        ExpectInvalid(() => IntervalAttribution.Analyze(lost, AttributionScope.Region, region.RegionId!.Value),
            "crosses a tick whose start wasn't recorded or was trimmed");
        ExpectInvalid(() => IntervalAttribution.Analyze(lost, region), "crosses a tick whose start wasn't recorded or was trimmed");
        var tick = SessionFile.ReadFrames(lost).Single(item => item.FrameNumber == 1).FrameId;
        ExpectInvalid(() => IntervalAttribution.Analyze(lost, AttributionScope.Tick, tick), "no recorded start or end");
    }

    // A runtime before Windows App SDK 2.0, which doesn't write CoreServices_Frame. The recording starts inside the first
    // tick. The second draws nothing, so the third keeps its number, and the fourth's stop is lost.
    private static void OlderRuntime(string directory)
    {
        var path = Path.Combine(directory, "older-runtime.sqlite");
        using (var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace)))
        {
            long sequence = 0;
            // The first event is time zero.
            void Store(double ms, string name, int opcode = 0, params EventField[] fields) =>
                writer.Process(++sequence, new(Q(100 + ms), ms, ProcessId, UiThread, XamlProvider.Xaml, false, name, opcode, fields));
            void Drew(double ms, bool drew) => Store(ms, "Frame", 0, new EventField("Value", drew));
            Store(0, "FrameNavigating");
            Drew(8, true);
            Store(10, "Frame/Stop", 2);
            Store(30, "Frame/Start", 1);
            Store(31, "Layout/Start", 1);
            Store(35, "Layout/Stop", 2);
            Drew(38, false);
            Store(40, "Frame/Stop", 2);
            Store(45, "FrameNavigating");
            Store(50, "Frame/Start", 1);
            Drew(58, true);
            Store(60, "Frame/Stop", 2);
            Store(70, "Frame/Start", 1);
            Drew(78, true);
            Store(90, "Frame/Start", 1);
            Drew(98, true);
            Store(100, "Frame/Stop", 2);
            writer.Close("End of trace", 0, 0);
            Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");
        }

        var ticks = SessionFile.ReadFrames(path);
        var text = string.Join("; ", ticks.Select(tick => string.Create(CultureInfo.InvariantCulture,
            $"{tick.FrameNumber}: {tick.StartMilliseconds}-{tick.EndMilliseconds} {tick.Drawn}")));
        Check(text == "1: -10 True; 2: 30-40 False; 2: 50-60 True; 3: 70- True; 4: 90-100 ",
            $"Frame/Start and Frame/Stop must give the ticks, and Frame which of them drew: {text}");

        var rows = SessionFile.ReadInterestingRows(path);
        var regions = rows.Where(row => row.Type == InterestingRowType.Region).OrderBy(row => row.StartSeq).ToArray();
        Check(regions is [{ StopMilliseconds: 40 }, { StartMilliseconds: 45, StopMilliseconds: 60 }] &&
            rows.Where(row => row.Type == InterestingRowType.Frame).All(row => row.FrameNumber == 2),
            $"Regions must end with these ticks, listed with their frame numbers: {string.Join("; ", rows)}");
        ExpectInvalid(() => IntervalAttribution.Analyze(path, AttributionScope.Region, regions[0].RegionId!.Value),
            "crosses a tick whose start wasn't recorded or was trimmed");
        ExpectInvalid(() => IntervalAttribution.Analyze(path, AttributionScope.Tick, ticks[3].FrameId), "no recorded start or end");
        var region = IntervalAttribution.Analyze(path, AttributionScope.Region, regions[1].RegionId!.Value);
        var second = IntervalAttribution.Analyze(path, AttributionScope.Tick, ticks[1].FrameId);
        Check(region.ElapsedMilliseconds == 15 && second.ElapsedMilliseconds == 10 &&
            Phases(second) == "Microsoft-Windows-XAML Layout Work 1x 4/4 ",
            $"These ticks and regions must be attributed like others: {region.ElapsedMilliseconds} ms, " +
            $"{second.ElapsedMilliseconds} ms; {Phases(second)}");
    }

    private static void Invalid(string path)
    {
        var open = SessionFile.ReadFrames(path).Single(tick => tick.FrameNumber == 3).FrameId;
        foreach (var (scope, id, text) in new[]
        {
            (AttributionScope.Tick, 999L, "Tick 999 was not found"),
            (AttributionScope.Region, 999L, "Region 999 was not found"),
            (AttributionScope.Tick, open, "no recorded start or end"),
        })
        {
            try
            {
                IntervalAttribution.Analyze(path, scope, id);
                throw new InvalidOperationException($"{scope} {id} must be rejected.");
            }
            catch (InvalidDataException error)
            {
                Check(error.Message.Contains(text, StringComparison.Ordinal), $"Unexpected rejection: {error.Message}");
            }
        }
    }

    // Missing, unreadable and trimmed samples are unavailable or partial, never zero CPU.
    private static void CpuLimits(string directory, string path, long tick, long region)
    {
        var none = Copy(directory, path, "no-cpu");
        Update(none, "UPDATE SessionInfo SET CpuDatabaseVersion = NULL");
        var unsampled = IntervalAttribution.Analyze(none, AttributionScope.Tick, tick);
        Check(unsampled.Cpu is { Availability: LatencyAvailability.Unavailable, OnCpuMilliseconds: null, Samples: null } &&
            unsampled.Cpu.Note!.Contains("no CPU samples", StringComparison.Ordinal) &&
            unsampled.Unphased is { SampledCpuMilliseconds: null, Samples: null } && unsampled.Phases.Count == 7 &&
            unsampled.Phases.All(phase => phase.Samples is null && phase.SampledCpuMilliseconds is null),
            "A session without CPU samples must keep its runtime phases and report CPU as unknown, not zero.");

        // As a closed recording stores them: a live session whose sampling didn't start, and a trace without a CPU profile.
        const string Elevation = "CPU sampling needs an elevated (administrator) profiler.";
        foreach (var (name, mode, expected) in new[]
        {
            ("not-started", CpuFixture.NotStarted, $"The session stored no CPU samples: {Elevation}"),
            ("no-profile", CpuFixture.NoProfile, "The session has no CPU samples."),
        })
        {
            var file = WriteSession(Path.Combine(directory, name + ".sqlite"), mode);
            var (fileTick, _, _) = Ids(file);
            var result = IntervalAttribution.Analyze(file, AttributionScope.Tick, fileTick);
            Check(CpuProfileReader.ReadSampling(file) is { Samples: 0 } &&
                result.Cpu is { Availability: LatencyAvailability.Unavailable, Samples: null, OnCpuMilliseconds: null,
                    NotObservedRunningMilliseconds: null, Note: { } note } && note.StartsWith(expected, StringComparison.Ordinal) &&
                result.Phases.All(phase => phase.Samples is null) && result.Unphased.Samples is null,
                $"A recording that stored its sampling row without samples must report CPU as unknown ({name}): {result.Cpu}");
            var text = Invoke(["attribution", file, "--tick", Id(fileTick)], 0);
            Check(text.Contains("Sampled CPU (Unavailable): unknown.", StringComparison.Ordinal) &&
                !System.Text.RegularExpressions.Regex.IsMatch(text, @"\d+ (CPU )?samples?\b") &&
                !text.Contains("sampled CPU", StringComparison.Ordinal) && !text.Contains("not observed running", StringComparison.Ordinal),
                $"The CLI must not print zero samples for unknown CPU ({name}):\n{text}");
        }

        var noInterval = WriteSession(Path.Combine(directory, "no-interval.sqlite"), CpuFixture.NoInterval);
        var (intervalTick, _, _) = Ids(noInterval);
        var counted = IntervalAttribution.Analyze(noInterval, AttributionScope.Tick, intervalTick);
        Check(counted.Cpu is { Availability: LatencyAvailability.Partial, Samples: 9, OnCpuMilliseconds: null } &&
            counted.Cpu.Note!.Contains("didn't store its sampling interval", StringComparison.Ordinal) &&
            !counted.Cpu.Note.Contains("isn't known yet", StringComparison.Ordinal) &&
            counted.Phases.Sum(phase => phase.Samples) + counted.Unphased.Samples == 9 &&
            counted.Phases.All(phase => phase.SampledCpuMilliseconds is null),
            $"Samples without a stored interval keep their counts but no CPU time: {counted.Cpu.Note}");

        var unsupported = Copy(directory, path, "unsupported-cpu");
        Update(unsupported, "UPDATE SessionInfo SET CpuDatabaseVersion = 999");
        Check(IntervalAttribution.Analyze(unsupported, AttributionScope.Tick, tick).Cpu is
            { Availability: LatencyAvailability.Unavailable, Note: { } reason } && reason.Contains("couldn't be read", StringComparison.Ordinal),
            "An unreadable CPU database must not fail the event attribution.");

        // Trimming records where it deleted the events, and the samples before them, in CompleteFromQpc.
        var trimmed = Copy(directory, path, "trimmed-cpu");
        Update(trimmed, $"UPDATE SessionInfo SET CompleteFromQpc = {Q(102.5)}");
        var partial = IntervalAttribution.Analyze(trimmed, AttributionScope.Tick, tick);
        var cutoff = (SessionFile.ReadFrames(trimmed, tick).Single().StartMilliseconds!.Value + 2.5)
            .ToString("F3", CultureInfo.InvariantCulture);
        Check(partial.Cpu is { Availability: LatencyAvailability.Partial, Samples: 8 } &&
            partial.Cpu.Note!.Contains($"Trimming deleted the CPU samples before {cutoff} ms", StringComparison.Ordinal),
            $"A recorded cutoff inside the interval must make it partial: {partial.Cpu.Note}");

        var gone = Copy(directory, path, "gone-cpu");
        Update(gone, $"UPDATE SessionInfo SET CompleteFromQpc = {Q(141)}");
        Check(IntervalAttribution.Analyze(gone, AttributionScope.Region, region).Cpu is
            { Availability: LatencyAvailability.Unavailable, Samples: null, OnCpuMilliseconds: null },
            "An interval before the recorded cutoff must not report zero CPU.");

        // Trimming the samples alone keeps every sample from the first event kept, and records no cutoff: a tick the thread
        // wasn't sampled in, before the first sample left, is still complete.
        var idle = Copy(directory, path, "samples-trimmed");
        Update(SessionFile.CpuDatabasePath(idle), $"UPDATE CpuSessionInfo SET Trimmed = 1; DELETE FROM CpuSamples WHERE Qpc < {Q(270)}");
        var idleTick = SessionFile.ReadFrames(idle).Single(item => item.FrameNumber == 2).FrameId;
        Check(IntervalAttribution.Analyze(idle, AttributionScope.Tick, idleTick).Cpu is
            { Availability: LatencyAvailability.Available, Samples: 0, OnCpuMilliseconds: 0, Note: { } idleNote } &&
            idleNote.Contains("wasn't observed running", StringComparison.Ordinal) &&
            !idleNote.Contains("Trimming", StringComparison.Ordinal),
            "Samples trimmed without a recorded cutoff must not make a later idle tick look trimmed.");
    }

    // What the recording noted about its sampling: lost or left-out samples make every interval partial; compressed stacks,
    // which keep every sample with only its leaf frame, don't.
    private static void CpuNotes(string directory)
    {
        var lossy = WriteSession(Path.Combine(directory, "lossy.sqlite"), CpuFixture.Lossy);
        var (lossyTick, _, _) = Ids(lossy);
        Check(IntervalAttribution.Analyze(lossy, AttributionScope.Tick, lossyTick).Cpu is
            { Availability: LatencyAvailability.Partial, Samples: 9, Note: { } lossNote } &&
            lossNote.Contains("noted incomplete CPU sampling: The kernel's ETW session lost 3 events", StringComparison.Ordinal),
            "Sample loss the recording noted must make the CPU time partial.");
        var compressed = WriteSession(Path.Combine(directory, "compressed.sqlite"), CpuFixture.Compressed);
        var (compressedTick, _, _) = Ids(compressed);
        Check(IntervalAttribution.Analyze(compressed, AttributionScope.Tick, compressedTick).Cpu is
            { Availability: LatencyAvailability.Available, Samples: 9, Note: { } stackNote } &&
            stackNote.Contains("only its leaf frame", StringComparison.Ordinal) &&
            !stackNote.Contains("noted incomplete", StringComparison.Ordinal),
            "Compressed stacks lose frames, not samples, so the CPU time stays available.");
    }

    // While the session is recorded the result is provisional: the sampling interval is stored when it ends.
    private static void Provisional(string directory)
    {
        var path = Path.Combine(directory, "recording.sqlite");
        using var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace));
        var module = new SampledModule(ProcessId, @"C:\WinUIProfilerTests\Missing\Test.dll", ModuleBase, 0x10000, 0);
        writer.Process(1, new(Q(100), 100, ProcessId, UiThread, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
            [new("IsStart", true), new("FrameNumber", 0u)]));
        writer.Process(2, new(Q(101), 101, ProcessId, UiThread, XamlProvider.Xaml, false, "Layout/Start", 1, []));
        writer.Process(3, new(Q(109), 109, ProcessId, UiThread, XamlProvider.Xaml, false, "Layout/Stop", 2, []));
        writer.Process(4, new(Q(110), 110, ProcessId, UiThread, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
            [new("IsStart", false), new("FrameNumber", 0u)]));
        writer.PostSample(new(Q(105), ProcessId, UiThread, [new(module, ModuleBase + 0x1000)]), wait: true);
        Check(SpinWait.SpinUntil(() => writer.Status.StoredEvents == 4 && CpuProfileReader.ReadSampling(path)?.Samples == 1,
            TimeSpan.FromSeconds(10)), "The recording must store its events and sample.");
        var tick = SessionFile.ReadFrames(path).Single().FrameId;
        var recording = IntervalAttribution.Analyze(path, AttributionScope.Tick, tick);
        Check(recording is { Provisional: true, Cpu: { Availability: LatencyAvailability.Partial, Samples: 1, OnCpuMilliseconds: null } } &&
            recording.Cpu.Note!.Contains("isn't known yet", StringComparison.Ordinal) &&
            recording.Notes.Any(note => note.Contains("still being recorded", StringComparison.Ordinal)),
            $"A tick attributed while the session records must say the result is provisional: {recording.Cpu.Note}");
        writer.SetCpuSampling(new(1.0, false, 1, [module]), null);
        writer.Close("End of trace", 0, 0);
        var ended = IntervalAttribution.Analyze(path, AttributionScope.Tick, tick);
        Check(ended is { Provisional: false, Cpu: { Availability: LatencyAvailability.Available, Samples: 1, OnCpuMilliseconds: 1 } } &&
            !ended.Notes.Any(note => note.Contains("still being recorded", StringComparison.Ordinal)),
            "Once the recording ends, the same tick's attribution is final.");
    }

    // CPU Precise reads only an existing ETL of an imported trace, and says why not otherwise.
    private static void SchedulingLimits(string directory, string path, long tick)
    {
        Check(IntervalAttribution.Analyze(path, AttributionScope.Tick, tick, scheduling: true).Scheduling is
            { Availability: LatencyAvailability.Unavailable, Time: null, Note: { } noEtl } &&
            noEtl.Contains("doesn't name its ETL", StringComparison.Ordinal),
            "Scheduling without an ETL must be unavailable with its reason.");
        var missing = Copy(directory, path, "missing-etl");
        Update(missing, $"UPDATE SessionInfo SET EtlPath = '{Path.Combine(directory, "missing.etl")}'");
        var named = IntervalAttribution.Analyze(missing, AttributionScope.Tick, tick);
        Check(named.SchedulingIntervalId == $"frame:{tick}" &&
            named.Notes.Any(note => note.Contains($"(frame:{tick})", StringComparison.Ordinal)) &&
            IntervalAttribution.Analyze(missing, AttributionScope.Tick, tick, scheduling: true).Scheduling is
                { Availability: LatencyAvailability.Unavailable, Note: { } notFound } &&
            notFound.Contains("was not found", StringComparison.Ordinal),
            "A session naming its ETL must offer CPU Precise and report a missing ETL.");
        var live = Copy(directory, path, "live");
        Update(live, "UPDATE SessionInfo SET Coverage = 'Connection', Source = 'Live'");
        Check(IntervalAttribution.Analyze(live, AttributionScope.Tick, tick, scheduling: true).Scheduling!.Note!
            .Contains("live recordings don't keep an ETL", StringComparison.Ordinal),
            "Live recordings must say why scheduling isn't available.");
    }

    // The waits are added up by reason and by the thread that ended them. When a timer or device did, the thread is only what
    // the CPU ran then, and there's one group for each reason.
    private static void WaitsByCause(string path, long tick)
    {
        LatencySegment[] segments =
        [
            new(LatencyState.Running, 0, 100),
            new(LatencyState.Waiting, 100, 103, "Executive", 0, 0, ReadyingByInterrupt: true),
            new(LatencyState.Ready, 103, 150, null, 0, 0, ReadyingByInterrupt: true),
            new(LatencyState.Waiting, 150, 154, "Executive", 80, 9, ReadyingByInterrupt: true),
            new(LatencyState.Waiting, 154, 159, "DelayExecution", 80, 9, ReadyingByInterrupt: true),
            new(LatencyState.Waiting, 160, 170, "Executive", 80, 9, ReadyingProcessName: "service.exe"),
            new(LatencyState.Waiting, 170, 172, "Executive", 80, 9, ReadyingProcessName: "service.exe"),
            new(LatencyState.Waiting, 172, 175, "Executive", 80, 10, ReadyingProcessName: "service.exe"),
            new(LatencyState.Waiting, 175, 176, "UserRequest"),
        ];
        var waits = IntervalAttribution.WaitCauses(segments, 10);
        Check(waits.SequenceEqual(
        [
            new("Executive", 80, 9, 2, 12, "service.exe"),
            new("Executive", null, null, 2, 7, null, true),
            new("DelayExecution", null, null, 1, 5, null, true),
            new("Executive", 80, 10, 1, 3, "service.exe"),
            new("UserRequest", null, null, 1, 1),
        ]) && IntervalAttribution.WaitCauses(segments, 2).SequenceEqual(waits.Take(2)),
            $"A wait must count for what ended it:\n{string.Join('\n', waits)}");

        using var output = new StringWriter();
        AttributionCommand.Write(IntervalAttribution.Analyze(path, AttributionScope.Tick, tick) with
        {
            Scheduling = new(LatencyAvailability.Available, null, new(0, 0, 28, 0), waits)
        }, 10, scheduling: true, output);
        Check(string.Join('\n', output.ToString().ReplaceLineEndings("\n").Split('\n').Where(line => line.StartsWith("  Waiting ", StringComparison.Ordinal))) ==
            """
              Waiting 12.000 ms (2x): Executive, readied by PID 80 TID 9 (service.exe)
              Waiting 7.000 ms (2x): Executive, readied by a timer or device
              Waiting 5.000 ms (1x): DelayExecution, readied by a timer or device
              Waiting 3.000 ms (1x): Executive, readied by PID 80 TID 10 (service.exe)
              Waiting 1.000 ms (1x): UserRequest, readied by an unknown thread
            """.ReplaceLineEndings("\n"), $"The text output must say what ended the waits:\n{output}");
    }

    // A function that ran around the whole interval is on nearly all of its samples and on the thread's nearest ones on both
    // sides. The tick (100-120 ms) has 20 samples, and what's on them only, such as Tick, isn't.
    private static void EnclosingFunctions(string directory)
    {
        var path = Path.Combine(directory, "enclosing.sqlite");
        using (var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace)))
        {
            Tick(1, 100, true);
            Tick(2, 120, false);
            var module = new SampledModule(ProcessId, @"C:\WinUIProfilerTests\Missing\Test.dll", ModuleBase, 0x10000, 0);
            const ulong Main = 0x1000, Loop = 0x1100, Dispatch = 0x1200, Before = 0x1300, After = 0x1400, OnTick = 0x1500, Other = 0x1600;
            // The sixth nearest one before the tick doesn't count, nor do another thread's.
            Sample(80, UiThread, Other);
            foreach (var ms in new[] { 90, 92, 94, 96, 98.0 }) Sample(ms, UiThread, Main, Loop, Dispatch, Before);
            Sample(99.5, OtherThread, Other);
            Sample(100.5, UiThread, Main, Before, After, OnTick);
            Sample(101.5, UiThread, Main, Loop, Before, After, OnTick);
            for (var ms = 102.5; ms < 120; ms++) Sample(ms, UiThread, Main, Loop, Dispatch, Before, After, OnTick);
            Sample(121, OtherThread, Other);
            foreach (var ms in new[] { 125.0, 130 }) Sample(ms, UiThread, Main, Loop, Dispatch, After);
            writer.SetCpuSampling(new(1.0, false, 30, [module]), null);
            writer.Close("End of trace", 0, 0);
            Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");

            void Tick(long sequence, double ms, bool starts) => writer.Process(sequence, new(Q(ms), ms, ProcessId, UiThread, XamlProvider.Xaml,
                true, "CoreServices_Frame", 0, [new("IsStart", starts), new("FrameNumber", 0u)]));
            // From the outermost function to the one that ran.
            void Sample(double ms, int thread, params ulong[] stack) => writer.PostSample(new(Q(ms), ProcessId, thread,
                [.. stack.Reverse().Select(rva => new CodeFrame(module, ModuleBase + rva))]), wait: true);
        }

        foreach (var (rva, name) in new[] { (0x1000, "Main"), (0x1100, "Loop"), (0x1200, "Dispatch"), (0x1300, "Before"), (0x1400, "After"), (0x1500, "OnTick") })
            Update(SessionFile.CpuDatabasePath(path), $"UPDATE CodeAddresses SET Function = '{name}' WHERE Rva = {rva}");
        var tick = SessionFile.ReadFrames(path).Single().FrameId;
        Expect(path, "After=20, Before=20, Main=20 enclosing, OnTick=20, Loop=19 enclosing, Dispatch=18",
            "a function on 95% of the tick's samples and on all of the nearest ones runs around it");
        var trimmed = Copy(directory, path, "enclosing-trimmed");
        Update(trimmed, $"UPDATE SessionInfo SET CompleteFromQpc = {Q(99)}");
        Expect(trimmed, "After=20 enclosing, Before=20, Main=20 enclosing, OnTick=20, Loop=19 enclosing, Dispatch=18",
            "trimmed samples before the tick don't count");
        var last = Copy(directory, path, "enclosing-last");
        Update(SessionFile.CpuDatabasePath(last), $"DELETE FROM CpuSamples WHERE Qpc > {Q(120)}");
        Expect(last, "After=20, Before=20 enclosing, Main=20 enclosing, OnTick=20, Loop=19 enclosing, Dispatch=18",
            "one side is enough");
        var only = Copy(directory, last, "enclosing-only");
        Update(SessionFile.CpuDatabasePath(only), $"DELETE FROM CpuSamples WHERE Qpc < {Q(100)}");
        Expect(only, "After=20, Before=20, Main=20, OnTick=20, Loop=19, Dispatch=18", "without other samples it isn't known");

        // Neither Before nor After is on every nearest sample, but one of the module's functions without a name always is.
        var unnamed = Copy(directory, path, "enclosing-unnamed");
        Update(SessionFile.CpuDatabasePath(unnamed), "UPDATE CodeAddresses SET Function = NULL WHERE Function NOT IN ('Main', 'OnTick')");
        Expect(unnamed, "0x1300=20 -, 0x1400=20 -, Main=20 enclosing, OnTick=20, 0x1100=19 - enclosing, 0x1200=18 -", "each address is a function");
        Expect(unnamed, "?=20 - enclosing, Main=20 enclosing, OnTick=20", "functions without a name can be one", "--group-unnamed");
        var text = Invoke(["attribution", unnamed, "--tick", Id(tick), "--group-unnamed"], 0);
        Check(text.Contains("  Test.dll!?  (ran around the interval)", StringComparison.Ordinal) &&
            text.Contains("  Test.dll!Main  (ran around the interval)", StringComparison.Ordinal) &&
            text.Split("(ran around the interval)").Length == 3 && !text.Contains("0x1", StringComparison.Ordinal),
            $"The text marks the functions that ran around the interval:\n{text}");

        // Each inclusive function with its samples, a - without a name, and whether it's enclosing.
        void Expect(string session, string functions, string because, params string[] options)
        {
            using var json = JsonDocument.Parse(Invoke(["attribution", session, "--tick", Id(tick), "--json", .. options], 0));
            var cpu = json.RootElement.GetProperty("cpu");
            var actual = string.Join(", ", cpu.GetProperty("inclusive").EnumerateArray().Select(row =>
                $"{row.GetProperty("frame").GetString()?.Replace("Test.dll!", "", StringComparison.Ordinal) ?? "?"}=" +
                $"{row.GetProperty("samples")}{(row.GetProperty("named").GetBoolean() ? "" : " -")}" +
                (row.GetProperty("enclosing").GetBoolean() ? " enclosing" : "")));
            Check(actual == functions, $"{Path.GetFileName(session)} must have {functions}, as {because}, not {actual}.");
            Check(cpu.GetProperty("exclusive").EnumerateArray().Single() is var self && self.GetProperty("named").GetBoolean() &&
                self.GetProperty("samples").GetInt64() == 20 && !self.TryGetProperty("enclosing", out _),
                "Only the inclusive functions can run around the interval.");
        }
    }

    private static void Cli(string path, long tick, long region)
    {
        var text = Invoke(["attribution", path, "--tick", Id(tick)], 0);
        Check(text.Contains($"Tick {tick} on UI thread {UiThread}", StringComparison.Ordinal) &&
            text.Contains("elapsed 40.000 ms", StringComparison.Ordinal) &&
            text.Contains("Sampled CPU (Available): 9 samples = 9.000 ms on CPU (23%); 31.000 ms not observed running.",
                StringComparison.Ordinal) &&
            text.Contains("UIThreadWaitGPUWork [Microsoft-Windows-XAML, wait]: exclusive 10.000 ms (25%), sampled CPU 1.000 ms (1 sample)",
                StringComparison.Ordinal) &&
            text.Contains("Outside every phase: 6.000 ms (15%)", StringComparison.Ordinal) &&
            text.Contains("Runtime-reported waits: 10.000 ms", StringComparison.Ordinal) &&
            text.Contains($"     6      6.000 ms  {Work}", StringComparison.Ordinal) &&
            !text.Contains("Add --scheduling", StringComparison.Ordinal),
            $"The text output must show CPU, phases and waits:\n{text}");
        using (var json = JsonDocument.Parse(Invoke(["attribution", path, "--region", Id(region), "--json"], 0)))
        {
            var root = json.RootElement;
            Check(root.GetProperty("scope").GetString() == "Region" && root.GetProperty("elapsedMilliseconds").GetDouble() == 50 &&
                root.GetProperty("cpu").GetProperty("samples").GetInt64() == 11 &&
                root.GetProperty("phases").GetArrayLength() == 8 &&
                root.GetProperty("phases")[0].GetProperty("kind").GetString() == "Wait" &&
                root.GetProperty("unphased").GetProperty("milliseconds").GetDouble() == 13,
                "JSON must list every phase with its kind and the unphased time.");
        }

        Check(Invoke(["attribution", path, "--tick", Id(tick), "--top", "2"], 0)
                .Contains("... 5 more phases: exclusive 16.000 ms", StringComparison.Ordinal) &&
            Invoke(["attribution", "--help"], 0).Contains("--scheduling", StringComparison.Ordinal) &&
            Invoke(["--help"], 0).Contains("attribution", StringComparison.Ordinal),
            "--top must summarize the unlisted phases, and the usage must document the command.");
        foreach (string[] args in new[]
        {
            new[] { "attribution", path },
            ["attribution", path, "--tick", "1", "--region", "1"],
            ["attribution", path, "--tick", "0"],
            ["attribution", path, "--tick", "abc"],
            ["attribution", path, "--tick", "1", "--top", "0"],
            ["attribution", path, "--tick", "1", "--json", "--json"],
            ["attribution", Path.ChangeExtension(path, ".etl"), "--tick", "1"],
            ["attribution", path, "--frame", "1"],
        })
            Invoke(args, 2);
        Invoke(["attribution", path, "--tick", "999"], 3);
        Invoke(["attribution", path, "--tick", Id(tick)], 4, new(canceled: true));
    }

    // The Frames tab's text, from the app's own string formats.
    private static void Presentation(string directory, string path, long tick, long boundaryTick)
    {
        var resources = XDocument.Load(Path.Combine(AppContext.BaseDirectory, "MetricResources.resw")).Root!
            .Elements("data").ToDictionary(item => item.Attribute("name")!.Value, item => item.Element("value")!.Value);
        string Format(string key, object?[] values) => string.Format(CultureInfo.InvariantCulture, resources[key], values);
        var lines = AttributionPresentation.Lines(IntervalAttribution.Analyze(path, AttributionScope.Tick, tick), Format);
        Check(lines[0] == "Sampled CPU: 9.000 ms of 40.000 ms (23%) · not observed running: 31.000 ms · 9 samples" &&
            lines[1] == "UIThreadWaitGPUWork (runtime wait) · 10.000 ms exclusive (25%) · 1.000 ms sampled CPU · 10.000 ms inclusive · 1×" &&
            lines.Contains("Other phases: 1, 2.000 ms exclusive") &&
            lines.Contains("Outside every phase · 6.000 ms (15%) · 1.000 ms sampled CPU") &&
            lines.Contains("Runtime-reported waits: 10.000 ms") &&
            lines.Contains($"{Work} · 6 samples") &&
            lines.Any(line => line.Contains("not CPU time", StringComparison.Ordinal)),
            $"The Frames tab must show CPU, phases, waits and functions with their notes:\n{string.Join('\n', lines)}");
        var none = Copy(directory, path, "presentation-no-cpu");
        Update(none, "UPDATE SessionInfo SET CpuDatabaseVersion = NULL");
        var unsampled = AttributionPresentation.Lines(IntervalAttribution.Analyze(none, AttributionScope.Tick, tick), Format);
        Check(unsampled[0].StartsWith("Sampled CPU (Unavailable): The session has no CPU samples", StringComparison.Ordinal) &&
            unsampled[1] == "UIThreadWaitGPUWork (runtime wait) · 10.000 ms exclusive (25%) · 10.000 ms inclusive · 1×" &&
            unsampled.Contains("Outside every phase · 6.000 ms (15%)"),
            $"Without samples the Frames tab must not show sampled CPU as zero:\n{string.Join('\n', unsampled)}");
        var boundary = AttributionPresentation.Lines(IntervalAttribution.Analyze(path, AttributionScope.Tick, boundaryTick), Format);
        Check(boundary.Contains("Measure · 0.000 ms exclusive (0%) · 0.000 ms sampled CPU · 0.000 ms inclusive · 0× · " +
                "1 without a recorded start or stop") &&
            boundary.Contains("Session · 5.000 ms exclusive (50%) · 1.000 ms sampled CPU · 10.000 ms inclusive · 1×"),
            $"The Frames tab must say which phases had no recorded start or stop:\n{string.Join('\n', boundary)}");
    }

    // The MCP view reports the same attribution, and every statement it ran replays as listed, the CPU ones on the CPU database.
    private static void Mcp(McpTestContext context)
    {
        var path = WriteSession(Path.Combine(context.TempDirectory, "slow.sqlite"));
        var (tick, boundaryTick, region) = Ids(path);
        var result = ToolResults.Run(() => FrameTools.Frames(sessionPath: path, view: "attribution", tickId: tick));
        McpExpect.Equal("attribution", result.Text("view"), "The view");
        McpExpect.True(result.IsNull("provisional"), "A closed session's attribution isn't provisional");
        McpExpect.Equal(40.0, result.Double("elapsedMs"), "The elapsed time");
        var cpu = result.Property("sampledCpu");
        McpExpect.Equal(9L, cpu.Long("samples"), "The tick's CPU samples");
        McpExpect.Equal(31.0, cpu.Double("notObservedRunningMs"), "The time not observed running");
        McpExpect.Equal(Work, cpu.Items("selfFunctions")[0].Text("function"), "The hottest function");
        McpExpect.True(cpu.Items("totalFunctions")[0].Bool("enclosing"), "The function the tick ran in");
        McpExpect.True(cpu.Items("totalFunctions")[1].IsNull("enclosing"), "A function that's on some of its samples");
        var phase = result.Items("listedPhases")[0];
        McpExpect.Equal("UIThreadWaitGPUWork", phase.Text("name"), "The longest phase");
        McpExpect.Equal("Wait", phase.Text("kind"), "Its kind");
        McpExpect.Equal(6.0, result.Property("outsidePhases").Double("ms"), "Time outside every phase");
        McpExpect.Equal(10.0, result.Double("runtimeWaitMs"), "Runtime-reported waits");
        var queries = QueryTests.CheckQueries(result, "The tick attribution");
        McpExpect.True(queries.Any(query => !query.IsNull("files") &&
                query.Strings("files").Single() == SessionFile.CpuDatabasePath(path)),
            "The CPU statements are listed with the CPU database they ran on.");

        var limited = ToolResults.Run(() => FrameTools.Frames(sessionPath: path, view: "attribution", regionId: region, limit: 2));
        McpExpect.Equal(2, limited.Items("listedPhases").Count, "Listed phases");
        McpExpect.Equal(8L, limited.Long("phases"), "All phases");
        HasNote(limited, "Only the 2 of 8 phases");
        QueryTests.CheckQueries(limited, "The region attribution");

        var boundary = ToolResults.Run(() => FrameTools.Frames(sessionPath: path, view: "attribution", tickId: boundaryTick));
        var measure = boundary.Items("listedPhases").Single(item => item.Text("name") == "Measure");
        McpExpect.Equal(1L, measure.Long("unpaired"), "A stop without a recorded start");
        McpExpect.Equal(0L, measure.Long("occurrences"), "Its timed occurrences");
        QueryTests.CheckQueries(boundary, "The boundary tick's attribution");

        Contains(Error(() => FrameTools.Frames(sessionPath: path, view: "attribution")), "The error without an interval",
            "needs either tickId or regionId");
        Contains(Error(() => FrameTools.Frames(sessionPath: path, view: "attribution", tickId: tick, regionId: region)),
            "The error with both", "needs either tickId or regionId");
        Contains(Error(() => FrameTools.Frames(sessionPath: path, view: "attribution", tickId: 999)), "The error for a missing tick",
            "Tick 999 was not found");
        Contains(Error(() => FrameTools.Frames(sessionPath: path, view: "attribution", tickId: tick, offset: 1)),
            "The error for offset", "doesn't read offset");
    }

    // A real ETL's scheduling, mapped onto the phases of a tick placed on one of its UI-thread dispatches.
    internal static void RunTrace(string etlPath, int processId)
    {
        using var trace = TraceProcessor.Create(etlPath, new TraceProcessorSettings { AllowLostEvents = true });
        var metadata = trace.UseMetadata();
        var scheduling = trace.UseCpuSchedulingData();
        trace.Process();
        var activity = scheduling.Result.ThreadActivity.First(item => item.Process?.Id == processId &&
            item.Thread is not null && item.StartTime.HasValue && !item.StartTime.IsPartial &&
            item.StopTime.HasValue && !item.StopTime.IsPartial &&
            item.AsCpuThreadActivity2().Wait is { StartTime: { HasValue: true, IsPartial: false } });
        var start = activity.AsCpuThreadActivity2().Wait!.StartTime!.Value.Value.RawValue;
        var end = activity.StopTime.Value.RawValue;
        var frequency = (long)metadata.PerformanceCounterFrequency.Hertz;
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-AttributionTrace-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(processId, "AttributionTrace", null, frequency, start - frequency,
                SessionCoverage.Trace, etlPath)))
            {
                var thread = activity.Thread!.Id;
                long sequence = 0;
                void Store(long qpc, string name, int opcode, params EventField[] fields) =>
                    writer.Process(++sequence, new(qpc, (qpc - start) * 1000.0 / frequency, processId, thread, XamlProvider.Xaml,
                        opcode == 0, name, opcode, fields));
                Store(start, "CoreServices_Frame", 0, new("IsStart", true), new("FrameNumber", 1u));
                Store(start + (end - start) / 3, "Layout/Start", 1);
                Store(start + (end - start) * 2 / 3, "Layout/Stop", 2);
                Store(end, "CoreServices_Frame", 0, new("IsStart", false), new("FrameNumber", 1u));
                writer.Close("End of trace", 0, 0);
            }

            var tick = SessionFile.ReadFrames(path).Single().FrameId;
            var result = IntervalAttribution.Analyze(path, AttributionScope.Tick, tick, scheduling: true);
            var interval = SessionFile.ReadLatencyIntervals(path).Intervals.Single(item => item.Id == $"frame:{tick}");
            var direct = CpuPreciseAnalysis.Analyze(etlPath, processId, interval, null, default);
            var time = result.Scheduling!.Time!;
            var layout = result.Phases.Single(phase => phase.Name == "Layout");
            static double Sum(ScheduledTime value) =>
                value.RunningMilliseconds + value.ReadyMilliseconds + value.WaitingMilliseconds + value.UnknownMilliseconds;
            Check(result.SchedulingIntervalId == interval.Id && result.Scheduling.Availability != LatencyAvailability.Unavailable &&
                Math.Abs(time.RunningMilliseconds - direct.RunningMilliseconds) < 1e-6 &&
                Math.Abs(time.WaitingMilliseconds - direct.WaitingMilliseconds) < 1e-6 &&
                Math.Abs(time.ReadyMilliseconds - direct.ReadyMilliseconds) < 1e-6 &&
                Math.Abs(Sum(layout.Scheduling!) - layout.ExclusiveMilliseconds) < 1e-6 &&
                Math.Abs(Sum(result.Unphased.Scheduling!) - result.Unphased.Milliseconds) < 1e-6 &&
                Math.Abs(layout.Scheduling!.RunningMilliseconds + result.Unphased.Scheduling!.RunningMilliseconds -
                    direct.RunningMilliseconds) < 1e-6 &&
                Math.Abs(result.Scheduling.Waits.Sum(wait => wait.Milliseconds) - direct.WaitingMilliseconds) < 1e-6,
                "Scheduling must match CPU Precise on the original ETL and split each phase's exclusive time by state.");
            var text = Invoke(["attribution", path, "--tick", Id(tick), "--scheduling"], 0);
            Check(text.Contains("Scheduling (CPU Precise", StringComparison.Ordinal) && text.Contains("running ", StringComparison.Ordinal),
                $"The CLI must print the scheduling: {text}");
            Console.WriteLine($"Passed: real ETL PID {processId} attribution scheduling: running {time.RunningMilliseconds:F6} ms, " +
                $"ready {time.ReadyMilliseconds:F6} ms, waiting {time.WaitingMilliseconds:F6} ms, split across Layout and unphased time.");
        }
        finally
        {
            foreach (var database in new[] { path, SessionFile.CpuDatabasePath(path) })
                foreach (var file in new[] { database, database + "-wal", database + "-shm", database + "-journal" })
                    File.Delete(file);
        }
    }

    // Tick 0 (100-140 ms on the events' clock) nests layout, templates, a GPU wait, a flyout operation and an app marker
    // phase; region 1 starts at a navigation at 90 ms, the recording's time zero, with XAML parsing before the tick. Tick 1
    // (200-210 ms), and the region its navigation starts, lie inside an app marker phase from 195 to 215 ms and have phases
    // without a recorded start or stop and one that ends after the tick. Tick 2 (250-260 ms) has no phases; tick 3 is still
    // open. The UI thread's samples are 1 ms each, unless cpu stores the sampling as a recording does when its sampling
    // didn't start or lost events, a trace has no CPU profile or compressed stacks, or the sampling interval wasn't stored.
    private static string WriteSession(string path, CpuFixture cpu = CpuFixture.Sampled, bool tickStartLost = false)
    {
        using var writer = SessionWriter.Create(path, new(ProcessId, "AttributionTests", null, Frequency, 0, SessionCoverage.Trace));
        long sequence = 0;
        void Store(double ms, string name, int opcode = 0, EventField[]? fields = null, int thread = UiThread,
            XamlProvider provider = XamlProvider.Xaml, MarkerProvider? marker = null) =>
            writer.Process(++sequence, new(Q(ms), ms, ProcessId, thread, provider, opcode == 0 || marker is not null, name,
                opcode, fields ?? [], marker));
        EventField[] Frame(bool starts, uint number) => [new("IsStart", starts), new("FrameNumber", number)];
        EventField[] Flyout(bool starts) => [new("IsStart", starts), new("EventName", "MenuFlyout::ShowAt"), new("ObjectPointer", 0x10L)];

        Store(90, "FrameNavigating");
        Store(91, "ParseXaml/Start", 1);
        Store(94, "ParseXaml/Stop", 2);
        Store(100, "Frame/Start", 1);
        Store(100, "CoreServices_Frame", fields: Frame(true, 0));
        Store(101, "Layout/Start", 1);
        Store(102, "Measure/Start", 1);
        Store(103, "Measure/Start", 1, thread: OtherThread);
        Store(104, "Measure/Stop", 2, thread: OtherThread);
        Store(110, "Measure/Stop", 2);
        Store(111, "Arrange/Start", 1);
        Store(113, "Arrange/Stop", 2);
        Store(114, "Layout/Stop", 2);
        Store(115, "ApplyTemplate/Start", 1);
        Store(116, "ApplyTemplate/Start", 1);
        Store(118, "ApplyTemplate/Stop", 2);
        Store(120, "ApplyTemplate/Stop", 2);
        Store(120, "UIThreadWaitGPUWork/Start", 1);
        Store(122, "Texture2D/Start", 1, provider: XamlProvider.Direct3D11);
        Store(130, "UIThreadWaitGPUWork/Stop", 2);
        Store(131, "PerfXamlEvent", fields: Flyout(true));
        Store(135, "PerfXamlEvent", fields: Flyout(false));
        Store(136, "LoadData/Start", 1, provider: XamlProvider.Marker, marker: Contoso);
        Store(138, "LoadData/Stop", 2, provider: XamlProvider.Marker, marker: Contoso);
        Store(140, "Frame/Stop", 2);
        Store(140, "CoreServices_Frame", fields: Frame(false, 0));
        Store(195, "Session/Start", 1, provider: XamlProvider.Marker, marker: Contoso);
        if (!tickStartLost) Store(200, "CoreServices_Frame", fields: Frame(true, 1));
        Store(201, "FrameNavigating");
        Store(203, "Measure/Stop", 2);
        Store(205, "Arrange/Start", 1);
        Store(207, "BlockOnGPU/Start", 1);
        Store(209, "UIThreadWaitGPUWork/Stop", 2);
        Store(210, "CoreServices_Frame", fields: Frame(false, 1));
        Store(212, "Arrange/Stop", 2);
        Store(215, "Session/Stop", 2, provider: XamlProvider.Marker, marker: Contoso);
        Store(250, "CoreServices_Frame", fields: Frame(true, 2));
        Store(260, "CoreServices_Frame", fields: Frame(false, 2));
        Store(300, "CoreServices_Frame", fields: Frame(true, 3));

        var module = new SampledModule(ProcessId, @"C:\WinUIProfilerTests\Missing\Test.dll", ModuleBase, 0x10000, 0);
        CodeFrame At(ulong rva) => new(module, ModuleBase + rva);
        var samples = 0;
        void Sample(double ms, int thread, params ulong[] stack)
        {
            if (cpu is CpuFixture.NotStarted or CpuFixture.NoProfile) return;
            writer.PostSample(new(Q(ms), ProcessId, thread, [.. stack.Select(At)]), wait: true);
            samples++;
        }

        Sample(92.5, UiThread, 0x1100, 0x1000);
        Sample(99.5, UiThread, 0x1000);
        Sample(101.5, UiThread, 0x1000);
        foreach (var ms in new[] { 102.5, 103.5, 104.5, 105.5, 106.5 }) Sample(ms, UiThread, 0x1100, 0x1000);
        Sample(103.5, OtherThread, 0x1100, 0x1000);
        Sample(112.5, UiThread, 0x1100, 0x1000);
        Sample(125.5, UiThread, 0x1200, 0x1000);
        Sample(139.5, UiThread, 0x1000);
        Sample(150, UiThread, 0x1000);
        Sample(201, UiThread, 0x1000);
        Sample(280, UiThread, 0x1000);
        // As TargetConnection stores a sampling that couldn't start, and TraceReplay a trace without samples.
        if (cpu == CpuFixture.NotStarted) writer.SetCpuSampling(null, "CPU sampling needs an elevated (administrator) profiler.");
        else if (cpu == CpuFixture.NoInterval) writer.SetCpuSampling(null, null);
        else
        {
            var summary = new CpuSamplingSummary(1.0, cpu == CpuFixture.Compressed, samples, cpu == CpuFixture.NoProfile ? [] : [module]);
            writer.SetCpuSampling(summary, cpu switch
            {
                CpuFixture.Lossy => "The kernel's ETW session lost 3 events, so some CPU samples or their stacks are missing.",
                CpuFixture.Compressed => StackSampleCollector.TraceNote(summary),
                _ => null,
            });
        }

        writer.Close("End of trace", 0, 0);
        Check(writer.Failure is null, $"Fixture writing failed: {writer.Failure}");
        return path;
    }

    private static (long Tick, long BoundaryTick, long Region) Ids(string path)
    {
        var ticks = SessionFile.ReadFrames(path);
        return (ticks.Single(tick => tick.FrameNumber == 0).FrameId, ticks.Single(tick => tick.FrameNumber == 1).FrameId,
            SessionFile.ReadInterestingRows(path).Where(row => row.Type == InterestingRowType.Region)
                .OrderBy(row => row.StartSeq).First().RegionId!.Value);
    }

    private static string Phases(IntervalAttributionResult result) => string.Join("; ", result.Phases.Select(phase =>
        string.Create(CultureInfo.InvariantCulture, $"{phase.Provider} {phase.Name} {phase.Kind} {phase.Occurrences}x " +
            $"{phase.ExclusiveMilliseconds:0.###}/{phase.InclusiveMilliseconds:0.###} {phase.Samples}" +
            $"{(phase.Clipped > 0 ? $" c{phase.Clipped}" : "")}{(phase.Unpaired > 0 ? $" u{phase.Unpaired}" : "")}")));

    private static void ExpectInvalid(Action attribute, string text)
    {
        try
        {
            attribute();
        }
        catch (InvalidDataException error)
        {
            Check(error.Message.Contains(text, StringComparison.Ordinal), $"Unexpected rejection: {error.Message}");
            return;
        }

        throw new InvalidOperationException($"Expected a rejection saying '{text}'.");
    }

    private static string Frames(IReadOnlyList<CpuFrameSamples> frames) =>
        string.Join(" ", frames.Select(frame => $"{frame.Frame}={frame.Samples}"));

    private static long Q(double ms) => (long)Math.Round(ms * Frequency / 1000);

    private static string Id(long id) => id.ToString(CultureInfo.InvariantCulture);

    private static string Copy(string directory, string source, string name)
    {
        var path = Path.Combine(directory, name + ".sqlite");
        File.Copy(source, path);
        File.Copy(SessionFile.CpuDatabasePath(source), SessionFile.CpuDatabasePath(path));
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

    private static byte[][] Hashes(string path) =>
        [SHA256.HashData(File.ReadAllBytes(path)), SHA256.HashData(File.ReadAllBytes(SessionFile.CpuDatabasePath(path)))];

    private static string Invoke(string[] args, int expected, CancellationToken token = default)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var code = CliApplication.Run(args, output, error, token);
        Check(code == expected, $"Expected exit {expected}, got {code}: {string.Join(' ', args)}\n{output}\n{error}");
        if (expected != 0) Check(output.ToString().Length == 0, "A failed attribution must not print a partial result.");
        return output.ToString();
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
