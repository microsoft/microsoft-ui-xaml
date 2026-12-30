// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Reflection;
using System.Reflection.PortableExecutable;
using System.Runtime.CompilerServices;
using System.Text;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using Microsoft.Diagnostics.Tracing;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Symbols;

// The names of the C# functions in a trace's CPU samples, from the .NET runtime's events.
internal static class ManagedCodeTests
{
    private const int Load = 143, Unload = 144, ModuleLoaded = 152, ModuleAtStart = 153, EntryPoint = 159;
    // Where the tests' compiled code is, and the image of an assembly.
    private const ulong Heap = 0x7FF8_0000_0000, Image = 0x7FF9_0000_0000;

    private static readonly Guid Runtime = new("e13c0d23-ccbc-4e12-931b-d9cc2eee27e4");
    private static readonly Guid Rundown = new("a669021c-c450-4609-a035-5af59af4df18");

    internal static void Run()
    {
        Names();
        ReusedAddresses();
        MethodsLoadedBefore();
        IncompleteEvents();
        PrecompiledCode();
        AssembliesByMethods();
        StoredNames();
        RecordedTrace();
        Console.WriteLine("Passed: a trace's C# functions are named, by address and time, and symbolizing keeps their names.");
    }

    private static void Names()
    {
        foreach (var (type, method, expected) in new[]
        {
            ("App.Program", "Main", "App.Program.Main"),
            ("App.Page", ".ctor", "App.Page..ctor"),
            ("dynamicClass", "IL_STUB_PInvoke", "dynamicClass.IL_STUB_PInvoke"),
            ("", "Main", "Main"),
            ("App.Page+<LoadAsync>d__3", "MoveNext", "App.Page.<LoadAsync>d__3.MoveNext"),
            ("System.Collections.Generic.List`1[System.__Canon]", "Add", "System.Collections.Generic.List<System.__Canon>.Add"),
            ("System.Collections.Generic.Dictionary`2+KeyCollection+Enumerator[System.Int32,App.Row+Cell]", "MoveNext",
                "System.Collections.Generic.Dictionary<System.Int32, App.Row.Cell>.KeyCollection.Enumerator.MoveNext"),
            ("App.Outer`1+Inner`2[System.Int32[],App.Box`1[System.Byte*],System.Int32[,]]", "Run",
                "App.Outer<System.Int32[]>.Inner<App.Box<System.Byte*>, System.Int32[,]>.Run"),
            ("App.<Read<App-Row,App-Cell>>d__3`1[System.Int32]", "MoveNext", "App.<Read<App-Row,App-Cell>>d__3<System.Int32>.MoveNext"),
            ("App.Box`1", "Fill", "App.Box`1.Fill"),
            (@"App.Odd\+Name\,Too`1[System.Int32]", "Run", "App.Odd+Name,Too<System.Int32>.Run"),
            // Forms that aren't known keep the runtime's name.
            ("App.Outer+Box`2[System.Int32]", "Run", "App.Outer.Box`2[System.Int32].Run"),
            ("App.Outer+Box`1[System.Int32", "Run", "App.Outer.Box`1[System.Int32.Run")
        })
        {
            Check(ManagedNames.Function(type, method) == expected,
                $"{type} and {method} must be {expected}, not {ManagedNames.Function(type, method)}.");
        }

        foreach (var (symbol, expected) in new[]
        {
            ("System.Boolean System.Collections.Generic.HashSet`1[System.__Canon]::Add(System.__Canon)",
                "System.Collections.Generic.HashSet<System.__Canon>.Add"),
            ("System.Collections.Generic.KeyValuePair`2[System.Int32, System.Int32] App.Table+Rows::First[System.Int32](System.Int32)",
                "App.Table.Rows.First"),
            ("System.Int32 System.Int32::System.Numerics.INumber<System.Int32,System.Int32>.Max(System.Int32, System.Int32)",
                "System.Int32.System.Numerics.INumber<System.Int32,System.Int32>.Max"),
            ("memcpy", "memcpy")
        })
        {
            Check(ManagedNames.FromSymbol(symbol) == expected, $"{symbol} must be {expected}, not {ManagedNames.FromSymbol(symbol)}.");
        }

        Check(ManagedNames.WithoutArguments("App.Outer`1+Inner`2[System.Int32,System.Int32,System.Int32]") == "App.Outer`1+Inner`2" &&
            ManagedNames.WithoutArguments(@"App.Odd\+Name") == "App.Odd+Name", "A type's name in its assembly has no arguments and escapes.");
    }

