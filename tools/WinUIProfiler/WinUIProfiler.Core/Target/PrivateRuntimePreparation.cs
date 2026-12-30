// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Reflection.PortableExecutable;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;

namespace WinUIProfiler.Engine.Target;

// Target is an executable or an AUMID. DllDirectory has the private Microsoft.UI.Xaml.dll and
// Microsoft.UI.Xaml.Controls.dll. RuntimeSource, the folder of the app's own runtime, is found when it is null.
public sealed record PrivateRuntimeRequest(TargetLaunchKind Kind, string Target, string DllDirectory,
    string? RuntimeSource = null, string? StagingDirectory = null);

// Makes the folder from which an app loads private WinUI DLLs: copies of the DLLs, and links to everything else of the
// app's own runtime. scripts\Profile-App.ps1 does the same for the profiler's window. The app and its runtime stay as they
// are.
[SupportedOSPlatform("windows")]
public static class PrivateRuntimePreparation
{
    private const int PrivilegeNotHeld = unchecked((int)0x80070522);

    // Next to the DLLs named Microsoft.UI.Xaml.*, these load from the folder of Microsoft.UI.Xaml.dll.
    private static readonly string[] CompanionFiles = ["WinUIEdit.dll", "Microsoft.UI.Input.dll", "Microsoft.DirectManipulation.dll",
        "Microsoft.Internal.FrameworkUdk.dll", "Microsoft.UI.Windowing.Core.dll", "CoreMessagingXP.dll"];

    private static readonly string[] RequiredFiles = [NativeLauncher.Mux, NativeLauncher.Muxc,
        "Microsoft.UI.Xaml.Resources.Common.dll", "Microsoft.UI.Xaml.Resources.19H1.dll"];

    // Returns the prepared folder, still open. A failed or canceled preparation leaves nothing behind.
    public static PreparedRuntimeFolder Prepare(PrivateRuntimeRequest request, CancellationToken cancellationToken) =>
        Prepare(request, PrivateRuntimeSystem.Current, cancellationToken);

    internal static PreparedRuntimeFolder Prepare(PrivateRuntimeRequest request, PrivateRuntimeSystem system,
        CancellationToken cancellationToken)
    {
        var package = request.Kind switch
        {
            TargetLaunchKind.Packaged => system.GetApplication(request.Target),
            TargetLaunchKind.Unpackaged => null,
            _ => throw new ArgumentException("Private WinUI DLLs need an app to launch.")
        };
        var executable = LocalPath.Resolve(package?.Executable ?? request.Target);
        if (!File.Exists(executable))
        {
            throw new FileNotFoundException($"Executable not found: {executable}");
        }

        var machine = GetMachine(executable);
        var architecture = NameOf(machine);
        if (machine is not (Machine.Amd64 or Machine.Arm64))
        {
            throw new NotSupportedException($"This is an {architecture} app. Only x64 and ARM64 apps can load private WinUI DLLs.");
        }

        if (machine == Machine.Arm64 && RuntimeInformation.OSArchitecture != Architecture.Arm64)
        {
            throw new NotSupportedException("An ARM64 app needs ARM64 Windows.");
        }

        PreparedRuntimeFile[] files =
        [
            FindPrivateDll(request.DllDirectory, NativeLauncher.Mux, machine, system),
            FindPrivateDll(request.DllDirectory, NativeLauncher.Muxc, machine, system)
        ];
        string[] executables = [.. (package?.Executables ?? []).Prepend(executable).Distinct(StringComparer.OrdinalIgnoreCase)];
        CheckNotRunning(executables);
        CheckNoRedirection(executable, package?.Directory);
        var runtime = FindRuntime(executable, architecture, package, request.RuntimeSource, system);
        var links = FindCompanions(runtime);
        cancellationToken.ThrowIfCancellationRequested();

        var staging = LocalPath.Resolve(request.StagingDirectory ?? PreparedRuntimeFolder.DefaultStagingDirectory);
        var folder = PreparedRuntimeFolder.Create(staging, new(1, false, request.Kind,
            package?.ApplicationUserModelId ?? executable, executable, executables, architecture, runtime,
            HashFile(Path.Combine(runtime, NativeLauncher.Mux)), false, files, links, []));
        try
        {
            Fill(folder, system, cancellationToken);
            return folder;
        }
        catch
        {
            folder.Dispose();
            try
            {
                PreparedRuntimeRemoval.Remove(folder.Location);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException or
                InvalidOperationException)
            {
                Trace.TraceWarning($"The unfinished private WinUI folder was kept: {error.Message}");
            }

            throw;
        }
    }

