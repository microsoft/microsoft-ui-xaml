// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

// The dlls command: a part of a recording's DLL loads, or why they aren't known.
internal static class DllCommandTests
{
    // Milliseconds aren't whole ticks at this rate.
    private const long Frequency = 10_000_000, Start = 1_000_000;

    internal static void Run()
    {
        TimeRange();
        Listing();
        Unknown();
        UsageErrors();
        Console.WriteLine("Passed: the dlls command lists, orders, filters and pages DLL loads, and says when they aren't known.");
    }

    // The milliseconds printed for an event find it again, and nothing next to it.
    private static void TimeRange()
    {
        for (long ticks = -50_000; ticks < 3_000_000; ticks += 7)
        {
            var milliseconds = ticks * 1000.0 / Frequency;
            Check(new SessionTimeRange(milliseconds, milliseconds).ToQpc(Start, Frequency) == (Start + ticks, Start + ticks),
                $"{milliseconds:R} ms must be tick {ticks}.");
        }

        Check(new SessionTimeRange(1.00001, 1.00019).ToQpc(Start, Frequency) == (Start + 10_001, Start + 10_001),
            "A tick between the range's ends belongs to it.");
        Check(new SessionTimeRange(-1e30, 1e30).ToQpc(Start, Frequency) is ( < 0, > 0) &&
            new SessionTimeRange().ToQpc(Start, Frequency) == (long.MinValue, long.MaxValue), "A range can be wider than the clock.");
    }

    private static void Listing() => WithSession(writer =>
    {
        writer.MarkImageCaptureEnabled();
        writer.MarkHardFaultCaptureEnabled();
        writer.Process(1, Image(-25_000, @"C:\App\Early.dll", 0x10000));
        writer.Process(2, Image(123_457, @"C:\App\Core.dll", 0x20000));
        writer.Process(3, Image(150_000, @"C:\Windows\System32\100%_ready.dll", 0x30000));
        writer.Process(4, Image(200_000, @"C:\Windows\System32\late.dll", 0x40000));
        foreach (var (seq, address) in new[] { (5, 0x20010UL), (6, 0x40010UL), (7, 0x40020UL) })
        {
            writer.Process(seq, new(Start + 300_000, 0, 1, 1, XamlProvider.KernelMemory, false, "Memory/HardFault", 32,
                [new("VirtualAddress", address)]));
        }
    }, path =>
    {
        var all = Json(path);
        Check(all.GetProperty("Session").GetProperty("ProcessId").GetInt32() == 1 && all.GetProperty("Recorded").GetBoolean() &&
            all.GetProperty("HardFaultsRecorded").GetBoolean() && all.GetProperty("Note").ValueKind == JsonValueKind.Null &&
            Page(all) == "0+4 of 4, next ", $"The whole list says what it has: {all}");
        var first = all.GetProperty("Dlls")[1];
        Check(first.GetProperty("Path").GetString() == @"C:\App\Core.dll" && first.GetProperty("LoadMilliseconds").GetDouble() == 12.3457 &&
            first.GetProperty("HardFaults").GetInt64() == 1, "A load has its path, time and hard faults.");
        foreach (var (arguments, names, page) in new (string[], string, string)[]
        {
            ([], "Early Core 100%_ready late", "0+4 of 4, next "),
            (["--sort", "time"], "Early Core 100%_ready late", "0+4 of 4, next "),
            (["--sort", "faults"], "late Core Early 100%_ready", "0+4 of 4, next "),
            (["--offset", "1", "--count", "2"], "Core 100%_ready", "1+2 of 4, next 3"),
            (["--offset", "3", "--count", "2"], "late", "3+1 of 4, next "),
            (["--offset", "9"], "", "9+0 of 4, next "),
            (["--count", "0"], "Early Core 100%_ready late", "0+4 of 4, next "),
            (["--filter", "SYSTEM32", "--count", "1"], "100%_ready", "0+1 of 2, next 1"),
            (["--filter", "%_"], "100%_ready", "0+1 of 1, next "),
            (["--from-ms", "12.3457", "--to-ms", "15"], "Core 100%_ready", "0+2 of 2, next "),
            (["--from-ms", "12.3458"], "100%_ready late", "0+2 of 2, next "),
            (["--to-ms", "-2.5"], "Early", "0+1 of 1, next "),
            (["--from-ms", "16", "--to-ms", "19.9"], "", "0+0 of 0, next "),
            (["--from-ms", "0", "--sort", "faults", "--offset", "1", "--count", "1"], "Core", "1+1 of 3, next 2")
        })
        {
            var json = Json([path, .. arguments]);
            Check((Names(json), Page(json)) == (names, page),
                $"dlls {string.Join(' ', arguments)} must list '{names}' ({page}), not '{Names(json)}' ({Page(json)}).");
        }

        var (code, text, _) = Run(path, "--count", "2");
        Check(code == 0 && text == string.Join(Environment.NewLine, "LoadMilliseconds\tHardFaults\tPath", "-2.500\t0\tC:\\App\\Early.dll",
            "12.346\t1\tC:\\App\\Core.dll", "2 of 4 DLL loads, from offset 0.", ""), "The text lists the same loads.");
    });

