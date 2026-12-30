// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Xml.Linq;

namespace WinUIProfiler.Engine.Target;

internal sealed record InstalledPackage(string FullName, string Directory);

// Executables are all that the package's manifest declares, as full paths. FrameworkDirectories are the folders of the
// framework packages that Windows uses for the package.
internal sealed record PackagedApplication(string ApplicationUserModelId, string Executable, string Directory,
    IReadOnlyList<string> Executables, IReadOnlyList<string> FrameworkDirectories);

[SupportedOSPlatform("windows")]
internal static class InstalledPackages
{
    private const int ErrorInsufficientBuffer = 122;
    private const uint PackageFilterDirect = 0x20;
    private const uint PackagePropertyFramework = 0x1;

    internal static IReadOnlyList<InstalledPackage> GetFamily(string packageFamilyName) =>
        [.. TargetLauncher.GetPackageFullNames(packageFamilyName).Select(name => new InstalledPackage(name, TargetLauncher.GetPackagePath(name)))];

    internal static PackagedApplication GetApplication(string applicationId)
    {
        var (package, identity, executable) = TargetLauncher.GetPackagedApplication(applicationId);
        var directory = TargetLauncher.GetPackagePath(package);
        var declared = TargetLauncher.LoadManifest(directory).Descendants().Attributes("Executable")
            .Select(attribute => attribute.Value)
            .Where(value => value.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
            .Select(value => Path.GetFullPath(Path.Combine(directory, value)));
        return new(identity, executable, directory, [.. declared], GetFrameworkDirectories(package));
    }

    private static string[] GetFrameworkDirectories(string packageFullName)
    {
        ThrowIfFailed(OpenPackageInfoByFullName(packageFullName, 0, out var package));
        var buffer = IntPtr.Zero;
        try
        {
            uint length = 0;
            var result = GetPackageInfo(package, PackageFilterDirect, ref length, IntPtr.Zero, out var count);
            if (result == ErrorInsufficientBuffer)
            {
                buffer = Marshal.AllocHGlobal(checked((nint)length));
                result = GetPackageInfo(package, PackageFilterDirect, ref length, buffer, out count);
            }

            ThrowIfFailed(result);
            return [.. Enumerable.Range(0, buffer == IntPtr.Zero ? 0 : checked((int)count))
                .Select(index => Marshal.PtrToStructure<PackageInfo>(buffer + index * Marshal.SizeOf<PackageInfo>()))
                .Where(info => (info.Flags & PackagePropertyFramework) != 0)
                .Select(info => Marshal.PtrToStringUni(info.Path)!)];
        }
        finally
        {
            Marshal.FreeHGlobal(buffer);
            _ = ClosePackageInfo(package);
        }
    }

    private static void ThrowIfFailed(int result)
    {
        if (result != 0)
        {
            throw new Win32Exception(result, "Cannot read the framework packages that the app's package uses.");
        }
    }

    // appmodel.h's PACKAGE_INFO with its PACKAGE_ID.
    [StructLayout(LayoutKind.Sequential, Pack = 4)]
    private struct PackageInfo
    {
        public uint Reserved;
        public uint Flags;
        public IntPtr Path;
        public IntPtr PackageFullName;
        public IntPtr PackageFamilyName;
        public uint IdReserved;
        public uint ProcessorArchitecture;
        public ulong Version;
        public IntPtr Name;
        public IntPtr Publisher;
        public IntPtr ResourceId;
        public IntPtr PublisherId;
    }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int OpenPackageInfoByFullName(string packageFullName, uint reserved, out IntPtr package);

    [DllImport("kernel32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int GetPackageInfo(IntPtr package, uint flags, ref uint bufferLength, IntPtr buffer, out uint count);

    [DllImport("kernel32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int ClosePackageInfo(IntPtr package);
}
