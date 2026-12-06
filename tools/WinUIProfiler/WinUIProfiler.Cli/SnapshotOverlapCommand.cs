using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static class SnapshotOverlapCommand
{
    internal static int Run(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        try
        {
            if (args is ["overlap", "--help"])
            {
                output.WriteLine("overlap <session.sqlite> (--frame ID | --region ID) [--json]\n" +
                    "Shows retained snapshot overlap, not attributable overhead. Original timings are unchanged.");
                return 0;
            }
            var options = CommandArguments.Parse(args.Skip(1), ["--frame", "--region"], ["--json"]);
            options.RequirePositionals(1);
            long? Id(string name) => !options.Has(name) ? null
                : long.TryParse(options.Required(name), NumberStyles.None, CultureInfo.InvariantCulture, out var id) && id > 0
                    ? id : throw new ArgumentException($"{name} requires a positive ID.");
            var result = SessionFile.ReadSnapshotOverlap(options.Positionals[0], Id("--frame"), Id("--region"), token);
            if (options.Has("--json"))
                output.WriteLine(JsonSerializer.Serialize(result, new JsonSerializerOptions { WriteIndented = true }));
            else
            {
                output.WriteLine($"Snapshot timing evidence: {result.Status}; overlap: " +
                    (result.OverlapMilliseconds?.ToString("N3", CultureInfo.InvariantCulture) ?? "unknown") +
                    $" ms; {result.Captures.Count} overlapping retained capture(s).");
                output.WriteLine(result.Note);
                foreach (var capture in result.Captures)
                    output.WriteLine($"{capture.CaptureId:D}: clipped QPC {capture.StartQpc} to {capture.EndQpc}");
            }
            return 0;
        }
        catch (OperationCanceledException) { error.WriteLine("Canceled."); return 4; }
        catch (ArgumentException failure) { error.WriteLine(failure.Message); return 2; }
        catch (Exception failure) when (failure is IOException or InvalidDataException or
            Microsoft.Data.Sqlite.SqliteException or InvalidOperationException)
        {
            error.WriteLine($"Could not read snapshot overlap: {failure.Message}");
            return 3;
        }
    }
}
