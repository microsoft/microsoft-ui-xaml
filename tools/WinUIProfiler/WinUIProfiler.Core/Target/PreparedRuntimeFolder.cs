// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Runtime.Versioning;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace WinUIProfiler.Engine.Target;

// A private DLL: where it was copied from, and the hash of the copy.
public sealed record PreparedRuntimeFile(string Name, string Source, string Sha256);

// A link to a file or folder of the app's own runtime, which has the same name.
public sealed record PreparedRuntimeLink(string Name, bool IsDirectory);

public sealed record PreparedRuntimeProcess(int ProcessId, long CreationTimeFileTime);

// What launching the app and removing the folder need to know. Ready is false until the preparation is complete. Target is
// the executable or the AUMID. Executables are all of the app's, of which none may run at the launch. RuntimeSource is the
// folder of the app's own runtime and RuntimeSha256 the hash of its Microsoft.UI.Xaml.dll. Processes are the ones that were
// started.
public sealed record PreparedRuntimeRecord(int SchemaVersion, bool Ready, TargetLaunchKind Kind, string Target,
    string Executable, IReadOnlyList<string> Executables, string Architecture, string RuntimeSource, string RuntimeSha256,
    bool MuiCorrected, IReadOnlyList<PreparedRuntimeFile> Files, IReadOnlyList<PreparedRuntimeLink> Links,
    IReadOnlyList<PreparedRuntimeProcess> Processes);

