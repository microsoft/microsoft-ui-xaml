// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Storage;

// Tree snapshots with a session that was made from a recorded trace: which sessions fit a snapshot, and the textures and
// composition objects that snapshot resources finds in them.
internal static class SnapshotMemoryTests
{
    // The clock of the sessions has 1000 ticks a second. Their trace started at 100 and ended at 10000, and the process's first
    // event in it is at 200.
    private const int ProcessId = 42;
    private static readonly DateTime Created = new DateTime(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc).AddTicks(1_234_567);
    private static readonly long CreationTime = Created.ToFileTimeUtc();

    internal static async Task RunAsync()
    {
        Times();
        OneSnapshot();
        TwoSnapshots();
        CompositionKinds();
        Notes();
        Formats();
        await RecordedTraceAsync();
    }

    // A trace's session fits a snapshot only when it is of the same process, on the same clock, and has all events up to it.
    private static void Times()
    {
        const string OtherProcess = "The session is of another process than the snapshot.";
        const string OtherClock = "The recording's times aren't known to be on the snapshot's clock.";
        const string NoEvents = "The recording has no * events of the process up to the snapshot.";
        const string HistoryClock = "The session's events are not known to be timed with the snapshot's clock.";
        const string HistoryEnd = "The recording is not known to last until the snapshot.";
        // The change is made to the session's information. The last one is snapshot history's error, if it has one.
        foreach (var (snapshot, change, status, note, history) in new (TreeSnapshotDocument, string?, string, string?, string?)[]
        {
            (At(300), null, "available", null, null),
            (At(10_000), null, "available", null, null),
            (At(10_001), null, "outsideRecording", "The snapshot was taken at 9801.0 ms, after the recording ended at 9800.0 ms.", HistoryEnd),
            (At(199), null, "noEvents", NoEvents, null),
            (At(100), null, "noEvents", NoEvents, null),
            (At(99), null, "outsideRecording", "The snapshot was taken before the recording started.", null),
            (At(300) with { ProcessId = 43 }, null, "differentProcess", OtherProcess, "belong to different process IDs."),
            (At(300) with { CreationTimeFileTime = CreationTime + 1 }, null, "differentProcess", OtherProcess,
                "belong to different process instances."),
            (At(300), "ProcessCreatedUtc = NULL", "differentProcess", "The session doesn't say when its process was created. " +
                $"If it's the snapshot's, record the trace with --creation-time {CreationTime}.", "creation time is unavailable"),
            (At(300) with { QpcFrequency = 2_000 }, null, "differentClock", OtherClock, HistoryClock),
            (At(300), "TraceClockIsQpc = 0", "differentClock", OtherClock, HistoryClock),
            (At(300), "TraceClockIsQpc = NULL", "differentClock", OtherClock, HistoryClock),
            (At(150), "TraceEndQpc = NULL", "outsideRecording",
                "The session doesn't have the whole trace, so the events up to the snapshot aren't known.", HistoryEnd),
            (At(300), "CompleteFromQpc = 400", "historyTrimmed",
                "The recording's events up to the snapshot were removed to limit its size.", null),
            // Until when a live session goes isn't stored.
            (At(10_001), "Source = 'Live', TraceClockIsQpc = NULL, TraceEndQpc = NULL", "available", null, null),
            (At(300) with { QpcFrequency = 2_000 }, "Source = 'Live'", "differentClock", OtherClock, HistoryClock)
        })
        {
            WithSession([Element(200), Texture(12, 0x1000, 200), .. Memory(4_096, 11, 200), Composition(200, 0x5000)], session =>
            {
                if (change is not null) Execute(session, "UPDATE SessionInfo SET " + change);
                var name = $"A snapshot at {snapshot.EndQpc} ({change})";
                var result = Resources(session, snapshot);
                foreach (var (part, provider) in new[] { ("textures", "Direct3D 11"), ("composition", "DirectComposition") })
                {
                    var values = result.GetProperty(part);
                    Check(values.GetProperty("afterStatus").GetString() == status &&
                        values.GetProperty("rows").GetArrayLength() == (status == "available" ? 1 : 0) &&
                        (note is null || values.GetProperty("note").GetString() == note.Replace("*", provider, StringComparison.Ordinal)),
                        $"{name} is {status}: {values}");
                }

                var (exit, output, error) = Snapshot(["history", "0", "--node", "1", "--session", session, "--json"], snapshot);
                Check(history is null ? exit == 0 && output.Contains("\"status\": \"matched\"", StringComparison.Ordinal)
                    : exit == 3 && error.Contains(history, StringComparison.Ordinal), $"{name}, history: {output}{error}");
            });
        }

        WithSession([Texture(12, 0x1000, 200)], session =>
        {
            // Dropping the columns would take seconds, as SQLite checks all views each time.
            Execute(session, """
                PRAGMA writable_schema = ON;
                UPDATE sqlite_schema SET sql = replace(replace(sql, 'TraceClockIsQpc', 'Other1'), 'TraceEndQpc', 'Other2')
                WHERE name = 'SessionInfo';
                """);
            Check(Resources(session, At(300)).GetProperty("textures").GetProperty("afterStatus").GetString() == "differentClock" &&
                SessionFile.ReadInfo(session).StoredEvents == 1, "The session of an older profiler can be read, but its clock isn't known.");
        });
        Console.WriteLine("Passed: a trace's session fits the snapshots of its process that were taken while it was recorded.");
    }

