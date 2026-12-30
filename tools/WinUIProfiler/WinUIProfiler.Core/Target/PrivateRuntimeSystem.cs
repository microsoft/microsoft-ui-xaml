// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;

namespace WinUIProfiler.Engine.Target;

// What the preparation needs from Windows and the Windows SDK. Tests replace parts of it.
[SupportedOSPlatform("windows")]
internal sealed record PrivateRuntimeSystem
{
    internal static PrivateRuntimeSystem Current { get; } = new();

    internal Func<string, string?> GetOriginalFileName { get; init; } = path => FileVersionInfo.GetVersionInfo(path).OriginalFilename;

    internal Func<string, ProfileAppMuiInfo> ReadMui { get; init; } = ProfileAppMui.Read;

    // Gives the second file the MUI checksum of the first.
    internal Action<string, string> CopyMuiChecksum { get; init; } = PrivateRuntimeMui.RunTool;

    internal Func<string, PackagedApplication> GetApplication { get; init; } = InstalledPackages.GetApplication;

    internal Func<string, IReadOnlyList<InstalledPackage>> GetPackageFamily { get; init; } = InstalledPackages.GetFamily;

    // The link's path, its target, and whether the target is a folder.
    internal Action<string, string, bool> CreateLink { get; init; } = (path, target, isDirectory) =>
        _ = isDirectory ? Directory.CreateSymbolicLink(path, target) : File.CreateSymbolicLink(path, target);
}
