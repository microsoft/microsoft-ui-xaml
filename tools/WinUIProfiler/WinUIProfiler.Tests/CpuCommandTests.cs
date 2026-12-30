// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Symbols;

// The cpu command: the samples of a part of a recording, its functions, its call tree, and one function's callers and
// callees. And symbolize's result as JSON, with its progress in the error output.
internal static class CpuCommandTests
{
    // Milliseconds aren't whole ticks at this rate.
    private const long Frequency = 10_000_000, Start = 1_000_000;
    private const ulong AppBase = 0x7FF0_0000_0000, CoreBase = 0x7FF1_0000_0000;

    internal static void Run()
    {
        WithSession(WriteCalls, path =>
        {
            NameFunctions(path);
            TimeRange(path);
            Functions(path);
            Tree(path);
            Function(path);
            Text(path);
            UsageErrors(path);
        });
        WithSession(WriteCalls, path =>
        {
            NameFunctions(path, "Recurse", "Middle");
            GroupUnnamed(path);
        });
        DeepStacks();
        NoSamples();
        SymbolizeJson();
        Console.WriteLine("Passed: the cpu command prints a time range, functions, call trees, callers and callees, and symbolize prints JSON and its progress.");
    }

    // 8 samples, each standing for 2 ms:
    //   Main > Layout::Measure > Layout::MeasureOverride (2), Main > Recurse > Middle > Recurse > Leaf, Main > Draw,
    //   Main > 0x1400 and Main alone on thread 5, and in Core.dll 0xABC0 > Layout::Measure and Layout::Measure > draw on
    //   thread 6.
    private static void WriteCalls(SessionWriter writer)
    {
        var app = new SampledModule(1, @"C:\WinUIProfilerTests\Missing\App.dll", AppBase, 0x10000, 0);
        var core = new SampledModule(1, @"C:\WinUIProfilerTests\Missing\Core.dll", CoreBase, 0x10000, 0);
        CodeFrame main = App(0x1000), measure = App(0x1100), measureOverride = App(0x1200), recurse = App(0x1300), middle = App(0x1310),
            leaf = App(0x1320), draw = App(0x1330), unnamed = App(0x1400), coreMeasure = Core(0x1000), coreDraw = Core(0x1100);
        Sample(-10_000, 5, main);
        Sample(100_001, 5, measureOverride, measure, main);
        Sample(105_000, 5, measureOverride, measure, main);
        Sample(200_000, 5, leaf, recurse, middle, recurse, main);
        Sample(300_000, 6, coreMeasure, new(null, 0xABC0));
        Sample(400_000, 6, coreDraw, coreMeasure);
        Sample(400_000, 5, draw, main);
        Sample(500_000, 5, unnamed, main);
        writer.SetCpuSampling(new(2.0, false, 8, [app, core]), null);

        CodeFrame App(ulong rva) => new(app, AppBase + rva);
        CodeFrame Core(ulong rva) => new(core, CoreBase + rva);
        void Sample(long ticks, int thread, params CodeFrame[] frames) =>
            writer.PostSample(new(Start + ticks, 1, thread, frames), wait: true);
    }

    private static void NameFunctions(string path, params string[] except)
    {
        using var connection = new SqliteConnection($"Data Source={CpuSchema.PathFor(path)};Pooling=False");
        connection.Open();
        foreach (var (module, rva, name) in new[]
        {
            ("App.dll", 0x1000, "Main"), ("App.dll", 0x1100, "Layout::Measure"), ("App.dll", 0x1200, "Layout::MeasureOverride"),
            ("App.dll", 0x1300, "Recurse"), ("App.dll", 0x1310, "Middle"), ("App.dll", 0x1320, "Leaf"), ("App.dll", 0x1330, "Draw"),
            ("Core.dll", 0x1000, "Layout::Measure"), ("Core.dll", 0x1100, "draw")
        }.Where(function => !except.Contains(function.Item3)))
        {
            Sql.Execute(connection, $"""
                UPDATE CodeAddresses SET Function = '{name}'
                WHERE Rva = {rva} AND ModuleId = (SELECT ModuleId FROM Modules WHERE Name = '{module}')
                """);
        }
    }