    private static void OneSnapshot() => WithSession(
    [
        Texture(12, 0x1000, 200, resource: 11, width: 704, height: 480), .. Memory(1_351_680, 11, 210),
        Texture(9, 0x2000, 230, width: 256, format: 61),
        Texture(12, 0x3000, 240), Texture(13, 0x3000, 250),
        Texture(12, 0x4000, 310),
        Composition(200, 0x5000), WinUI(200, "Composition.SpriteVisual"),
        Composition(310, 0x6000)
    ], session =>
    {
        var result = Resources(session, At(300));
        Check(Names(result).SequenceEqual(["schemaVersion", "command", "resources", "textures", "composition"]),
            $"The session's values follow the snapshot's own: {result}");
        CheckJson(result.GetProperty("textures"), $$"""
            {
              "beforeStatus": null, "afterStatus": "available", "note": "The size of 1 of 2 textures isn't known.",
              "beforeBytes": null, "afterBytes": 1351680,
              "rows": [
                { "id": {{TextureId(session, 0x2000)}}, "kind": "Texture1D", "handle": "0x0000000000002000", "format": "R8_UNORM",
                  "width": 256, "height": null, "beforeBytes": null, "afterBytes": null, "change": null },
                { "id": {{TextureId(session, 0x1000)}}, "kind": "Texture2D", "handle": "0x0000000000001000", "format": "R8G8B8A8_UNORM",
                  "width": 704, "height": 480, "beforeBytes": null, "afterBytes": 1351680, "change": null }
              ]
            }
            """);
        CheckJson(result.GetProperty("composition"), """
            {
              "beforeStatus": null, "afterStatus": "available", "note": null,
              "rows": [{ "resourceName": "Composition.SpriteVisual", "nativeTypes": [180], "before": null, "after": 1, "delta": null }]
            }
            """);
        CheckText(Text(session, At(300)), """
            Textures: available
            The size of 1 of 2 textures isn't known.
            Known texture bytes: 1351680
            Texture1D 0x0000000000002000 R8_UNORM 256: unavailable
            Texture2D 0x0000000000001000 R8G8B8A8_UNORM 704x480: 1351680
            Composition objects: available
            Composition.SpriteVisual: 1
            """);

        var (exit, output, _) = Snapshot(["resources", "0", "--json"], At(300));
        using var alone = JsonDocument.Parse(output);
        Check(exit == 0 && Names(alone.RootElement).SequenceEqual(["schemaVersion", "command", "resources"]),
            $"Without a session, only the snapshot's own values are known: {output}");
        Check(Snapshot(["resources", "0", "--session", ""], At(300)) is (2, _, var empty) && empty.Contains("--session is required.") &&
            Snapshot(["resources", "0", "--session", session + ".missing"], At(300)).Exit == 3, "The session file must exist.");
        Console.WriteLine("Passed: snapshot resources has the textures and composition objects that a trace had at the snapshot's time.");

        static IEnumerable<string> Names(JsonElement element) => element.EnumerateObject().Select(property => property.Name);
    });

