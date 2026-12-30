// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.Versioning;
using System.Text.Json;
using System.Text.Json.Nodes;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Cli;

// Starts an app with private WinUI DLLs and leaves it running, for a tool that records it itself.
internal static class PrivateRuntimeCommand
{
    private const string Usage = """
        private-runtime prepare (--exe <app.exe> | --aumid <AUMID>) --dlls <folder> [--runtime-source <folder>]
                                [--staging <folder>] [--json]
        private-runtime launch --prepared <folder> [--arguments <text>] --trust-local-binaries [--json]
        private-runtime remove --prepared <folder> [--json]
        private-runtime cleanup [--staging <folder>] [--json]
        Starts an app with your own build of Microsoft.UI.Xaml.dll and Microsoft.UI.Xaml.Controls.dll. Nothing is recorded.
        prepare  Makes a folder with copies of the two DLLs in --dlls and links to the rest of the WinUI runtime that the
                 app normally uses. The app and that runtime stay as they are. --runtime-source is that runtime's folder,
                 for an app whose runtime isn't found. --staging is where the folder is made (default
                 %LOCALAPPDATA%\WinUIProfiler\PrivateRuntime). Links need Developer Mode or administrator rights.
        launch   Starts the app with normal rights and returns when it has loaded the private DLLs. It keeps running.
        remove   Deletes the prepared folder of an app that has closed.
        cleanup  Deletes the prepared folders of all apps that have closed, and says which folders it kept.
        Exit codes: 0 complete, 2 usage, 3 failed, 4 canceled.
        """;

    private static readonly JsonSerializerOptions JsonOptions = new() { WriteIndented = true };

    internal static async Task<int> RunAsync(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        var options = args.Skip(2).ToList();
        try
        {
            token.ThrowIfCancellationRequested();
            if (args is ["private-runtime", "--help"] or ["private-runtime", _, "--help"])
            {
                output.WriteLine(Usage);
                return 0;
            }

            if (!OperatingSystem.IsWindows())
            {
                throw new PlatformNotSupportedException("Private WinUI DLLs require Windows.");
            }

            switch (args.ElementAtOrDefault(1))
            {
                case "prepare":
                    Prepare(options, output, token);
                    break;
                case "launch":
                    await LaunchAsync(options, output, token).ConfigureAwait(false);
                    break;
                case "remove":
                    Remove(options, output);
                    break;
                case "cleanup":
                    Cleanup(options, output, token);
                    break;
                default:
                    throw new ArgumentException("Use private-runtime prepare, launch, remove or cleanup.");
            }

            return 0;
        }
        catch (OperationCanceledException)
        {
            error.WriteLine("Canceled.");
            return 4;
        }
        catch (ArgumentException failure)
        {
            error.WriteLine(failure.Message);
            error.WriteLine(Usage);
            return 2;
        }
        catch (PrivateRuntimeException failure) when (options.Contains("--json"))
        {
            error.WriteLine(failure.Reason);
            return 3;
        }
        catch (Exception failure) when (failure is not OutOfMemoryException)
        {
            error.WriteLine(failure.Message);
            return 3;
        }
    }

    [SupportedOSPlatform("windows")]
    private static void Prepare(List<string> args, TextWriter output, CancellationToken token)
    {
        var options = Parse(args, "--exe", "--aumid", "--dlls", "--runtime-source", "--staging");
        if (options.Has("--exe") == options.Has("--aumid"))
        {
            throw new ArgumentException("Specify exactly one of --exe or --aumid.");
        }

        var packaged = options.Has("--aumid");
        using var folder = PrivateRuntimePreparation.Prepare(new(packaged ? TargetLaunchKind.Packaged : TargetLaunchKind.Unpackaged,
            options.Required(packaged ? "--aumid" : "--exe"), options.Required("--dlls"), options.Get("--runtime-source"),
            options.Get("--staging")), token);
        if (options.Has("--json"))
        {
            WriteJson(output, Describe("prepare", folder));
            return;
        }

        var record = folder.Record;
        output.WriteLine($"Prepared: {folder.Location}");
        output.WriteLine($"App: {record.Target} ({record.Architecture})");
        output.WriteLine($"The app's own WinUI runtime: {record.RuntimeSource}");
        foreach (var file in record.Files)
        {
            output.WriteLine($"Private {file.Name}: {file.Source}");
        }

        if (record.MuiCorrected)
        {
            output.WriteLine("The copy of the private Microsoft.UI.Xaml.dll got the MUI checksum of the app's own runtime.");
        }

        output.WriteLine($"Start the app with: private-runtime launch --prepared \"{folder.Location}\" --trust-local-binaries");
    }

