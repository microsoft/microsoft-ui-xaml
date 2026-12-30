// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.Versioning;

namespace WinUIProfiler.Engine.Target;

public sealed record PreparedRuntimeKept(string Prepared, string Reason);
public sealed record PreparedRuntimeCleanup(string Staging, IReadOnlyList<string> Removed, IReadOnlyList<PreparedRuntimeKept> Kept);

// Deletes prepared folders. A link in them is deleted itself and never followed: it leads to the app's own runtime.
[SupportedOSPlatform("windows")]
public static class PreparedRuntimeRemoval
{
    // Another command may be about to launch the app of a new folder.
    private static readonly TimeSpan LaunchTime = TimeSpan.FromHours(1);

    // What the names of the files in a launch's folder start with.
    private static readonly string[] LaunchFiles = ["launch.json", "redirect.", "recordings.json"];

    // Returns the folder's full path. Throws and keeps the whole folder while its app runs, or when something in it is not
    // from the profiler.
    public static string Remove(string location) => Remove(location, false);

    // Removes the folders whose app has closed, or was not launched within an hour, and says why it kept the others.
    public static PreparedRuntimeCleanup Cleanup(string? stagingDirectory, CancellationToken cancellationToken)
    {
        var staging = LocalPath.Resolve(stagingDirectory ?? PreparedRuntimeFolder.DefaultStagingDirectory);
        var removed = new List<string>();
        var kept = new List<PreparedRuntimeKept>();
        var locations = Directory.Exists(staging) ? Directory.GetDirectories(staging) : [];
        foreach (var location in locations.Where(location => PreparedRuntimeFolder.IsFolderName(Path.GetFileName(location))))
        {
            cancellationToken.ThrowIfCancellationRequested();
            try
            {
                removed.Add(Remove(location, true));
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException or
                InvalidOperationException)
            {
                kept.Add(new(location, error.Message));
            }
        }

        return new(staging, removed, kept);
    }

    private static string Remove(string location, bool keepNew)
    {
        using (var folder = PreparedRuntimeFolder.OpenForRemoval(location))
        {
            location = folder.Location;
            var running = folder.Record.Processes.Where(IsRunning).Select(process => process.ProcessId).ToArray();
            if (running.Length > 0)
            {
                throw new InvalidOperationException($"The app is still running (PID {string.Join(", ", running)}). Close it first.");
            }

            if (keepNew && folder.Record.Processes.Count == 0 &&
                DateTime.UtcNow - Directory.GetCreationTimeUtc(location) < LaunchTime)
            {
                throw new InvalidOperationException("The app was not launched yet. Use private-runtime remove if it won't be.");
            }

            // Look at every entry before deleting the first one.
            var entries = FindEntries(folder, location).ToArray();
            foreach (var file in entries.OfType<FileInfo>().Where(file => !IsLink(file)))
            {
                RequireUnused(file);
            }

            foreach (var entry in entries)
            {
                entry.Delete();
            }
        }

        // Last, so that a removal that failed halfway can be repeated.
        File.Delete(Path.Combine(location, PreparedRuntimeFolder.RecordFile));
        Directory.Delete(location);
        return location;
    }

    // The folder's content without its record; a folder comes after its own content.
    private static IEnumerable<FileSystemInfo> FindEntries(PreparedRuntimeFolder folder, string directory)
    {
        foreach (var entry in new DirectoryInfo(directory).EnumerateFileSystemInfos())
        {
            var path = Path.GetRelativePath(folder.Location, entry.FullName).Split(Path.DirectorySeparatorChar);
            if (path is [PreparedRuntimeFolder.RecordFile])
            {
                continue;
            }

            if (!IsOwn(folder, entry, path))
            {
                throw new InvalidOperationException($"The folder was kept, because this is not from the profiler or was changed: {entry.FullName}");
            }

            if (entry is DirectoryInfo && !IsLink(entry))
            {
                foreach (var child in FindEntries(folder, entry.FullName))
                {
                    yield return child;
                }
            }

            yield return entry;
        }
    }

    // Path is relative to the prepared folder. The launch folder has a numbered folder for each launch, with the launcher,
    // its result and its logs (WinUIProfiler.Launcher\README.md); a live session keeps its recordings.json there too.
    private static bool IsOwn(PreparedRuntimeFolder folder, FileSystemInfo entry, string[] path)
    {
        if (path is [PreparedRuntimeFolder.RuntimeFolder, _])
        {
            return IsLink(entry) ? folder.IsOwnLink(entry) : entry is FileInfo && folder.IsOwnCopy(entry);
        }

        if (IsLink(entry) || (path is [PreparedRuntimeFolder.LaunchFolder, var number, ..] && !number.All(char.IsAsciiDigit)))
        {
            return false;
        }

        return entry is DirectoryInfo
            ? path is [PreparedRuntimeFolder.RuntimeFolder or PreparedRuntimeFolder.LaunchFolder] or
                [PreparedRuntimeFolder.LaunchFolder, _] or [PreparedRuntimeFolder.LaunchFolder, _, "native"]
            : path is [PreparedRuntimeFolder.LaunchFolder, _, "native", "ProfilerLauncher.exe" or "ProfilerRedirect.dll"] ||
                (path is [PreparedRuntimeFolder.LaunchFolder, _, var name] &&
                    LaunchFiles.Any(prefix => name.StartsWith(prefix, StringComparison.Ordinal)));
    }

    private static bool IsLink(FileSystemInfo entry) => (entry.Attributes & FileAttributes.ReparsePoint) != 0;

    private static bool IsRunning(PreparedRuntimeProcess started)
    {
        try
        {
            using var process = Process.GetProcessById(started.ProcessId);
            return process.StartTime.ToFileTimeUtc() == started.CreationTimeFileTime && !process.HasExited;
        }
        catch (Exception error) when (error is ArgumentException or InvalidOperationException or Win32Exception)
        {
            return false;
        }
    }

    // Windows doesn't open a DLL for writing while a process has it loaded.
    private static void RequireUnused(FileInfo file)
    {
        file.IsReadOnly = false;
        try
        {
            using var stream = new FileStream(file.FullName, FileMode.Open, FileAccess.ReadWrite, FileShare.None);
        }
        catch (IOException error) when (error.HResult == PreparedRuntimeFolder.SharingViolation)
        {
            throw new IOException($"The folder was kept, because this is in use: {file.FullName}", error);
        }
    }
}
