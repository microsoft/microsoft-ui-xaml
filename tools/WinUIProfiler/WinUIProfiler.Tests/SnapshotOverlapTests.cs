using System.Text.Json;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

internal static class SnapshotOverlapTests
{
    internal static async Task RunAsync()
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-Overlap-{Guid.NewGuid():N}.sqlite");
        var created = new DateTime(2026, 1, 1, 0, 0, 0, DateTimeKind.Utc);
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "Overlap", created, 1000, 0, SessionCoverage.Connection)))
            {
                writer.Process(1, Event(50, "FrameNavigating", []));
                writer.Process(2, Event(100, "CoreServices_Frame", [new("IsStart", true), new("FrameNumber", 1U)]));
                writer.Process(3, Event(200, "CoreServices_Frame", [new("IsStart", false), new("FrameNumber", 1U)]));
                writer.Process(4, Event(300, "CoreServices_Frame", [new("IsStart", true), new("FrameNumber", 2U)]));
                writer.Process(5, Event(350, "CoreServices_Frame", [new("IsStart", false), new("FrameNumber", 2U)]));
                writer.Process(6, Event(400, "CoreServices_Frame", [new("IsStart", true), new("FrameNumber", 3U)]));
                foreach (var (start, end) in new[] { (80L, 120L), (110L, 150L), (150L, 200L), (200L, 210L), (90L, 100L) })
                {
                    var properties = JsonSerializer.SerializeToElement(new { });
                    var capture = new TreeSnapshotDocument(1, Guid.NewGuid(), 42, created.ToFileTimeUtc(), 1000, start, end,
                        [new(1, 7, start, end, "0x9000")],
                        [new(1, 1, null, 0, "Microsoft.UI.Xaml.Controls.Grid", null, "0x1000", null, properties)],
                        [new(2, 1, null, 0, "Windows.UI.Composition.ContainerVisual", "0x2000", "0x3000", properties)],
                        [new(1, 2)], []);
                    await writer.SaveSnapshotAsync(capture, path + ".json");
                }
            }
            var original = SessionFile.ReadFrames(path);
            var result = SessionFile.ReadSnapshotOverlap(path, frameId: 1);
            Check(result.Status == "available" && result.StartQpc == 100 && result.EndQpc == 200 &&
                result.Captures.Count == 3 && result.OverlapMilliseconds == 100,
                "Overlapping captures must be clipped, unioned and exclude merely touching boundaries.");
            Check(SessionFile.ReadFrames(path).SequenceEqual(original) && original[0].TickMilliseconds == 100,
                "Overlap annotations must not change raw tick durations, counts or association.");
            var region = SessionFile.ReadInterestingRows(path).Single(row => row.Type == InterestingRowType.Region);
            var regionResult = SessionFile.ReadSnapshotOverlap(path, regionId: region.RegionId);
            Check(regionResult.StartQpc == 50 && regionResult.EndQpc == 200 && regionResult.OverlapMilliseconds == 120,
                "A region must use its trigger-to-tick boundary, not only the tick.");
            Check(SessionFile.ReadSnapshotOverlap(path, frameId: 2) is { Status: "available", OverlapMilliseconds: 0 },
                "Zero overlap means no overlap with retained captures, not zero overhead.");
            Check(SessionFile.ReadSnapshotOverlap(path, frameId: 3) is { Status: "unavailable", OverlapMilliseconds: null },
                "An incomplete tick must not supply a measured overlap.");
            using var output = new StringWriter();
            using var error = new StringWriter();
            Check(CliApplication.Run(["overlap", path, "--frame", "1", "--json"], output, error, default) == 0,
                $"Overlap CLI failed: {error}");
            using (var json = JsonDocument.Parse(output.ToString()))
                Check(json.RootElement.GetProperty("OverlapMilliseconds").GetDouble() == 100 &&
                    json.RootElement.GetProperty("Captures").GetArrayLength() == 3,
                    "CLI output must carry the exact interval evidence.");
            Check(CliApplication.Run(["overlap", path, "--frame", "1", "--region", "1"], output, error, default) == 2,
                "Ambiguous interval selectors must be rejected.");
            using var canceled = new CancellationTokenSource();
            canceled.Cancel();
            Check(CliApplication.Run(["overlap", path, "--frame", "1"], output, error, canceled.Token) == 4,
                "Cancellation must be reported instead of returning partial success.");
            using (var connection = SessionFile.Open(path, mode: Microsoft.Data.Sqlite.SqliteOpenMode.ReadWrite))
                Sql.Execute(connection, "DELETE FROM TreeSnapshots");
            Check(SessionFile.ReadSnapshotOverlap(path, frameId: 1) is { Status: "notRecorded", OverlapMilliseconds: null },
                "Deleted timing evidence must remain unknown.");
            using (var connection = SessionFile.Open(path, mode: Microsoft.Data.Sqlite.SqliteOpenMode.ReadWrite))
                Sql.Execute(connection, "DROP TABLE TreeSnapshots");
            Check(SessionFile.ReadSnapshotOverlap(path, frameId: 1).Status == "notRecorded",
                "Older files must remain readable without snapshot tables.");
            Console.WriteLine("Passed: snapshot overlap clipping, union, regions, old files, cancellation and unchanged raw ticks.");
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm", path + ".cpu", path + ".cpu-wal", path + ".cpu-shm" })
                File.Delete(file);
        }
    }

    private static ProfilerEvent Event(long qpc, string name, IReadOnlyList<EventField> fields) =>
        new(qpc, qpc, 42, 7, XamlProvider.Xaml, true, name, 0, fields);
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