    // Code compiled again can be where other code was before.
    private static void ReusedAddresses()
    {
        var code = new ManagedCode(1);
        Method(code, Runtime, Load, 10_000, "First", Heap, 0x100);
        Method(code, Runtime, Unload, 20_000, "First", Heap, 0x100);
        Method(code, Runtime, Load, 30_000, "Second", Heap + 0x80, 0x1000);
        // Without the event of the second's unload.
        Method(code, Runtime, Load, 40_000, "Third", Heap + 0x1000, 0x40);
        Method(code, Runtime, Load, 9_000_000, "Fourth", Heap, 0x40);
        foreach (var (offset, time, expected) in new (ulong, long, string?)[]
        {
            (0, 10_000, "App.Code.First"), (0xFF, 19_999, "App.Code.First"), (0, 20_000, null), (0x100, 10_000, "App.Code.Second"),
            (0xFF, 30_000, "App.Code.Second"), (0x1010, 39_999, "App.Code.Second"), (0x1010, 40_000, "App.Code.Third"),
            (0x80, 40_000, null), (0x1040, 40_000, null), (0x1040, 39_999, "App.Code.Second"),
            // A call can come a moment before the event of the load, at most 0.1 s.
            (0, 8_000_000, "App.Code.Fourth"), (0, 7_999_999, null), (0x1000, 5_000, "App.Code.Second")
        })
        {
            Check(code.Find(Heap + offset, time)?.Function == expected,
                $"The code at 0x{offset:X} at {time} must be {expected}, not {code.Find(Heap + offset, time)?.Function}.");
        }
    }

    // The rundown lists what was loaded before it. Each recording on the PC can ask for one, so a trace can have several.
    private static void MethodsLoadedBefore()
    {
        const long second = 10_000_000;
        var code = new ManagedCode(1);
        Method(code, Runtime, Load, 1 * second, "Earlier", Heap, 0x40);
        Method(code, Runtime, Unload, 2 * second, "Earlier", Heap, 0x40);
        Method(code, Rundown, Load, 5 * second, "Listed", Heap, 0x40);
        Method(code, Rundown, Load, 5 * second, "Other", Heap + 0x40, 0x40);
        var listed = code.Find(Heap, 5 * second);
        Method(code, Rundown, Unload, 9 * second, "Listed", Heap, 0x40);
        Method(code, Rundown, Unload, 9 * second, "Other", Heap + 0x40, 0x40);
        Check(listed?.Function == "App.Code.Listed" && code.Find(Heap, 2 * second) == listed && code.Find(Heap, 10 * second) == listed &&
            code.Find(Heap + 0x40, 0)?.Function == "App.Code.Other",
            "A method the rundown lists was there from the start, or from when what was there before was unloaded, and stays when it's listed again.");
        Check(code.Find(Heap, 2 * second - 1)?.Function == "App.Code.Earlier" && code.Find(Heap, 0) is null,
            "A method the rundown lists wasn't there before another one was.");
    }