    private static void TimeRange(string path)
    {
        var whole = Json(path);
        Check(whole.GetProperty("Samples").GetInt64() == 8 && whole.GetProperty("FromMilliseconds").ValueKind == JsonValueKind.Null &&
            whole.GetProperty("ToMilliseconds").ValueKind == JsonValueKind.Null, "Without a range every sample counts.");
        foreach (var part in new[] { "Functions", "Tree", "Function" })
        {
            Check(whole.GetProperty(part).ValueKind == JsonValueKind.Null, $"{part} must be null when it isn't asked for.");
        }

        foreach (var (arguments, samples, threads, exclusive) in new (string[], int, string, string)[]
        {
            (["--from-ms", "10.0001", "--to-ms", "20"], 3, "5:3", "App.dll!Layout::MeasureOverride:2 App.dll!Leaf:1"),
            (["--from-ms", "10.0002", "--to-ms", "19.9999"], 1, "5:1", "App.dll!Layout::MeasureOverride:1"),
            (["--from-ms", "40"], 3, "5:2 6:1", "App.dll!0x1400:1 App.dll!Draw:1 Core.dll!draw:1"),
            (["--to-ms", "-1"], 1, "5:1", "App.dll!Main:1"),
            (["--from-ms", "30", "--to-ms", "40", "--thread", "6"], 2, "6:2 5:1", "Core.dll!Layout::Measure:1 Core.dll!draw:1"),
            (["--from-ms", "31", "--to-ms", "39"], 0, "", "")
        })
        {
            var json = Json([path, .. arguments]);
            var actual = (json.GetProperty("Samples").GetInt32(), List(json.GetProperty("Threads"), "ThreadId"), List(json.GetProperty("Exclusive"), "Frame"));
            Check(actual == (samples, threads, exclusive), $"cpu {string.Join(' ', arguments)} must have {(samples, threads, exclusive)}, not {actual}.");
            Check(json.GetProperty("Sampling").GetProperty("Samples").GetInt32() == 8, "The recording's own sample count doesn't change.");
        }

        var range = Json(path, "--from-ms", "10.0001", "--to-ms", "20");
        Check(range.GetProperty("FromMilliseconds").GetDouble() == 10.0001 && range.GetProperty("ToMilliseconds").GetDouble() == 20 &&
            range.GetProperty("Exclusive")[0].GetProperty("Ms").GetDouble() == 4, "The range is in the result.");
        Check(CpuProfileReader.ReadStacks(path, 6, range: new(0, 35)) is { Samples: 1, Threads.Count: 2 },
            "Call stacks can be read for a range too.");

        static string List(JsonElement rows, string name) =>
            string.Join(' ', rows.EnumerateArray().Select(row => $"{row.GetProperty(name)}:{row.GetProperty("Samples")}"));
    }

    private static void Functions(string path)
    {
        const string bySelf = "App.dll!Layout::MeasureOverride=2/2 App.dll!Main=1/6 Core.dll!Layout::Measure=1/2 App.dll!0x1400=1/1 " +
            "App.dll!Draw=1/1 App.dll!Leaf=1/1 Core.dll!draw=1/1 App.dll!Layout::Measure=0/2 ?!0xABC0=0/1 App.dll!Middle=0/1 App.dll!Recurse=0/1";
        foreach (var (arguments, rows, page) in new (string[], string, string)[]
        {
            ([], bySelf, "self 0+11 of 11, next "),
            (["--sort", "self", "--count", "0"], bySelf, "self 0+11 of 11, next "),
            (["--offset", "2", "--count", "3"], "Core.dll!Layout::Measure=1/2 App.dll!0x1400=1/1 App.dll!Draw=1/1", "self 2+3 of 11, next 5"),
            (["--offset", "10", "--count", "3"], "App.dll!Recurse=0/1", "self 10+1 of 11, next "),
            (["--offset", "11"], "", "self 11+0 of 11, next "),
            (["--sort", "inclusive", "--count", "4"],
                "App.dll!Main=1/6 App.dll!Layout::MeasureOverride=2/2 Core.dll!Layout::Measure=1/2 App.dll!Layout::Measure=0/2",
                "inclusive 0+4 of 11, next 4"),
            (["--thread", "6"], "Core.dll!Layout::Measure=1/2 Core.dll!draw=1/1 ?!0xABC0=0/1", "self 0+3 of 3, next "),
            (["--from-ms", "31", "--to-ms", "39"], "", "self 0+0 of 0, next ")
        })
        {
            var functions = Json([path, "--functions", .. arguments]).GetProperty("Functions");
            var actualPage = $"{functions.GetProperty("Sort")} {functions.GetProperty("Offset")}+{functions.GetProperty("Returned")} of " +
                $"{functions.GetProperty("Total")}, next {functions.GetProperty("NextOffset")}";
            Check((Rows(functions.GetProperty("Rows")), actualPage) == (rows, page),
                $"cpu --functions {string.Join(' ', arguments)} must list '{rows}' ({page}), not '{Rows(functions.GetProperty("Rows"))}' ({actualPage}).");
        }

        var all = Json(path, "--functions").GetProperty("Functions").GetProperty("Rows");
        Check(all[1].GetProperty("Module").GetString() == "App.dll" && all[1].GetProperty("Frame").GetString() == "Main" &&
            all[1].GetProperty("Named").GetBoolean() && all[1].GetProperty("SelfMs").GetDouble() == 2 &&
            all[1].GetProperty("InclusiveMs").GetDouble() == 12 && !all[3].GetProperty("Named").GetBoolean(),
            "A function has its module, name and time, and says when its name isn't known.");
    }

