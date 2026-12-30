// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Reflection.PortableExecutable;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using Microsoft.Win32;

namespace WinUIProfiler.Engine.Target;

// Microsoft.UI.Xaml.dll has its texts in one .mui file per language, and Windows only uses a .mui file that has the DLL's
// checksum. A private DLL uses the .mui files of the app's own runtime, so its copy may need that runtime's checksum.
[SupportedOSPlatform("windows")]
internal static class PrivateRuntimeMui
{
    private const int LanguageNeutralFile = 2;
    private const int LanguageFile = 4;
    private static readonly TimeSpan ToolTimeout = TimeSpan.FromMinutes(1);

    // Returns whether the copy of the private Microsoft.UI.Xaml.dll needed the checksum and got it.
    internal static bool Align(PreparedRuntimeFile core, string copy, PreparedRuntimeRecord record, PrivateRuntimeSystem system)
    {
        var source = system.ReadMui(core.Source);
        if (source.FileType != LanguageNeutralFile)
        {
            return false;
        }

        var originalPath = Path.Combine(record.RuntimeSource, core.Name);
        var original = system.ReadMui(originalPath);
        if (original.FileType != LanguageNeutralFile || string.IsNullOrWhiteSpace(source.ServiceChecksum) ||
            source.ServiceChecksum.All(digit => digit == '0') || source.ServiceChecksum != original.ServiceChecksum ||
            source.MainTypes != original.MainTypes || source.MuiTypes != original.MuiTypes ||
            string.IsNullOrWhiteSpace(source.Language) || !IsLanguage(source, original.Language))
        {
            throw new InvalidDataException($"The private {core.Name} and the original runtime have different localized resource " +
                "definitions, so they cannot share the original MUI files. Use DLLs from the Windows App SDK version that the app uses.");
        }

        if (source.Checksum == original.Checksum)
        {
            return false;
        }

        if (IsSigned(copy))
        {
            throw new InvalidOperationException($"The signed private {core.Name} doesn't fit the MUI files of the app's runtime, " +
                "and changing it would break its signature. Use DLLs from the Windows App SDK version that the app uses, an " +
                "unsigned build, or align its MUI association before signing it.");
        }

        var languages = FindLanguageFiles(source, original, record, system);
        system.CopyMuiChecksum(originalPath, copy);
        if (system.ReadMui(copy).Checksum != original.Checksum)
        {
            throw new InvalidDataException("MUIRCT did not produce the expected original-runtime resource association.");
        }

        ProfileAppMui.VerifyChecksumOnlyChange(core.Source, copy, source.Checksum, original.Checksum);
        foreach (var (path, hash) in languages.Append((core.Source, core.Sha256)).Append((originalPath, record.RuntimeSha256)))
        {
            if (PrivateRuntimePreparation.HashFile(path) != hash)
            {
                throw new InvalidDataException($"This file changed during the preparation: {path}");
            }
        }

        return true;
    }

    // Runs the Windows SDK's MUIRCT, which gives the second file the MUI checksum of the first.
    internal static void RunTool(string original, string copy)
    {
        var tool = FindTool() ?? throw new FileNotFoundException("The private Microsoft.UI.Xaml.dll needs its MUI association " +
            "aligned with the app's runtime, but the Windows SDK MUIRCT tool was not found. Install the Windows SDK or put " +
            "muirct.exe on PATH.");
        // Without a window it has its own console, so Ctrl+C does not stop it halfway.
        using var process = Process.Start(new ProcessStartInfo(tool, ["-c", original, "-e", copy])
        {
            CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true
        }) ?? throw new InvalidOperationException($"Starting {tool} failed.");
        var output = process.StandardOutput.ReadToEndAsync();
        var error = process.StandardError.ReadToEndAsync();
        if (!process.WaitForExit(ToolTimeout))
        {
            process.Kill();
            process.WaitForExit();
            throw new TimeoutException($"{tool} did not finish within {ToolTimeout.TotalSeconds} seconds.");
        }

        if (process.ExitCode != 0)
        {
            throw new InvalidOperationException($"{tool} exited with code {process.ExitCode}. " +
                $"{output.GetAwaiter().GetResult().Trim()} {error.GetAwaiter().GetResult().Trim()}".Trim());
        }
    }

    // The app's own .mui files must fit its own Microsoft.UI.Xaml.dll, or the copy would not find its texts either.
    private static List<(string Path, string Hash)> FindLanguageFiles(ProfileAppMuiInfo source, ProfileAppMuiInfo original,
        PreparedRuntimeRecord record, PrivateRuntimeSystem system)
    {
        var files = new List<(string Path, string Hash)>();
        var hasFallback = false;
        foreach (var folder in record.Links.Where(link => link.IsDirectory))
        {
            var path = Path.Combine(record.RuntimeSource, folder.Name, $"{NativeLauncher.Mux}.mui");
            if (!File.Exists(path))
            {
                continue;
            }

            var language = system.ReadMui(LocalPath.Resolve(path));
            if (language.FileType != LanguageFile || language.Checksum != original.Checksum ||
                language.ServiceChecksum != source.ServiceChecksum || !IsLanguage(language, folder.Name))
            {
                throw new InvalidDataException($"Original language resource does not match its runtime association/content: {path}");
            }

            hasFallback |= IsLanguage(language, original.Language);
            files.Add((path, PrivateRuntimePreparation.HashFile(path)));
        }

        return hasFallback ? files : throw new PrivateRuntimeException(
            $"The original runtime's '{original.Language}' fallback MUI file is missing.", PrivateRuntimeException.RuntimeSourceHint);
    }

    private static bool IsLanguage(ProfileAppMuiInfo info, string language) =>
        string.Equals(info.Language, language, StringComparison.OrdinalIgnoreCase);

    private static bool IsSigned(string path)
    {
        using var stream = File.OpenRead(path);
        using var image = new PEReader(stream);
        return image.PEHeaders.PEHeader is not { CertificateTableDirectory.Size: 0 };
    }

    private static string? FindTool()
    {
        const string name = "muirct.exe";
        var folders = (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator,
            StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries).Where(Path.IsPathFullyQualified);
        var kits = new[]
        {
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Windows Kits", "10"),
            Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows Kits\Installed Roots", "KitsRoot10", null) as string,
            Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots", "KitsRoot10", null) as string
        };
        var architecture = RuntimeInformation.ProcessArchitecture.ToString().ToLowerInvariant();
        var tools = kits.OfType<string>().Select(kit => Path.Combine(kit, "bin")).Where(Directory.Exists)
            .SelectMany(bin => Directory.GetDirectories(bin)
                .Select(directory => (Directory: directory, Version: Version.TryParse(Path.GetFileName(directory), out var version) ? version : null))
                .Where(kit => kit.Version is not null).OrderByDescending(kit => kit.Version)
                .Select(kit => Path.Combine(kit.Directory, architecture)));
        return folders.Concat(tools).Select(folder => Path.Combine(folder, name)).FirstOrDefault(File.Exists);
    }
}