    private static void IncompleteEvents()
    {
        foreach (var (provider, id, complete) in new[]
        {
            (Runtime, Load, MethodPayload("Type", "Method", Heap, 0x40, 1, 1)), (Runtime, ModuleLoaded, ModulePayload(1, @"C:\App.dll")),
            (Rundown, ModuleAtStart, ModulePayload(1, @"C:\App.dll")), (Runtime, EntryPoint, EntryPointPayload("Type", "Method", Heap)),
            (Runtime, Unload, MethodPayload("Type", "Method", Heap, 0x40, 1, 1))
        })
        {
            var code = new ManagedCode(1);
            for (var length = 0; length < complete.Length; length++)
            {
                code.Read(provider, id, complete.AsSpan(0, length), 0);
            }

            code.Read(provider, id, complete, 0);
        }

        var ignored = new ManagedCode(1);
        ignored.Read(Runtime, Load, MethodPayload("Type", "Method", Heap, 0x40, 1, 1).AsSpan(0, 44), 0);
        ignored.Read(Runtime, Load, MethodPayload("Type", "Method", Heap, 0, 1, 1), 0);
        ignored.Read(Runtime, Load, MethodPayload("Type", "Method", ulong.MaxValue - 0x10, 0x40, 1, 1), 0);
        ignored.Read(Guid.NewGuid(), Load, MethodPayload("Type", "Method", Heap, 0x40, 1, 1), 0);
        Check(ignored.Find(Heap, 0) is null && ignored.Find(ulong.MaxValue, 0) is null, "An event that is cut off or not the runtime's names nothing.");
    }

    // Only the start of a precompiled method is in the trace: the rest of the function comes from its assembly's file.
    private static void PrecompiledCode()
    {
        var path = typeof(object).Assembly.Location;
        var (stamp, size) = (0, 0);
        using (var file = new PEReader(File.OpenRead(path)))
        {
            (stamp, size) = (file.PEHeaders.CoffHeader.TimeDateStamp, file.PEHeaders.PEHeader!.SizeOfImage);
        }

        var functions = ImageFunctions.Read(path, stamp, size)!;
        Check(functions.Length > 1_000 && functions.All(function => function.Start < function.End && function.End <= size) &&
            functions.Zip(functions.Skip(1)).All(pair => pair.First.End <= pair.Second.Start) && ImageFunctions.Read(path, stamp + 1, size) is null &&
            ImageFunctions.Read(path, stamp, size + 1) is null, "The functions of the image that was loaded, and of no other, must be read from its file.");
        var (function, next) = (functions[1_000], functions[1_001]);
        Check(ImageFunctions.At(functions, function.Start) == function && ImageFunctions.At(functions, function.End - 1) == function &&
            ImageFunctions.At(functions, next.Start) == next && ImageFunctions.At(functions, 0) is null &&
            ImageFunctions.At(functions, functions[^1].End) is null, "An offset must be in the function that has it.");

        var code = new ManagedCode(1);
        code.Read(Runtime, EntryPoint, EntryPointPayload("App.Precompiled", "Run", Image + function.Start), 5_000);
        Check(code.Find(Loaded(), Image + function.Start)?.Function == "App.Precompiled.Run" &&
            code.Find(Loaded(), Image + function.End - 1)?.Function == "App.Precompiled.Run", "All of a precompiled method's code has its name.");
        Check(code.Find(Loaded(), Image + next.Start) is null && code.Find(Loaded(stamp + 1), Image + function.Start) is null &&
            code.Find(Loaded(unloaded: 5_000), Image + function.Start) is null,
            "Other functions, another build of the file and an image that was there before have no name.");

        Method(code, Rundown, Load, 6_000, "Listed", Image + next.Start, next.End - next.Start);
        Check(code.Find(new SampledModule(1, @"C:\WinUIProfilerTests\Missing\App.dll", Image, size, 0), Image + next.Start)?.Function == "App.Code.Listed",
            "A precompiled method the rundown lists needs no file.");

        SampledModule Loaded(int? other = null, long unloaded = long.MaxValue) => new(1, path, Image, size, other ?? stamp) { UnloadQpc = unloaded };
    }