    private static void Tree(string path)
    {
        const string measured = "Layout::Measure 2/0 (Layout::MeasureOverride 2/2)";
        const string all = $"Main 6/1 ({measured}, 0x1400 1/1, Draw 1/1, Recurse 1/0 (Middle 1/0 (Recurse 1/0 (Leaf 1/1)))), " +
            "0xABC0 1/0 (Layout::Measure 1/1), Layout::Measure 1/0 (draw 1/1)";
        foreach (var (arguments, tree) in new (string[], string)[]
        {
            ([], all),
            (["--min-percent", "0"], all),
            (["--min-percent", "12.5"], all),
            (["--depth", "4", "--thread", "5"], $"Main 6/1 ({measured}, 0x1400 1/1, Draw 1/1, Recurse 1/0 (Middle 1/0 (Recurse 1/0*)))"),
            (["--depth", "1"], "Main 6/1*, 0xABC0 1/0*, Layout::Measure 1/0*"),
            (["--depth", "2"], "Main 6/1 (Layout::Measure 2/0*, 0x1400 1/1, Draw 1/1, Recurse 1/0*), 0xABC0 1/0 (Layout::Measure 1/1), " +
                "Layout::Measure 1/0 (draw 1/1)"),
            (["--min-percent", "25"], $"Main 6/1* ({measured})"),
            (["--min-percent", "25.1"], "Main 6/1*"),
            (["--min-percent", "100"], ""),
            // A share of the samples that are left, not of all.
            (["--min-percent", "100", "--from-ms", "10", "--to-ms", "15"], $"Main 2/0 ({measured})"),
            (["--from-ms", "31", "--to-ms", "39"], "")
        })
        {
            var actual = Outline(Json([path, "--tree", .. arguments]).GetProperty("Tree"));
            Check(actual == tree, $"cpu --tree {string.Join(' ', arguments)} must be '{tree}', not '{actual}'.");
        }

        var main = Json(path, "--tree").GetProperty("Tree")[0];
        Check(main.GetProperty("Module").GetString() == "App.dll" && main.GetProperty("Named").GetBoolean() &&
            main.GetProperty("Ms").GetDouble() == 12 && main.GetProperty("SelfMs").GetDouble() == 2, "A call has its module and time.");
    }

