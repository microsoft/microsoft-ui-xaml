// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Latency;

public enum LatencyIntervalKind { Frame, Scenario, Range }
public enum LatencyState { Running, Ready, Waiting, Unknown }
public enum LatencyAvailability { Available, Partial, Unavailable }

public sealed record LatencyInterval(string Id, LatencyIntervalKind Kind, string Name, int ThreadId,
    long? StartQpc, long? EndQpc, long QpcFrequency, double? StartMilliseconds, double? EndMilliseconds,
    string? UnavailableReason)
{
    public double? DurationMilliseconds => StartQpc is { } start && EndQpc is { } end && QpcFrequency > 0
        ? (double)((decimal)end - start) * 1000 / QpcFrequency : null;
    public bool CanAnalyze => UnavailableReason is null && ThreadId > 0 && QpcFrequency > 0 &&
        StartQpc is { } start && EndQpc is { } end && end > start;
}

public sealed record LatencyCatalog(string SessionPath, string? EtlPath, int ProcessId, string? ProcessName,
    IReadOnlyList<LatencyInterval> Intervals, string? UnavailableReason);

// Times are relative to the selected interval, not the SQLite recording's time zero. ReadyingByInterrupt is true when a timer
// or device ended the wait: the readying process and thread are then only what the CPU happened to run, so the process has no
// name here. It's null when a thread ended it, or when that isn't known.
public sealed record LatencySegment(LatencyState State, double StartMilliseconds, double EndMilliseconds,
    string? WaitReason = null, int? ReadyingProcessId = null, int? ReadyingThreadId = null,
    IReadOnlyList<string>? SwitchInStack = null, IReadOnlyList<string>? ReadyingStack = null,
    string? ReadyingProcessName = null, bool? ReadyingByInterrupt = null)
{
    public double DurationMilliseconds => EndMilliseconds - StartMilliseconds;
}

public sealed record CpuPreciseResult(LatencyAvailability Availability, string? Note,
    double RunningMilliseconds, double ReadyMilliseconds, double WaitingMilliseconds, double UnknownMilliseconds,
    long LostEvents, long LostBuffers, IReadOnlyList<LatencySegment> Segments);

// CPA nodes preserve the engine's hierarchy. Inclusive parent durations must not be added to their children's.
public sealed record CriticalPathNode(string Kind, string Description, int? ProcessId, int? ThreadId,
    double StartMilliseconds, double EndMilliseconds, IReadOnlyList<string> Stack,
    IReadOnlyList<CriticalPathNode> Children);

public sealed record CriticalPathResult(LatencyAvailability Availability, string? Note,
    IReadOnlyList<CriticalPathNode> Nodes);

public sealed record LatencyResult(LatencyInterval Interval, int ProcessId, string EtlPath,
    CpuPreciseResult CpuPrecise, CriticalPathResult CriticalPath);

public interface ICriticalPathBackend
{
    CriticalPathResult Analyze(string etlPath, int processId, LatencyInterval interval,
        string? symbolPath, CancellationToken cancellationToken);
}
