// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Launch;
using WinUIProfiler.Engine.Storage;

// What a recorded trace's session says about its process's launch: from the kernel's event for the creation, or from the
// creation time and launcher given for it.
internal static class TraceLaunchTests
{
    // Its zero is at 100 s of the performance counter.
    private static readonly TraceClock Clock = new(10_000_000, true, 1_000_000_000, new(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc));

    internal static void Run()
    {
        ClockConversion();
        KernelFlags();
        Creations();
        ReusedProcessId();
        AttachedTrace();
        RecordCommand();
    }

    private static void ClockConversion()
    {
        var slow = Clock with { Frequency = 3_579_545 };
        Check(Clock.ToQpc(Clock.StartUtc.AddSeconds(1.5)) == 1_015_000_000 && Clock.ToQpc(Clock.StartUtc.AddTicks(-1)) == 999_999_999 &&
            Clock.ToMilliseconds(1_015_000_000) == 1_500 && slow.ToQpc(Clock.StartUtc.AddSeconds(2)) == 1_007_159_090,
            "A UTC time must be placed on the trace's clock.");
        Check(Clock.ToQpc(Clock.StartUtc.AddSeconds(-101)) is null, "A time before the clock started isn't on it.");
        var ended = Clock with { EndUtc = Clock.StartUtc.AddSeconds(10) };
        Check(new KnownLaunch(ended, Clock.StartUtc.AddSeconds(9), null).CreatedQpc == 1_090_000_000 &&
            new KnownLaunch(ended, Clock.StartUtc.AddSeconds(11), null).CreatedQpc is null, "No process in a trace was created after it.");
    }

    private static void KernelFlags()
    {
        var flags = new TraceKernelFlags();
        flags.Add(0x01000003);
        Check(!flags.ImagesRecorded, "Process, thread and sampling events alone must not count as image loads.");
        flags.Add(0x01000007);
        flags.Add(0);
        Check(flags.ImagesRecorded, "The image load flag must count, whatever a later event says.");
        Check(!flags.HardFaultsRecorded, "Process, thread, image and sampling events alone must not count as hard faults.");
        flags.Add(0x2000);
        flags.Add(0);
        Check(flags.HardFaultsRecorded, "The hard fault flag must count, whatever a later event says.");
        Console.WriteLine("Passed: a trace's clock and the kernel events it was recorded with.");
    }

    // Process 200 was created at 5 s by the service 900 for the launcher 100.
    private static void Creations()
    {
        var utc = Clock.StartUtc.AddSeconds(5);
        KnownLaunch both = new(Clock, utc, 100), time = new(Clock, utc, null), launcher = new(Clock, null, 100);
        Action<LaunchWatcher>[] launch = [LauncherEvent(100, 4_950), LauncherEvent(900, 4_960), Created(200, 900, 5_000.2), FirstEvent(5_100)];
        Action<LaunchWatcher>[] withoutKernel = [launch[0], launch[1], launch[3]];
        Action<LaunchWatcher>[] earlierToo = [Created(200, 900, 1_000), .. launch];
        var later = time with { Clock = Clock with { EndUtc = Clock.StartUtc.AddSeconds(10) }, CreatedUtc = Clock.StartUtc.AddHours(1) };
        foreach (var (name, known, trace, expected) in new[]
        {
            ("only the kernel's event", null, launch, "1050002000 by 900: 900@4960"),
            ("the kernel's event and the creation time", time, launch, "1050002000 by 900: 900@4960"),
            ("the kernel's event and a launcher", launcher, launch, "1050002000 by 100: 100@4950"),
            ("the kernel's event, the creation time and a launcher", both, launch, "1050002000 by 100: 100@4950"),
            ("only the creation time", time, withoutKernel, "1050000000 by :"),
            ("the creation time and a launcher", both, withoutKernel, "1050000000 by 100: 100@4950"),
            ("a launcher, but no creation", launcher, withoutKernel, " by :"),
            ("the kernel's event for an earlier process too", both, earlierToo, "1050002000 by 100: 100@4950"),
            ("the kernel's event for an earlier process only", both, [earlierToo[0], .. withoutKernel], "1050000000 by 100: 100@4950"),
            ("a creation time after the trace", later, withoutKernel, " by :"),
            ("the kernel's event and a creation time after the trace", later, launch, " by :")
        })
        {
            TraceProcessStart? start = null;
            var events = new List<string>();
            var watcher = new LaunchWatcher(200, value => start = value,
                launcherEvent => events.Add($" {launcherEvent.ProcessId}@{launcherEvent.RelativeMilliseconds:R}"), known);
            foreach (var step in trace)
            {
                step(watcher);
            }

            watcher.Complete();
            var actual = $"{start?.Qpc} by {start?.LauncherProcessId}:{string.Concat(events)}";
            Check(actual == expected, $"With {name}, the launch must be '{expected}', not '{actual}'.");
        }

        Console.WriteLine("Passed: a trace's launch from the kernel's event, a given creation time and a given launcher.");
    }