    // Without the event of a module's load, its file is the one that has the methods.
    private static void AssembliesByMethods()
    {
        var own = typeof(ManagedCodeTests).Assembly.Location;
        var copy = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-ManagedCode-{Guid.NewGuid():N}.dll");
        File.Copy(own, copy);
        try
        {
            string[] images = [typeof(object).Assembly.Location, own, @"C:\WinUIProfilerTests\Missing\App.dll"];
            var (run, fill) = (Row(typeof(ManagedCodeTests), nameof(Names)), Row(typeof(Box<>), nameof(Box<int>.Fill)));
            Check(Assembly(images, ("ManagedCodeTests", "Names", run), ("ManagedCodeTests+Box`1[System.Int32]", "Fill", fill)) == own,
                "An assembly must be found by its methods.");
            Check(Assembly([.. images, copy], ("ManagedCodeTests", "Names", run)) is null, "One of two files must not be guessed.");
            Check(Assembly(images, ("ManagedCodeTests", "Names", run), ("ManagedCodeTests", "Fill", fill)) is null &&
                Assembly(images, ("ManagedCodeTests", "Names", run + 1)) is null && Assembly(images, ("ManagedCodeTests", "Names", 0xFFFFFF)) is null,
                "Every method must be the assembly's.");
        }
        finally
        {
            File.Delete(copy);
        }

        static string? Assembly(string[] images, params (string Type, string Name, int Row)[] methods)
        {
            var code = new ManagedCode(1);
            for (var index = 0; index < methods.Length; index++)
            {
                var (type, name, row) = methods[index];
                code.Read(Runtime, Load, MethodPayload(type, name, Heap + (ulong)index * 0x100, 0x100, 7, row), 0);
            }

            return code.AssemblyOf(code.Find(Heap, 0)!, images);
        }

        static int Row(Type type, string method) =>
            type.GetMethod(method, BindingFlags.NonPublic | BindingFlags.Static)!.MetadataToken & 0xFFFFFF;
    }