    private static void TwoSnapshots() => WithSession(
    [
        Texture(12, 0x1000, 200, resource: 11), .. Memory(4_096, 11, 210),
        Texture(12, 0x2000, 200, resource: 12), .. Memory(8_192, 12, 210),
        Texture(12, 0x3000, 200, resource: 13), .. Memory(100, 13, 210),
        Texture(13, 0x2000, 350), MemoryUse(37, 13, 360),
        Texture(12, 0x4000, 370, resource: 14), .. Memory(16_384, 14, 380)
    ], session =>
    {
        var textures = Resources(session, At(300), At(400)).GetProperty("textures");
        CheckJson(textures.GetProperty("rows")[1], $$"""
            { "id": {{TextureId(session, 0x4000)}}, "kind": "Texture2D", "handle": "0x0000000000004000", "format": "R8G8B8A8_UNORM",
              "width": 64, "height": 32, "beforeBytes": null, "afterBytes": 16384, "change": "added" }
            """);
        Check(textures.GetProperty("beforeBytes").GetInt64() == 12_388 && textures.GetProperty("afterBytes").GetInt64() == 20_480,
            $"The known bytes at both snapshots: {textures}");
        CheckText(Text(session, At(300), At(400)), """
            Textures: before=available, after=available
            After: The size of 1 of 3 textures isn't known.
            Known texture bytes: 12388 -> 20480 (delta 8092)
            Texture2D 0x0000000000001000 R8G8B8A8_UNORM 64x32: 4096 -> 4096 (unchanged)
            Texture2D 0x0000000000004000 R8G8B8A8_UNORM 64x32: none -> 16384 (added)
            Texture2D 0x0000000000002000 R8G8B8A8_UNORM 64x32: 8192 -> none (removed)
            Texture2D 0x0000000000003000 R8G8B8A8_UNORM 64x32: 100 -> unavailable (changed)
            Composition objects: before=noEvents, after=noEvents
            The recording has no DirectComposition events of the process up to the snapshot.
            """);

        // The process had no events before the first snapshot, so there is nothing to compare with.
        CheckJson(Resources(session, At(199), At(300)).GetProperty("textures").GetProperty("rows")[0], $$"""
            { "id": {{TextureId(session, 0x1000)}}, "kind": "Texture2D", "handle": "0x0000000000001000", "format": "R8G8B8A8_UNORM",
              "width": 64, "height": 32, "beforeBytes": null, "afterBytes": 4096, "change": "notComparable" }
            """);
        CheckText(Text(session, At(199), At(300))[..4], """
            Textures: before=noEvents, after=available
            Before: The recording has no Direct3D 11 events of the process up to the snapshot.
            Known texture bytes: unavailable -> 12388 (delta unavailable)
            Texture2D 0x0000000000001000 R8G8B8A8_UNORM 64x32: unavailable -> 4096 (notComparable)
            """);
        CheckText(Text(session, At(205), At(400))[..3], """
            Textures: before=available, after=available
            Before: No texture's size is known. Sizes come from the allocation events of Microsoft-Windows-DxgKrnl. After: The size of 1 of 3 textures isn't known.
            Known texture bytes: unavailable -> 20480 (delta unavailable)
            """);
        Console.WriteLine("Passed: snapshot resources compares the textures that a trace had at two snapshots.");
    });