    private static void ReusedProcessId()
    {
        var watcher = new LaunchWatcher(200, null, _ => { }, new(Clock, Clock.StartUtc.AddSeconds(5), null));
        Created(200, 900, 1_000)(watcher);
        Check(!watcher.IsProcess(1_500) && watcher.IsProcess(5_000), "An earlier process's events with the same ID aren't the process's.");
        FirstEvent(5_100)(watcher);
        Created(200, 900, 9_000)(watcher);
        Check(watcher.IsProcess(8_999) && !watcher.IsProcess(9_001) &&
            !watcher.IsProcessAtFileTime(Clock.StartUtc.AddSeconds(9.5).ToFileTimeUtc()),
            "A later process's events with the same ID aren't the process's.");
        var clockSetBack = new LaunchWatcher(200, null, _ => { }, new(Clock with { EndUtc = Clock.StartUtc.AddSeconds(10) },
            Clock.StartUtc.AddHours(1), null));
        Check(clockSetBack.IsProcess(500), "A creation time after the trace must not leave out the process's events.");
        Created(200, 900, 1_000)(clockSetBack);
        Check(!clockSetBack.IsProcess(1_500), "The events of a process created at another time aren't the process's.");
        var unknown = new LaunchWatcher(200, null, _ => { });
        Created(200, 900, 1_000)(unknown);
        Created(200, 900, 9_000)(unknown);
        Check(unknown.IsProcess(500) && unknown.IsProcess(9_001), "Without a creation time, every event with the ID counts.");
        Console.WriteLine("Passed: a given creation time tells the process from others that had its ID.");
    }