    private static void StoredNames()
    {
        const string missing = @"WinUIProfilerTests\Missing\";
        var app = new SampledModule(1, $@"C:\{missing}App.dll", Image, 0x10000, 0);
        var native = new SampledModule(1, $@"C:\{missing}Native.dll", Image + 0x10000, 0x10000, 0);
        var code = new ManagedCode(1);
        code.Read(Runtime, ModuleLoaded, ModulePayload(1, $@"\Device\HarddiskVolume3\{missing}App.dll"), 0);
        code.Read(Runtime, ModuleLoaded, ModulePayload(2, $@"C:\{missing}Rows.dll"), 0);
        Method(code, Runtime, Load, 1_000, "First", Heap, 0x40);
        Method(code, Runtime, Load, 2_000, "Second", Heap, 0x40);
        Method(code, Rundown, Load, 9_000, "Listed", Heap + 0x100, 0x40, module: 2);
        Method(code, Rundown, Load, 9_000, "Dynamic", Heap + 0x200, 0x40, module: 3);
        Method(code, Rundown, Load, 9_000, "Precompiled", Image + 0x1000, 0x40);
        WithSession(1, writer =>
        {
            Sample(1_500, 1, new(null, Heap + 1, code.Find(Heap + 1, 1_500)));
            Sample(2_500, 1, new(null, Heap + 1, code.Find(Heap + 1, 2_500)));
            Sample(1_600, 1, new(null, Heap + 0x101));
            Sample(1_600, 1, new(null, Heap + 0x201));
            Sample(1_600, 1, new(app, Image + 0x1001));
            Sample(1_600, 1, new(app, Image + 0x2000));
            // Known before the event of its image, which the trace had loaded before it started.
            Sample(1_600, 1, new(null, Image + 0x10010));
            // Not known when it was sampled, by two methods, and in another process.
            Sample(1_600, 1, new(null, Heap + 2));
            Sample(2_600, 1, new(null, Heap + 2));
            Sample(1_600, 2, new(null, Heap + 0x102));
            writer.SetCpuSampling(new(1.0, false, 10, [app, native], Managed: code), null);
            writer.Close("Test complete");
            Check(writer.ManagedFunctions == 5, $"5 functions must be named, not {writer.ManagedFunctions}.");

            void Sample(long time, int process, CodeFrame frame) => writer.PostSample(new(time, process, 5, [frame]), wait: true);
        }, path =>
        {
            string[] named = ["?!App.Code.Dynamic", "App.dll!App.Code.First", "App.dll!App.Code.Precompiled", "App.dll!App.Code.Second", "Rows.dll!App.Code.Listed"];
            string[] unnamed = [$"?!0x{Heap + 2:X}", $"?!0x{Heap + 2:X}", $"?!0x{Heap + 0x102:X}", "App.dll!0x2000", "Native.dll!0x10"];
            CheckFrames(path, [.. named, .. unnamed]);
            Check(CpuProfileReader.Read(path)!.Modules.Select(module => $"{module.Name} {module.Addresses}").Order(StringComparer.Ordinal)
                .SequenceEqual(["App.dll 4", "Native.dll 1", "Rows.dll 1"]), "A function compiled of an assembly is in its module.");

            var symbols = Directory.CreateTempSubdirectory("WinUIProfiler-ManagedCode-").FullName;
            try
            {
                Check(Symbolize().Contains("; the trace named 1 of 2 addresses", StringComparison.Ordinal), "Symbolizing says what the trace named.");
                foreach (string[] options in new string[][] { ["--json"], ["--json", "--force"] })
                {
                    using var result = JsonDocument.Parse(Symbolize(options));
                    Check((Count(result, "Modules"), Count(result, "Named"), Count(result, "Addresses")) == (2, 1, 3),
                        $"Only code in an image is looked up, and what the trace named counts: {result.RootElement}");
                    CheckFrames(path, [.. named, .. unnamed]);
                }

                using (var connection = SessionFile.Open(path, includeCpu: true, SqliteOpenMode.ReadWrite))
                {
                    var module = SessionSymbolizer.ReadModules(connection).Single(module => module.Name == "App.dll");
                    var stored = SessionSymbolizer.Store(connection, module, SessionSymbolizer.ReadAddresses(connection)[module.ModuleId], null, false,
                        new(SymbolStatus.Resolved, "App.pdb", rva => $"Native{rva:X}"), default);
                    Check(stored is { Status: SymbolStatus.Resolved, Named: 2 }, $"Both of the module's addresses have a name: {stored}");
                }

                CheckFrames(path, [.. named, .. unnamed[..3], "App.dll!Native2000", "Native.dll!0x10"]);

                // A file of an earlier version.
                using (var connection = new SqliteConnection($"Data Source={CpuSchema.PathFor(path)};Pooling=False"))
                {
                    connection.Open();
                    Sql.Execute(connection, "ALTER TABLE CodeAddresses DROP COLUMN Managed");
                }

                using var earlier = JsonDocument.Parse(Symbolize("--json", "--force"));
                Check(Count(earlier, "Addresses") == 3, "A file without the column can be symbolized.");
            }
            finally
            {
                Directory.Delete(symbols, recursive: true);
            }

            string Symbolize(params string[] options) => Cli(["symbolize", path, "--symbol-path", symbols, .. options]);
        });

        static int Count(JsonDocument result, string name) => result.RootElement.GetProperty(name).GetInt32();
    }