    internal static void CheckNotRunning(IReadOnlyList<string> executables)
    {
        var running = new List<string>();
        foreach (var executable in executables)
        {
            foreach (var process in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(executable)))
            {
                using (process)
                {
                    // Another copy of the app, in another folder, may keep running.
                    if (ProcessImage.TryGetPath(process.Id, out var path) &&
                        (path is null || NativeLauncher.IsSameFile(path, executable)))
                    {
                        running.Add($"{process.ProcessName} (PID {process.Id})");
                    }
                }
            }
        }

        if (running.Count > 0)
        {
            throw new InvalidOperationException($"Close all instances of the app first: {string.Join(", ", running)}.");
        }
    }

    // Windows' own DLL redirection would decide which WinUI DLLs the app loads.
    internal static void CheckNoRedirection(string executable, string? packageDirectory)
    {
        string?[] paths = [$"{executable}.local", packageDirectory is null ? null
            : Path.Combine(packageDirectory, "Microsoft.System.Package.Metadata", "application.local")];
        if (paths.FirstOrDefault(Path.Exists) is { } existing)
        {
            throw new InvalidOperationException(
                $"Existing .local redirection conflicts with the private WinUI launch and has been kept: {existing}");
        }
    }

    internal static string HashFile(string path)
    {
        using var stream = File.OpenRead(path);
        return Convert.ToHexString(SHA256.HashData(stream));
    }

    private static string NameOf(Machine machine) => machine switch
    {
        Machine.I386 => "x86",
        Machine.Amd64 => "x64",
        Machine.Arm64 => "ARM64",
        _ => $"0x{(ushort)machine:X4}"
    };

    private static Machine GetMachine(string path)
    {
        using var stream = File.OpenRead(path);
        using var image = new PEReader(stream);
        try
        {
            return image.PEHeaders.CoffHeader.Machine;
        }
        catch (BadImageFormatException error)
        {
            throw new InvalidDataException($"Not a Windows executable or DLL: {path}", error);
        }
    }

    private static PreparedRuntimeFile FindPrivateDll(string directory, string name, Machine machine, PrivateRuntimeSystem system)
    {
        var path = LocalPath.Resolve(Path.Combine(directory, name));
        if (!File.Exists(path))
        {
            throw new FileNotFoundException($"Private DLL not found: {path}");
        }

        // Microsoft.UI.Xaml.dll has its texts in .mui files, so its original name can end with .mui.
        var original = system.GetOriginalFileName(path) ?? "";
        if (!original.Equals(name, StringComparison.OrdinalIgnoreCase) &&
            !(name == NativeLauncher.Mux && original.Equals($"{name}.mui", StringComparison.OrdinalIgnoreCase)))
        {
            throw new InvalidDataException($"'{path}' is not a {name} build; its original file name is '{original}'.");
        }

        var dllMachine = GetMachine(path);
        return dllMachine == machine ? new(name, path, HashFile(path)) : throw new InvalidDataException(
            $"'{path}' is built for {NameOf(dllMachine)}, but the app is an {NameOf(machine)} app. " +
            "Use DLLs built for the app's architecture.");
    }

    // The app's own runtime is in the app's or its package's folder, or else in a framework package.
    private static string FindRuntime(string executable, string architecture, PackagedApplication? package, string? runtimeSource,
        PrivateRuntimeSystem system)
    {
        if (runtimeSource is not null)
        {
            var directory = LocalPath.Resolve(runtimeSource);
            return Directory.Exists(directory) ? directory
                : throw new DirectoryNotFoundException($"Original WinUI runtime directory not found: {directory}");
        }

        var appDirectory = Path.GetDirectoryName(executable)!;
        IReadOnlyList<string>[] places = package is null ? [[appDirectory]]
            : [[appDirectory, package.Directory], package.FrameworkDirectories];
        foreach (var directories in places)
        {
            var found = directories.Where(directory => File.Exists(Path.Combine(directory, NativeLauncher.Mux)))
                .Select(LocalPath.Resolve).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
            if (found.Length > 1)
            {
                throw new PrivateRuntimeException($"Multiple original WinUI runtimes were found: {string.Join(", ", found)}.",
                    PrivateRuntimeException.RuntimeSourceHint);
            }

            if (found.Length == 1)
            {
                return found[0];
            }
        }

        return package is null ? LocalPath.Resolve(WindowsAppRuntimeFinder.Find(executable, architecture, system.GetPackageFamily))
            : throw WindowsAppRuntimeFinder.NotFound();
    }

    // Everything next to the original Microsoft.UI.Xaml.dll that WinUI loads from its own folder.
    private static List<PreparedRuntimeLink> FindCompanions(string runtime)
    {
        if (RequiredFiles.FirstOrDefault(name => !File.Exists(Path.Combine(runtime, name))) is { } missing)
        {
            throw new PrivateRuntimeException($"The original WinUI runtime '{runtime}' has no {missing}.",
                PrivateRuntimeException.RuntimeSourceHint);
        }

        var links = new List<PreparedRuntimeLink>();
        foreach (var entry in new DirectoryInfo(runtime).EnumerateFileSystemInfos())
        {
            var isCompanion = entry is DirectoryInfo directory
                ? IsName(entry.Name, "Microsoft.UI.Xaml") || directory.EnumerateFiles("Microsoft.UI.Xaml*.mui").Any()
                : !IsName(entry.Name, NativeLauncher.Mux) && !IsName(entry.Name, NativeLauncher.Muxc) &&
                    (entry.Name.StartsWith("Microsoft.UI.Xaml.", StringComparison.OrdinalIgnoreCase) ||
                        CompanionFiles.Contains(entry.Name, StringComparer.OrdinalIgnoreCase));
            if (isCompanion)
            {
                _ = LocalPath.Resolve(entry.FullName);
                links.Add(new(entry.Name, entry is DirectoryInfo));
            }
        }

        return links;

        static bool IsName(string first, string second) => first.Equals(second, StringComparison.OrdinalIgnoreCase);
    }

    private static void Fill(PreparedRuntimeFolder folder, PrivateRuntimeSystem system, CancellationToken cancellationToken)
    {
        var record = folder.Record;
        CreateRuntimeDirectory(folder.RuntimeDirectory);
        foreach (var link in record.Links)
        {
            cancellationToken.ThrowIfCancellationRequested();
            var path = Path.Combine(folder.RuntimeDirectory, link.Name);
            var target = Path.Combine(record.RuntimeSource, link.Name);
            try
            {
                system.CreateLink(path, target, link.IsDirectory);
            }
            catch (IOException error) when (error.HResult == PrivilegeNotHeld)
            {
                throw new InvalidOperationException("Windows does not let this user create symbolic links. " +
                    "Turn on Developer Mode in Windows Settings, or run the command as administrator.", error);
            }

            if (!link.IsDirectory && !NativeLauncher.IsSameFile(path, target))
            {
                throw new InvalidDataException($"The link does not lead to the original runtime file: {path}");
            }
        }

        foreach (var file in record.Files)
        {
            cancellationToken.ThrowIfCancellationRequested();
            var path = Path.Combine(folder.RuntimeDirectory, file.Name);
            File.Copy(file.Source, path);
            File.SetAttributes(path, FileAttributes.Normal);
            if (HashFile(path) != file.Sha256)
            {
                throw new InvalidDataException($"The private DLL changed during the preparation: {file.Source}");
            }
        }

        cancellationToken.ThrowIfCancellationRequested();
        var core = record.Files[0];
        var copy = Path.Combine(folder.RuntimeDirectory, core.Name);
        var corrected = PrivateRuntimeMui.Align(core, copy, record, system);
        Directory.CreateDirectory(folder.LaunchDirectory);
        folder.Save(record with
        {
            Ready = true, MuiCorrected = corrected, Files = [core with { Sha256 = HashFile(copy) }, record.Files[1]]
        });
    }

    // The app reads the folder as this user, but maybe with fewer rights than this process.
    private static void CreateRuntimeDirectory(string path)
    {
        var directory = Directory.CreateDirectory(path);
        using var user = WindowsIdentity.GetCurrent();
        var security = directory.GetAccessControl();
        security.AddAccessRule(new(user.User!, FileSystemRights.ReadAndExecute,
            InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit, PropagationFlags.None, AccessControlType.Allow));
        directory.SetAccessControl(security);
    }
}