    private static void Function(string path)
    {
        const string both = "Core.dll!Layout::Measure=1/2 App.dll!Layout::Measure=0/2";
        foreach (var (arguments, matches, callers, callees) in new (string[], string, string?, string?)[]
        {
            (["measureoverride"], "App.dll!Layout::MeasureOverride=2/2", "Layout::Measure 2/0 (Main 2/0)", ""),
            // The exact name leaves out the longer one, but not another module's function.
            (["Layout::Measure"], both, null, null),
            (["LAYOUT::MEASURE"], both, null, null),
            (["layout::"], "App.dll!Layout::MeasureOverride=2/2 " + both, null, null),
            (["Layout::Measure", "--module", "app"], "App.dll!Layout::Measure=0/2", "Main 2/0", "Layout::MeasureOverride 2/2"),
            (["core.dll!layout::measure"], "Core.dll!Layout::Measure=1/2", "0xABC0 1/0", "draw 1/1"),
            (["App.dll!L"], "App.dll!Layout::MeasureOverride=2/2 App.dll!Layout::Measure=0/2 App.dll!Leaf=1/1", null, null),
            (["Draw"], "App.dll!Draw=1/1", "Main 1/0", ""),
            (["draw"], "Core.dll!draw=1/1", "Layout::Measure 1/0", ""),
            (["DRAW"], "App.dll!Draw=1/1 Core.dll!draw=1/1", null, null),
            (["0x1400"], "App.dll!0x1400=1/1", "Main 1/0", ""),
            // Once per sample, from its outermost call.
            (["recurse"], "App.dll!Recurse=0/1", "Main 1/0", "Middle 1/0 (Recurse 1/0 (Leaf 1/1))"),
            (["leaf", "--depth", "2"], "App.dll!Leaf=1/1", "Recurse 1/0 (Middle 1/0*)", ""),
            (["main", "--depth", "1"], "App.dll!Main=1/6", "", "Layout::Measure 2/0*, 0x1400 1/1, Draw 1/1, Recurse 1/0*"),
            (["main", "--from-ms", "15", "--to-ms", "45"], "App.dll!Main=0/2", "",
                "Draw 1/1, Recurse 1/0 (Middle 1/0 (Recurse 1/0 (Leaf 1/1)))"),
            (["main", "--thread", "6"], "", null, null),
            (["Layout::Measure", "--module", "other"], "", null, null),
            (["nothing"], "", null, null)
        })
        {
            var function = Json([path, "--function", .. arguments]).GetProperty("Function");
            var selected = function.GetProperty("Selected");
            var actual = (Rows(function.GetProperty("Matches")),
                selected.ValueKind == JsonValueKind.Null ? null : Outline(function.GetProperty("Callers")),
                selected.ValueKind == JsonValueKind.Null ? null : Outline(function.GetProperty("Callees")));
            Check(actual == (matches, callers, callees),
                $"cpu --function {string.Join(' ', arguments)} must be {(matches, callers, callees)}, not {actual}.");
            Check(function.GetProperty("Text").GetString() == arguments[0] && (selected.ValueKind == JsonValueKind.Null
                    ? function.GetProperty("Callers").GetArrayLength() == 0 && function.GetProperty("Callees").GetArrayLength() == 0
                    : JsonElement.DeepEquals(selected, function.GetProperty("Matches")[0])),
                "The result repeats the text, and has callers and callees of the selected function only.");
        }
    }

