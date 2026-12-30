// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Reflection;
using System.Reflection.PortableExecutable;
using System.Runtime.InteropServices;
using Microsoft.Data.Sqlite;
using Microsoft.Win32.SafeHandles;
using Microsoft.Windows.EventTracing;
using Microsoft.Windows.EventTracing.Cpu;
using Microsoft.Windows.EventTracing.Processes;
using WinUIProfiler.Cli;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Latency;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Symbols;

internal static class LatencyTests
{
    internal static void Run()
    {
        Presentation();
        ImageIdentities();
        WaitEnds();
        var clipped = CpuPreciseAnalysis.Summarize(10,
        [
            new(LatencyState.Ready, -5, 2), new(LatencyState.Running, 2, 5),
            new(LatencyState.Waiting, 5, 12)
        ]);
        Check(clipped.Availability == LatencyAvailability.Available && clipped.Segments.Count == 3 &&
            clipped.ReadyMilliseconds == 2 && clipped.RunningMilliseconds == 3 && clipped.WaitingMilliseconds == 5,
            "Scheduling states crossing either boundary must be clipped to the selected interval.");
        var gaps = CpuPreciseAnalysis.Summarize(10, [new(LatencyState.Running, 2, 5), new(LatencyState.Ready, 7, 8)]);
        Check(gaps.Availability == LatencyAvailability.Partial && gaps.UnknownMilliseconds == 6 &&
            gaps.WaitingMilliseconds == 0 && gaps.Segments.Sum(item => item.DurationMilliseconds) == 10,
            "Uncovered leading, internal and trailing time must be Unknown, not Waiting.");
        Check(CpuPreciseAnalysis.Summarize(10, []).Availability == LatencyAvailability.Unavailable,
            "No context-switch coverage must not produce successful CPU Precise analysis.");
        foreach (var degraded in new[]
        {
            CpuPreciseAnalysis.Summarize(10, [new(LatencyState.Running, 0, 10)], lostEvents: 1),
            CpuPreciseAnalysis.Summarize(10, [new(LatencyState.Running, 0, 10)], lostBuffers: 1),
            CpuPreciseAnalysis.Summarize(10, [new(LatencyState.Running, 0, 10)], hasReadyEvents: false)
        })
            Check(degraded.Availability == LatencyAvailability.Partial && !string.IsNullOrEmpty(degraded.Note),
                "Lost events/buffers or absent ready-thread evidence must be reported as partial.");
        var overlap = CpuPreciseAnalysis.Summarize(10,
            [new(LatencyState.Running, 0, 6), new(LatencyState.Ready, 5, 10)]);
        Check(overlap.Availability == LatencyAvailability.Partial && overlap.RunningMilliseconds == 5 &&
            overlap.ReadyMilliseconds == 4 && overlap.UnknownMilliseconds == 1 &&
            overlap.Note?.Contains("Overlapping") == true,
            "Conflicting native observations must preserve uncontested coverage and label only their intersection Unknown.");
        var tinyOverlap = CpuPreciseAnalysis.Summarize(10,
            [new(LatencyState.Running, 0, 10), new(LatencyState.Ready, 9.9999999, 9.99999995)]);
        Check(tinyOverlap.Availability == LatencyAvailability.Partial && tinyOverlap.UnknownMilliseconds > 0 &&
            tinyOverlap.ReadyMilliseconds == 0 &&
            Math.Abs(tinyOverlap.Segments.Sum(item => item.DurationMilliseconds) - 10) < 1e-12,
            "Even a tiny nested overlap must remain explicitly Unknown, without losing the enclosing interval's tail.");
        Throws<InvalidDataException>(() => CpuPreciseAnalysis.Summarize(10, [new(LatencyState.Running, double.NaN, 6)]));
        Throws<ArgumentOutOfRangeException>(() => CpuPreciseAnalysis.Summarize(0, []));

        CriticalPathNode nested = new("Running", "Leaf", 42, 7, 0, 1, [], []);
        for (var depth = 1; depth < 128; depth++)
            nested = new("Dependency", "Parent", 42, 7, 0, 1, [], [nested]);
        var deepResult = new LatencyResult(new("frame:deep", LatencyIntervalKind.Frame, "Deep CPA", 7,
            0, 10, 10_000, 0, 1, null), 42, "trace.etl",
            CpuPreciseAnalysis.Summarize(1, [new(LatencyState.Running, 0, 1)]),
            new(LatencyAvailability.Available, null, [nested]));
        using (var deepJson = JsonDocument.Parse(CliApplication.SerializeLatencyResult(deepResult),
            new JsonDocumentOptions { MaxDepth = 264 }))
        {
            var node = deepJson.RootElement.GetProperty("CriticalPath").GetProperty("Nodes")[0];
            var levels = 1;
            while (node.GetProperty("Children").GetArrayLength() > 0)
            {
                node = node.GetProperty("Children")[0];
                levels++;
            }

            Check(levels == 128 && node.GetProperty("Description").GetString() == "Leaf",
                "CLI JSON must preserve deep CPA dependency trees beyond the default JSON depth, including their leaf.");
        }

        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-LatencyTests-{Guid.NewGuid():N}.sqlite");
        const long zero = 9_000_000_000_000_000;
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "LatencyTests", null, 10_000, zero,
                SessionCoverage.Trace, path + ".etl")))
            {
                writer.Process(1, new(zero + 1000, 100, 42, 7, XamlProvider.Xaml, true, "FrameNavigating", 0, []));
                writer.Process(2, Frame(zero + 2000, 200, 7, 41, true));
                writer.Process(3, Frame(zero + 2500, 250, 7, 41, false));
                writer.Process(4, Frame(zero + 3000, 300, 9, 42, true));
                writer.Process(5, Frame(zero + 3800, 380, 9, 42, false));
                writer.Process(6, Frame(zero + 4000, 400, 7, 43, true));
                writer.Process(7, Frame(zero + 5000, 500, 8, 44, false));
            }
            var catalog = SessionFile.ReadLatencyIntervals(path);
            var frame = catalog.Intervals.Single(item => item.Kind == LatencyIntervalKind.Frame && item.CanAnalyze && item.ThreadId == 7);
            var scenario = catalog.Intervals.Single(item => item.Kind == LatencyIntervalKind.Scenario);
            Check(frame.StartQpc == zero + 2000 && frame.EndQpc == zero + 2500 &&
                frame.StartMilliseconds == 200 && frame.DurationMilliseconds == 50 && frame.ThreadId == 7,
                "A frame must keep exact raw QPC boundaries, distinct from recording-relative time.");
            Check(scenario.StartQpc == zero + 1000 && scenario.EndQpc == zero + 2500 && scenario.ThreadId == 7 &&
                scenario.DurationMilliseconds == 150, "A scenario must end on its own UI thread's next completed frame.");
            Check(catalog.Intervals.Any(item => item.CanAnalyze && item.ThreadId == 9) &&
                catalog.Intervals.Count(item => !item.CanAnalyze) == 2,
                "Multiple UI threads must remain distinct; missing frame endpoints must be disabled.");
            var between = SessionFile.ReadLatencyRange(path, 9, 260.05, 290).Intervals.Single();
            Check(between.CanAnalyze && between.Kind == LatencyIntervalKind.Range && between.ThreadId == 9 &&
                between.StartQpc == zero + 2601 && between.EndQpc == zero + 2900,
                "A time between the frames must be analyzed on the given thread, from the first to the last tick inside it.");
            Check(!SessionFile.ReadLatencyRange(path, 9, 290, 290).Intervals.Single().CanAnalyze,
                "A moment has no waits to analyze.");
            Throws<FileNotFoundException>(() => LatencyAnalysis.Analyze(catalog, frame.Id));
            Throws<ArgumentException>(() => LatencyAnalysis.Analyze(catalog, "frame:not-present"));
            Throws<InvalidOperationException>(() => LatencyAnalysis.Analyze(catalog,
                catalog.Intervals.First(item => !item.CanAnalyze).Id));

            var listed = Cli(["latency", path, "--json"], 0);
            using var json = JsonDocument.Parse(listed);
            Check(json.RootElement.GetProperty("Intervals").EnumerateArray().Any(item =>
                item.GetProperty("Id").GetString() == frame.Id && item.GetProperty("ThreadId").GetInt32() == 7),
                "The CLI interval catalog must expose stable selectors and the ending UI thread.");
            Cli(["latency", path, "--interval", frame.Id], 3);
            Cli(["latency", path, "--thread", "9", "--from-ms", "260", "--to-ms", "290"], 3);
            foreach (var invalid in new[]
            {
                new[] { "latency", path, "--pid", "42" },
                ["latency", path, "--thread", "9"], ["latency", path, "--start", "1"],
                ["latency", path, "--thread", "9", "--from-ms", "260"], ["latency", path, "--from-ms", "260", "--to-ms", "290"],
                ["latency", path, "--thread", "9", "--from-ms", "290", "--to-ms", "260"],
                ["latency", path, "--interval", frame.Id, "--thread", "9", "--from-ms", "260", "--to-ms", "290"],
                ["latency", path, "--markers", "markers.json"], ["latency", path, "--interval"],
                ["latency", path, "--json", "--json"], ["latency", path + ".etl"],
                ["latency", path + ".etl", "--pid", "0"], ["latency", path, "--symbol-path", ""]
            })
                Cli(invalid, 2);
            Cli(["latency", path, "--json"], 4, new CancellationToken(true));

            using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
            {
                connection.Open();
                using var command = connection.CreateCommand();
                command.CommandText = "UPDATE SessionInfo SET EndedUtc = NULL";
                command.ExecuteNonQuery();
                var unfinished = SessionFile.ReadLatencyIntervals(path);
                Check(unfinished.UnavailableReason is not null && unfinished.Intervals.All(item => !item.CanAnalyze) &&
                    !SessionFile.ReadLatencyRange(path, 9, 260, 290).Intervals.Single().CanAnalyze,
                    "An import still being written must not be analyzed.");
                command.CommandText = "UPDATE SessionInfo SET Coverage = 'Connection'";
                command.ExecuteNonQuery();
                Check(SessionFile.ReadLatencyIntervals(path).UnavailableReason?.Contains("live recordings") == true,
                    "Live SQLite recordings must not masquerade as original ETLs.");
            }
            Console.WriteLine("Passed: latency clocks, UI-thread interval selection, scheduling clipping/coverage and CLI validation.");
        }
        finally
        {
            foreach (var file in new[] { path, SessionFile.CpuDatabasePath(path) }
                .SelectMany(file => new[] { file, file + "-wal", file + "-shm", file + "-journal" })) File.Delete(file);
        }

        static ProfilerEvent Frame(long qpc, double ms, int thread, uint number, bool start) =>
            new(qpc, ms, 42, thread, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                [new("FrameNumber", number), new("IsStart", start)]);
    }

    private static void Presentation()
    {
        LatencySegment[] segments =
        [
            new(LatencyState.Waiting, 0, 4, "Executive", 80, 9, ["app!Wait"], ["service!Complete"]),
            new(LatencyState.Running, 4, 5, SwitchInStack: ["app!Render"]),
            new(LatencyState.Waiting, 5, 12, "DelayExecution", 81, 10)
        ];
        var waits = LatencyPresentation.FilterSegments(segments, LatencyState.Waiting, "", true);
        Check(waits.Count == 2 && ReferenceEquals(waits[0], segments[2]) && ReferenceEquals(waits[1], segments[0]),
            "Longest-first filtering must retain exact scheduling evidence without altering timestamps or ownership.");
        var restored = LatencyPresentation.FilterSegments(segments, null, "", false);
        Check(restored.SequenceEqual(segments), "Returning to all states must restore chronological order and all observations.");
        Check(LatencyPresentation.FilterSegments(segments, null, "SERVICE!complete", false).Single() == segments[0] &&
            LatencyPresentation.FilterSegments(segments, LatencyState.Waiting, "81", false).Single() == segments[2] &&
            LatencyPresentation.FilterSegments(segments, LatencyState.Running, "Executive", false).Count == 0,
            "Scheduling search must match readying symbols and process identity while respecting the selected state.");
        LatencySegment[] ended =
        [
            new(LatencyState.Waiting, 0, 4, "Executive", 80, 9, ReadyingProcessName: "service.exe"),
            new(LatencyState.Waiting, 4, 6, "Executive", 80, 9, ReadyingByInterrupt: true)
        ];
        Check(LatencyPresentation.FilterSegments(ended, null, "SERVICE.exe", false).Single() == ended[0] &&
            LatencyPresentation.FilterSegments(ended, null, "80", false).Single() == ended[0] &&
            LatencyPresentation.FilterSegments(ended, null, "9", false).Single() == ended[0] &&
            LatencyPresentation.FilterSegments(ended, null, "Executive", false).Count == 2,
            "Search must find the process that ended a wait by its name, but not what the CPU ran when a timer or device did.");

        CriticalPathNode match = new("CpuActivity", "Worker", 80, 9, -1, 4, ["service!Complete"], []);
        CriticalPathNode sibling = new("Wait", "Other wait", 81, 10, 4, 7, [], []);
        CriticalPathNode root = new("Wait", "UI dependency", 42, 7, 0, 12, [], [match, sibling]);
        var included = LatencyPresentation.FindDependencies([root], "SERVICE!complete")!;
        Check(included.Count == 2 && included.Contains(root) && included.Contains(match) && !included.Contains(sibling),
            "CPA search must preserve the matching cross-process dependency's ancestors, without unrelated branches.");
        Check(root.Children[0] == match && root.Children[1] == sibling && root.EndMilliseconds == 12,
            "Presentation search must not reorder the engine's causal hierarchy or modify inclusive durations.");
        Check(LatencyPresentation.FindDependencies([root], "not-present")!.Count == 0 &&
            LatencyPresentation.FindDependencies([root], "") is null,
            "An empty match set must not fall back to showing everything; clearing search must remove the filter.");
        Check(LatencyPresentation.ClampInspectorExtent(1600, 960, 280, 280) == 960 &&
            LatencyPresentation.ClampInspectorExtent(1600, 50, 280, 280) == 280 &&
            LatencyPresentation.ClampInspectorExtent(1600, 1500, 280, 280) == 1320,
            "A wide stack pane must accept the requested size while retaining readable minimum widths for both panes.");
        Check(LatencyPresentation.ClampInspectorExtent(600, 80, 120, 220) == 220 &&
            LatencyPresentation.ClampInspectorExtent(600, 550, 120, 220) == 480,
            "Stacked resizing must respect the inspector's actual minimum height without hiding the data pane.");
        Throws<ArgumentOutOfRangeException>(() => LatencyPresentation.ClampInspectorExtent(300, 200, 280, 280));
    }

    // The PDB of a function on a stack comes from the image's file, when that's still what was loaded. A trace has the path of
    // the image's volume, and no timestamp for a DLL that was loaded before the recording started.
    private static void ImageIdentities()
    {
        var path = typeof(LatencyTests).Assembly.Location;
        var written = File.GetLastWriteTimeUtc(path);
        var later = written.AddTicks(1);
        var expected = PeIdentity.Read(path);
        long stamp, size;
        using (var image = new PEReader(File.OpenRead(path)))
            (stamp, size) = (unchecked((uint)image.PEHeaders.CoffHeader.TimeDateStamp), image.PEHeaders.PEHeader!.SizeOfImage);
        var differentStamp = stamp == uint.MaxValue ? 1U : stamp + 1;
        var buffer = new char[1024];
        using (var file = File.OpenHandle(path)) GetFinalPathNameByHandleW(file, buffer, buffer.Length, VolumeNameNt);
        var device = new string(buffer).TrimEnd('\0');
        Check(device.StartsWith(@"\Device\", StringComparison.Ordinal), $"The test's own file must be on a volume: {device}");
        foreach (var name in new[] { path, device })
        {
            Check(expected is not null && CpuPreciseAnalysis.ReadImageIdentity(name, stamp, size, written) == expected &&
                CpuPreciseAnalysis.ReadImageIdentity(name, 0, size, later) == expected,
                $"The image that was loaded must supply the PDB identity for recorded scheduling stacks: {name}");
            Check(CpuPreciseAnalysis.ReadImageIdentity(name, differentStamp, size, later) is null &&
                CpuPreciseAnalysis.ReadImageIdentity(name, stamp, size + 1, later) is null &&
                CpuPreciseAnalysis.ReadImageIdentity(name, 0, size + 1, later) is null &&
                CpuPreciseAnalysis.ReadImageIdentity(name, 0, size, written) is null,
                "A changed image, or one without a recorded timestamp that isn't older than the recording, must not supply a PDB identity.");
        }
        Check(PeIdentity.LocalPath(@"\Device\Mup\server\share\App.dll") is null && !PeIdentity.IsOnDrive(@"\Device\Mup\server\share\App.dll"),
            "A server's file must not be read.");
    }

    // What ended a wait: a thread of a process, or a timer or device, whatever thread the CPU ran then.
    private static void WaitEnds()
    {
        Check(EndedBy("service.exe") == ("service.exe", null) && EndedBy("") == (null, null) && EndedBy(null) == (null, null) &&
            CpuPreciseAnalysis.Readying(Fake.Of<IReadyThreadEvent2>(("ReadyingThreadId", 9))) == (null, null) &&
            CpuPreciseAnalysis.Readying(null) == (null, null),
            "The readying process must have its name, and an unknown one none.");
        Check(EndedBy("service.exe", interrupt: true) == (null, true) && EndedBy("Idle", thread: 0) == (null, true) &&
            EndedBy("Idle", process: 0) == (null, true),
            "A deferred procedure call and the idle thread must count as a timer or device, and blame no process.");

        LatencySegment thread = new(LatencyState.Waiting, -1, 4, "Executive", 80, 9, ReadyingProcessName: "service.exe");
        LatencySegment interrupt = new(LatencyState.Waiting, 4, 12, "DelayExecution", 81, 10, ReadyingByInterrupt: true);
        Check(CliApplication.Describe(thread).EndsWith(" | Waiting | Executive | readying PID 80 TID 9 (service.exe)", StringComparison.Ordinal) &&
            CliApplication.Describe(thread with { ReadyingProcessName = null }).EndsWith(" | readying PID 80 TID 9", StringComparison.Ordinal) &&
            CliApplication.Describe(interrupt).EndsWith(" | Waiting | DelayExecution | readied by a timer or device", StringComparison.Ordinal),
            "The CLI must say what ended a wait.");
        using var json = JsonDocument.Parse(CliApplication.SerializeLatencyResult(new(new("frame:waits", LatencyIntervalKind.Frame, "Waits", 7,
            0, 10, 10_000, 0, 1, null), 42, "trace.etl", CpuPreciseAnalysis.Summarize(10, [thread, interrupt]),
            new(LatencyAvailability.Unavailable, null, []))));
        Check(string.Join('\n', json.RootElement.GetProperty("CpuPrecise").GetProperty("Segments").EnumerateArray().Select(segment =>
            string.Join(' ', new[] { "ReadyingProcessId", "ReadyingThreadId", "ReadyingProcessName", "ReadyingByInterrupt" }
                .Select(name => segment.GetProperty(name).GetRawText())))) == "80 9 \"service.exe\" null\n81 10 null true",
            $"JSON must have what ended each wait: {json.RootElement}");

        static (string?, bool?) EndedBy(string? name, int process = 80, int thread = 9, bool interrupt = false) =>
            CpuPreciseAnalysis.Readying(Fake.Of<IReadyThreadEvent2>(("IsExecutingDeferredProcedureCall", interrupt), ("ReadyingThreadId", thread),
                ("ReadyingProcess", Fake.Of<IProcess>(("Id", process), ("ImageName", name)))));
    }

    internal static void RunTrace(string etlPath, int processId, bool internalCpa = false)
    {
        using var trace = TraceProcessor.Create(etlPath, new TraceProcessorSettings { AllowLostEvents = true });
        var metadata = trace.UseMetadata();
        var scheduling = trace.UseCpuSchedulingData();
        trace.Process();
        var activity = scheduling.Result.ThreadActivity.First(item => item.Process?.Id == processId &&
            item.Thread is not null && item.StartTime.HasValue && !item.StartTime.IsPartial &&
            item.StopTime.HasValue && !item.StopTime.IsPartial &&
            item.AsCpuThreadActivity2().Wait is { StartTime: { HasValue: true, IsPartial: false } } &&
            item.AsCpuThreadActivity2().ReadyInterval is { StartTime: { HasValue: true, IsPartial: false } });
        var wait = activity.AsCpuThreadActivity2().Wait!;
        var start = wait.StartTime!.Value;
        var end = activity.StopTime;
        var interval = new LatencyInterval("frame:fixture", LatencyIntervalKind.Frame, "Native fixture interval",
            activity.Thread!.Id, start.Value.RawValue, end.Value.RawValue, (long)metadata.PerformanceCounterFrequency.Hertz,
            1000, 1000 + (double)(end.TotalMilliseconds - start.TotalMilliseconds), null);
        var result = CpuPreciseAnalysis.Analyze(etlPath, processId, interval, null, default);
        var expectedRunning = (double)(activity.StopTime.TotalMilliseconds - activity.StartTime.TotalMilliseconds);
        var expectedWaiting = (double)(wait.StopTime.TotalMilliseconds - start.TotalMilliseconds);
        var ready = activity.AsCpuThreadActivity2().ReadyInterval!;
        var expectedReady = (double)(ready.StopTime.TotalMilliseconds - ready.StartTime!.Value.TotalMilliseconds);
        Check(result.Availability != LatencyAvailability.Unavailable && result.UnknownMilliseconds < 0.00001 &&
            Math.Abs(result.RunningMilliseconds - expectedRunning) < 0.00001 &&
            Math.Abs(result.WaitingMilliseconds - expectedWaiting) < 0.00001 &&
            Math.Abs(result.ReadyMilliseconds - expectedReady) < 0.00001,
            "Native scheduling analysis must match TraceProcessor's exact wait/ready/run intervals on the original ETL clock.");
        Console.WriteLine($"Passed: real ETL PID {processId} TID {interval.ThreadId}, " +
            $"running {result.RunningMilliseconds:F6} ms, ready {result.ReadyMilliseconds:F6} ms, waiting {result.WaitingMilliseconds:F6} ms.");
        var following = scheduling.Result.ThreadActivity.Where(item => item.Process?.Id == processId &&
            item.Thread?.Id == interval.ThreadId && item.StopTime.HasValue && !item.StopTime.IsPartial &&
            item.StopTime.Value.RawValue >= interval.EndQpc).OrderBy(item => item.StopTime.Value.RawValue).Take(5).ToArray();
        var span = interval with { EndQpc = following[^1].StopTime.Value.RawValue };
        var spanning = CpuPreciseAnalysis.Analyze(etlPath, processId, span, null, default);
        var expectedSpanRunning = scheduling.Result.ThreadActivity.Where(item => item.Process?.Id == processId &&
            item.Thread?.Id == interval.ThreadId && item.StartTime.HasValue && !item.StartTime.IsPartial &&
            item.StopTime.HasValue && !item.StopTime.IsPartial).Sum(item =>
                (double)Math.Max(0, (decimal)Math.Min(span.EndQpc!.Value, item.StopTime.Value.RawValue) -
                    Math.Max(span.StartQpc!.Value, item.StartTime.Value.RawValue)) * 1000 / span.QpcFrequency);
        Check(spanning.RunningMilliseconds <= expectedSpanRunning + 0.00001 &&
            spanning.RunningMilliseconds + spanning.UnknownMilliseconds >= expectedSpanRunning - 0.00001 &&
            Math.Abs(spanning.Segments.Sum(item => item.DurationMilliseconds) - span.DurationMilliseconds!.Value) < 0.00001,
            "Multi-dispatch raw-QPC running time must lie within known running plus explicitly Unknown coverage, without double counting.");
        if (scheduling.Result.ThreadActivity.FirstOrDefault(item => item.Process?.Id == processId && item.StartTime.HasValue &&
            !item.StartTime.IsPartial && item.StopTime.HasValue && !item.StopTime.IsPartial && item.SwitchIn?.Stack is { } managedStack &&
            managedStack.Frames.Any(frame => frame.Symbol?.FunctionName.Contains("::", StringComparison.Ordinal) == true)) is { } managed)
        {
            var functions = CpuPreciseAnalysis.Analyze(etlPath, processId, interval with { ThreadId = managed.Thread!.Id,
                StartQpc = managed.StartTime.Value.RawValue, EndQpc = managed.StopTime.Value.RawValue }, null, default).Segments[0].SwitchInStack!;
            Check(functions.Count == managed.SwitchIn.Stack.Frames.Count && !functions.Any(function =>
                function.Contains("::", StringComparison.Ordinal) || function.EndsWith(" 0x0", StringComparison.Ordinal)),
                $"C# functions on a stack must be named as in the CPU samples: {string.Join('\n', functions)}");
            Console.WriteLine("Passed: C# functions on scheduling stacks have the names they have in the CPU samples.");
        }
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-LatencyNative-{Guid.NewGuid():N}.sqlite");
        var sampledPath = Path.ChangeExtension(path, "samples.sqlite");
        var emptySymbols = Path.ChangeExtension(path, "symbols");
        try
        {
            using (var writer = SessionWriter.Create(path, new(processId, "LatencyNative", null,
                interval.QpcFrequency, interval.StartQpc - interval.QpcFrequency, SessionCoverage.Trace, etlPath)))
            {
                writer.Process(1, Frame(interval.StartQpc!.Value, 1000, true));
                writer.Process(2, Frame(interval.EndQpc!.Value, 1000 + interval.DurationMilliseconds!.Value, false));
                writer.PostSample(new(interval.StartQpc.Value, processId, interval.ThreadId, [new(null, 0x1234)]), wait: true);
            }
            var selected = SessionFile.ReadLatencyIntervals(path).Intervals.Single(item => item.CanAnalyze);
            var databaseHashes = new[] { path, SessionFile.CpuDatabasePath(path) }
                .ToDictionary(file => file, file => SHA256.HashData(File.ReadAllBytes(file)));
            using var json = JsonDocument.Parse(Cli(["latency", path, "--interval", selected.Id, "--json"], 0));
            var cpu = json.RootElement.GetProperty("CpuPrecise");
            Check(Math.Abs(cpu.GetProperty("RunningMilliseconds").GetDouble() - expectedRunning) < 0.00001 &&
                cpu.GetProperty("Segments").GetArrayLength() > 0 &&
                json.RootElement.GetProperty("Interval").GetProperty("ThreadId").GetInt32() == interval.ThreadId,
                "The CLI must use the same native analysis and retain the interval's ending UI thread in JSON.");
            string Text(double number) => number.ToString("R", System.Globalization.CultureInfo.InvariantCulture);
            using var range = JsonDocument.Parse(Cli(["latency", path, "--thread", Text(interval.ThreadId), "--from-ms", "1000",
                "--to-ms", Text(1000 + interval.DurationMilliseconds!.Value), "--json"], 0));
            Check(Math.Abs(range.RootElement.GetProperty("CpuPrecise").GetProperty("RunningMilliseconds").GetDouble() - expectedRunning) < 0.00001 &&
                range.RootElement.GetProperty("Interval").GetProperty("Kind").GetString() == "Range",
                "The time of a frame must have the same scheduling whether it's selected as a frame or as a range.");
            using var noData = new StringWriter();
            using var reason = new StringWriter();
            Check(CliApplication.Run(["latency", path, "--thread", "1", "--from-ms", "1000", "--to-ms", "1001", "--json"], noData, reason, default) == 3 &&
                reason.ToString().Contains("no scheduling data for this thread", StringComparison.Ordinal),
                "A thread without scheduling data must say why, also next to JSON.");
            Check(databaseHashes.All(pair => SHA256.HashData(File.ReadAllBytes(pair.Key)).SequenceEqual(pair.Value)),
                "CPU Precise/CPA analysis must not modify either the session database or its sampled CPU sidecar.");
            var cpa = json.RootElement.GetProperty("CriticalPath");
            if (internalCpa)
                Check(cpa.GetProperty("Availability").GetString() == "Unavailable" &&
                    cpa.GetProperty("Nodes").GetArrayLength() == 0 &&
                    cpa.GetProperty("Note").GetString() is { } prerequisite &&
                    (prerequisite.Contains("MissingDpcData", StringComparison.Ordinal) ||
                        prerequisite.Contains("Two info sources disagree on the number of processors", StringComparison.Ordinal)),
                    $"The actual internal engine must report the legacy fixture's missing DPC or incompatible processor metadata, not a public stub or invented path. Actual: {cpa}");
            else
                Check(cpa.GetProperty("Availability").GetString() == "Unavailable" &&
                    cpa.GetProperty("Note").GetString()?.Contains("requires the internal CPA module") == true,
                    "Community builds must retain public CPU Precise without loading private CPA.");
            Console.WriteLine("Passed: native latency CLI JSON and " + (internalCpa ? "internal CPA missing-prerequisite reporting." : "community CPA isolation."));
            var temporaryImports = Directory.GetDirectories(Path.GetTempPath(), "WinUIProfiler-Latency-*").ToHashSet();
            using var importedOutput = new StringWriter();
            using var importedError = new StringWriter();
            var importedCode = CliApplication.Run(
                ["latency", etlPath, "--pid", processId.ToString(System.Globalization.CultureInfo.InvariantCulture), "--json"],
                importedOutput, importedError, default);
            using var importedCatalog = JsonDocument.Parse(importedOutput.ToString());
            Check(importedCode == (importedCatalog.RootElement.GetProperty("UnavailableReason").ValueKind == JsonValueKind.Null &&
                importedCatalog.RootElement.GetProperty("Intervals").GetArrayLength() > 0 ? 0 : 3),
                $"ETL listing must report whether the native fixture contains analyzable WinUI intervals: {importedError}");
            Check(!Directory.GetDirectories(Path.GetTempPath(), "WinUIProfiler-Latency-*").Except(temporaryImports).Any(),
                "ETL interval listing must remove its temporary session, sampled CPU sidecar and SQLite journals.");
            Directory.CreateDirectory(emptySymbols);
            using var recorded = JsonDocument.Parse(Cli(
                ["record", etlPath, "--pid", processId.ToString(System.Globalization.CultureInfo.InvariantCulture),
                    "--out", sampledPath, "--symbol-path", emptySymbols, "--json"], 0));
            if (CpuProfileReader.ReadSampling(sampledPath) is { Samples: > 0 } sampling)
            {
                Check(sampling.SymbolizedUtc is not null && sampling.SymbolPath is not null &&
                    recorded.RootElement.GetProperty("Symbolization").ValueKind == JsonValueKind.Object,
                    "Record --json must honor the supplied symbol path and persist the symbolization metadata, not return early.");
                Console.WriteLine("Passed: recorded CPU samples are symbolized and reported consistently in JSON mode.");
            }

            ProfilerEvent Frame(long qpc, double ms, bool starts) =>
                new(qpc, ms, processId, interval.ThreadId, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("FrameNumber", 1U), new("IsStart", starts)]);
        }
        finally
        {
            foreach (var file in new[] { path, sampledPath }.SelectMany(file => new[] { file, SessionFile.CpuDatabasePath(file) }).SelectMany(file =>
                new[] { file, file + "-wal", file + "-shm", file + "-journal" })) File.Delete(file);
            if (Directory.Exists(emptySymbols)) Directory.Delete(emptySymbols, recursive: true);
        }
    }

    internal static void RunSymbolCancellation(string etlPath, int processId)
    {
        LatencyInterval interval;
        using (var trace = TraceProcessor.Create(etlPath, new TraceProcessorSettings { AllowLostEvents = true }))
        {
            var metadata = trace.UseMetadata();
            var scheduling = trace.UseCpuSchedulingData();
            trace.UseSymbols();
            trace.Process();
            var activity = scheduling.Result.ThreadActivity.First(item => item.Process?.Id == processId &&
                item.Thread is not null && item.StartTime.HasValue && !item.StartTime.IsPartial &&
                item.StopTime.HasValue && !item.StopTime.IsPartial && item.StopTime.Value.RawValue > item.StartTime.Value.RawValue &&
                item.SwitchIn?.Stack?.Frames.Any(frame => frame.Symbol is null && frame.Image?.Pdb is { Id: var id } && id != Guid.Empty) == true);
            interval = new("frame:symbol-cancel", LatencyIntervalKind.Frame, "Symbol cancellation fixture", activity.Thread!.Id,
                activity.StartTime.Value.RawValue, activity.StopTime.Value.RawValue,
                (long)metadata.PerformanceCounterFrequency.Hertz, null, null, null);
        }
        var cache = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-PreciseSymbolCancel-{Guid.NewGuid():N}");
        using var serverLifetime = new CancellationTokenSource();
        using var analysisLifetime = new CancellationTokenSource();
        var requested = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        var server = Task.Run(async () =>
        {
            try
            {
                using var client = await listener.AcceptTcpClientAsync(serverLifetime.Token);
                await using var stream = client.GetStream();
                var buffer = new byte[4096];
                var count = await stream.ReadAsync(buffer, serverLifetime.Token);
                if (count > 0) requested.TrySetResult();
                await Task.Delay(Timeout.Infinite, serverLifetime.Token);
            }
            catch (OperationCanceledException) when (serverLifetime.IsCancellationRequested) { }
        });
        Task<CpuPreciseResult>? analysis = null;
        try
        {
            var port = ((IPEndPoint)listener.LocalEndpoint).Port;
            analysis = Task.Run(() => CpuPreciseAnalysis.Analyze(etlPath, processId, interval,
                $"srv*{cache}*http://127.0.0.1:{port}", analysisLifetime.Token));
            requested.Task.WaitAsync(TimeSpan.FromSeconds(30)).GetAwaiter().GetResult();
            analysisLifetime.Cancel();
            Throws<OperationCanceledException>(() => analysis.WaitAsync(TimeSpan.FromSeconds(5)).GetAwaiter().GetResult());
            Console.WriteLine("Passed: CPU Precise cancellation interrupts an actual stalled symbol-server request.");
        }
        finally
        {
            analysisLifetime.Cancel();
            serverLifetime.Cancel();
            listener.Stop();
            server.GetAwaiter().GetResult();
            if (analysis is not null)
            {
                try { analysis.WaitAsync(TimeSpan.FromSeconds(10)).GetAwaiter().GetResult(); }
                catch (OperationCanceledException) when (analysisLifetime.IsCancellationRequested) { }
            }
            if (Directory.Exists(cache)) Directory.Delete(cache, recursive: true);
        }
    }

    private static string Cli(string[] arguments, int expectedCode, CancellationToken token = default)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var code = CliApplication.Run(arguments, output, error, token);
        Check(code == expectedCode, $"CLI {string.Join(" ", arguments)} returned {code}, expected {expectedCode}: {error}");
        return output.ToString();
    }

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

    // An object of TraceProcessor's that has only the given properties; the others have their type's default value.
    private class Fake : DispatchProxy
    {
        private Dictionary<string, object?> values = [];

        internal static T Of<T>(params (string Property, object? Value)[] values) where T : class
        {
            var fake = Create<T, Fake>();
            ((Fake)(object)fake).values = values.ToDictionary(item => $"get_{item.Property}", item => item.Value);
            return fake;
        }

        protected override object? Invoke(MethodInfo? method, object?[]? arguments) =>
            values.TryGetValue(method!.Name, out var value) ? value
                : method.ReturnType.IsValueType ? Activator.CreateInstance(method.ReturnType) : null;
    }

    private const uint VolumeNameNt = 2;

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern uint GetFinalPathNameByHandleW(SafeFileHandle file, [Out] char[] path, int length, uint flags);
}