    [SupportedOSPlatform("windows")]
    private static async Task LaunchAsync(List<string> args, TextWriter output, CancellationToken token)
    {
        var arguments = TakeArguments(args);
        var options = Parse(args, "--prepared", "--arguments", "--trust-local-binaries");
        if (options.Has("--arguments"))
        {
            throw new ArgumentException("--arguments was specified more than once.");
        }

        var prepared = options.Required("--prepared");
        if (!options.Has("--trust-local-binaries"))
        {
            throw new ArgumentException("Launching requires explicit --trust-local-binaries consent.");
        }

        using var folder = PreparedRuntimeFolder.OpenForLaunch(prepared);
        var launch = await PreparedRuntimeLauncher.LaunchAsync(folder, arguments,
            Path.Combine(AppContext.BaseDirectory, "NativeLauncher"), token).ConfigureAwait(false);
        if (options.Has("--json"))
        {
            var result = Describe("launch", folder);
            result["processId"] = launch.ProcessId;
            result["creationTimeFileTime"] = launch.CreationTimeFileTime;
            result["activationProcessId"] = launch.ActivationProcessId;
            result["launcherProcessId"] = launch.LauncherProcessId;
            result["processes"] = new JsonArray([.. launch.Processes.Select(process => new JsonObject
            {
                ["processId"] = process.ProcessId,
                ["parentProcessId"] = process.ParentProcessId,
                ["creationTimeFileTime"] = process.CreationTimeFileTime,
                ["runtimeLoaded"] = process.RuntimeLoaded
            })]);
            result["modules"] = new JsonArray([.. launch.Modules.Select(module => new JsonObject
            {
                ["name"] = module.Name, ["path"] = module.Path, ["private"] = true
            })]);
            WriteJson(output, result);
            return;
        }

        output.WriteLine($"The app is running (PID {launch.ProcessId}) with these private DLLs:");
        foreach (var module in launch.Modules)
        {
            output.WriteLine($"  {module.Path}");
        }

        output.WriteLine($"After it has closed, delete the prepared folder with: private-runtime remove --prepared \"{folder.Location}\"");
    }

    [SupportedOSPlatform("windows")]
    private static void Remove(List<string> args, TextWriter output)
    {
        var options = Parse(args, "--prepared");
        var location = PreparedRuntimeRemoval.Remove(options.Required("--prepared"));
        if (options.Has("--json"))
        {
            WriteJson(output, new()
            {
                ["schemaVersion"] = 1, ["command"] = "private-runtime remove", ["prepared"] = location, ["removed"] = true
            });
            return;
        }

        output.WriteLine($"Removed: {location}");
    }

    [SupportedOSPlatform("windows")]
    private static void Cleanup(List<string> args, TextWriter output, CancellationToken token)
    {
        var options = Parse(args, "--staging");
        var result = PreparedRuntimeRemoval.Cleanup(options.Get("--staging"), token);
        if (options.Has("--json"))
        {
            WriteJson(output, new()
            {
                ["schemaVersion"] = 1,
                ["command"] = "private-runtime cleanup",
                ["staging"] = result.Staging,
                ["removed"] = new JsonArray([.. result.Removed.Select(location => JsonValue.Create(location))]),
                ["kept"] = new JsonArray([.. result.Kept.Select(kept => new JsonObject
                {
                    ["prepared"] = kept.Prepared, ["reason"] = kept.Reason
                })])
            });
            return;
        }

        foreach (var location in result.Removed)
        {
            output.WriteLine($"Removed: {location}");
        }

        foreach (var kept in result.Kept)
        {
            output.WriteLine($"Kept: {kept.Prepared}: {kept.Reason}");
        }

        output.WriteLine($"{result.Removed.Count} prepared folders removed, {result.Kept.Count} kept in {result.Staging}");
    }

    private static CommandArguments Parse(List<string> args, params string[] names)
    {
        const string trust = "--trust-local-binaries";
        var options = CommandArguments.Parse(args, [.. names.Where(name => name != trust)],
            names.Contains(trust, StringComparer.Ordinal) ? ["--json", trust] : ["--json"]);
        options.RequirePositionals(0);
        return options;
    }

    // The app's arguments can start with --, which no other value can, so they are read first.
    private static string TakeArguments(List<string> args)
    {
        const string name = "--arguments";
        var index = args.FindIndex(arg => arg == name || arg.StartsWith($"{name}=", StringComparison.Ordinal));
        if (index < 0)
        {
            return "";
        }

        var text = args[index];
        args.RemoveAt(index);
        if (text != name)
        {
            return text[(name.Length + 1)..];
        }

        if (index == args.Count)
        {
            throw new ArgumentException($"{name} needs a value.");
        }

        text = args[index];
        args.RemoveAt(index);
        return text;
    }

    [SupportedOSPlatform("windows")]
    private static JsonObject Describe(string command, PreparedRuntimeFolder folder)
    {
        var record = folder.Record;
        return new()
        {
            ["schemaVersion"] = 1,
            ["command"] = $"private-runtime {command}",
            ["prepared"] = folder.Location,
            ["runtimeDirectory"] = folder.RuntimeDirectory,
            ["runtimeSource"] = record.RuntimeSource,
            ["launchDirectory"] = folder.LaunchDirectory,
            ["kind"] = record.Kind == TargetLaunchKind.Packaged ? "packaged" : "unpackaged",
            ["target"] = record.Target,
            ["architecture"] = record.Architecture,
            ["muiCorrected"] = record.MuiCorrected,
            ["files"] = new JsonArray([.. record.Files.Select(file => new JsonObject
            {
                ["path"] = Path.Combine(folder.RuntimeDirectory, file.Name), ["source"] = file.Source, ["sha256"] = file.Sha256
            })])
        };
    }

    private static void WriteJson(TextWriter output, JsonObject value) => output.WriteLine(value.ToJsonString(JsonOptions));
}
