using System.Security.Cryptography;
using System.Text.Json;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

internal static class InteractionTests
{
    internal static void Run()
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-Interactions-{Guid.NewGuid():N}.sqlite");
        var configPath = path + ".json";
        var marker = new MarkerProvider("SampleMarkers", Guid.Parse("11223344-5566-7788-99aa-bbccddeeff00"));
        var config = new InteractionConfig(1, marker.Id, "Work/Start", "Work/Stop", "InteractionId", "Stage")
            { DetailFields = ["Reason", "Rebuilds"] };
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "Interactions", null, 1000, 0, SessionCoverage.Trace)))
            {
                long sequence = 0;
                void Mark(long qpc, bool start, object? id, string stage = "Action", int thread = 7, MarkerProvider? provider = null) =>
                    writer.Process(++sequence, new(qpc, qpc, 42, thread, XamlProvider.Marker, true,
                        start ? "Work/Start" : "Work/Stop", 0,
                        [new("InteractionId", id), new("Stage", stage), new("Reason", "LayoutChanged"), new("Rebuilds", 4U)],
                        provider ?? marker));
                Mark(150, false, "A");
                Mark(50, true, "A");
                Mark(60, true, "B");
                Mark(170, false, "B", thread: 9);
                Mark(55, true, "A", "Prepare");
                Mark(90, false, "A", "Prepare");
                Mark(100, true, "C");
                Mark(110, true, "C");
                Mark(120, false, "C");
                Mark(140, false, "D");
                Mark(180, true, "E");
                Mark(145, true, null);
                Mark(100, true, "Unrelated", provider: new("Other", Guid.NewGuid()));
                Mark(200, true, ulong.MaxValue);
                Mark(210, false, ulong.MaxValue);
                Mark(220, true, ulong.MaxValue.ToString(System.Globalization.CultureInfo.InvariantCulture));
                Mark(230, false, ulong.MaxValue.ToString(System.Globalization.CultureInfo.InvariantCulture));
                writer.Process(++sequence, new(200, 200, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", true), new("FrameNumber", 1U)]));
                writer.Process(++sequence, new(250, 250, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", false), new("FrameNumber", 1U)]));
                writer.Process(++sequence, new(260, 260, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", true), new("FrameNumber", 2U)]));
                Mark(265, true, "TieLate");
                writer.Process(++sequence, new(270, 270, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", false), new("FrameNumber", 2U)]));
                Mark(270, false, "TieLate");
                writer.Process(++sequence, new(280, 280, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", true), new("FrameNumber", 3U)]));
                Mark(285, true, "TieEarly");
                Mark(300, false, "TieEarly");
                writer.Process(++sequence, new(300, 300, 42, 7, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", false), new("FrameNumber", 3U)]));
                Mark(310, true, "F");
                Mark(320, true, "F");
                Mark(330, false, "F");
                Mark(340, true, "F");
                Mark(350, false, "F");
                Mark(360, false, "F");
                writer.Process(++sequence, new(400, 400, 42, 11, XamlProvider.Marker, true, "Work/Start", 0,
                    [new("InteractionId", "MidTick"), new("Stage", "Action")], marker));
                writer.Process(++sequence, new(410, 410, 42, 11, XamlProvider.Marker, true, "Work/Stop", 0,
                    [new("InteractionId", "MidTick"), new("Stage", "Action")], marker));
                writer.Process(++sequence, new(420, 420, 42, 11, XamlProvider.Xaml, true, "CoreServices_Frame", 0,
                    [new("IsStart", false), new("FrameNumber", 1U)]));
                foreach (var stage in new object[] { 7U, "7" })
                {
                    writer.Process(++sequence, new(430, 430, 42, 7, XamlProvider.Marker, true, "Work/Start", 0,
                        [new("InteractionId", "NumericStage"), new("Stage", stage)], marker));
                    writer.Process(++sequence, new(440, 440, 42, 7, XamlProvider.Marker, true, "Work/Stop", 0,
                        [new("InteractionId", "NumericStage"), new("Stage", stage)], marker));
                }
                writer.Process(++sequence, new(450, 450, 42, 7, XamlProvider.Marker, true, "Whole/Start", 0,
                    [new("InteractionId", "Whole")], marker));
                writer.Process(++sequence, new(460, 460, 42, 7, XamlProvider.Marker, true, "Whole/Stop", 0,
                    [new("InteractionId", "Whole")], marker));
                var guid = Guid.Parse("aabbccdd-1122-3344-5566-778899aabbcc");
                Mark(470, true, guid);
                Mark(480, false, guid.ToString("D"));
                foreach (var (starts, stage) in new (bool, object)[] { (true, guid), (false, guid.ToString("D")) })
                    writer.Process(++sequence, new(starts ? 470 : 480, starts ? 470 : 480, 42, 7,
                        XamlProvider.Marker, true, starts ? "Work/Start" : "Work/Stop", 0,
                        [new("InteractionId", "GuidStageMismatch"), new("Stage", stage)], marker));
                var validGuid = Guid.Parse("aabbccdd-1122-3344-5566-778899aabbdd");
                Mark(490, true, validGuid);
                Mark(490, true, validGuid.ToString("D"));
                Mark(500, false, validGuid);
                Mark(500, false, validGuid.ToString("D"));
            }
            var hash = SHA256.HashData(File.ReadAllBytes(path));
            var ticks = SessionFile.ReadFrames(path);
            var result = SessionFile.ReadInteractions(path, config);
            var complete = result.Intervals.Where(item => item.Status == "complete").ToArray();
            Check(complete.Length == 12 && result.Intervals.Count(item => item.Status == "ambiguous") == 9 &&
                result.Intervals.Count(item => item.Status == "missingStart") == 3 &&
                result.Intervals.Count(item => item.Status == "missingStop") == 3 &&
                result.Intervals.Count(item => item.Status == "missingCorrelation") == 1,
                "Interleaved/nested actions must pair independently; ambiguous or missing boundaries must not be guessed.");
            Check(complete.Where(item => item.Start!.Qpc == 490)
                .Select(item => item.Start!.CorrelationType).Order().SequenceEqual(["guid", "string"]) &&
                result.Intervals.Where(item => item.Start?.Qpc == 470 || item.Stop?.Qpc == 480)
                    .All(item => item.Status is "missingStart" or "missingStop"),
                "GUID and canonical string values must remain separate for both correlation and stage keys.");
            Check(complete.Single(item => item.Start!.Correlation is { ValueKind: JsonValueKind.String } id &&
                id.GetString() == "MidTick").NextTickEndQpc == 420,
                "A tick with an unrecorded start still supplies an observed completion.");
            var numericStages = complete.Where(item => item.Start!.Correlation is { ValueKind: JsonValueKind.String } id &&
                id.GetString() == "NumericStage").ToArray();
            Check(numericStages.Length == 2 && numericStages.All(item => item.ElapsedMilliseconds == 10) &&
                numericStages.Select(item => item.Start!.StageValue!.Value.ValueKind).Distinct().Count() == 2,
                "Integer/enum and string stages must remain distinguishable and must not be reported missing.");
            Check(result.Intervals.Where(item => (item.Start ?? item.Stop)!.Correlation is
                    { ValueKind: JsonValueKind.String } id && id.GetString() == "F")
                .All(item => item.Status == "ambiguous" && item.ElapsedMilliseconds is null &&
                    (item.Start is null) != (item.Stop is null)),
                "Overlapping IDs must stay ambiguous until all boundaries are exhausted, without inventing start/stop pairs.");
            Check(complete.Single(item => item.Start!.Correlation!.Value.ValueKind == JsonValueKind.String &&
                    item.Start.Correlation.Value.GetString() == "TieLate").NextTickEndQpc == 300 &&
                complete.Single(item => item.Start!.Correlation!.Value.ValueKind == JsonValueKind.String &&
                    item.Start.Correlation.Value.GetString() == "TieEarly").NextTickEndQpc == 300,
                "Equal-QPC stops must respect sequence order on both sides of the tick completion.");
            var action = complete.Single(item => item.Start!.Correlation!.Value.ValueKind == JsonValueKind.String &&
                item.Start.Correlation.Value.GetString() == "A" && item.Start.Stage == "Action");
            Check(action.ElapsedMilliseconds == 100 && action.StartToNextTickEndMilliseconds == 200 &&
                action.NextTickEndQpc == 250 && action.Start!.Sequence > action.Stop!.Sequence,
                "Use (Qpc, Seq), preserve arrival identity, and separate marker completion from later tick completion.");
            var preparation = complete.Single(item => item.Start!.Stage == "Prepare");
            Check(preparation.ElapsedMilliseconds == 35 && preparation.Start!.Details["Reason"].GetString() == "LayoutChanged" &&
                preparation.Stop!.Details["Rebuilds"].GetUInt32() == 4,
                "Recorded stage reasons/counts must be retained without treating every call as a rebuild.");
            Check(complete.Any(item => item.Start!.Correlation!.Value.ValueKind == JsonValueKind.Number &&
                    item.Start.Correlation.Value.GetUInt64() == ulong.MaxValue) &&
                complete.Any(item => item.Start!.Correlation!.Value.ValueKind == JsonValueKind.String &&
                    item.Start.Correlation.Value.GetString() == ulong.MaxValue.ToString(System.Globalization.CultureInfo.InvariantCulture)),
                "Full-width numeric and string correlation identities must remain distinct.");
            Check(ticks.SequenceEqual(SessionFile.ReadFrames(path)) &&
                hash.SequenceEqual(SHA256.HashData(File.ReadAllBytes(path))),
                "Interaction analysis must not mutate tick attribution or the recording.");
            Check(SessionFile.ReadInteractions(path, config with { ProviderId = Guid.NewGuid() }).Intervals.Count == 0,
                "Other providers' similarly named events cannot substitute for missing markers.");
            File.WriteAllText(configPath, JsonSerializer.Serialize(config,
                new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase }));
            using var output = new StringWriter();
            using var error = new StringWriter();
            Check(CliApplication.Run(["interactions", path, "--config", configPath, "--count", "1", "--json"],
                output, error, default) == 0, $"Interaction CLI failed: {error}");
            using (var json = JsonDocument.Parse(output.ToString()))
                Check(json.RootElement.GetProperty("returned").GetInt32() == 1 &&
                    json.RootElement.GetProperty("intervals")[0].GetProperty("elapsedMilliseconds").GetDouble() == 100 &&
                    json.RootElement.GetProperty("total").GetInt32() == 28,
                    "CLI paging must retain exact intervals and distinguish returned from total observations.");
            File.WriteAllText(configPath, JsonSerializer.Serialize(config with { StageField = "NotRecorded" },
                new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase }));
            output.GetStringBuilder().Clear();
            Check(CliApplication.Run(["interactions", path, "--config", configPath], output, error, default) == 0 &&
                output.ToString().Contains("missingStage"), "Missing configured stage fields must be explicit.");
            File.WriteAllText(configPath, JsonSerializer.Serialize(new
            {
                schemaVersion = 1, providerId = marker.Id, startEvent = "Whole/Start", stopEvent = "Whole/Stop",
                correlationField = "InteractionId"
            }));
            output.GetStringBuilder().Clear();
            Check(CliApplication.Run(["interactions", path, "--config", configPath, "--json"], output, error, default) == 0,
                $"Omitting a stage field must select whole-action mode: {error}");
            using (var json = JsonDocument.Parse(output.ToString()))
                Check(json.RootElement.GetProperty("total").GetInt32() == 1 &&
                    json.RootElement.GetProperty("intervals")[0].GetProperty("elapsedMilliseconds").GetDouble() == 10,
                    "Whole-action mode must read the real recorded pair without a stage field.");
            File.WriteAllText(configPath, JsonSerializer.Serialize(new
            {
                schemaVersion = 1, providerId = marker.Id, startEvent = "Whole/Start", stopEvent = "Whole/Stop",
                correlationField = "InteractionId", stageFiled = "Stage"
            }));
            Check(CliApplication.Run(["interactions", path, "--config", configPath], output, error, default) == 3,
                "Unknown configuration fields must not silently change the selected marker contract.");
            using var canceled = new CancellationTokenSource();
            canceled.Cancel();
            Check(CliApplication.Run(["interactions", path, "--config", configPath], output, error, canceled.Token) == 4,
                "Canceled analysis must not return successful empty data.");
            Console.WriteLine("Passed: interaction boundaries, stages, correlation identity, reordered events, next ticks and read-only CLI.");
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm", configPath })
                File.Delete(file);
        }
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
