using System.Text.Json;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;

internal static class CaptureLimitationTests
{
    internal static async Task RunAsync()
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-CaptureLimits-{Guid.NewGuid():N}.json");
        var legacyPath = path + ".legacy.json";
        try
        {
            SnapshotResourceCapture?[] captures =
            [
                null,
                new("unavailable", unchecked((int)0x80004002), 1, 2, null),
                new("failed", unchecked((int)0x80004005), 1, 2, null),
                new("available", 0, 1, 2, new(0, 0, -1, 0, 0, []))
            ];
            foreach (var capture in captures)
            {
                var properties = JsonSerializer.SerializeToElement(new { });
                var snapshot = new TreeSnapshotDocument(capture is null ? 1 : 4, Guid.NewGuid(), 42, 100, 1000, 0, 10,
                    [new(1, 7, 0, 10, "0x9000")],
                    [new(1, 1, null, 0, "Microsoft.UI.Xaml.Controls.Grid", null, "0x1000", null, properties)],
                    [new(2, 1, null, 0, "Windows.UI.Composition.ContainerVisual", "0x2000", "0x3000", properties)],
                    [new(1, 2)], [], capture);
                await File.WriteAllTextAsync(path, JsonSerializer.Serialize(snapshot,
                    new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase }));
                if (capture is null) File.Copy(path, legacyPath);
                using var output = new StringWriter();
                using var error = new StringWriter();
                Check(CliApplication.Run(["snapshot", "resources", path, "--json"], output, error, default) == 0,
                    $"Resource inspection failed: {error}");
                using var json = JsonDocument.Parse(output.ToString());
                var resource = json.RootElement.GetProperty("resources");
                var note = resource.GetProperty("afterNote").GetString()!;
                var beforeNote = resource.GetProperty("beforeNote").GetString()!;
                Check(beforeNote.Contains("No before snapshot") && beforeNote.Contains("baseline") &&
                    !beforeNote.Contains("not recorded") && !beforeNote.Contains("cannot be recovered") &&
                    resource.GetProperty("beforeHResult").ValueKind == JsonValueKind.Null,
                    "A missing baseline must suggest supplying one, not recapturing unrecorded counters.");
                if (capture is null)
                {
                    Check(resource.GetProperty("afterHResult").ValueKind == JsonValueKind.Null &&
                        note.Contains("not recorded") && note.Contains("cannot be recovered"),
                        "An older snapshot must not invent an error or recoverable counters.");
                }
                else
                {
                    Check(resource.GetProperty("afterHResult").GetInt32() == capture.HResult &&
                        resource.GetProperty("afterStatus").GetString() == capture.Status,
                        "Explanations must preserve the actual HRESULT and status.");
                    Check(capture.Status switch
                    {
                        "unavailable" => note.Contains("0x80004002") && note.Contains("matching") &&
                            note.Contains("cannot add") && note.Contains("not established"),
                        "failed" => note.Contains("0x80004005") && note.Contains("cause is not established") &&
                            note.Contains("unknown, not zero"),
                        _ => note.Contains("not process heap")
                    }, "The remedy must match the recorded capability, not an inferred cause.");
                }
                var rows = resource.GetProperty("rows").EnumerateArray().ToArray();
                Check(rows.Single(row => row.GetProperty("metric").GetString() == "AllocatedMemory")
                    .GetProperty("after").ValueKind == JsonValueKind.Null,
                    "Unavailable managed tracking must remain null even in an available resource capture.");
                Check(rows[0].GetProperty("after").ValueKind ==
                    (capture?.Status == "available" ? JsonValueKind.Number : JsonValueKind.Null),
                    "Measured zero and missing counters must remain distinct.");
                output.GetStringBuilder().Clear();
                Check(CliApplication.Run(["snapshot", "resources", path], output, error, default) == 0 &&
                    output.ToString().Contains(note) && !output.ToString().Contains(beforeNote),
                    "Single-snapshot text output must explain only the supplied capture.");
            }
            using (var output = new StringWriter())
            using (var error = new StringWriter())
            {
                Check(CliApplication.Run(["snapshot", "resources", legacyPath, path, "--json"], output, error, default) == 0,
                    $"Resource comparison failed: {error}");
                using var json = JsonDocument.Parse(output.ToString());
                var resource = json.RootElement.GetProperty("resources");
                var note = resource.GetProperty("beforeNote").GetString()!;
                Check(note.Contains("not recorded") && note.Contains("cannot be recovered") &&
                    !note.Contains("No before snapshot") &&
                    resource.GetProperty("beforeHResult").ValueKind == JsonValueKind.Null &&
                    resource.GetProperty("rows").EnumerateArray().All(row =>
                        row.GetProperty("before").ValueKind == JsonValueKind.Null &&
                        row.GetProperty("delta").ValueKind == JsonValueKind.Null),
                    "A supplied legacy baseline must retain its missing-counter explanation and unknown deltas.");
                output.GetStringBuilder().Clear();
                Check(CliApplication.Run(["snapshot", "resources", legacyPath, path], output, error, default) == 0 &&
                    output.ToString().Contains($"Before: {note}"),
                    "Comparison text must explain the supplied legacy baseline.");
            }
            Console.WriteLine("Passed: capture limitation explanations preserve HRESULTs, missing data and measured zero.");
        }
        finally
        {
            File.Delete(path);
            File.Delete(legacyPath);
        }
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