    // The counts are of the native objects. WinUI's own events give their types a name.
    private static void CompositionKinds() => WithSession(
    [
        // Most objects of the type were created with the name's event, but not the last one.
        Composition(200, 1), WinUI(200, "Composition.ContainerVisual"), Composition(210, 2), WinUI(210, "Composition.ContainerVisual"),
        Composition(360, 3), Release(350, 2),
        // One of two can be a coincidence.
        Composition(220, 4, type: 7), WinUI(220, "Composition.SpriteVisual"), Composition(230, 5, type: 7),
        // Two types with one name.
        Composition(240, 6, type: 21), WinUI(240, "Composition.SurfaceBrush"),
        Composition(250, 7, type: 20), WinUI(250, "Composition.SurfaceBrush"),
        // The first object must be gone when another one has its address.
        Composition(260, 8, type: 9), Composition(370, 8, type: 9),
        Composition(270, 9, type: 11), Release(380, 9),
        // Created before the recording started.
        Release(280, 10),
        Composition(390, 11, type: 5)
    ], session =>
    {
        CheckJson(Resources(session, At(300), At(400)).GetProperty("composition"), """
            {
              "beforeStatus": "available", "afterStatus": "available", "note": null,
              "rows": [
                { "resourceName": "Composition.ContainerVisual", "nativeTypes": [180], "before": 2, "after": 2, "delta": 0 },
                { "resourceName": "Composition.SurfaceBrush", "nativeTypes": [20, 21], "before": 2, "after": 2, "delta": 0 },
                { "resourceName": "Native resource type 7", "nativeTypes": [7], "before": 2, "after": 2, "delta": 0 },
                { "resourceName": "Native resource type 9", "nativeTypes": [9], "before": 1, "after": 1, "delta": 0 },
                { "resourceName": "Native resource type 5", "nativeTypes": [5], "before": 0, "after": 1, "delta": 1 },
                { "resourceName": "Native resource type 11", "nativeTypes": [11], "before": 1, "after": 0, "delta": -1 }
              ]
            }
            """);
        CheckText(Text(session, At(199), At(205))[^3..], """
            Composition objects: before=noEvents, after=available
            Before: The recording has no DirectComposition events of the process up to the snapshot.
            Composition.ContainerVisual: unavailable -> 1 (delta unavailable)
            """);
        CheckText(Text(session, At(205), At(10_001))[^3..], """
            Composition objects: before=available, after=outsideRecording
            After: The snapshot was taken at 9801.0 ms, after the recording ended at 9800.0 ms.
            Composition.ContainerVisual: 1 -> unavailable (delta unavailable)
            """);
        Console.WriteLine("Passed: snapshot resources counts the composition objects that a trace had at a snapshot by kind.");
    });

