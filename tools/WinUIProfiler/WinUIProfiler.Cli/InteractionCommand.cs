using System.Globalization;
using System.Text.Json;
using System.Text.Json.Serialization;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static class InteractionCommand
{
    internal static int Run(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        try
        {
            token.ThrowIfCancellationRequested();
            if (args is ["interactions", "--help"])
            {
                output.WriteLine("interactions <session.sqlite> --config <interactions.json> [--offset N] [--count N] [--json]\n" +
                    "Pairs recorded action/stage markers. Counts default to 1000; 0 reads all. Configure provider capture before recording.");
                return 0;
            }
            var options = CommandArguments.Parse(args.Skip(1), ["--config", "--offset", "--count"], ["--json"]);
            options.RequirePositionals(1);
            var jsonOptions = new JsonSerializerOptions
            {
                PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true,
                UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow
            };
            using var stream = File.OpenRead(options.Required("--config"));
            var config = JsonSerializer.Deserialize<InteractionConfig>(stream, jsonOptions)
                ?? throw new InvalidDataException("Interaction configuration cannot be null.");
            var offset = options.Integer("--offset", 0);
            var count = options.Integer("--count", 1000);
            var result = SessionFile.ReadInteractions(options.Positionals[0], config, token);
            var page = count == 0 ? result.Intervals.Skip(offset).ToArray() : result.Intervals.Skip(offset).Take(count).ToArray();
            token.ThrowIfCancellationRequested();
            if (options.Has("--json"))
                output.WriteLine(JsonSerializer.Serialize(new
                {
                    schemaVersion = 1, config, result.Session, result.QpcFrequency,
                    total = result.Intervals.Count, offset, returned = page.Length, intervals = page, result.Note
                }, jsonOptions));
            else
            {
                output.WriteLine($"{result.Intervals.Count} recorded interval observation(s); {page.Length} shown.");
                foreach (var item in page)
                {
                    var marker = item.Start ?? item.Stop!;
                    output.WriteLine($"{marker.Correlation?.GetRawText() ?? "unknown"} / {marker.Stage ?? "unknown"}: {item.Status}; " +
                        $"marker elapsed={Number(item.ElapsedMilliseconds)} ms; " +
                        $"elapsed to next completed tick={Number(item.StartToNextTickEndMilliseconds)} ms " +
                        $"(tick {item.NextTickId?.ToString(CultureInfo.InvariantCulture) ?? "not observed"})");
                    if (item.Start is { } start) output.WriteLine($"  Start Seq={start.Sequence} QPC={start.Qpc} TID={start.ThreadId}: {JsonSerializer.Serialize(start.Details)}");
                    if (item.Stop is { } stop) output.WriteLine($"  Stop Seq={stop.Sequence} QPC={stop.Qpc} TID={stop.ThreadId}: {JsonSerializer.Serialize(stop.Details)}");
                }
                output.WriteLine($"Recording: {result.Session.Coverage}; retained from Seq={result.Session.CompleteFromSeq?.ToString(CultureInfo.InvariantCulture) ?? "start"}; " +
                    $"lost={result.Session.LostByEtw?.ToString(CultureInfo.InvariantCulture) ?? "unknown"}; dropped={result.Session.DroppedByProfiler?.ToString(CultureInfo.InvariantCulture) ?? "unknown"}.");
                output.WriteLine(result.Note);
            }
            return 0;
        }
        catch (OperationCanceledException) { error.WriteLine("Canceled."); return 4; }
        catch (ArgumentException failure) { error.WriteLine(failure.Message); return 2; }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or InvalidDataException or
            JsonException or Microsoft.Data.Sqlite.SqliteException or InvalidOperationException)
        {
            error.WriteLine($"Could not read interactions: {failure.Message}");
            return 3;
        }
    }

    private static string Number(double? value) => value?.ToString("N3", CultureInfo.InvariantCulture) ?? "unknown";
}
