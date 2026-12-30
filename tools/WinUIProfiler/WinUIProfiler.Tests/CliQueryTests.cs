using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

internal static class CliQueryTests
{
    internal static void Run()
    {
        RunComposition();
        RunEventRange();
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-CliFields-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "CliFields", DateTime.FromFileTimeUtc(100),
                1000, 0, SessionCoverage.Trace)))
            {
                writer.Process(1, new(1, 1, 42, 7, XamlProvider.Xaml, true, "Fields", 0,
                    [new("nan", double.NaN), new("positive", double.PositiveInfinity), new("negative", float.NegativeInfinity),
                        new("unsigned", ulong.MaxValue), new("signed", long.MinValue)]));
            }
            foreach (string[] command in new[]
            {
                new[] { "dump", path, "--json" },
                ["events", path, "--thread", "7", "--first-seq", "1", "--last-seq", "1", "--json"]
            })
            {
                using var output = new StringWriter();
                using var error = new StringWriter();
                var code = CliApplication.Run(command, output, error, default);
                if (code != 0) throw new InvalidOperationException($"{command[0]} must serialize nonfinite fields: {error}");
                using var json = JsonDocument.Parse(output.ToString());
                var text = output.ToString();
                if (!text.Contains("\"NaN\"") || !text.Contains("\"Infinity\"") || !text.Contains("\"-Infinity\"") ||
                    !text.Contains("18446744073709551615") || !text.Contains("-9223372036854775808"))
                    throw new InvalidOperationException("Raw fields must preserve named floats and full-width integer tokens.");
            }
            Console.WriteLine("Passed: CLI query and dump JSON preserve named floating-point values and full-width integers.");
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm" }) File.Delete(file);
        }
    }

    private static void RunEventRange()
    {
        const int kernelImage = 6;
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-CliEvents-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "CliEvents", null, 10_000_000, 1_000_000, SessionCoverage.Trace)))
            {
                Write(1, 7, 0, "Start");
                Write(2, 7, 10_001, "Measure");
                Write(3, 8, 15_000, "Commit");
                Write(4, 7, 20_000, "Arrange");
                // Stored later than its time says, as events of another reader can be.
                Write(5, 8, 12_000, "Late");
                Write(kernelImage, 7, 17_000, "Image/Load", XamlProvider.KernelImage);
                Write(7, 7, 1_234_567, "Measure");

                void Write(long seq, int thread, long ticks, string name, XamlProvider provider = XamlProvider.Xaml) =>
                    writer.Process(seq, new(1_000_000 + ticks, ticks / 10_000.0, 42, thread, provider, true, name, 0, []));
            }

            // Every thread's events in the order they were recorded, not in the order of their times.
            Expect(["--from-ms", "1", "--to-ms", "2"], ["2 Measure", "3 Commit", "4 Arrange", "5 Late"], 4, null, 1, 2);
            Expect(["--thread", "8", "--from-ms", "1.3"], ["3 Commit"], 1, null, 1.3, null, 8);
            // The time an event is listed with finds the event.
            Expect(["--to-ms", "1.0001"], ["1 Start", "2 Measure"], 2, null, null, 1.0001);
            Expect(["--from-ms", "123.4567", "--to-ms", "123.4567"], ["7 Measure"], 1, null, 123.4567, 123.4567);
            Expect(["--from-ms", "200"], [], 0, null, 200, null);
            // A thread alone stands for all of its events.
            Expect(["--thread", "7"], ["1 Start", "2 Measure", "4 Arrange", "7 Measure"], 4, null, null, null, 7);
            Expect(["--thread", "7", "--offset", "1", "--count", "2"], ["2 Measure", "4 Arrange"], 4, 3, null, null, 7);
            Expect(["--from-ms", "0", "--offset", "2", "--count", "2"], ["3 Commit", "4 Arrange"], 6, 4, 0, null);
            Expect(["--from-ms", "0", "--count", "0", "--filter", "measure"], ["2 Measure", "7 Measure"], 2, null, 0, null);
            Expect(["--from-ms", "0", "--bucket", "Xaml"], [], 0, null, 0, null);
            Expect(["--thread", "7", "--first-seq", "2", "--last-seq", "6"], ["2 Measure", "4 Arrange"], 2, null, null, null, 7, 2, 6);

            var (code, output, _) = Run(["--from-ms", "1", "--to-ms", "2", "--count", "1"]);
            if (code != 0 || !output.Contains("       1.000      7 ") || !output.Contains("1 of 4 events, from offset 0."))
                throw new InvalidOperationException($"The text must have each event's time and thread, and the page: {output}");
            foreach (string[] wrong in new[]
            {
                Array.Empty<string>(), ["--from-ms", "1", "--frame", "1"], ["--to-ms", "1", "--region", "1"],
                ["--from-ms", "1", "--row", "1", "--thread", "7"],
                ["--from-ms", "1", "--first-seq", "1", "--last-seq", "2", "--thread", "7"], ["--from-ms", "2", "--to-ms", "1"],
                ["--from-ms", "soon"], ["--frame", "1", "--thread", "7"], ["--row", "1"], ["--first-seq", "1", "--last-seq", "2"]
            })
            {
                (code, output, var error) = Run(wrong);
                if (code != 2 || output.Length != 0 || error.Length == 0)
                    throw new InvalidOperationException($"events {string.Join(' ', wrong)} must be a usage error, but exits with {code}.");
            }

            Console.WriteLine("Passed: events reads every thread's or one thread's events in a time range, a page at a time.");
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm" }) File.Delete(file);
        }

        (int Code, string Output, string Error) Run(string[] options)
        {
            using var output = new StringWriter();
            using var error = new StringWriter();
            var code = CliApplication.Run(["events", path, .. options], output, error, default);
            return (code, output.ToString(), error.ToString());
        }

        void Expect(string[] options, string[] events, long total, long? next, double? from, double? to, int? thread = null,
            long? first = null, long? last = null)
        {
            var (code, output, error) = Run([.. options, "--json"]);
            if (code != 0) throw new InvalidOperationException($"events {string.Join(' ', options)} must succeed: {error}");
            using var json = JsonDocument.Parse(output);
            var root = json.RootElement;
            var expected = JsonSerializer.Serialize(new
            {
                ThreadId = thread, FirstSeq = first, LastSeq = last, FromMilliseconds = from, ToMilliseconds = to,
                Returned = events.Length, Total = total, NextOffset = next
            });
            using var wanted = JsonDocument.Parse(expected);
            // The sequence number isn't in the JSON; the times above give it.
            long[] ticks = [0, 10_001, 15_000, 20_000, 12_000, 17_000, 1_234_567];
            var read = root.GetProperty("Events").EnumerateArray().Select(item => item.GetProperty("Event")).Select(item =>
                $"{Array.IndexOf(ticks, item.GetProperty("TimestampQpc").GetInt64() - 1_000_000) + 1} {item.GetProperty("Name").GetString()}");
            if (!wanted.RootElement.EnumerateObject().All(property => JsonElement.DeepEquals(property.Value, root.GetProperty(property.Name))) ||
                !read.SequenceEqual(events))
                throw new InvalidOperationException($"events {string.Join(' ', options)} must give {expected} and {string.Join(", ", events)}: {output}");
        }
    }

    internal static void RunComposition()
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-CliComposition-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "CliComposition", null, 1_000_000, 0, SessionCoverage.Trace)))
            {
                writer.Process(1, new(1000, 1, 42, 7, XamlProvider.DirectComposition, false, "RESOURCE_CREATION", 0,
                    [new("resourcePointer", ulong.MaxValue), new("resourceHandle", uint.MaxValue), new("channelHandle", 2U)],
                    EventId: 1, Version: 0));
                writer.Process(2, new(1100, 1.1, 42, 7, XamlProvider.XamlProfiler, true, "GraphicsResourceCreated", 0,
                    [new("ResourceKind", 0), new("ResourceName", "Composition.ContainerVisual"), new("HasLifetime", false)]));
                writer.Process(3, new(2000, 2, 42, 70, XamlProvider.DirectComposition, false, "RESOURCE_RELEASE", 0,
                    [new("resourcePointer", ulong.MaxValue), new("resourceHandle", uint.MaxValue), new("channelHandle", 0x20342520U)],
                    EventId: 30, Version: 0));
            }
            foreach (var view in new[] { "winui", "native" })
            {
                using var output = new StringWriter();
                using var error = new StringWriter();
                var code = CliApplication.Run(["composition", path, "--view", view, "--json"], output, error, default);
                if (code != 0) throw new InvalidOperationException($"composition {view} must succeed: {error}");
                using var json = JsonDocument.Parse(output.ToString());
                var root = json.RootElement;
                var row = root.GetProperty("Rows")[0];
                if (root.GetProperty("Summary").GetProperty("MatchedReleaseObservations").GetInt64() != 1 ||
                    row.GetProperty("ResourcePointer").GetString() != "0xffffffffffffffff" ||
                    row.GetProperty("ResourceHandle").GetString() != "0x00000000ffffffff" ||
                    row.GetProperty("ReleaseSeq").GetInt64() != 3 ||
                    (view == "winui" && row.GetProperty("Correlation").GetString() != "InferredSequence"))
                    throw new InvalidOperationException("Composition JSON must preserve native identities, observed endpoints and inferred attribution.");
            }
            foreach (string[] command in new[]
            {
                new[] { "composition", path, "--resource", "1", "--count", "1" },
                ["composition", path, "--view", "native", "--offset", "1", "--count", "0", "--json"]
            })
            {
                using var output = new StringWriter();
                using var error = new StringWriter();
                if (CliApplication.Run(command, output, error, default) != 0)
                    throw new InvalidOperationException($"Composition filtering and paging must succeed: {error}");
                if (command.Contains("--json"))
                {
                    using var json = JsonDocument.Parse(output.ToString());
                    if (json.RootElement.GetProperty("Returned").GetInt64() != 0 ||
                        json.RootElement.GetProperty("Total").GetInt64() != 1)
                        throw new InvalidOperationException("Composition paging must preserve total counts.");
                }
                else if (!output.ToString().Contains("InferredSequence / ReleaseObserved", StringComparison.Ordinal) ||
                    !output.ToString().Contains("not final COM destruction", StringComparison.Ordinal))
                    throw new InvalidOperationException("Composition text must expose confidence and avoid claiming final object destruction.");
            }
            using (var output = new StringWriter())
            using (var error = new StringWriter())
            {
                if (CliApplication.Run(["composition", path, "--view", "wrong"], output, error, default) != 2 ||
                    CliApplication.Run(["composition", path, "--resource", "0"], output, error, default) != 2 ||
                    CliApplication.Run(["composition", path, "--pid", "42"], output, error, default) != 2 ||
                    CliApplication.Run(["composition", "capture.etl"], output, error, default) != 2 ||
                    CliApplication.Run(["composition", path], output, error, new(canceled: true)) != 4)
                    throw new InvalidOperationException("Composition options and cancellation must follow CLI exit-code conventions.");
            }
            using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
            {
                connection.Open();
                Sql.Execute(connection, "DROP VIEW WinUICompositionLifetimes; DROP VIEW CompositionLifetimes;");
            }
            using (var output = new StringWriter())
            using (var error = new StringWriter())
            {
                if (CliApplication.Run(["composition", path], output, error, default) != 3 ||
                    !error.ToString().Contains("Re-import the original ETL", StringComparison.Ordinal) ||
                    CliApplication.Run(["info", path], output, error, default) != 0)
                    throw new InvalidOperationException("Older session files must give actionable composition guidance without breaking other readers.");
            }
            Console.WriteLine("Passed: composition CLI JSON/text, native-ID filtering, paging, validation and older-session guidance.");
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm" }) File.Delete(file);
        }
    }
}