    // What can be missing in the values.
    private static void Notes()
    {
        const string OlderTextures = "Textures created before the recording started aren't included.";
        const string OlderObjects = "Composition objects created before the recording started aren't included.";
        ProfilerEvent[] known = [Texture(12, 0x1000, 200, resource: 11), .. Memory(4_096, 11, 210), Composition(200, 0x5000)];
        foreach (var (events, attached, change, bytes, textures, composition) in new (ProfilerEvent[], bool, string?, long, string?, string?)[]
        {
            (known, false, null, 4_096, null, null),
            (known, true, null, 4_096, OlderTextures, OlderObjects),
            ([.. known, Texture(12, 0x2000, 230)], true, null, 4_096, OlderTextures + " The size of 1 of 2 textures isn't known.", OlderObjects),
            // The recorder asked for the textures that existed already.
            ([.. known, Texture(14, 0x2000, 230, resource: 12), .. Memory(8_192, 12, 240)], true, null, 12_288, null, OlderObjects),
            // The process has no texture any more.
            ([Texture(12, 0x1000, 200), Texture(13, 0x1000, 210), Composition(200, 0x5000)], false, null, 0, null, null),
            Changed("CompleteFromSeq = 1, CompleteFromQpc = 150", "The recording's oldest events were removed to limit its size."),
            Changed("LostByEtw = 3, DroppedByProfiler = 2", "The recording lost 5 events."),
            Changed("LostByEtw = NULL, DroppedByProfiler = 2", "The recording lost 2 events."),
            Changed("EndedUtc = NULL", "The recording is still running or was cut off. Its latest events can be missing.")
        })
        {
            WithSession(events, session =>
            {
                if (change is not null) Execute(session, "UPDATE SessionInfo SET " + change);
                // Both snapshots miss the same, which is said once.
                foreach (var result in new[] { Resources(session, At(300)), Resources(session, At(300), At(400)) })
                {
                    Check(result.GetProperty("textures").GetProperty("note").GetString() == textures &&
                        result.GetProperty("textures").GetProperty("afterBytes").GetInt64() == bytes &&
                        result.GetProperty("composition").GetProperty("note").GetString() == composition,
                        $"The values' note must be '{textures}' ('{composition}') and the known bytes {bytes}: {result}");
                }
            }, attached);
        }

        Console.WriteLine("Passed: snapshot resources says what can be missing in a trace's values.");

        (ProfilerEvent[], bool, string?, long, string?, string?) Changed(string change, string note) =>
            (known, false, change, 4_096, note, note);
    }

    private static void Formats()
    {
        foreach (var (format, name) in new[]
        {
            (0, "UNKNOWN"), (28, "R8G8B8A8_UNORM"), (65, "A8_UNORM"), (87, "B8G8R8A8_UNORM"), (115, "B4G4R4A4_UNORM"), (116, "116"),
            (130, "P208"), (191, "A4B4G4R4_UNORM"), (-1, "-1")
        })
        {
            Check(DxgiFormats.Name(format) == name, $"Format {format} is {name}, not {DxgiFormats.Name(format)}.");
        }

        Console.WriteLine("Passed: texture formats have their DXGI names.");
    }