    // Recurse and Middle have no name here, like 0x1400. With --group-unnamed, a module's functions without a name (?) are one
    // function, and one call where they called each other.
    private static void GroupUnnamed(string path)
    {
        var grouped = Json(path, "--group-unnamed", "--functions", "--tree", "--function", "leaf");
        var actual = $"""
            {grouped.GetProperty("Samples")} samples
            {Rows(grouped.GetProperty("Functions").GetProperty("Rows"))}
            {Outline(grouped.GetProperty("Tree"))}
            {Outline(grouped.GetProperty("Function").GetProperty("Callers"))}
            {Frames(grouped.GetProperty("Exclusive"))}
            {Frames(grouped.GetProperty("Inclusive"))}
            """;
        Check(actual == """
            8 samples
            App.dll!Layout::MeasureOverride=2/2 App.dll!Main=1/6 App.dll!?=1/2 Core.dll!Layout::Measure=1/2 App.dll!Draw=1/1 App.dll!Leaf=1/1 Core.dll!draw=1/1 App.dll!Layout::Measure=0/2 ?!?=0/1
            Main 6/1 (? 2/1 (Leaf 1/1), Layout::Measure 2/0 (Layout::MeasureOverride 2/2), Draw 1/1), ? 1/0 (Layout::Measure 1/1), Layout::Measure 1/0 (draw 1/1)
            ? 1/0 (Main 1/0)
            App.dll!Layout::MeasureOverride 2, App.dll ? 1, App.dll!Draw 1, App.dll!Leaf 1, App.dll!Main 1, Core.dll!Layout::Measure 1, Core.dll!draw 1
            App.dll!Main 6, App.dll ? 2, App.dll!Layout::Measure 2, App.dll!Layout::MeasureOverride 2, Core.dll!Layout::Measure 2, ? ? 1, App.dll!Draw 1, App.dll!Leaf 1, Core.dll!draw 1
            """, $"Functions without a name must be one per module: {actual}");
        Check(Outline(Json(path, "--group-unnamed", "--function", "main", "--depth", "1").GetProperty("Function").GetProperty("Callees")) ==
                "? 2/1*, Layout::Measure 2/0*, Draw 1/1" &&
            Rows(Json(path, "--group-unnamed", "--functions", "--thread", "5", "--from-ms", "50").GetProperty("Functions").GetProperty("Rows")) ==
                "App.dll!?=1/1 App.dll!Main=0/1", "The option works with the others.");
        foreach (var text in new[] { "0x1400", "0x", "?", "app.dll!?", "App.dll!0x1300" })
        {
            Check(Json(path, "--group-unnamed", "--function", text).GetProperty("Function").GetProperty("Matches").GetArrayLength() == 0,
                $"--function {text} must not match functions without a name.");
        }

        Check(Run(path, "--group-unnamed", "--functions") is (0, var functions, _) &&
            functions.Contains("  App.dll!?" + Environment.NewLine) && functions.Contains("Module!? is all of a module's functions without a name.") &&
            !functions.Contains("0x") && Run(path, "--group-unnamed") is (0, var lists, _) &&
            lists.Contains("  App.dll!?" + Environment.NewLine) && !lists.Contains("!0x"), "The text shows them as Module!?.");
        var separate = Json(path, "--functions", "--tree", "--function", "app.dll!0x");
        Check(separate.GetProperty("Functions").GetProperty("Total").GetInt32() == 11 &&
            Outline(separate.GetProperty("Tree")).Contains("0x1300 1/0 (0x1310 1/0 (0x1300 1/0 (Leaf 1/1)))") &&
            separate.GetProperty("Function").GetProperty("Matches").GetArrayLength() == 3 &&
            Frames(separate.GetProperty("Inclusive")).Contains("App.dll!0x1310 1 -"), "Without the option each address is a function.");

        // Each frame and its samples, with a - when it has no name.
        static string Frames(JsonElement rows) => string.Join(", ", rows.EnumerateArray().Select(row => row.GetProperty("Frame") switch
        {
            { ValueKind: JsonValueKind.Null } when !row.GetProperty("Named").GetBoolean() => $"{row.GetProperty("Module")} ? {row.GetProperty("Samples")}",
            var frame => $"{frame} {row.GetProperty("Samples")}" + (row.GetProperty("Named").GetBoolean() ? "" : " -")
        }));
    }

    private static void Text(string path)
    {
        Check(Run(path, "--from-ms", "10", "--to-ms", "20") is (0, var range, _) &&
            range.Contains("all 3 samples from 10.000 ms to 20.000 ms") && range.Contains("Exclusive") && range.Contains("Modules (2)"),
            "The text says which samples it has.");
        Check(Run(path, "--from-ms", "31", "--to-ms", "39", "--tree") is (0, var none, _) &&
            none.Contains("No samples from 31.000 ms to 39.000 ms.") && !none.Contains("Call tree"), "The text says that a range has no samples.");
        var (code, text, _) = Run(path, "--functions", "--count", "1", "--tree", "--depth", "2", "--function", "leaf");
        Check(code == 0 && !text.Contains("Exclusive") && !text.Contains("Modules (") && text.Contains("1 of 11 functions, from offset 0.") &&
            text.Contains("  App.dll!Main" + Environment.NewLine) && text.Contains("    App.dll!Layout::Measure ..." + Environment.NewLine) &&
            text.Contains("Called by (up to 2 levels)") && text.Contains("Calls (up to 2 levels)"),
            $"The text has the parts that were asked for: {text}");
        Check(Run(path, "--function", "measure") is (0, var several, _) && several.Contains("(top 3 of 3)") && several.Contains("--module") &&
            Run(path, "--function", "nothing") is (0, var unknown, _) && unknown.Contains("No sampled function matches 'nothing'."),
            "The text says how to select one of several functions.");
    }