    // A trace that started after its process's creation doesn't have its launch, though it knows the creation time.
    private static void AttachedTrace()
    {
        foreach (var attached in new[] { false, true })
        {
            var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-TraceLaunch-{Guid.NewGuid():N}.sqlite");
            try
            {
                using (var writer = SessionWriter.Create(path, new(200, null, Clock.StartUtc.AddSeconds(attached ? -1 : 1), Clock.Frequency,
                    null, SessionCoverage.Trace, @"C:\trace.etl", 100, TraceStartQpc: Clock.StartQpc)))
                {
                    writer.SetProcessStart(new(Clock.StartQpc + (attached ? -10_000_000 : 10_000_000), "Contoso", null, null));
                    for (var index = 0; index < 4; index++)
                    {
                        writer.Process(index + 1, new(Clock.StartQpc + 20_000_000 + index * 100_000, 2_000 + index * 10, 200, 1, XamlProvider.Xaml,
                            true, "CoreServices_Frame", 0, [new("FrameNumber", (uint)(1 + index / 2)), new("IsStart", index % 2 == 0)]));
                    }
                }

                var info = SessionFile.ReadInfo(path);
                Check(info is { ProcessName: "Contoso", LauncherProcessId: 100, StartQpc: 1_020_000_000, QpcFrequency: 10_000_000,
                        CompleteFromQpc: null, HardFaultsRecorded: false } && info.Attached == attached &&
                    info.ProcessStartMilliseconds == (attached ? -3_000 : -1_000) &&
                    info.ProcessCreatedUtc == Clock.StartUtc.AddSeconds(attached ? -1 : 1),
                    $"The session must say how its process was launched (attached {attached}): {info}");
                var timeline = new LaunchTimelineReader(path, MarkerConfig.Default).Read();
                Check(timeline.Origin == LaunchOrigin.ProcessCreated && timeline.Notes.HasFlag(LaunchNotes.Attached) == attached &&
                    timeline.RecordingStartMilliseconds == (attached ? 1_000 : null) &&
                    timeline.Milestones.Any(milestone => milestone.Definition.BuiltIn == BuiltInMilestone.FirstFrameDrawn) != attached,
                    $"The launch timeline must not take a later frame for the launch's (attached {attached}).");
                using var connection = new SqliteConnection($"Data Source={path};Pooling=False");
                connection.Open();
                using var command = connection.CreateCommand();
                command.CommandText = "SELECT MeasuredFrom || ' ' || Ms FROM LaunchSummary WHERE Position = 1";
                var first = (string?)command.ExecuteScalar();
                Check(first == (attached ? "RecordingStart 10.0" : "ProcessStart 1010.0"),
                    $"LaunchSummary must measure only from a creation the trace recorded (attached {attached}): {first}");
            }
            finally
            {
                Delete(path);
            }
        }

        Console.WriteLine("Passed: a trace that started after its process's creation doesn't time the launch from it.");
    }