    // The clock and end that record and the app's import find in a real trace of this process.
    private static async Task RecordedTraceAsync()
    {
        var clock = new TraceClock(1_000, true, 100, Created, Created.AddSeconds(2));
        Check(clock.EndQpc(1_500) == 2_100 && clock.EndQpc(2_500) == 2_500 && (clock with { EndUtc = null }).EndQpc(1_500) is null &&
            (clock with { IsWhole = false }).EndQpc(1_500) is null, "A trace ends when its header says, but not before its last event.");

        var directory = Directory.CreateTempSubdirectory("WinUIProfiler-SnapshotMemory-").FullName;
        try
        {
            string trace = Path.Combine(directory, "trace.etl"), cut = Path.Combine(directory, "cut.etl");
            var markers = Path.Combine(directory, "markers.json");
            var provider = Guid.Parse("5b1f7c62-3d0e-4a59-9c84-7e2d6f1a0b3c");
            File.WriteAllText(markers, $$"""
                {
                  "version": 1,
                  "providers": [{ "name": "Contoso.App", "guid": "{{provider}}" }],
                  "milestones": [{ "label": "Ready", "provider": "Contoso.App", "event": "Ready" }]
                }
                """);
            using var process = Process.GetCurrentProcess();
            var created = process.StartTime.ToFileTimeUtc();
            long before = Stopwatch.GetTimestamp(), during = 0;
            PrivateTrace.Record(trace, [(provider, 0)], () =>
            {
                // Enough events for more than one of the file's buffers.
                for (var index = 0; index < 3_000; index++) PrivateTrace.Write(provider, "Contoso.App", "Ready");
                during = Stopwatch.GetTimestamp();
                Thread.Sleep(50);
            });
            Thread.Sleep(50);
            var after = Stopwatch.GetTimestamp();

            var lastEvent = OfflineEtlSource.Read(trace, null, [], _ => { }).LastEventQpc;
            Check(lastEvent > before && lastEvent < during, "The last event was written before the recording ended.");
            var recorded = Record(trace);
            Check(Status(recorded, before) == "outsideRecording" && Status(recorded, during) == "noEvents" &&
                Status(recorded, after) == "outsideRecording" && Clock(recorded) == 1 && End(recorded) > during && End(recorded) < after,
                "The session of a real trace knows when that was recorded.");

            File.WriteAllBytes(cut, File.ReadAllBytes(trace)[..^65_536]);
            var part = Record(cut);
            Check(SessionFile.ReadInfo(part).StoredEvents > 0 && Status(part, during) == "outsideRecording" && End(part) is null,
                "A trace file without its last buffer doesn't have all events until its end.");

            string kept = RecordInMemory("kept.etl", 0), replaced = RecordInMemory("replaced.etl", before);
            Check(End(Record(kept)) is not null && End(Record(replaced)) is null,
                "A recording that was kept in memory has all events only when none was replaced.");

            foreach (var (etl, stop) in new[] { (trace, false), (trace, true), (kept, false), (replaced, false) })
            {
                await using var replay = TraceReplay.Start(etl, Environment.ProcessId, null, directory);
                if (stop) await replay.StopAsync();
                await replay.Completion;
                Check(Clock(replay.Recording.Path) == 1 &&
                    End(replay.Recording.Path) == (replay.State == TraceReplayState.Stopped ? null : End(etl + ".sqlite")),
                    $"The app's import must store the clock, and the end only when it read all of the trace ({replay.State}).");
            }

            Console.WriteLine("Passed: a session knows a real trace's clock and, when no part of it is missing, its end.");

            // Windows writes this event into the file of such a recording: here of two processors, with the time of the second
            // one's last replaced event.
            string RecordInMemory(string name, long lastReplaced)
            {
                var etl = Path.Combine(directory, name);
                PrivateTrace.Record(etl, [(provider, 0)], session =>
                {
                    PrivateTrace.WriteClassic(session, new("68fdd900-4a3e-11d1-84f4-0000f80464e3"), 82,
                        [.. BitConverter.GetBytes(2L), .. BitConverter.GetBytes(0L), .. BitConverter.GetBytes(lastReplaced)]);
                    PrivateTrace.Write(provider, "Contoso.App", "Ready");
                });
                return etl;
            }

            string Record(string etl)
            {
                var session = etl + ".sqlite";
                using var output = new StringWriter();
                using var error = new StringWriter();
                Check(CliApplication.Run(["record", etl, "--out", session, "--markers", markers, "--pid", $"{Environment.ProcessId}",
                    "--creation-time", $"{created}"], output, error, default) == 0, $"record failed: {error}");
                return session;
            }

            string? Status(string session, long qpc) => Resources(session, At(qpc) with
            {
                ProcessId = (uint)Environment.ProcessId,
                CreationTimeFileTime = created,
                QpcFrequency = Stopwatch.Frequency
            }).GetProperty("textures").GetProperty("afterStatus").GetString();

            long? Clock(string session) => Number(session, "SELECT TraceClockIsQpc FROM SessionInfo");
            long? End(string session) => Number(session, "SELECT TraceEndQpc FROM SessionInfo");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    private static TreeSnapshotDocument At(long qpc)
    {
        var properties = JsonSerializer.SerializeToElement(new { });
        return new(1, Guid.NewGuid(), ProcessId, CreationTime, 1_000, qpc, qpc, [new(1, 7, qpc, qpc, "0x9000")],
            [new(1, 1, null, 0, "Microsoft.UI.Xaml.Controls.Grid", null, "0x1002", null, properties)],
            [new(2, 1, null, 0, "Windows.UI.Composition.ContainerVisual", "0x2000", "0x3000", properties)], [new(1, 2)], []);
    }

    // An event of the snapshot's element.
    private static ProfilerEvent Element(long qpc) => new(qpc, qpc, ProcessId, 7, XamlProvider.Xaml, true, "ElementEnteredTree", 0,
        [new("ElementId", 0x8002L), new("PeerHandle", 0x1002L)]);

    // Direct3D 11's events: 9 creates a one-dimensional texture, 12 a two-dimensional one, 13 ends that, and 14 tells about one
    // that existed when the recording started. Resource is the texture's kernel resource.
    private static ProfilerEvent Texture(int id, ulong handle, long qpc, uint resource = 0, uint width = 64, uint height = 32,
        uint format = 28)
    {
        EventField[] size = id == 9 ? [new("Width", width)] : [new("Width", width), new("Height", height)];
        return new(qpc, qpc, ProcessId, 7, XamlProvider.Direct3D11, false, id switch
        {
            9 => "Texture1D/Start",
            12 => "Texture2D/Start",
            13 => "Texture2D/Stop",
            _ => "Texture2D/DCStart"
        }, id == 9 ? 1 : id - 11, [new("pID3D11Resource", handle), new("pID3D11Device", 10UL), new("hKMResource", resource), .. size,
            new("Format", format)], EventId: id, Version: 0);
    }

    // The memory that a kernel resource gets, and its use by the process's device.
    private static ProfilerEvent[] Memory(ulong size, uint resource, long qpc) =>
        [MemoryUse(33, resource, qpc, size), MemoryUse(36, resource, qpc)];

    // DxgKrnl's events: 33 creates memory on the adapter, 36 opens it on a device, and 37 closes it there.
    private static ProfilerEvent MemoryUse(int id, uint resource, long qpc, ulong size = 0) => new(qpc, qpc, ProcessId, 7,
        XamlProvider.DxgKrnl, false, id == 33 ? "AdapterAllocation" : "DeviceAllocation", (id - 33) % 3 + 1,
        [new("hProcessId", (ulong)ProcessId), new("hVidMmAlloc", (id == 33 ? 1_000UL : 100UL) + resource),
            new("hVidMmGlobalAlloc", 1_000UL + resource), new("hDevice", 10UL), new("pDxgAdapter", 20UL),
            new("hThunkResource", (ulong)resource), new("allocSize", size)], EventId: id, Version: id == 33 ? 3 : 2);

    private static ProfilerEvent Composition(long qpc, ulong pointer, uint type = 180) => new(qpc, qpc, ProcessId, 7,
        XamlProvider.DirectComposition, false, "RESOURCE_CREATION", 0,
        [new("channelHandle", 2U), new("resourceHandle", (uint)pointer), new("resourcePointer", pointer), new("resourceType", type),
            new("createShared", false), new("openShared", false), new("externalHandleAndChannel", 0xffff000000000001UL)],
        EventId: 1, Version: 0);

    private static ProfilerEvent Release(long qpc, ulong pointer) => new(qpc, qpc, ProcessId, 7, XamlProvider.DirectComposition, false,
        "RESOURCE_RELEASE", 0, [new("channelHandle", 2U), new("resourceHandle", (uint)pointer), new("resourcePointer", pointer)],
        EventId: 30, Version: 0);

    // WinUI's own event for the object that its thread just created.
    private static ProfilerEvent WinUI(long qpc, string name) => new(qpc, qpc, ProcessId, 7, XamlProvider.XamlProfiler, true,
        "GraphicsResourceCreated", 0, [new("ResourceKind", 0), new("ResourceName", name), new("HasLifetime", false)]);

    private static void WithSession(IEnumerable<ProfilerEvent> events, Action<string> check, bool attached = false)
    {
        var session = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-SnapshotMemory-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(session, new(ProcessId, "Contoso", Created, 1_000, null, SessionCoverage.Trace,
                @"C:\trace.etl", TraceStartQpc: 100, TraceClockIsQpc: true)))
            {
                writer.SetProcessStart(new(attached ? 50 : 150, "Contoso", null, null));
                var sequence = 0;
                foreach (var item in events.OrderBy(item => item.TimestampQpc)) writer.Process(++sequence, item);
                writer.Close("End of trace", 0, 0, 10_000);
                if (writer.Failure is { } failure) throw new InvalidOperationException("The session wasn't written.", failure);
            }

            check(session);
        }
        finally
        {
            foreach (var file in new[] { session, session + "-wal", session + "-shm", SessionFile.CpuDatabasePath(session) })
            {
                File.Delete(file);
            }
        }
    }

