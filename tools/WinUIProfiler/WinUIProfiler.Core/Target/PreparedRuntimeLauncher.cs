// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.Versioning;

namespace WinUIProfiler.Engine.Target;

public sealed record PreparedRuntimeModule(string Name, string Path);

// ProcessId is the process that loaded WinUI and ActivationProcessId the app's first process. LauncherProcessId is the
// process that created the first one, or null when it is unknown. Modules are the private DLLs that the app has loaded.
public sealed record PreparedRuntimeLaunchResult(int ProcessId, long CreationTimeFileTime, int ActivationProcessId,
    int? LauncherProcessId, IReadOnlyList<NativeLaunchProcess> Processes, IReadOnlyList<PreparedRuntimeModule> Modules);

[SupportedOSPlatform("windows")]
public static class PreparedRuntimeLauncher
{
    private static readonly TimeSpan ModuleTimeout = TimeSpan.FromSeconds(10);
    private static readonly TimeSpan PollInterval = TimeSpan.FromMilliseconds(100);

    // Starts the app of a prepared folder and returns when it has loaded the private DLLs. The app keeps running.
    public static async Task<PreparedRuntimeLaunchResult> LaunchAsync(PreparedRuntimeFolder folder, string arguments,
        string launcherDirectory, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(folder);
        Check(folder, arguments, PrivateRuntimeSystem.Current);
        var record = folder.Record;
        var runtime = new PrivateRuntimeLaunch(folder.RuntimeDirectory, record.RuntimeSource, true, folder.LaunchDirectory,
            launcherDirectory);
        using var launch = await NativeLauncher.LaunchAsync(record.Kind, record.Target, arguments, runtime, cancellationToken,
            isolateStandardHandles: true).ConfigureAwait(false);
        var app = launch.Process;
        var result = launch.Result;
        var processes = result.Processes.Count > 0 ? result.Processes
            : [new(result.ProcessId, 0, result.CreationTimeFileTime, true, true, 0)];
        // Before anything can fail, so the folder is not removed while the app runs.
        folder.Save(record with
        {
            Processes = [.. record.Processes, .. processes.Select(process =>
                new PreparedRuntimeProcess(process.ProcessId, process.CreationTimeFileTime))]
        });
        try
        {
            var modules = await WaitForModulesAsync(app, cancellationToken).ConfigureAwait(false);
            NativeLauncher.VerifyModules(app, runtime);
            return new(result.ProcessId, result.CreationTimeFileTime, result.ActivationProcessId ?? result.ProcessId,
                TargetConnection.FindLauncher(result, app)?.ProcessId, processes, modules);
        }
        catch (Exception error) when (error is InvalidOperationException or Win32Exception)
        {
            throw new InvalidOperationException(app.HasExited
                ? $"The app closed during its startup with exit code 0x{app.ExitCode:X8}. " +
                    "Private DLLs from another Windows App SDK version than the app uses can cause this."
                : $"{error.Message} The app is still running (PID {app.Id}).", error);
        }
    }

    // The folder can be older than the app or its runtime, so check again what the preparation relied on.
    internal static void Check(PreparedRuntimeFolder folder, string arguments, PrivateRuntimeSystem system)
    {
        var record = folder.Record;
        if (!record.Ready)
        {
            throw new InvalidOperationException($"The preparation did not finish, so prepare the app again: {folder.Location}");
        }

        if (record.Kind == TargetLaunchKind.Packaged && arguments.Length > 0)
        {
            throw new ArgumentException("A packaged app launched with private WinUI DLLs is activated without --arguments.");
        }

        var package = record.Kind == TargetLaunchKind.Packaged ? system.GetApplication(record.Target) : null;
        RequireUnchanged(record.Executable, File.Exists(record.Executable) && (package is null ||
            LocalPath.Resolve(package.Executable).Equals(record.Executable, StringComparison.OrdinalIgnoreCase)));
        foreach (var (path, hash) in record.Files.Select(file => (Path.Combine(folder.RuntimeDirectory, file.Name), file.Sha256))
            .Append((Path.Combine(record.RuntimeSource, NativeLauncher.Mux), record.RuntimeSha256)))
        {
            RequireUnchanged(path, File.Exists(path) && PrivateRuntimePreparation.HashFile(path) == hash);
        }

        foreach (var link in record.Links)
        {
            var path = Path.Combine(folder.RuntimeDirectory, link.Name);
            RequireUnchanged(path, folder.IsOwnLink(link.IsDirectory ? new DirectoryInfo(path) : new FileInfo(path)));
        }

        PrivateRuntimePreparation.CheckNotRunning(record.Executables);
        PrivateRuntimePreparation.CheckNoRedirection(record.Executable, package?.Directory);
    }

    private static void RequireUnchanged(string path, bool unchanged)
    {
        if (!unchanged)
        {
            throw new InvalidOperationException($"This changed since the preparation, so prepare the app again: {path}");
        }
    }

    // The controls load after the core, and only when the app uses them: an app without them shows its window first.
    private static async Task<IReadOnlyList<PreparedRuntimeModule>> WaitForModulesAsync(Process app, CancellationToken cancellationToken)
    {
        var start = Stopwatch.GetTimestamp();
        while (true)
        {
            var modules = FindModules(app);
            if (modules.Count == 2 || (modules.Count == 1 && app.MainWindowHandle != IntPtr.Zero) ||
                Stopwatch.GetElapsedTime(start) > ModuleTimeout)
            {
                return modules;
            }

            await Task.Delay(PollInterval, cancellationToken).ConfigureAwait(false);
        }
    }

    private static List<PreparedRuntimeModule> FindModules(Process app)
    {
        app.Refresh();
        try
        {
            var modules = app.Modules.Cast<ProcessModule>().ToArray();
            return [.. new[] { NativeLauncher.Mux, NativeLauncher.Muxc }.SelectMany(name => modules
                .Where(module => module.ModuleName.Equals(name, StringComparison.OrdinalIgnoreCase))
                .Select(module => new PreparedRuntimeModule(name, module.FileName)))];
        }
        catch (Win32Exception) when (!app.HasExited)
        {
            // Windows can't list the modules while the app is loading some.
            return [];
        }
    }
}