    // The record and launch commands on a real trace of this process, which has no kernel events.
    private static void RecordCommand()
    {
        var trace = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-TraceLaunch-{Guid.NewGuid():N}.etl");
        var session = Path.ChangeExtension(trace, ".sqlite");
        var markers = Path.ChangeExtension(trace, ".json");
        var provider = Guid.Parse("0f9d6b4e-8c1a-4b7e-a2d3-5e6f7a8b9c0d");
        try
        {
            using var process = Process.GetCurrentProcess();
            var created = process.StartTime.ToFileTimeUtc();
            File.WriteAllText(markers, $$"""
                {
                  "version": 1,
                  "providers": [{ "name": "Contoso.Launch", "guid": "{{provider}}" }],
                  "milestones": [
                  { "builtin": "ProcessCreated" },
                  { "label": "Ready", "provider": "Contoso.Launch", "event": "Ready" }
                  ]
                }
                """);
            long before = 0, after = 0;
            PrivateTrace.Record(trace, [(provider, 0)], () =>
            {
                before = Stopwatch.GetTimestamp();
                PrivateTrace.Write(provider, "Contoso.Launch", "Ready");
                after = Stopwatch.GetTimestamp();
            });
            var age = (DateTime.UtcNow - DateTime.FromFileTimeUtc(created) - Stopwatch.GetElapsedTime(after)).TotalMilliseconds;

            string[] input = ["record", trace, "--out", session, "--markers", markers], record = [.. input, "--pid", $"{Environment.ProcessId}"];
            var info = Json([.. record, "--json"]).GetProperty("Session");
            Delete(session);
            Check(info.GetProperty("ProcessStartMilliseconds").ValueKind == JsonValueKind.Null &&
                info.GetProperty("ProcessCreatedUtc").ValueKind == JsonValueKind.Null && !info.GetProperty("HardFaultsRecorded").GetBoolean() &&
                info.GetProperty("StartQpc").GetInt64() >= before && info.GetProperty("StartQpc").GetInt64() <= after &&
                info.GetProperty("QpcFrequency").GetInt64() == Stopwatch.Frequency, $"A trace without kernel events: {info}");

            info = Json([.. record, "--creation-time", $"{created}", "--launcher", "4", "--json"]).GetProperty("Session");
            Check(info.GetProperty("ProcessCreatedUtc").GetDateTime().ToFileTimeUtc() == created &&
                info.GetProperty("LauncherProcessId").GetInt32() == 4 &&
                Math.Abs(info.GetProperty("ProcessStartMilliseconds").GetDouble() + age) < 1_000,
                $"The creation time and launcher given for a trace, {age} ms before its event: {info}");
            var launch = Json(["launch", session, "--markers", markers, "--json"]);
            Check(launch.GetProperty("Origin").GetString() == "ProcessCreated" && launch.GetProperty("Notes").GetString() == "Attached" &&
                launch.GetProperty("RecordingStartMilliseconds").GetDouble() > 0 &&
                launch.GetProperty("Milestones").EnumerateArray().Select(milestone => milestone.GetProperty("Label").GetString())
                    .SequenceEqual(["Process created", "Ready"]), $"The launch from the given creation time: {launch}");
            Delete(session);

            using var output = new StringWriter();
            using var error = new StringWriter();
            Check(CliApplication.Run([.. record, "--creation-time", $"{created + TimeSpan.TicksPerHour}"], output, error, default) == 0 &&
                error.ToString().Contains("can't be placed", StringComparison.Ordinal) &&
                SessionFile.ReadInfo(session) is { StoredEvents: 1, ProcessStartMilliseconds: null },
                $"A creation time after the trace must be reported and not used: {output}{error}");
            Delete(session);
            Check(CliApplication.Run([.. input, "--pid", "4", "--creation-time", $"{created}"], output, error, default) == 0 &&
                error.ToString().Contains("no events", StringComparison.Ordinal), $"A process without events must be reported: {error}");
            foreach (string[] options in new[]
            {
                new[] { "--creation-time", "0" }, ["--creation-time", "-5"], ["--creation-time", "today"],
                ["--creation-time", $"{long.MaxValue}"], ["--launcher", "0"], ["--launcher", "explorer"]
            })
            {
                Check(CliApplication.Run([.. record, .. options], output, error, default) == 2, $"Must reject {string.Join(' ', options)}.");
            }

            Console.WriteLine("Passed: record takes the process's creation time and launcher for a trace without kernel events.");
        }
        finally
        {
            foreach (var file in new[] { trace, markers })
            {
                File.Delete(file);
            }

            Delete(session);
        }
    }

    private static JsonElement Json(string[] arguments)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        Check(CliApplication.Run(arguments, output, error, default) == 0, $"{arguments[0]} failed: {error}");
        using var document = JsonDocument.Parse(output.ToString());
        return document.RootElement.Clone();
    }

    private static Action<LaunchWatcher> Created(int id, int parentId, double milliseconds) =>
        watcher => watcher.ReadCreation(id, parentId, null, Qpc(milliseconds), milliseconds);

    private static Action<LaunchWatcher> LauncherEvent(int id, double milliseconds) =>
        watcher => watcher.ReadLauncherProviderEvent(new(Qpc(milliseconds), milliseconds, id, 1, XamlProvider.Marker, true, "Clicked", 0, []),
            Guid.Empty);

    private static Action<LaunchWatcher> FirstEvent(double milliseconds) => watcher => watcher.ProcessEvent(milliseconds);

    private static long Qpc(double milliseconds) => Clock.StartQpc + (long)Math.Round(milliseconds * Clock.Frequency / 1_000);

    private static void Delete(string session)
    {
        foreach (var file in new[] { session, session + "-wal", session + "-shm", SessionFile.CpuDatabasePath(session) })
        {
            File.Delete(file);
        }
    }

    private static void Check(bool condition, string description)
    {
        if (!condition) throw new InvalidOperationException(description);
    }
}