    // A stack can be deeper than JSON is by default.
    private static void DeepStacks() => WithSession(writer =>
    {
        writer.PostSample(new(Start, 1, 5, [.. Enumerable.Range(0, 600).Select(level => new CodeFrame(null, 0x10000 + (ulong)level))]), wait: true);
        writer.SetCpuSampling(new(1.0, false, 1, []), null);
    }, path =>
    {
        Check(Levels(Json(path, "--tree").GetProperty("Tree")) == (12, true) &&
            Levels(Json(path, "--tree", "--depth", "1000").GetProperty("Tree")) == (600, false) &&
            Levels(Json(path, "--function", "0x10000", "--depth", "599").GetProperty("Function").GetProperty("Callers")) == (599, false),
            "Every level of a deep stack can be printed.");

        static (int Levels, bool Truncated) Levels(JsonElement tree)
        {
            var levels = 0;
            var truncated = false;
            for (; tree.GetArrayLength() == 1; tree = tree[0].GetProperty("Children"))
            {
                truncated = tree[0].GetProperty("Truncated").GetBoolean();
                levels++;
            }

            return (levels, truncated);
        }
    });

    private static void NoSamples() => WithSession(_ => { }, path =>
    {
        Check(Json(path, "--functions", "--tree", "--function", "Main").ValueKind == JsonValueKind.Null &&
            Run(path, "--tree") is (0, var text, _) && text.Contains("did not sample CPU"), "A session without CPU samples says so.");
    });

    private static void UsageErrors(string path)
    {
        foreach (string[] arguments in new string[][]
        {
            [], [path, path], ["trace.etl"], [path, "--thread", "0"], [path, "--top", "0"], [path, "--from-ms", "2", "--to-ms", "1"],
            [path, "--sort", "self"], [path, "--offset", "1"], [path, "--count", "1"], [path, "--functions", "--sort", "name"],
            [path, "--functions", "--count", "-1"], [path, "--depth", "3"], [path, "--functions", "--depth", "3"], [path, "--tree", "--depth", "0"],
            [path, "--tree", "--depth", "1001"], [path, "--min-percent", "3"], [path, "--function", "a", "--min-percent", "3"],
            [path, "--tree", "--min-percent", "-1"], [path, "--tree", "--min-percent", "101"], [path, "--module", "a"], [path, "--function"],
            [path, "--function", ""], [path, "--unknown"]
        })
        {
            Check(Run(arguments) is (2, "", { Length: > 0 }), $"cpu {string.Join(' ', arguments)} must be a usage error.");
        }

        Check(Run(path + ".missing.sqlite").Code == 3, "A missing file can't be read.");
    }

