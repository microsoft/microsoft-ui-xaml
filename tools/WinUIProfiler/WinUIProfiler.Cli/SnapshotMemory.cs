// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Processing;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal sealed record TextureOutput(long Id, string Kind, string Handle, string? Format, int? Width, int? Height,
    decimal? BeforeBytes, decimal? AfterBytes, string? Change);

internal sealed record TexturesOutput(string? BeforeStatus, string AfterStatus, string? Note, decimal? BeforeBytes,
    decimal? AfterBytes, IReadOnlyList<TextureOutput> Rows);

internal sealed record CompositionCountOutput(string ResourceName, IReadOnlyList<long?> NativeTypes, long? Before, long? After,
    long? Delta);

internal sealed record CompositionOutput(string? BeforeStatus, string AfterStatus, string? Note,
    IReadOnlyList<CompositionCountOutput> Rows);

// The textures and composition objects of a recording's process when a snapshot of it was taken. With one snapshot, its values
// are the "after" ones, as for the snapshot's own counters.
internal sealed record SnapshotMemory(TexturesOutput Textures, CompositionOutput Composition)
{
    internal static SnapshotMemory Read(string session, TreeSnapshotDocument? before, TreeSnapshotDocument after,
        CancellationToken token)
    {
        var info = SessionFile.ReadInfo(session);
        return new(ReadTextures(session, info, before, after, token), ReadComposition(session, info, before, after, token));
    }

    private static TexturesOutput ReadTextures(string session, SessionFileInfo info, TreeSnapshotDocument? before,
        TreeSnapshotDocument after, CancellationToken token)
    {
        var captures = SessionFile.ReadTextureSnapshots(session, before is null ? [after] : [before, after], token);
        var (old, current) = (before is null ? null : captures[0], captures[^1]);
        List<string> Notes(SnapshotTextureCapture capture, TreeSnapshotDocument snapshot)
        {
            // Direct3D only tells which textures exist already when the recorder asks for it; their creation time isn't known.
            var hasOlder = !info.Attached || capture.Textures.Any(texture => texture.StartQpc is null);
            var notes = Reasons(Name(capture.Status), info, snapshot, "Direct3D 11", "Textures", hasOlder);
            var unknown = capture.Textures.Count(texture => texture.LinkedBytes is null);
            if (unknown > 0)
                notes.Add(unknown < capture.Textures.Count ? $"The size of {unknown} of {capture.Textures.Count} textures isn't known."
                    : "No texture's size is known. Sizes come from the allocation events of Microsoft-Windows-DxgKrnl.");
            return notes;
        }

        return new(old is null ? null : Name(old.Status), Name(current.Status),
            Note(old is null ? null : Notes(old, before!), Notes(current, after)), KnownBytes(old), KnownBytes(current),
            [.. new SnapshotTextureComparison(old, current).Rows.Select(row => Texture(row, old is not null))]);
    }

    private static TextureOutput Texture(SnapshotTextureDifference row, bool compared)
    {
        var texture = row.After ?? row.Before!;
        using var descriptor = JsonDocument.Parse(texture.Descriptor);
        int? Field(string name) => descriptor.RootElement.TryGetProperty(name, out var value) && value.TryGetInt32(out var number)
            ? number : null;
        return new(texture.Id, texture.Kind, texture.Handle, Field("Format") is { } format ? DxgiFormats.Name(format) : null,
            Field("Width"), Field("Height"), row.Before?.LinkedBytes, row.After?.LinkedBytes,
            compared ? Name(row.Change) : null);
    }

    // Textures without any known size don't take 0 bytes.
    private static decimal? KnownBytes(SnapshotTextureCapture? capture) =>
        capture?.Textures is { Count: > 0 } textures && textures.All(texture => texture.LinkedBytes is null)
            ? null : capture?.KnownLinkedBytes;

    private static CompositionOutput ReadComposition(string session, SessionFileInfo info, TreeSnapshotDocument? before,
        TreeSnapshotDocument after, CancellationToken token)
    {
        var old = before is null ? null : SessionFile.ReadCompositionSnapshot(session, before, token);
        var current = SessionFile.ReadCompositionSnapshot(session, after, token);
        List<string> Notes(SnapshotCompositionCapture capture, TreeSnapshotDocument snapshot) =>
            Reasons(Name(capture.Status), info, snapshot, "DirectComposition", "Composition objects", !info.Attached);
        return new(old is null ? null : Name(old.Status), Name(current.Status),
            Note(old is null ? null : Notes(old, before!), Notes(current, after)),
            [.. new SnapshotCompositionComparison(old, current).Rows.Select(row => new CompositionCountOutput(
                row.Name ?? (row.NativeTypes[0] is { } type ? $"Native resource type {type}" : "Native resource type not observed"),
                row.NativeTypes, row.Before, row.After, row.Delta))]);
    }

