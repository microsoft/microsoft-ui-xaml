// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Storage;

// Keys are local to this recording and its recorded process, not global object or pointer identities.
public sealed record AnimationProcessIdentity(string RecordingPath, int ProcessId, long? CreationTimeFileTime);
public sealed record AnimationTimelineIdentity(AnimationProcessIdentity Process, ulong TimelineId);
public sealed record AnimationRunIdentity(AnimationTimelineIdentity Timeline, AnimationTimelineIdentity RootTimeline,
    ulong RunGeneration, ulong TimelineRunGeneration);

// One observation, not a reconstructed lifetime. Missing endpoint labels are empty; other missing fields stay null.
public sealed record AnimationActivity
{
    public required AnimationTimelineIdentity Timeline { get; init; }
    public required long Sequence { get; init; }
    public required double Milliseconds { get; init; }
    public required int ThreadId { get; init; }
    public required string Operation { get; init; }
    public ulong? ParentTimelineId { get; init; }
    public ulong? RootTimelineId { get; init; }
    public ulong? RunGeneration { get; init; }
    public ulong? TimelineRunGeneration { get; init; }
    public ulong? HandoffId { get; init; }
    public ulong? StartedRootTimelineId { get; init; }
    public ulong? StartedRunGeneration { get; init; }
    public ulong? StartedTimelineRunGeneration { get; init; }
    public bool? IsHandoffActive { get; init; }
    public bool? IsStartKnown { get; init; }
    public ulong? ServiceId { get; init; }
    public ulong? BaseTimelineId { get; init; }
    public int? Result { get; init; }
    public uint? OmittedEvents { get; init; }
    public ulong? ObjectAddress { get; init; }
    public string? Name { get; init; }
    public string? TargetName { get; init; }
    public string SourceName { get; init; } = "";
    public string DestinationName { get; init; } = "";
    public string? PropertyPath { get; init; }
    public string? SourceUri { get; init; }
    public ulong? SourceLocation { get; init; }
    public uint? TimelineType { get; init; }
    public uint? Flags { get; init; }
    public string? AnimationKind { get; init; }
    public ulong? RequestedDelay { get; init; }

    public AnimationTimelineIdentity? ParentTimeline => Identify(ParentTimelineId);
    public AnimationTimelineIdentity? RootTimeline => Identify(RootTimelineId);
    public AnimationTimelineIdentity? BaseTimeline => Identify(BaseTimelineId);

    public AnimationRunIdentity? CurrentAttempt =>
        Run(RootTimelineId, RunGeneration, TimelineRunGeneration);

    // Never use current generations or another observation to fill a missing successful start.
    // An inactive/released handoff may still report its historical successful start.
    public AnimationRunIdentity? SuccessfulStart => IsStartKnown == true
        ? Run(StartedRootTimelineId, StartedRunGeneration, StartedTimelineRunGeneration)
        : null;

    private AnimationTimelineIdentity? Identify(ulong? id) =>
        id is > 0 ? new(Timeline.Process, id.Value) : null;

    private AnimationRunIdentity? Run(ulong? root, ulong? generation, ulong? localGeneration) =>
        Identify(root) is { } rootIdentity && generation is > 0 && localGeneration is > 0
            ? new(Timeline, rootIdentity, generation.Value, localGeneration.Value)
            : null;