    // A trace of this process, in which it compiles a method.
    private static void RecordedTrace()
    {
        var trace = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-ManagedCode-{Guid.NewGuid():N}.etl");
        try
        {
            PrivateTrace.Record(trace, [(Runtime, 0x2000000019), (Rundown, 0x78)], () => Box<int>.Fill());
            ulong start = 0;
            long loaded = 0;
            using (var source = new ETWTraceEventSource(trace))
            {
                source.Clr.MethodLoadVerbose += data =>
                {
                    if (data.MethodName == "Fill" && data.MethodNamespace.Contains("Box", StringComparison.Ordinal))
                    {
                        start = data.MethodStartAddress;
#pragma warning disable CS0618 // The clock the session's events are stored with.
                        loaded = data.TimeStampQPC;
#pragma warning restore CS0618
                    }
                };
                source.Process();
            }

            Check(start != 0, "The trace must have the method.");
            var (own, other) = (Environment.ProcessId, Environment.ProcessId + 4);
            foreach (var process in new[] { own, other })
            {
                WithSession(process, writer =>
                {
                    writer.PostSample(new(loaded, process, 5, [new(null, start + 1)]), wait: true);
                    OfflineEtlSource.Read(trace, process, [], _ => { }, cpuSamples: writer);
                    writer.Close("Test complete");
                    Check(writer.ManagedFunctions == (process == own ? 1 : 0), "Only the process's own methods name its functions.");
                }, path => CheckFrames(path, process == own ? "WinUIProfiler.Tests.dll!ManagedCodeTests.Box<System.Int32>.Fill" : $"?!0x{start + 1:X}"));
            }

            // A marker configuration can have the .NET runtime as a provider.
            long[] events = [.. new[] { false, true }.Select(sampled =>
            {
                long delivered = 0;
                WithSession(own, writer => delivered = OfflineEtlSource.Read(trace, own, [new(new("Microsoft-Windows-DotNETRuntime", Runtime))], _ => { },
                    cpuSamples: sampled ? writer : null).EventsDelivered, _ => { });
                return delivered;
            })];
            Check(events[0] > 0 && events[0] == events[1], $"Reading the methods must not take the events from a marker provider: {events[0]}, {events[1]}");

            var session = Path.ChangeExtension(trace, ".sqlite");
            try
            {
                using var record = JsonDocument.Parse(Cli("record", trace, "--out", session, "--pid", $"{own}", "--json"));
                Check(record.RootElement.GetProperty("ManagedFunctions").GetInt64() == 0, "Without samples there are no functions to name.");
            }
            finally
            {
                Delete(session);
            }
        }
        finally
        {
            File.Delete(trace);
        }
    }

    private static class Box<T>
    {
        [MethodImpl(MethodImplOptions.NoInlining)]
        internal static void Fill() => GC.KeepAlive(typeof(T));
    }

    private static void Method(ManagedCode code, Guid provider, int id, long time, string name, ulong start, uint size, ulong module = 1) =>
        code.Read(provider, id, MethodPayload("App.Code", name, start, size, module, 0), time);

    private static byte[] MethodPayload(string type, string name, ulong start, uint size, ulong module, int row) =>
    [
        .. BitConverter.GetBytes(0L), .. BitConverter.GetBytes(module), .. BitConverter.GetBytes(start), .. BitConverter.GetBytes(size),
        .. BitConverter.GetBytes(0x06000000 | row), .. BitConverter.GetBytes(0), .. Text(type), .. Text(name), .. Text("void  ()")
    ];

    private static byte[] ModulePayload(ulong module, string path) =>
        [.. BitConverter.GetBytes(module), .. BitConverter.GetBytes(0L), .. BitConverter.GetBytes(0L), .. Text(path), .. Text("")];

    private static byte[] EntryPointPayload(string type, string name, ulong start) =>
        [.. BitConverter.GetBytes(0L), .. Text(type), .. Text(name), .. Text("void  ()"), .. BitConverter.GetBytes(start)];

    private static byte[] Text(string text) => Encoding.Unicode.GetBytes(text + '\0');

    private static void CheckFrames(string path, params string[] expected)
    {
        // Each sample has one frame.
        var frames = CpuProfileReader.Read(path)!.Exclusive.SelectMany(frame => Enumerable.Repeat(frame.Frame, (int)frame.Samples));
        Check(frames.Order(StringComparer.Ordinal).SequenceEqual(expected.Order(StringComparer.Ordinal)),
            $"The samples must be in {string.Join(' ', expected)}, not {string.Join(' ', frames)}.");
    }

    private static void WithSession(int processId, Action<SessionWriter> write, Action<string> check)
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-ManagedCode-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(processId, "Managed", null, 10_000_000, 0, SessionCoverage.Trace)))
            {
                write(writer);
            }

            check(path);
        }
        finally
        {
            Delete(path);
        }
    }

    private static void Delete(string session)
    {
        foreach (var file in new[] { session, CpuSchema.PathFor(session) })
        {
            foreach (var suffix in new[] { "", "-wal", "-shm" }) File.Delete(file + suffix);
        }
    }

    private static string Cli(params string[] arguments)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        Check(CliApplication.Run(arguments, output, error, default) == 0, $"{arguments[0]} failed: {error}");
        return output.ToString();
    }

    private static void Check(bool condition, string description)
    {
        if (!condition) throw new InvalidOperationException(description);
    }
}
