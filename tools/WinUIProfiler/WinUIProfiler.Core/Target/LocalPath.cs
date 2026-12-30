// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Target;

internal static class LocalPath
{
    // Returns the full path of a file or folder on a local drive. Neither it nor a folder above it may be a link, so
    // the file that was checked is the file that is used.
    internal static string Resolve(string path)
    {
        if (string.IsNullOrWhiteSpace(path) || !IsLocal(Path.GetFullPath(path)))
        {
            throw new InvalidOperationException($"Use a local filesystem path: {path}");
        }

        var fullPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(path));
        for (var current = fullPath; current is not null; current = Path.GetDirectoryName(current))
        {
            if (Path.Exists(current) && (File.GetAttributes(current) & FileAttributes.ReparsePoint) != 0)
            {
                throw new InvalidOperationException($"Reparse-point paths are not supported: {current}");
            }
        }

        return fullPath;
    }

    // True for a path that Resolve could have returned. Doesn't look at the disk.
    internal static bool IsResolved(string path) => IsLocal(path) &&
        string.Equals(Path.TrimEndingDirectorySeparator(Path.GetFullPath(path)), path, StringComparison.Ordinal);

    private static bool IsLocal(string path) => path.Length >= 3 && char.IsAsciiLetter(path[0]) && path[1] == ':' &&
        path[2] == '\\' && path.IndexOf(':', 2) < 0 && !path.Contains('\0');
}