    private static string Name<T>(T value) where T : struct, Enum => JsonNamingPolicy.CamelCase.ConvertName(value.ToString());

    // Why a snapshot's values aren't available, or what can be missing in them. hasOlder is whether they include the objects
    // that were created before the recording started.
    private static List<string> Reasons(string status, SessionFileInfo info, TreeSnapshotDocument snapshot, string provider,
        string objects, bool hasOlder)
    {
        List<string> reasons = [];
        switch (status)
        {
            case "available":
                if (!hasOlder) reasons.Add($"{objects} created before the recording started aren't included.");
                if (info.CompleteFromSeq is not null) reasons.Add("The recording's oldest events were removed to limit its size.");
                if (info.LostByEtw > 0 || info.DroppedByProfiler > 0)
                    reasons.Add($"The recording lost {(info.LostByEtw ?? 0) + (info.DroppedByProfiler ?? 0)} events.");
                if (info.EndedUtc is null) reasons.Add("The recording is still running or was cut off. Its latest events can be missing.");
                break;
            case "notRecorded":
                reasons.Add("An older profiler wrote the session file, without this data.");
                break;
            case "noEvents":
                reasons.Add($"The recording has no {provider} events of the process up to the snapshot.");
                break;
            case "differentProcess":
                reasons.Add(info is { Source: "Trace", ProcessCreatedUtc: null } && info.ProcessId == snapshot.ProcessId
                    ? "The session doesn't say when its process was created. If it's the snapshot's, record the trace with " +
                        $"--creation-time {snapshot.CreationTimeFileTime}."
                    : "The session is of another process than the snapshot.");
                break;
            case "differentClock":
                reasons.Add("The recording's times aren't known to be on the snapshot's clock.");
                break;
            case "outsideRecording":
                reasons.Add(Outside(info, snapshot));
                break;
            case "historyTrimmed":
                reasons.Add("The recording's events up to the snapshot were removed to limit its size.");
                break;
        }
        return reasons;
    }

    private static string Outside(SessionFileInfo info, TreeSnapshotDocument snapshot)
    {
        if (info.StartQpc is not { } start) return "The recording has no events of the process.";
        var at = (snapshot.EndQpc - start) * 1000.0 / info.QpcFrequency;
        return at < (info.TraceStartMilliseconds ?? 0) ? "The snapshot was taken before the recording started."
            : info.TraceEndMilliseconds is { } end ? string.Create(CultureInfo.InvariantCulture,
                $"The snapshot was taken at {at:F1} ms, after the recording ended at {end:F1} ms.")
            : "The session doesn't have the whole trace, so the events up to the snapshot aren't known.";
    }

    private static string? Note(IReadOnlyList<string>? before, IReadOnlyList<string> after)
    {
        var current = string.Join(' ', after);
        var old = before is null ? current : string.Join(' ', before);
        var note = old == current ? current : string.Join(' ', new[] { old.Length == 0 ? "" : "Before: " + old,
            current.Length == 0 ? "" : "After: " + current }.Where(text => text.Length > 0));
        return note.Length == 0 ? null : note;
    }

    internal void Write(TextWriter output, CancellationToken token)
    {
        var compared = Textures.BeforeStatus is not null;
        string Status(string? before, string after) => compared ? $"before={before}, after={after}" : after;
        string Values(string before, string after, decimal? delta) =>
            compared ? $"{before} -> {after} (delta {Number(delta)})" : after;

        output.WriteLine($"Textures: {Status(Textures.BeforeStatus, Textures.AfterStatus)}");
        if (Textures.Note is { } textureNote) output.WriteLine(textureNote);
        output.WriteLine("Known texture bytes: " + Values(Number(Textures.BeforeBytes), Number(Textures.AfterBytes),
            Textures.AfterBytes - Textures.BeforeBytes));
        foreach (var row in Textures.Rows)
        {
            token.ThrowIfCancellationRequested();
            var size = row.Height is null ? Number(row.Width) : $"{Number(row.Width)}x{row.Height}";
            var bytes = !compared ? Number(row.AfterBytes)
                : $"{(row.Change == "added" ? "none" : Number(row.BeforeBytes))} -> " +
                    $"{(row.Change == "removed" ? "none" : Number(row.AfterBytes))} ({row.Change})";
            output.WriteLine($"{row.Kind} {row.Handle} {row.Format ?? "unavailable"} {size}: {bytes}");
        }
        output.WriteLine($"Composition objects: {Status(Composition.BeforeStatus, Composition.AfterStatus)}");
        if (Composition.Note is { } compositionNote) output.WriteLine(compositionNote);
        foreach (var row in Composition.Rows)
        {
            token.ThrowIfCancellationRequested();
            output.WriteLine($"{row.ResourceName}: {Values(Number(row.Before), Number(row.After), row.Delta)}");
        }
    }

    private static string Number(decimal? value) => value?.ToString(CultureInfo.InvariantCulture) ?? "unavailable";
}
