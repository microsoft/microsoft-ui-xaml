// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Buffers.Binary;
using System.Diagnostics;
using System.Reflection.PortableExecutable;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Text;
using System.Text.Json.Nodes;
using WinUIProfiler.Cli;
using WinUIProfiler.Engine.Target;

// `private-runtime` with an app and WinUI DLLs that are only headers. StartupIntegration launches an app this way.
[SupportedOSPlatform("windows")]
internal static class PrivateRuntimeTests
{
    private const string Mux = "Microsoft.UI.Xaml.dll";
    private const string Muxc = "Microsoft.UI.Xaml.Controls.dll";
    private const int ChecksumOffset = 0x270;

    internal static void Run()
    {
        var directory = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-PrivateRuntime-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            CommandLines(directory);
            SharedRuntimes(Path.Combine(directory, "shared"));
            Refusals(Path.Combine(directory, "refusals"));
            RunningApps(directory);
            if (!CanLink(directory))
            {
                Console.WriteLine("Skipped: folders with private WinUI DLLs need Developer Mode or an elevated test run.");
                return;
            }
            Preparation(Path.Combine(directory, "preparation"));
            LanguageResources(Path.Combine(directory, "languages"));
            LaunchChecks(Path.Combine(directory, "launch"));
            Records(Path.Combine(directory, "records"));
            Removal(Path.Combine(directory, "removal"));
            Cleanup(Path.Combine(directory, "cleanup"));
        }
        finally
        {
            Directory.Delete(directory, true);
        }
        Console.WriteLine("Passed: folders with private WinUI DLLs are prepared, checked and removed, and the app and its runtime stay as they are.");
    }

    private static void CommandLines(string directory)
    {
        const string app = @"C:\App\App.exe";
        const string dlls = @"C:\Private";
        var missing = Path.Combine(directory, "20260102-030405-0123abcd");
        string[][] invalid =
        [
            [],
            ["start"],
            ["prepare", "--dlls", dlls],
            ["prepare", "--exe", app],
            ["prepare", "--exe", app, "--aumid", FakeApp.ApplicationId, "--dlls", dlls],
            ["prepare", "--exe", app, "--dlls", dlls, "--trust-local-binaries"],
            ["prepare", "--exe", app, "--dlls", dlls, "more"],
            ["launch", "--trust-local-binaries"],
            ["launch", "--prepared", missing],
            ["launch", "--prepared", missing, "--trust-local-binaries", "--arguments"],
            ["launch", "--prepared", missing, "--trust-local-binaries", "--arguments", "a", "--arguments=b"],
            ["remove"],
            ["remove", "--prepared", missing, "--staging", directory],
            ["cleanup", "--prepared", missing]
        ];
        foreach (var arguments in invalid) RunCommand(2, arguments);

        // The app's arguments can look like options.
        foreach (var arguments in new string[][] { [], ["--arguments", "--json"], ["--arguments=--prepared x"] })
        {
            Require(RunCommand(3, ["launch", "--prepared", missing, "--trust-local-binaries", .. arguments]).Contains("does not exist"),
                "The app's arguments must be taken as they are.");
        }
        Require(RunCommand(3, "remove", "--prepared", missing).Contains("does not exist") &&
            RunCommand(0, "--help").Contains("private-runtime cleanup"), "Wrong text for a missing folder or for the help.");
    }

    // An app without WinUI DLLs in its folder: its own files name the release of the shared runtime that it uses.
    private static void SharedRuntimes(string directory)
    {
        const string family = Microsoft.WindowsAppSDK.Runtime.Packages.Framework.PackageFamilyName;
        Directory.CreateDirectory(directory);
        var executable = Path.Combine(directory, "App.exe");
        var assembly = Path.Combine(directory, "App.dll");
        var dependencies = Path.Combine(directory, "App.deps.json");
        Require(WindowsAppRuntimeFinder.Read(executable) is null, "A runtime must not be guessed.");
        foreach (var (library, name) in new[]
        {
            ("Microsoft.WindowsAppSDK/1.8.260317003", "Microsoft.WindowsAppRuntime.1.8_8wekyb3d8bbwe"),
            ("Microsoft.WindowsAppSDK/1.8.250702007-experimental4", "Microsoft.WindowsAppRuntime.1.8-experimental4_8wekyb3d8bbwe"),
            ("Microsoft.WindowsAppSDK.Runtime/2.5.1", "Microsoft.WindowsAppRuntime.2_8wekyb3d8bbwe")
        })
        {
            File.WriteAllText(dependencies, $$"""{ "libraries": { "Other/3.0.0": {}, "{{library}}": {} } }""");
            Require(WindowsAppRuntimeFinder.Read(executable) == new WindowsAppRuntimeFinder.SharedRuntime(name, null),
                $"{library} must need {name}.");
        }
        foreach (var text in new[] { "", "{", "[]", """{ "libraries": [] }""", """{ "libraries": { "Microsoft.WindowsAppSDK/next": {} } }""" })
        {
            File.WriteAllText(dependencies, text);
            Require(WindowsAppRuntimeFinder.Read(executable) is null, $"This must not name a release: {text}");
        }

        // This test has the constants of an app that was built with version 2.7.1.
        File.WriteAllText(dependencies, """{ "libraries": { "Microsoft.WindowsAppSDK/1.6.0": {} } }""");
        File.Copy(typeof(PrivateRuntimeTests).Assembly.Location, assembly);
        Require(WindowsAppRuntimeFinder.Read(executable) == new WindowsAppRuntimeFinder.SharedRuntime(family, new(2, 7, 1, 0)),
            "The constants in the app must come first.");

        InstalledPackage Package(string version, string architecture, bool complete = true)
        {
            var name = $"Microsoft.WindowsAppRuntime.2_{version}_{architecture}__8wekyb3d8bbwe";
            var location = Directory.CreateDirectory(Path.Combine(directory, name)).FullName;
            if (complete) File.WriteAllText(Path.Combine(location, Mux), "");
            return new(name, location);
        }
        InstalledPackage[] installed = [Package("2.7.0.0", "x64"), Package("2.7.9.0", "x64"), Package("2.7.10.0", "x64"),
            Package("2.8.0.0", "arm64"), Package("2.9.0.0", "x64", complete: false)];
        string Find(string architecture, params InstalledPackage[] packages) =>
            WindowsAppRuntimeFinder.Find(executable, architecture, name => name == family ? packages : []);
        Require(Find("x64", installed) == installed[2].Directory && Find("ARM64", installed) == installed[3].Directory,
            "The newest installed runtime of the release and the app's architecture must be used.");
        RequireFailure<InvalidOperationException>("2.7.1.0 or later", () => Find("x64", installed[0]));
        File.Delete(assembly);
        File.Delete(dependencies);
        RequireFailure<PrivateRuntimeException>("--runtime-source", () => Find("x64", installed));
        Require(!WindowsAppRuntimeFinder.NotFound().Reason.Contains("--", StringComparison.Ordinal),
            "A program that calls the command must not be told to use the command's options.");
    }

    private static void Refusals(string directory)
    {
        var count = 0;
        void Refuse<T>(string message, Action<FakeApp> change) where T : Exception
        {
            var app = new FakeApp(Path.Combine(directory, $"{++count}"));
            change(app);
            RequireFailure<T>(message, () => app.Prepare().Dispose());
            Require(!Directory.Exists(app.Staging) || !Directory.EnumerateFileSystemEntries(app.Staging).Any(),
                $"A failed preparation must leave nothing behind: {message}");
        }

        Refuse<FileNotFoundException>("Executable not found", app => File.Delete(app.Executable));
        Refuse<InvalidDataException>("Not a Windows executable", app => File.WriteAllText(app.Executable, "text"));
        Refuse<NotSupportedException>("x86 app", app => WriteImage(app.Executable, Machine.I386));
        if (RuntimeInformation.OSArchitecture != Architecture.Arm64)
        {
            Refuse<NotSupportedException>("ARM64 Windows", app => WriteImage(app.Executable, Machine.Arm64));
        }
        Refuse<InvalidOperationException>("local filesystem path", app => app.Request = app.Request with { DllDirectory = @"\\server\share" });
        Refuse<FileNotFoundException>("Private DLL not found", app => File.Delete(Path.Combine(app.Dlls, Muxc)));
        Refuse<InvalidDataException>("built for ARM64", app => WriteImage(Path.Combine(app.Dlls, Mux), Machine.Arm64));
        Refuse<InvalidDataException>("original file name is 'Other.dll'",
            app => app.Windows = app.Windows with { GetOriginalFileName = _ => "Other.dll" });
        Refuse<InvalidDataException>($"not a {Muxc} build",
            app => app.Windows = app.Windows with { GetOriginalFileName = path => $"{Path.GetFileName(path)}.mui" });
        Refuse<InvalidOperationException>("App.exe.local", app => File.WriteAllText($"{app.Executable}.local", ""));
        Refuse<InvalidOperationException>("application.local", app =>
        {
            app.Package([]);
            Directory.CreateDirectory(Path.Combine(app.Root, "Microsoft.System.Package.Metadata", "application.local"));
        });
        Refuse<DirectoryNotFoundException>("runtime directory not found",
            app => app.Request = app.Request with { RuntimeSource = Path.Combine(app.Root, "missing") });
        Refuse<PrivateRuntimeException>("has no Microsoft.UI.Xaml.Resources.19H1.dll",
            app => File.Delete(Path.Combine(app.Runtime, "Microsoft.UI.Xaml.Resources.19H1.dll")));
        Refuse<PrivateRuntimeException>("--runtime-source", app => File.Delete(Path.Combine(app.Runtime, Mux)));
        Refuse<PrivateRuntimeException>("Multiple original WinUI runtimes", app =>
        {
            app.Package([]);
            WriteImage(Path.Combine(app.Root, Mux));
        });
        Refuse<InvalidOperationException>("Developer Mode", app => app.Windows = app.Windows with
        {
            CreateLink = (_, _, _) => throw new IOException("A required privilege is not held by the client.", unchecked((int)0x80070522))
        });
    }

    private static void RunningApps(string directory)
    {
        var executable = Environment.ProcessPath!;
        RequireFailure<InvalidOperationException>($"PID {Environment.ProcessId}",
            () => PrivateRuntimePreparation.CheckNotRunning([Path.Combine(directory, "Other.exe"), executable]));
        var copy = Path.Combine(directory, Path.GetFileName(executable));
        WriteImage(copy);
        PrivateRuntimePreparation.CheckNotRunning([copy]);
    }

    private static void Preparation(string directory)
    {
        var app = new FakeApp(directory);
        var before = Describe(app.Runtime) + Describe(app.Dlls);
        using (var folder = app.Prepare())
        {
            var record = folder.Record;
            Require(record is { Ready: true, Kind: TargetLaunchKind.Unpackaged, Architecture: "x64", MuiCorrected: true, Processes.Count: 0 } &&
                record.Target == app.Executable && record.RuntimeSource == app.Runtime &&
                Path.GetDirectoryName(folder.Location) == app.Staging, $"Wrong record: {record}");
            var entries = new DirectoryInfo(folder.RuntimeDirectory).GetFileSystemInfos().OrderBy(entry => entry.Name, StringComparer.Ordinal).ToArray();
            Require(entries.Where(entry => entry.LinkTarget == Path.Combine(app.Runtime, entry.Name)).Select(entry => entry.Name)
                    .SequenceEqual(["Microsoft.UI.Xaml", "Microsoft.UI.Xaml.Resources.19H1.dll", "Microsoft.UI.Xaml.Resources.Common.dll",
                        "WinUIEdit.dll", "en-us"]) &&
                entries.Where(entry => entry.LinkTarget is null).Select(entry => entry.Name).SequenceEqual([Muxc, Mux]),
                "The folder must have copies of the private DLLs and links to what WinUI loads from its own folder: " +
                    string.Join(", ", entries.Select(entry => entry.Name)));
            var copy = File.ReadAllBytes(Path.Combine(folder.RuntimeDirectory, Mux));
            var core = File.ReadAllBytes(Path.Combine(app.Dlls, Mux));
            Require(copy[ChecksumOffset] == FakeApp.RuntimeChecksum && copy.AsSpan(0, ChecksumOffset).SequenceEqual(core.AsSpan(0, ChecksumOffset)) &&
                record.Files[0].Sha256 == PrivateRuntimePreparation.HashFile(Path.Combine(folder.RuntimeDirectory, Mux)),
                "The copy must have the MUI checksum of the runtime, and the record the hash of the copy.");
            RequireFailure<IOException>("Another command", () => PreparedRuntimeFolder.OpenForLaunch(folder.Location).Dispose());
            RequireFailure<IOException>("Another command", () => PreparedRuntimeRemoval.Remove(folder.Location));
        }

        // A packaged app without WinUI DLLs has them from a framework package.
        var packaged = new FakeApp(Path.Combine(directory, "packaged"));
        File.Delete(Path.Combine(packaged.Runtime, Mux));
        packaged.Package([app.Runtime]);
        using (var folder = packaged.Prepare())
        {
            Require(folder.Record.Kind == TargetLaunchKind.Packaged && folder.Record.Target == FakeApp.ApplicationId &&
                folder.Record.RuntimeSource == app.Runtime, $"Wrong record of a packaged app: {folder.Record}");
        }
        Require(Describe(app.Runtime) + Describe(app.Dlls) == before, "The preparation must not change the app or the private DLLs.");

        var link = Path.Combine(directory, "link");
        Directory.CreateSymbolicLink(link, app.Dlls);
        app.Request = app.Request with { DllDirectory = link };
        RequireFailure<InvalidOperationException>("Reparse-point", () => app.Prepare().Dispose());
    }

    // The private Microsoft.UI.Xaml.dll has to fit the .mui files of the app's runtime.
    private static void LanguageResources(string directory)
    {
        var app = new FakeApp(directory);
        var windows = app.Windows;
        var core = Path.Combine(app.Dlls, Mux);
        void Refuse<T>(string message, Action<string, ProfileAppMuiInfo>? change = null, Action<string, string>? copyChecksum = null)
            where T : Exception
        {
            app.Windows = windows with
            {
                ReadMui = path =>
                {
                    var info = windows.ReadMui(path);
                    change?.Invoke(path, info);
                    return info;
                },
                CopyMuiChecksum = copyChecksum ?? windows.CopyMuiChecksum
            };
            RequireFailure<T>(message, () => app.Prepare().Dispose());
            Require(!Directory.EnumerateFileSystemEntries(app.Staging).Any(), $"A failed preparation must leave nothing behind: {message}");
        }

        Refuse<InvalidDataException>("different localized resource definitions", (path, info) =>
        {
            if (path == core) info.ServiceChecksum = new('2', 32);
        });
        Refuse<InvalidDataException>("does not match its runtime", (path, info) =>
        {
            if (path.EndsWith(".mui", StringComparison.Ordinal)) info.Checksum = new('3', 32);
        });
        Refuse<InvalidDataException>("did not produce", copyChecksum: (_, _) => { });
        Refuse<InvalidDataException>("changed the PE layout", copyChecksum: (original, copy) =>
        {
            windows.CopyMuiChecksum(original, copy);
            File.AppendAllText(copy, "more");
        });
        WriteImage(core, checksum: 2, signed: true);
        Refuse<InvalidOperationException>("signed private");

        app.Windows = windows;
        WriteImage(core, checksum: FakeApp.RuntimeChecksum, signed: true);
        string location;
        using (var folder = app.Prepare())
        {
            location = folder.Location;
            Require(!folder.Record.MuiCorrected && Describe(folder.RuntimeDirectory, Mux) == Describe(app.Dlls, Mux),
                "A private DLL with the runtime's checksum must be copied as it is.");
        }
        PreparedRuntimeRemoval.Remove(location);

        WriteImage(core, checksum: 2);
        Directory.Delete(Path.Combine(app.Runtime, "en-us"), true);
        Refuse<PrivateRuntimeException>("fallback MUI file");
    }

    // The app, its runtime or the folder can have changed since the preparation.
    private static void LaunchChecks(string directory)
    {
        var app = new FakeApp(directory);
        using var folder = app.Prepare();
        PreparedRuntimeLauncher.Check(folder, "--mode \"a b\"", app.Windows);

        void Refuse(string message, string path, Action change)
        {
            var bytes = File.Exists(path) ? File.ReadAllBytes(path) : null;
            change();
            RequireFailure<InvalidOperationException>(message, () => PreparedRuntimeLauncher.Check(folder, "", app.Windows));
            File.Delete(path);
            if (bytes is not null) File.WriteAllBytes(path, bytes);
            PreparedRuntimeLauncher.Check(folder, "", app.Windows);
        }
        var copy = Path.Combine(folder.RuntimeDirectory, Mux);
        Refuse($"prepare the app again: {copy}", copy, () => File.Copy(Path.Combine(app.Dlls, Mux), copy, true));
        foreach (var path in new[] { app.Executable, Path.Combine(app.Runtime, Mux), Path.Combine(folder.RuntimeDirectory, Muxc) })
        {
            Refuse($"prepare the app again: {path}", path, () => File.Delete(path));
        }
        Refuse(".local", $"{app.Executable}.local", () => File.WriteAllText($"{app.Executable}.local", ""));

        var link = Path.Combine(folder.RuntimeDirectory, "WinUIEdit.dll");
        File.Delete(link);
        File.CreateSymbolicLink(link, Path.Combine(app.Runtime, "Other.dll"));
        RequireFailure<InvalidOperationException>($"prepare the app again: {link}", () => PreparedRuntimeLauncher.Check(folder, "", app.Windows));
        folder.Save(folder.Record with { Ready = false });
        RequireFailure<InvalidOperationException>("did not finish", () => PreparedRuntimeLauncher.Check(folder, "", app.Windows));
        folder.Save(folder.Record with { Ready = true, Kind = TargetLaunchKind.Packaged, Target = FakeApp.ApplicationId });
        RequireFailure<ArgumentException>("without --arguments", () => PreparedRuntimeLauncher.Check(folder, "x", app.Windows));
    }

    // The record says what may be deleted, so a folder whose record isn't as it was written stays as it is.
    private static void Records(string directory)
    {
        var app = new FakeApp(directory);
        string location;
        using (var folder = app.Prepare()) location = folder.Location;
        var path = Path.Combine(location, PreparedRuntimeFolder.RecordFile);
        var text = File.ReadAllText(path);
        void Refuse(string changed)
        {
            File.WriteAllText(path, changed);
            var before = Describe(location);
            RequireFailure<InvalidDataException>("is not valid", () => PreparedRuntimeRemoval.Remove(location));
            RequireFailure<InvalidDataException>("is not valid", () => PreparedRuntimeFolder.OpenForLaunch(location).Dispose());
            Require(Describe(location) == before, "A folder without a valid record must be kept.");
        }

        Refuse("");
        Refuse("null");
        Refuse(new string(' ', 1024 * 1024) + text);
        foreach (var change in new Action<JsonNode>[]
        {
            record => record["schemaVersion"] = 2,
            record => record["more"] = 1,
            record => record.AsObject().Remove("links"),
            record => record["links"] = null,
            record => record["links"]!.AsArray().Add(null),
            record => record["links"]![0]!["name"] = @"..\link",
            record => record["links"]![0]!["name"] = "..",
            record => record["links"]![0]!["name"] = Mux,
            record => record["files"]!.AsArray().RemoveAt(0),
            record => record["files"]![1]!["name"] = "Other.dll",
            record => record["files"]![0]!["sha256"] = "00",
            record => record["target"] = @"C:\Other\App.exe",
            record => record["executables"] = new JsonArray(),
            record => record["kind"] = "attach",
            record => record["kind"] = "packaged",
            record => record["architecture"] = "x86",
            record => record["runtimeSource"] = "app",
            record => record["runtimeSource"] = @"\\server\share",
            record => record["processes"]!.AsArray().Add(new JsonObject { ["processId"] = 0, ["creationTimeFileTime"] = 1 })
        })
        {
            var record = JsonNode.Parse(text)!;
            change(record);
            Refuse(record.ToJsonString());
        }

        foreach (var name in new[] { "20260102-030405", "20260102-030405-0123ABCD", "20261302-030405-0123abcd", "x20260102-030405-0123abcd" })
        {
            var other = Directory.CreateDirectory(Path.Combine(app.Staging, name)).FullName;
            File.WriteAllText(Path.Combine(other, PreparedRuntimeFolder.RecordFile), text);
            RequireFailure<InvalidDataException>("was not made by", () => PreparedRuntimeRemoval.Remove(other));
        }
        File.Delete(path);
        RequireFailure<InvalidDataException>("was not made by", () => PreparedRuntimeRemoval.Remove(location));
        File.WriteAllText(path, text);
        Require(PreparedRuntimeRemoval.Remove(location) == location && !Directory.Exists(location), "With its record the folder must be removed.");
    }

    private static void Removal(string directory)
    {
        var app = new FakeApp(directory);
        var before = Describe(app.Runtime);
        string location;
        using (var folder = app.Prepare())
        {
            location = folder.Location;
            // What two launches and a live session leave.
            foreach (var launch in new[] { "1", "2" }.Select(number => Path.Combine(folder.LaunchDirectory, number)))
            {
                Directory.CreateDirectory(Path.Combine(launch, "native"));
                foreach (var name in new[] { @"native\ProfilerLauncher.exe", @"native\ProfilerRedirect.dll", "launch.json",
                    "launch.json.owner.json", "launch.json.accepted", "redirect.jsonl", "redirect.42.jsonl", "recordings.json" })
                {
                    File.WriteAllText(Path.Combine(launch, name), "");
                }
            }
            folder.Save(folder.Record with { Processes = [ThisProcess()] });
        }

        void Keep<T>(string message, string? path = null, Action? change = null) where T : Exception
        {
            change?.Invoke();
            var content = Describe(location);
            RequireFailure<T>(message, () => PreparedRuntimeRemoval.Remove(location));
            Require(Describe(location) == content, $"The whole folder must be kept: {message}");
            if (Directory.Exists(path)) Directory.Delete(path);
            else if (path is not null) File.Delete(path);
        }

        Keep<InvalidOperationException>($"still running (PID {Environment.ProcessId})");
        // The ID of a closed process can belong to another one now.
        using (var folder = PreparedRuntimeFolder.OpenForLaunch(location)) folder.Save(folder.Record with { Processes = [ClosedProcess()] });
        foreach (var name in new[] { "notes.txt", @"runtime\notes.txt", @"runtime\Other.dll", @"launch\notes.txt", @"launch\1\notes.txt",
            @"launch\1\native\notes.txt" })
        {
            var path = Path.Combine(location, name);
            Keep<InvalidOperationException>($"was changed: {path}", path, () => File.WriteAllText(path, "mine"));
        }
        foreach (var name in new[] { "more", @"runtime\more", @"launch\x1", @"launch\1\more" })
        {
            var path = Path.Combine(location, name);
            Keep<InvalidOperationException>($"was changed: {path}", path, () => Directory.CreateDirectory(path));
        }
        var link = Path.Combine(location, "launch", "3");
        Keep<InvalidOperationException>($"was changed: {link}", link, () => Directory.CreateSymbolicLink(link, app.Runtime));

        var copy = Path.Combine(location, "runtime", Muxc);
        var bytes = File.ReadAllBytes(copy);
        Keep<InvalidOperationException>($"was changed: {copy}", copy, () => File.WriteAllText(copy, "mine"));
        File.WriteAllBytes(copy, bytes);
        using (File.Open(copy, FileMode.Open, FileAccess.Read, FileShare.Read)) Keep<IOException>($"in use: {copy}");

        PreparedRuntimeRemoval.Remove(location);
        Require(!Directory.Exists(location) && Describe(app.Runtime) == before, "Links must be deleted, but never what they lead to.");

        using (var folder = app.Prepare())
        {
            location = folder.Location;
            folder.Save(folder.Record with { Ready = false });
        }
        File.WriteAllText(Path.Combine(location, "runtime", Mux), "half a copy");
        PreparedRuntimeRemoval.Remove(location);
        Require(!Directory.Exists(location), "What is left of an interrupted preparation must be removable.");
    }

    private static void Cleanup(string directory)
    {
        var app = new FakeApp(directory);
        string Create(params PreparedRuntimeProcess[] processes)
        {
            using var folder = app.Prepare();
            folder.Save(folder.Record with { Processes = processes });
            return folder.Location;
        }
        var closed = Create(ClosedProcess());
        var old = Create();
        Directory.SetCreationTimeUtc(old, DateTime.UtcNow.AddHours(-2));
        var notLaunched = Create();
        var running = Create(ThisProcess(), ClosedProcess());
        var changed = Create(ClosedProcess());
        File.WriteAllText(Path.Combine(changed, "notes.txt"), "mine");
        var other = Directory.CreateDirectory(Path.Combine(app.Staging, "other")).FullName;

        var result = JsonNode.Parse(RunCommand(0, "cleanup", "--staging", app.Staging, "--json"))!;
        var removed = result["removed"]!.AsArray().Select(location => (string)location!).ToHashSet();
        var kept = result["kept"]!.AsArray().ToDictionary(folder => (string)folder!["prepared"]!, folder => (string)folder!["reason"]!);
        Require((int)result["schemaVersion"]! == 1 && (string?)result["command"] == "private-runtime cleanup" &&
            (string?)result["staging"] == app.Staging && removed.SetEquals([closed, old]) && kept.Count == 3 &&
            kept[notLaunched].Contains("not launched yet") && kept[running].Contains("still running") && kept[changed].Contains("notes.txt"),
            $"Wrong cleanup: {result}");
        Require(!Directory.Exists(closed) && !Directory.Exists(old) &&
            new[] { notLaunched, running, changed, other }.All(Directory.Exists), "Only the folders in 'removed' may be gone.");

        result = JsonNode.Parse(RunCommand(0, "remove", "--prepared", notLaunched, "--json"))!;
        Require((string?)result["prepared"] == notLaunched && (bool)result["removed"]! && !Directory.Exists(notLaunched),
            $"A folder that was not launched must be removable: {result}");
        Require(RunCommand(3, "remove", "--prepared", running).Contains("still running"), "The folder of a running app must be kept.");
        result = JsonNode.Parse(RunCommand(0, "cleanup", "--staging", Path.Combine(directory, "missing"), "--json"))!;
        Require(result["removed"]!.AsArray().Count == 0 && result["kept"]!.AsArray().Count == 0, "Without prepared folders there must be nothing to do.");
    }

    // An app with a WinUI runtime in its folder, and private DLLs with another MUI checksum.
    private sealed class FakeApp
    {
        internal const string ApplicationId = "Fabrikam.App_8wekyb3d8bbwe!App";
        internal const byte RuntimeChecksum = 1;

        internal FakeApp(string root)
        {
            Root = root;
            WriteImage(Executable);
            foreach (var name in new[] { Mux, Muxc, "Microsoft.UI.Xaml.Resources.Common.dll", "Microsoft.UI.Xaml.Resources.19H1.dll",
                "WinUIEdit.dll", "Other.dll", @"en-us\Microsoft.UI.Xaml.dll.mui", @"Microsoft.UI.Xaml\Assets\a.png", @"Assets\b.png" })
            {
                WriteImage(Path.Combine(Runtime, name), checksum: RuntimeChecksum);
            }
            foreach (var name in new[] { Mux, Muxc }) WriteImage(Path.Combine(Dlls, name), checksum: 2);
            Request = new(TargetLaunchKind.Unpackaged, Executable, Dlls, null, Staging);
        }

        internal string Root { get; }
        internal string Runtime => Path.Combine(Root, "app");
        internal string Executable => Path.Combine(Runtime, "App.exe");
        internal string Dlls => Path.Combine(Root, "dlls");
        internal string Staging => Path.Combine(Root, "staging");
        internal PrivateRuntimeRequest Request { get; set; }

        internal PrivateRuntimeSystem Windows { get; set; } = PrivateRuntimeSystem.Current with
        {
            GetOriginalFileName = path => Path.GetFileName(path) == Mux ? $"{Mux}.mui" : Path.GetFileName(path),
            ReadMui = path => new()
            {
                FileType = path.EndsWith(".mui", StringComparison.Ordinal) ? 4 : 2,
                Checksum = Convert.ToHexString(File.ReadAllBytes(path).AsSpan(ChecksumOffset, 16)),
                ServiceChecksum = new('1', 32), Language = "en-US", MainTypes = "", MuiTypes = "6"
            },
            CopyMuiChecksum = (original, copy) =>
            {
                var bytes = File.ReadAllBytes(copy);
                File.ReadAllBytes(original).AsSpan(ChecksumOffset, 16).CopyTo(bytes.AsSpan(ChecksumOffset));
                File.WriteAllBytes(copy, bytes);
            },
            GetPackageFamily = _ => []
        };

        // Makes it a packaged app whose executable is in a folder of the package.
        internal void Package(string[] frameworks)
        {
            Request = Request with { Kind = TargetLaunchKind.Packaged, Target = ApplicationId };
            Windows = Windows with { GetApplication = id => new(id, Executable, Root, [Executable], frameworks) };
        }

        internal PreparedRuntimeFolder Prepare() => PrivateRuntimePreparation.Prepare(Request, Windows, default);
    }

    // The headers of an executable or DLL whose only content is a MUI resource: 16 times the checksum byte.
    private static void WriteImage(string path, Machine machine = Machine.Amd64, byte checksum = 0, bool signed = false)
    {
        const int subdirectory = int.MinValue;
        const int optionalHeader = 0x58;
        var bytes = new byte[0x400];
        void Write(int offset, params int[] values)
        {
            foreach (var value in values)
            {
                BinaryPrimitives.WriteInt32LittleEndian(bytes.AsSpan(offset), value);
                offset += sizeof(int);
            }
        }
        "MZ"u8.CopyTo(bytes);
        Write(0x3C, 0x40);
        "PE\0\0"u8.CopyTo(bytes.AsSpan(0x40));
        // One section and a 64-bit optional header with 16 directories, of which 2 has the resources and 4 the signatures.
        Write(0x44, (int)machine | 1 << 16);
        Write(0x54, 240, 0x20B);
        Write(optionalHeader + 60, 0x200);
        Write(optionalHeader + 108, 16);
        Write(optionalHeader + 112 + 2 * 8, 0x1000, 0x200);
        if (signed) Write(optionalHeader + 112 + 4 * 8, 0x400, 8);
        ".rsrc"u8.CopyTo(bytes.AsSpan(0x148));
        Write(0x150, 0x200, 0x1000, 0x200, 0x200);
        // Resource directories with one entry each: the type "MUI", ID 1 and language 1033, which has the data.
        Write(0x20C, 1, subdirectory | 0x60, subdirectory | 0x18);
        Write(0x224, 1 << 16, 1, subdirectory | 0x30);
        Write(0x23C, 1 << 16, 1033, 0x48);
        Write(0x248, 0x1070, 16);
        Write(0x260, 3);
        Encoding.Unicode.GetBytes("MUI", bytes.AsSpan(0x262));
        bytes.AsSpan(ChecksumOffset, 16).Fill(checksum);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllBytes(path, bytes);
    }

    private static PreparedRuntimeProcess ThisProcess()
    {
        using var process = Process.GetCurrentProcess();
        return new(process.Id, process.StartTime.ToFileTimeUtc());
    }

    private static PreparedRuntimeProcess ClosedProcess() => ThisProcess() with { CreationTimeFileTime = 1 };

    private static bool CanLink(string directory)
    {
        var path = Path.Combine(directory, "can-link");
        try
        {
            File.CreateSymbolicLink(path, Path.Combine(directory, "target"));
        }
        catch (IOException)
        {
            return false;
        }
        File.Delete(path);
        return true;
    }

    // The names of all files and folders in a folder, and the content of the files.
    private static string Describe(string directory, string pattern = "*") => string.Join('\n', Directory
        .EnumerateFileSystemEntries(directory, pattern, SearchOption.AllDirectories).Order(StringComparer.Ordinal)
        .Select(path => Path.GetRelativePath(directory, path) + (Directory.Exists(path) ? "" : $" {PrivateRuntimePreparation.HashFile(path)}")));

    // Returns what the command wrote: its output, or its error message when it failed.
    private static string RunCommand(int code, params string[] arguments)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        var result = CliApplication.Run(["private-runtime", .. arguments], output, error, default);
        Require(result == code, $"private-runtime {string.Join(' ', arguments)}: expected exit {code}, got {result}: {output} {error}");
        return code == 0 ? output.ToString() : error.ToString();
    }

    private static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    private static void RequireFailure<T>(string message, Action action) where T : Exception
    {
        try { action(); }
        catch (T error) when (error.Message.Contains(message, StringComparison.Ordinal)) { return; }
        throw new InvalidOperationException($"Must fail with: {message}");
    }
}

// The constants that the Windows App SDK compiles into an app that uses its shared runtime.
namespace Microsoft.WindowsAppSDK.Runtime
{
    internal static class Version
    {
        public const string DotQuadString = "2.7.1.0";
    }
}

namespace Microsoft.WindowsAppSDK.Runtime.Packages
{
    internal static class Framework
    {
        public const string PackageFamilyName = "Microsoft.WindowsAppRuntime.2_8wekyb3d8bbwe";
    }
}