// A folder from which an app loads private WinUI DLLs. While it is open its record file is locked, so no other command
// launches from the folder or removes it.
[SupportedOSPlatform("windows")]
public sealed class PreparedRuntimeFolder : IDisposable
{
    internal const string RecordFile = "private-runtime.json";
    internal const string RuntimeFolder = "runtime";
    internal const string LaunchFolder = "launch";
    internal const int SharingViolation = unchecked((int)0x80070020);
    private const string TimeFormat = "yyyyMMdd-HHmmss";
    private const int MaxRecordBytes = 1024 * 1024;

    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        WriteIndented = true,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        RespectNullableAnnotations = true,
        RespectRequiredConstructorParameters = true,
        Converters = { new JsonStringEnumConverter(JsonNamingPolicy.CamelCase, allowIntegerValues: false) }
    };

    private readonly FileStream stream;

    private PreparedRuntimeFolder(string location, FileStream stream, PreparedRuntimeRecord record)
    {
        Location = location;
        this.stream = stream;
        Record = record;
    }

    public static string DefaultStagingDirectory => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "WinUIProfiler", "PrivateRuntime");

    public string Location { get; }
    public string RuntimeDirectory => Path.Combine(Location, RuntimeFolder);
    public string LaunchDirectory => Path.Combine(Location, LaunchFolder);
    public PreparedRuntimeRecord Record { get; private set; }

    public static PreparedRuntimeFolder OpenForLaunch(string location) => Open(location, FileAccess.ReadWrite, FileShare.Read);

    internal static PreparedRuntimeFolder OpenForRemoval(string location) => Open(location, FileAccess.Read, FileShare.None);

    internal static PreparedRuntimeFolder Create(string stagingDirectory, PreparedRuntimeRecord record)
    {
        var name = $"{DateTime.Now.ToString(TimeFormat, CultureInfo.InvariantCulture)}-" +
            Convert.ToHexStringLower(RandomNumberGenerator.GetBytes(4));
        var location = Directory.CreateDirectory(Path.Combine(stagingDirectory, name)).FullName;
        var path = Path.Combine(location, RecordFile);
        var stream = new FileStream(path, FileMode.CreateNew, FileAccess.ReadWrite, FileShare.Read);
        try
        {
            var folder = new PreparedRuntimeFolder(location, stream, record);
            folder.Save(record);
            return folder;
        }
        catch
        {
            stream.Dispose();
            File.Delete(path);
            Directory.Delete(location);
            throw;
        }
    }

    // True for a name that Create, or Profile-App.ps1, gives a folder.
    internal static bool IsFolderName(string name) => name.Length == TimeFormat.Length + 9 && name[TimeFormat.Length] == '-' &&
        DateTime.TryParseExact(name[..TimeFormat.Length], TimeFormat, CultureInfo.InvariantCulture, DateTimeStyles.None, out _) &&
        name[(TimeFormat.Length + 1)..].All(char.IsAsciiHexDigitLower);

    // Whether an entry of the runtime folder is a link that the preparation made.
    internal bool IsOwnLink(FileSystemInfo entry) => Record.Links.Any(link =>
        link.Name.Equals(entry.Name, StringComparison.OrdinalIgnoreCase) && link.IsDirectory == entry is DirectoryInfo &&
        Path.Combine(Record.RuntimeSource, link.Name).Equals(entry.LinkTarget, StringComparison.OrdinalIgnoreCase));

    // Whether an entry of the runtime folder is a private DLL as the preparation left it.
    internal bool IsOwnCopy(FileSystemInfo entry) => Record.Files.Any(file =>
        file.Name.Equals(entry.Name, StringComparison.OrdinalIgnoreCase) &&
        (!Record.Ready || PrivateRuntimePreparation.HashFile(entry.FullName) == file.Sha256));

    internal void Save(PreparedRuntimeRecord record)
    {
        var bytes = JsonSerializer.SerializeToUtf8Bytes(record, JsonOptions);
        stream.Position = 0;
        stream.Write(bytes);
        stream.SetLength(bytes.Length);
        stream.Flush();
        Record = record;
    }

    public void Dispose() => stream.Dispose();

    private static PreparedRuntimeFolder Open(string location, FileAccess access, FileShare share)
    {
        location = LocalPath.Resolve(location);
        if (!Directory.Exists(location))
        {
            throw new DirectoryNotFoundException($"The prepared folder does not exist: {location}");
        }

        var path = LocalPath.Resolve(Path.Combine(location, RecordFile));
        if (!IsFolderName(Path.GetFileName(location)) || !File.Exists(path))
        {
            throw new InvalidDataException($"This folder was not made by private-runtime prepare: {location}");
        }

        FileStream stream;
        try
        {
            stream = new FileStream(path, FileMode.Open, access, share);
        }
        catch (IOException error) when (error.HResult == SharingViolation)
        {
            throw new IOException($"Another command is using the prepared folder: {location}", error);
        }

        try
        {
            return new(location, stream, Read(stream) ??
                throw new InvalidDataException($"The record of the prepared folder is not valid: {path}"));
        }
        catch
        {
            stream.Dispose();
            throw;
        }
    }

    private static PreparedRuntimeRecord? Read(FileStream stream)
    {
        if (stream.Length > MaxRecordBytes)
        {
            return null;
        }

        try
        {
            return JsonSerializer.Deserialize<PreparedRuntimeRecord>(stream, JsonOptions) is { } record && IsValid(record)
                ? record : null;
        }
        catch (JsonException)
        {
            return null;
        }
    }

    private static bool IsValid(PreparedRuntimeRecord record) =>
        record.SchemaVersion == 1 &&
        record.Kind switch
        {
            TargetLaunchKind.Unpackaged => record.Target == record.Executable,
            TargetLaunchKind.Packaged => record.Target.Split('!') is [{ Length: > 0 }, { Length: > 0 }],
            _ => false
        } &&
        record.Executables.Contains(record.Executable) && record.Executables.All(LocalPath.IsResolved) &&
        record.Architecture is "x64" or "ARM64" &&
        LocalPath.IsResolved(record.RuntimeSource) && IsHash(record.RuntimeSha256) &&
        record.Files is [{ Name: NativeLauncher.Mux }, { Name: NativeLauncher.Muxc }] &&
        record.Files.All(file => LocalPath.IsResolved(file.Source) && IsHash(file.Sha256)) &&
        record.Links.All(link => IsPlainName(link?.Name)) &&
        record.Links.Select(link => link.Name).Concat(record.Files.Select(file => file.Name))
            .Distinct(StringComparer.OrdinalIgnoreCase).Count() == record.Links.Count + record.Files.Count &&
        record.Processes.All(process => process is { ProcessId: > 0, CreationTimeFileTime: > 0 });

    private static bool IsHash(string text) => text.Length == 64 && text.All(char.IsAsciiHexDigitUpper);

    private static bool IsPlainName(string? name) => !string.IsNullOrWhiteSpace(name) && name is not ("." or "..") &&
        name.IndexOfAny(Path.GetInvalidFileNameChars()) < 0;
}