    internal static AnimationActivity? FromEvent(ProfilerEvent value, long sequence, AnimationProcessIdentity process)
    {
        if (value.Provider != XamlProvider.XamlProfiler || !value.TraceLogging ||
            !string.Equals(value.Name, "AnimationActivity", StringComparison.OrdinalIgnoreCase))
        {
            return null;
        }

        var fields = new Dictionary<string, object?>(StringComparer.Ordinal);
        foreach (var field in value.Fields) fields[field.Name] = field.Value;
        object? Field(string name) => fields.GetValueOrDefault(name);
        ulong? Id(string name) => Unsigned(Field(name));
        uint? UInt(string name) => Id(name) is { } number && number <= uint.MaxValue ? (uint)number : null;
        string? Text(string name) => Field(name) as string;
        bool? Boolean(string name) => Field(name) is bool boolean ? boolean : Id(name) switch
        {
            0 => false,
            1 => true,
            _ => null
        };

        if (Id("TimelineId") is not > 0 || Text("Operation") is not { Length: > 0 } operation) return null;

        return new()
        {
            Timeline = new(process, Id("TimelineId")!.Value),
            Sequence = sequence,
            Milliseconds = value.RelativeMilliseconds,
            ThreadId = value.ThreadId,
            Operation = operation,
            ParentTimelineId = Id("ParentTimelineId"),
            RootTimelineId = Id("RootTimelineId"),
            RunGeneration = Id("RunGeneration"),
            TimelineRunGeneration = Id("TimelineRunGeneration"),
            HandoffId = Id("HandoffId"),
            StartedRootTimelineId = Id("StartedRootTimelineId"),
            StartedRunGeneration = Id("StartedRunGeneration"),
            StartedTimelineRunGeneration = Id("StartedTimelineRunGeneration"),
            IsHandoffActive = Boolean("IsHandoffActive"),
            IsStartKnown = Boolean("IsStartKnown"),
            ServiceId = Id("ServiceId"),
            BaseTimelineId = Id("BaseTimelineId"),
            Result = HResult(Field("Result")),
            OmittedEvents = UInt("OmittedEvents"),
            ObjectAddress = Id("ObjectAddress"),
            Name = Text("Name"),
            TargetName = Text("TargetName"),
            SourceName = Text("SourceName") ?? "",
            DestinationName = Text("DestinationName") ?? "",
            PropertyPath = Text("PropertyPath"),
            SourceUri = Text("SourceUri"),
            SourceLocation = Id("SourceLocation"),
            TimelineType = UInt("TimelineType"),
            Flags = UInt("Flags"),
            AnimationKind = Text("AnimationKind"),
            RequestedDelay = Id("RequestedDelay")
        };
    }

    private static ulong? Unsigned(object? value) => value switch
    {
        ulong number => number,
        long number when number >= 0 => (ulong)number,
        uint number => number,
        int number when number >= 0 => (ulong)number,
        ushort number => number,
        short number when number >= 0 => (ulong)number,
        byte number => number,
        sbyte number when number >= 0 => (ulong)number,
        _ => null
    };

    private static int? HResult(object? value) => value switch
    {
        int number => number,
        short number => number,
        sbyte number => number,
        long number when number is >= int.MinValue and <= int.MaxValue => (int)number,
        _ => Unsigned(value) is { } number && number <= uint.MaxValue ? unchecked((int)(uint)number) : null
    };
}

public static partial class SessionFile
{
    public static IReadOnlyList<AnimationActivity> ReadAnimationActivities(string path,
        CancellationToken cancellationToken = default)
    {
        using var snapshot = OpenSnapshot(path);
        var observations = new List<AnimationActivity>();
        snapshot.ReadAnimationActivities(null, observations.Add, cancellationToken);
        return observations;
    }

    public sealed partial class Snapshot
    {
        // Same cursor/retention contract as ReadEvents. All identities and fields come from this snapshot.
        public long? ReadAnimationActivities(long? afterSeq, Action<AnimationActivity> sink,
            CancellationToken cancellationToken = default)
        {
            ArgumentNullException.ThrowIfNull(sink);
            long? created = null;
            if (HasColumn(connection, transaction, "SessionInfo", "ProcessCreatedUtc"))
            {
                using var command = Command(connection, transaction, "SELECT ProcessCreatedUtc FROM SessionInfo");
                var value = command.ExecuteScalar();
                if (value is string text)
                {
                    created = DateTime.Parse(text, CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind).ToFileTimeUtc();
                }
                SessionQueries.Report(command, value is null ? 0 : 1);
            }

            return ReadEventsWithSequence([(XamlProviders.IdOf(XamlProvider.XamlProfiler), "AnimationActivity")],
                afterSeq, (value, sequence) =>
                {
                    // Launcher rows, if any, must not inherit the target's creation identity.
                    var process = new AnimationProcessIdentity(recordingPath, value.ProcessId,
                        value.ProcessId == Info.ProcessId ? created : null);
                    if (AnimationActivity.FromEvent(value, sequence, process) is { } observation) sink(observation);
                }, cancellationToken);
        }
    }
}