    private static JsonElement Resources(string session, params TreeSnapshotDocument[] snapshots)
    {
        var (exit, output, error) = Snapshot(["resources", .. Numbers(snapshots), "--session", session, "--json"], snapshots);
        Check(exit == 0, $"snapshot resources failed: {error}");
        using var document = JsonDocument.Parse(output);
        return document.RootElement.Clone();
    }

    // The lines about the session.
    private static string[] Text(string session, params TreeSnapshotDocument[] snapshots)
    {
        var (exit, output, error) = Snapshot(["resources", .. Numbers(snapshots), "--session", session], snapshots);
        Check(exit == 0, $"snapshot resources failed: {error}");
        return [.. output.Split(Environment.NewLine, StringSplitOptions.RemoveEmptyEntries)
            .SkipWhile(line => !line.StartsWith("Textures:", StringComparison.Ordinal))];
    }

    private static IEnumerable<string> Numbers(TreeSnapshotDocument[] snapshots) => snapshots.Select((_, index) => $"{index}");

    // Runs a snapshot command, whose arguments start with its name and the snapshots' numbers instead of their files.
    private static (int Exit, string Output, string Error) Snapshot(string[] arguments, params TreeSnapshotDocument[] snapshots)
    {
        var files = snapshots.Select(_ => Path.Combine(Path.GetTempPath(), $"WinUIProfiler-SnapshotMemory-{Guid.NewGuid():N}.json")).ToArray();
        try
        {
            foreach (var (index, file) in files.Index())
            {
                File.WriteAllText(file, JsonSerializer.Serialize(snapshots[index],
                    new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase }));
            }

            using var output = new StringWriter();
            using var error = new StringWriter();
            var exit = CliApplication.Run(["snapshot", arguments[0], .. files, .. arguments[(files.Length + 1)..]], output, error, default);
            return (exit, output.ToString(), error.ToString());
        }
        finally
        {
            foreach (var file in files)
            {
                File.Delete(file);
            }
        }
    }

    private static long? TextureId(string session, long handle) =>
        Number(session, $"SELECT GraphicsObjectId FROM GraphicsObjects WHERE Kind LIKE 'Texture%' AND Handle = '0x{handle:x16}'");

    private static long? Number(string session, string query)
    {
        using var connection = new SqliteConnection($"Data Source={session};Mode=ReadOnly;Pooling=False");
        connection.Open();
        using var command = connection.CreateCommand();
        command.CommandText = query;
        return command.ExecuteScalar() as long?;
    }

    private static void Execute(string session, string statements)
    {
        using var connection = new SqliteConnection($"Data Source={session};Pooling=False");
        connection.Open();
        Sql.Execute(connection, statements);
    }

    private static void CheckJson(JsonElement actual, string expected)
    {
        using var document = JsonDocument.Parse(expected);
        Check(JsonElement.DeepEquals(actual, document.RootElement), $"Expected {expected}{Environment.NewLine}Actual {actual}");
    }

    private static void CheckText(string[] actual, string expected) => Check(actual.SequenceEqual(expected.Split(Environment.NewLine)),
        $"Expected {expected}{Environment.NewLine}Actual {string.Join(Environment.NewLine, actual)}");

    private static void Check(bool condition, string description)
    {
        if (!condition) throw new InvalidOperationException(description);
    }
}
