// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;
using System.Runtime.Versioning;
using System.Text.Json;

namespace WinUIProfiler.Engine.Target;

// Finds the Windows App SDK runtime of an app without a package that uses the shared, installed one. Such an app has no
// WinUI DLLs in its folder and no package dependency; its own files say which release it was built for.
[SupportedOSPlatform("windows")]
internal static class WindowsAppRuntimeFinder
{
    private const string FamilyPrefix = "Microsoft.WindowsAppRuntime.";
    private const string FamilySuffix = "_8wekyb3d8bbwe";

    // MinimumVersion is null when the app's files only name the release.
    internal sealed record SharedRuntime(string PackageFamilyName, Version? MinimumVersion);

    // Returns the folder of the newest installed runtime of the app's release, the one that Windows App SDK picks too.
    internal static string Find(string executable, string architecture, Func<string, IReadOnlyList<InstalledPackage>> getPackages)
    {
        if (Read(executable) is not { } runtime)
        {
            throw NotFound();
        }

        var newest = getPackages(runtime.PackageFamilyName)
            .Select(package => (package.Directory, Version: GetVersion(package.FullName, architecture)))
            .Where(package => package.Version is not null && package.Version >= (runtime.MinimumVersion ?? new Version()) &&
                File.Exists(Path.Combine(package.Directory, NativeLauncher.Mux)))
            .OrderByDescending(package => package.Version)
            .FirstOrDefault();
        return newest.Directory ?? throw new PrivateRuntimeException(
            $"The app uses the shared Windows App SDK runtime {runtime.PackageFamilyName}" +
            $"{(runtime.MinimumVersion is null ? "" : $" {runtime.MinimumVersion} or later")}, but no {architecture} version of it " +
            "is installed for this user. Install it.", PrivateRuntimeException.RuntimeSourceHint);
    }

    internal static PrivateRuntimeException NotFound() => new(
        "The WinUI runtime that the app normally uses was not found. Private WinUI DLLs only work in WinUI 3 apps.",
        PrivateRuntimeException.RuntimeSourceHint);

    // Null when the app's files don't name a release.
    internal static SharedRuntime? Read(string executable) =>
        ReadAssembly(Path.ChangeExtension(executable, ".dll")) ??
        ReadDependencies(Path.ChangeExtension(executable, ".deps.json")) ??
        ReadBootstrap(Path.Combine(Path.GetDirectoryName(executable)!, "Microsoft.WindowsAppRuntime.Bootstrap.dll"));

    // A C# app has the constants that the Windows App SDK compiled into it for its start code.
    private static SharedRuntime? ReadAssembly(string path)
    {
        if (!File.Exists(path))
        {
            return null;
        }

        try
        {
            using var stream = File.OpenRead(path);
            using var image = new PEReader(stream);
            if (!image.HasMetadata)
            {
                return null;
            }

            var metadata = image.GetMetadataReader();
            var family = ReadConstant(metadata, "Microsoft.WindowsAppSDK.Runtime.Packages", "Framework", "PackageFamilyName");
            var version = ReadConstant(metadata, "Microsoft.WindowsAppSDK.Runtime", "Version", "DotQuadString");
            return family is not null && family.StartsWith(FamilyPrefix, StringComparison.OrdinalIgnoreCase) &&
                family.EndsWith(FamilySuffix, StringComparison.OrdinalIgnoreCase)
                ? new(family, Version.TryParse(version, out var minimum) ? minimum : null) : null;
        }
        catch (BadImageFormatException)
        {
            return null;
        }
    }

    private static string? ReadConstant(MetadataReader metadata, string space, string type, string field)
    {
        foreach (var definition in metadata.TypeDefinitions.Select(metadata.GetTypeDefinition))
        {
            if (!metadata.StringComparer.Equals(definition.Name, type) || !metadata.StringComparer.Equals(definition.Namespace, space))
            {
                continue;
            }

            foreach (var member in definition.GetFields().Select(metadata.GetFieldDefinition))
            {
                if (metadata.StringComparer.Equals(member.Name, field) && member.GetDefaultValue() is { IsNil: false } value &&
                    metadata.GetConstant(value) is { TypeCode: ConstantTypeCode.String } constant)
                {
                    return (string?)metadata.GetBlobReader(constant.Value).ReadConstant(ConstantTypeCode.String);
                }
            }
        }

        return null;
    }

    private static SharedRuntime? ReadDependencies(string path)
    {
        if (!File.Exists(path))
        {
            return null;
        }

        using var document = ParseJson(File.ReadAllBytes(path));
        if (document is null || document.RootElement.ValueKind != JsonValueKind.Object ||
            !document.RootElement.TryGetProperty("libraries", out var libraries) || libraries.ValueKind != JsonValueKind.Object)
        {
            return null;
        }

        // For example Microsoft.WindowsAppSDK/1.8.260317003 or Microsoft.WindowsAppSDK/1.8.250702007-experimental4.
        foreach (var library in libraries.EnumerateObject().Select(library => library.Name.Split('/')))
        {
            if (library is [var name, var release] &&
                (name.Equals("Microsoft.WindowsAppSDK", StringComparison.OrdinalIgnoreCase) ||
                    name.Equals("Microsoft.WindowsAppSDK.Runtime", StringComparison.OrdinalIgnoreCase)) &&
                release.Split('-', 2) is [var number, .. var tag] && Version.TryParse(number, out var version))
            {
                return ForRelease(version.Major, version.Minor, tag is [var text] ? text : "");
            }
        }

        return null;
    }

    private static JsonDocument? ParseJson(byte[] text)
    {
        try
        {
            return JsonDocument.Parse(text);
        }
        catch (JsonException)
        {
            return null;
        }
    }

    // A C++ app, and a C# app that was compiled ahead of time, have only the DLL that starts the shared runtime.
    private static SharedRuntime? ReadBootstrap(string path)
    {
        if (!File.Exists(path))
        {
            return null;
        }

        var version = FileVersionInfo.GetVersionInfo(path);
        return version.FileMajorPart > 0 ? ForRelease(version.FileMajorPart, version.FileMinorPart, "") : null;
    }

    // Every 1.x release has a package family of its own; from 2 on, a major version has one.
    private static SharedRuntime ForRelease(int major, int minor, string tag) => new(FamilyPrefix +
        (major == 1 ? string.Create(CultureInfo.InvariantCulture, $"1.{minor}") : major.ToString(CultureInfo.InvariantCulture)) +
        (tag.Length == 0 ? "" : $"-{tag}") + FamilySuffix, null);

    // A package's full name is Name_Version_Architecture_ResourceId_PublisherId.
    private static Version? GetVersion(string packageFullName, string architecture) =>
        packageFullName.Split('_') is [_, var version, var processor, "", _] &&
        processor.Equals(architecture, StringComparison.OrdinalIgnoreCase) && Version.TryParse(version, out var parsed) ? parsed : null;
}