    // An empty list means no DLL was loaded only when the recording has image loads.
    private static void Unknown()
    {
        WithSession(writer => writer.Process(1, Xaml()), path =>
        {
            var json = Json(path);
            Check(!json.GetProperty("Recorded").GetBoolean() && !json.GetProperty("HardFaultsRecorded").GetBoolean() &&
                json.GetProperty("Note").GetString()!.Contains("no image load events") && Page(json) == "0+0 of 0, next ",
                "A recording without image loads must say so.");
            Check(Run(path) is (0, var text, _) && text.Contains("no image load events") && !text.Contains("Path"), "The text says so too.");
        });
        WithSession(writer =>
        {
            writer.MarkImageCaptureEnabled();
            writer.Process(1, Xaml());
        }, path => Check(Json(path) is var json && json.GetProperty("Recorded").GetBoolean() && Names(json).Length == 0,
            "A recording with image loads turned on, but without one, must be known to have none."));
        WithSession(writer => writer.Process(1, Image(10_000, "a.dll", 0x10000)), path =>
        {
            var json = Json(path);
            Check(json.GetProperty("Recorded").GetBoolean() && !json.GetProperty("HardFaultsRecorded").GetBoolean() &&
                json.GetProperty("Dlls")[0].GetProperty("HardFaults").ValueKind == JsonValueKind.Null,
                "Without hard faults in the recording, a load's hard faults aren't known.");
            Execute(path, "ALTER TABLE SessionInfo DROP COLUMN ImageCaptureEnabled");
            Check(Json(path).GetProperty("Recorded").GetBoolean() && Names(Json(path)) == "a",
                "A load in an older file shows that it has image loads.");
            Execute(path, "DROP VIEW DllLoads");
            Check(Json(path) is var older && !older.GetProperty("Recorded").GetBoolean() &&
                older.GetProperty("Note").GetString()!.Contains("predates"), "A file from before DLL loads must say so.");
        });
        WithSession(writer => writer.Process(1, Image(10_000, "a.dll", 0x10000)), path =>
            Check(Json(path).GetProperty("Note").GetString()!.Contains("before the recording started"),
                "The loads before an attached recording aren't in it."), SessionCoverage.Connection);
    }

    private static void UsageErrors() => WithSession(writer => writer.Process(1, Xaml()), path =>
    {
        foreach (string[] arguments in new string[][]
        {
            [], [path, path], ["trace.etl"], [path, "--sort", "size"], [path, "--from-ms", "soon"], [path, "--from-ms", "NaN"],
            [path, "--from-ms", "2", "--to-ms", "1"], [path, "--offset", "-1"], [path, "--count", "many"], [path, "--thread", "1"]
        })
        {
            Check(Run(arguments) is (2, "", { Length: > 0 }), $"dlls {string.Join(' ', arguments)} must be a usage error.");
        }

        Check(Run(path + ".missing.sqlite").Code == 3, "A missing file can't be read.");
    });

    private static ProfilerEvent Image(long ticks, string path, ulong address) =>
        new(Start + ticks, 0, 1, 1, XamlProvider.KernelImage, false, "ImageLoad", 10,
            [new("ImageName", path), new("ImageBase", address), new("ImageSize", 0x1000u)]);

    private static ProfilerEvent Xaml() => new(Start + 1, 0, 1, 1, XamlProvider.Xaml, true, "Layout/Start", 1, []);

    private static void WithSession(Action<SessionWriter> write, Action<string> check, SessionCoverage coverage = SessionCoverage.ProcessStart)
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-DllCommand-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(1, "Dlls", null, Frequency, Start, coverage)))
            {
                write(writer);
            }

            check(path);
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm" }) File.Delete(file);
        }
    }

    private static void Execute(string path, string sql)
    {
        using var connection = new SqliteConnection($"Data Source={path};Pooling=False");
        connection.Open();
        Sql.Execute(connection, sql);
    }

    private static (int Code, string Output, string Error) Run(params string[] arguments)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var code = CliApplication.Run(["dlls", .. arguments], output, error, default);
        return (code, output.ToString(), error.ToString());
    }

    private static JsonElement Json(params string[] arguments)
    {
        var (code, output, error) = Run([.. arguments, "--json"]);
        Check(code == 0, $"dlls {string.Join(' ', arguments.Skip(1))} must succeed: {error}");
        using var json = JsonDocument.Parse(output);
        return json.RootElement.Clone();
    }

    private static string Names(JsonElement json) => string.Join(' ', json.GetProperty("Dlls").EnumerateArray()
        .Select(dll => Path.GetFileNameWithoutExtension(dll.GetProperty("Path").GetString())));

    private static string Page(JsonElement json) => string.Create(CultureInfo.InvariantCulture,
        $"{json.GetProperty("Offset")}+{json.GetProperty("Returned")} of {json.GetProperty("Total")}, next {json.GetProperty("NextOffset")}");

    private static void Check(bool condition, string description)
    {
        if (!condition) throw new InvalidOperationException(description);
    }
}