    private static void SymbolizeJson()
    {
        var symbols = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-CpuCommand-{Guid.NewGuid():N}");
        Directory.CreateDirectory(symbols);
        try
        {
            var used = SymbolPaths.Normalize(symbols);
            WithSession(WriteCalls, path =>
            {
                var (result, progress) = Symbolize(path, "--json");
                Check(Properties(result) == $"SymbolPath={used} Modules=2 Resolved=0 NotFound=0 NoIdentity=2 Portable=0 Failed=0 " +
                    "Skipped=0 Named=0 Addresses=10", $"The output must be only the result: {result}");
                Check(Starts(progress, "[1/2] App.dll: ", "[2/2] Core.dll: "),
                    $"The error output must get each module, the one with the most addresses first: {progress}");
                (result, progress) = Symbolize(path);
                Check(Starts(result, "App.dll: ", "Core.dll: ", "Symbolized 2 modules: ", "0 of 10 ") && progress.Length == 0,
                    $"Without --json the modules must stay in the output: {result}{progress}");

                // A module that is named already isn't looked up, so it isn't counted.
                using (var connection = SessionFile.Open(path, includeCpu: true, SqliteOpenMode.ReadWrite))
                {
                    Sql.Execute(connection, "UPDATE cpu.Modules SET SymbolStatus = 'Resolved' WHERE Name = 'App.dll'");
                }

                (result, progress) = Symbolize(path, "--json");
                Check(Properties(result).Contains(" Skipped=1 ", StringComparison.Ordinal) && Starts(progress, "[1/1] Core.dll: "),
                    $"Only the modules that are looked up must be counted: {result}{progress}");
            });
            WithSession(_ => { }, path =>
            {
                var (result, progress) = Symbolize(path, "--json");
                Check(Properties(result) == $"SymbolPath={used} Modules=0 Resolved=0 NotFound=0 NoIdentity=0 Portable=0 Failed=0 " +
                    "Skipped=0 Named=0 Addresses=0" && progress.Length == 0, $"A session without CPU samples has nothing to name: {result}{progress}");
            });
        }
        finally
        {
            Directory.Delete(symbols, recursive: true);
        }

        (string Output, string Error) Symbolize(string path, params string[] options)
        {
            using var output = new StringWriter();
            using var error = new StringWriter();
            Check(CliApplication.Run(["symbolize", path, "--symbol-path", symbols, .. options], output, error, default) == 0, $"symbolize failed: {error}");
            return (output.ToString(), error.ToString());
        }

        static string Properties(string text)
        {
            using var json = JsonDocument.Parse(text);
            return string.Join(' ', json.RootElement.EnumerateObject().Select(property => $"{property.Name}={property.Value}"));
        }

        // Whether the text has one line for each start.
        static bool Starts(string text, params string[] starts) =>
            text.Split(Environment.NewLine, StringSplitOptions.RemoveEmptyEntries) is var lines && lines.Length == starts.Length &&
                lines.Zip(starts).All(line => line.First.StartsWith(line.Second, StringComparison.Ordinal));
    }

    // Each function as Module!Frame=self/inclusive samples.
    private static string Rows(JsonElement rows) => string.Join(' ', rows.EnumerateArray().Select(row =>
        $"{row.GetProperty("Module")}!{Frame(row)}={row.GetProperty("SelfSamples")}/{row.GetProperty("InclusiveSamples")}"));

    // Each call as Frame samples/self samples, with a * when it's truncated, and its children in parentheses.
    private static string Outline(JsonElement tree) => string.Join(", ", tree.EnumerateArray().Select(node =>
        $"{Frame(node)} {node.GetProperty("Samples")}/{node.GetProperty("SelfSamples")}" +
        (node.GetProperty("Truncated").GetBoolean() ? "*" : "") +
        (node.GetProperty("Children").GetArrayLength() > 0 ? $" ({Outline(node.GetProperty("Children"))})" : "")));

    // A function's name, or ? for null: all of a module's functions without one.
    private static string Frame(JsonElement function)
    {
        var frame = function.GetProperty("Frame");
        Check(frame.ValueKind != JsonValueKind.Null || !function.GetProperty("Named").GetBoolean(), "Only a function without a name has none.");
        return frame.GetString() ?? "?";
    }

    private static void WithSession(Action<SessionWriter> write, Action<string> check)
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-CpuCommand-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(1, "Cpu", null, Frequency, Start, SessionCoverage.ProcessStart)))
            {
                write(writer);
            }

            check(path);
        }
        finally
        {
            foreach (var file in new[] { path, CpuSchema.PathFor(path) })
            {
                foreach (var suffix in new[] { "", "-wal", "-shm" }) File.Delete(file + suffix);
            }
        }
    }

    private static (int Code, string Output, string Error) Run(params string[] arguments)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var code = CliApplication.Run(["cpu", .. arguments], output, error, default);
        return (code, output.ToString(), error.ToString());
    }

    private static JsonElement Json(params string[] arguments)
    {
        var (code, output, error) = Run([.. arguments, "--json"]);
        Check(code == 0, $"cpu {string.Join(' ', arguments.Skip(1))} must succeed: {error}");
        using var json = JsonDocument.Parse(output, new() { MaxDepth = 4000 });
        return json.RootElement.Clone();
    }

    private static void Check(bool condition, string description)
    {
        if (!condition) throw new InvalidOperationException(description);
    }
}
