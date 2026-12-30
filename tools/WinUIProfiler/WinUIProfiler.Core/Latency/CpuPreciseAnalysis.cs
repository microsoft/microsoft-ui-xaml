// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Windows.EventTracing;
using Microsoft.Windows.EventTracing.Cpu;
using Microsoft.Windows.EventTracing.Processes;
using Microsoft.Windows.EventTracing.Symbols;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Symbols;

namespace WinUIProfiler.Engine.Latency;

internal static class CpuPreciseAnalysis
{
    internal static CpuPreciseResult Analyze(string etlPath, int processId, LatencyInterval interval,
        string? symbolPath, CancellationToken token)
    {
        using var trace = TraceProcessor.Create(etlPath, new TraceProcessorSettings { AllowLostEvents = true });
        var metadata = trace.UseMetadata();
        if (metadata.ClockType != TraceClockType.PerformanceCounter ||
            metadata.PerformanceCounterFrequency.Hertz != interval.QpcFrequency)
            throw new InvalidDataException("The original ETL's clock does not match the imported interval.");
        var scheduling = trace.UseCpuSchedulingData();
        var processes = trace.UseProcesses();
        var managed = new ManagedCode(processId) { TicksPerSecond = interval.QpcFrequency };
        trace.Use(ManagedCode.Providers, context =>
        {
            var data = context.Event;
            if (data.ProcessId == processId)
                managed.Read(data.ProviderId, data.Id, data.Data, data.Timestamp.Value.RawValue);
        });
        if (token.CanBeCanceled)
        {
            var events = 0;
            trace.Use(_ =>
            {
                if ((++events & 0x3fff) == 0) token.ThrowIfCancellationRequested();
            });
        }
        token.ThrowIfCancellationRequested();
        trace.Process();
        token.ThrowIfCancellationRequested();
        var names = new StackNames(managed, processes.Result.Processes.Where(process => process.Id == processId)
            .SelectMany(process => process.Images).Select(image => image.Path).Where(path => !string.IsNullOrEmpty(path)));
        var stacks = new StackReader(names, processId);

        var origin = interval.StartQpc!.Value;
        var duration = interval.DurationMilliseconds!.Value;
        var segments = new List<LatencySegment>();
        var waits = new HashSet<ICpuWait>(ReferenceEqualityComparer.Instance);
        var ready = new HashSet<ICpuReadyInterval>(ReferenceEqualityComparer.Instance);
        foreach (var activity in scheduling.Result.ThreadActivity)
        {
            token.ThrowIfCancellationRequested();
            if (activity.Thread?.Id != interval.ThreadId || activity.Process?.Id != processId) continue;
            Add(LatencyState.Running, activity.StartTime, activity.StopTime, switchIn: activity.SwitchIn?.Stack);
            var precise = activity.AsCpuThreadActivity2();
            if (precise.Wait is { StartTime: { } waitStart } wait && waits.Add(wait))
                Add(LatencyState.Waiting, waitStart, wait.StopTime, wait.WaitReason?.ToString(),
                    wait.ReadyThreadEvent, activity.SwitchIn?.Stack);
            if (precise.ReadyInterval is { StartTime: { } readyStart } readyInterval && ready.Add(readyInterval))
                Add(LatencyState.Ready, readyStart, readyInterval.StopTime, readying: readyInterval.ReadyThreadEvent,
                    switchIn: activity.SwitchIn?.Stack);
        }
        var result = Summarize(duration, segments, metadata.LostEventCount, metadata.LostBufferCount,
            scheduling.Result.ReadyThreadEvents.Count > 0 &&
                !segments.Any(item => item.State == LatencyState.Waiting && item.ReadyingThreadId is null));
        return symbolPath is null || NameNative(names, symbolPath, metadata.StartTime.UtcDateTime, token) ? result : result with
        {
            Note = (result.Note is null ? "" : result.Note + " ") +
                "Some stack functions could not be named from the explicit symbol path; image/RVA frames are preserved."
        };

        void Add(LatencyState state, TraceTimestamp begin, TraceTimestamp end, string? reason = null,
            IReadyThreadEvent2? readying = null, IStackSnapshot? switchIn = null)
        {
            if (!begin.HasValue || !end.HasValue || begin.IsPartial || end.IsPartial) return;
            var from = Math.Max(0, Relative(begin));
            var to = Math.Min(duration, Relative(end));
            if (to <= from) return;
            var (process, byInterrupt) = Readying(readying);
            segments.Add(new(state, from, to, reason, readying?.ReadyingProcess?.Id, readying?.ReadyingThreadId,
                stacks.Read(switchIn, state == LatencyState.Running ? begin : end),
                stacks.Read(readying?.Stack, readying is { Timestamp: { HasValue: true, IsPartial: false } time } ? time : end),
                process, byInterrupt));
        }

        double Relative(TraceTimestamp timestamp) =>
            (double)((decimal)timestamp.Value.RawValue - origin) * 1000 / interval.QpcFrequency;
    }

    // The name of the process that readied the thread, and whether a timer or device did. Those run in a deferred procedure
    // call, or on the idle thread, and the process and thread are then only what the CPU happened to run.
    internal static (string? Process, bool? ByInterrupt) Readying(IReadyThreadEvent2? readying) =>
        readying is null ? (null, null)
            : readying.IsExecutingDeferredProcedureCall || readying.ReadyingThreadId == 0 || readying.ReadyingProcess?.Id == 0 ? (null, true)
            : (readying.ReadyingProcess?.ImageName is { Length: > 0 } name ? name : null, null);

    // Gives StackNames the stacks of TraceProcessor. A wait, the time ready after it and the running then have the same
    // switch-in stack.
    private sealed class StackReader(StackNames names, int processId)
    {
        private readonly Dictionary<IImage, SampledModule?> modules = new(ReferenceEqualityComparer.Instance);
        private readonly Dictionary<IStackSnapshot, string[]> stacks = new(ReferenceEqualityComparer.Instance);

        internal IReadOnlyList<string>? Read(IStackSnapshot? stack, TraceTimestamp time)
        {
            if (stack is null) return null;
            if (!stacks.TryGetValue(stack, out var functions))
            {
                var frames = stack.Frames.Select(frame => new TraceFrame(unchecked((ulong)frame.Address.Value),
                    Module(frame.Image), frame.Symbol?.FunctionName)).ToArray();
                functions = names.Read(frames, stack.ProcessId == processId, time.Value.RawValue);
                stacks.Add(stack, functions);
            }
            return functions;
        }

        // Null for the image without a path that TraceProcessor makes up for a C# method compiled while the process ran.
        private SampledModule? Module(IImage? image)
        {
            if (image is null || string.IsNullOrEmpty(image.Path)) return null;
            if (!modules.TryGetValue(image, out var module))
            {
                module = new(image.ProcessId, image.Path, unchecked((ulong)image.AddressRange.BaseAddress.Value),
                    (int)image.Size.Bytes, unchecked((int)(uint)image.Timestamp))
                {
                    LoadQpc = image.LoadTime is { HasValue: true, IsPartial: false } load ? load.Value.RawValue : long.MinValue,
                    UnloadQpc = image.UnloadTime is { HasValue: true, IsPartial: false } unload ? unload.Value.RawValue : long.MaxValue,
                    PdbName = image.Pdb?.Path,
                    PdbGuid = image.Pdb?.Id ?? Guid.Empty,
                    PdbAge = image.Pdb?.Age ?? 0,
                };
                modules.Add(image, module);
            }
            return module;
        }
    }

    // The public tracing API's LoadSymbolsAsync has no cancellation contract. Reuse the profiler's
    // cancellable resolver for only the switch-in/readying frames selected by this analysis.
    private static bool NameNative(StackNames names, string symbolPath, DateTime recordingStartUtc, CancellationToken token)
    {
        if (!names.HasNative) return true;
        SessionSymbolizer.Gate.Wait(token);
        try
        {
            using var resolver = new SymbolResolver(symbolPath,
                warning => System.Diagnostics.Trace.TraceWarning(warning), cancellationToken: token);
            return names.NameNative(module => resolver.Open(module.PdbName is { Length: > 0 } pdb && module.PdbGuid != Guid.Empty
                ? new PdbIdentity(Path.GetFileName(pdb), module.PdbGuid, module.PdbAge)
                : ReadImageIdentity(module.FilePath, (uint)module.TimeDateStamp, module.ImageSize, recordingStartUtc), token), token);
        }
        finally { SessionSymbolizer.Gate.Release(); }
    }

    // From the image's file, when that's still what was loaded: with the same timestamp and size. The trace has a zero timestamp
    // for a DLL loaded before the recording started, and then the file must be older than the recording.
    internal static PdbIdentity? ReadImageIdentity(string path, long timestamp, long imageSize, DateTime recordingStartUtc) =>
        timestamp is >= 0 and <= uint.MaxValue && imageSize is > 0 and <= int.MaxValue
            ? PeIdentity.Read(path, unchecked((int)(uint)timestamp), (int)imageSize, recordingStartUtc)
            : null;

    internal static CpuPreciseResult Summarize(double duration, IEnumerable<LatencySegment> observations,
        long lostEvents = 0, long lostBuffers = 0, bool hasReadyEvents = true)
    {
        if (!double.IsFinite(duration) || duration <= 0)
            throw new ArgumentOutOfRangeException(nameof(duration), "An interval must have a finite positive duration.");
        var segments = new List<LatencySegment>();
        var clipped = new List<LatencySegment>();
        var boundaries = new List<(double Time, int Index, bool Start)>();
        foreach (var observation in observations)
        {
            if (observation.State == LatencyState.Unknown || !double.IsFinite(observation.StartMilliseconds) ||
                !double.IsFinite(observation.EndMilliseconds) || observation.EndMilliseconds <= observation.StartMilliseconds)
                throw new InvalidDataException("The scheduling data contains an invalid interval.");
            var begin = Math.Max(0, observation.StartMilliseconds);
            var end = Math.Min(duration, observation.EndMilliseconds);
            if (end <= begin) continue;
            boundaries.Add((begin, clipped.Count, true));
            boundaries.Add((end, clipped.Count, false));
            clipped.Add(observation);
        }
        var cursor = 0.0;
        var active = new HashSet<int>();
        var overlaps = false;
        foreach (var boundary in boundaries.GroupBy(item => item.Time).OrderBy(group => group.Key))
        {
            if (boundary.Key > cursor)
            {
                var observation = active.Count == 1 ? clipped[active.First()] : new(LatencyState.Unknown, cursor, boundary.Key);
                segments.Add(observation with { StartMilliseconds = cursor, EndMilliseconds = boundary.Key });
                overlaps |= active.Count > 1;
            }
            foreach (var item in boundary)
            {
                if (item.Start) active.Add(item.Index);
                else active.Remove(item.Index);
            }
            cursor = boundary.Key;
        }
        if (cursor < duration) segments.Add(new(LatencyState.Unknown, cursor, duration));
        double Sum(LatencyState state) => segments.Where(item => item.State == state).Sum(item => item.DurationMilliseconds);
        var unknown = Sum(LatencyState.Unknown);
        var availability = unknown >= duration ? LatencyAvailability.Unavailable
            : unknown > 0 || lostEvents > 0 || lostBuffers > 0 || !hasReadyEvents
                ? LatencyAvailability.Partial : LatencyAvailability.Available;
        var notes = new List<string>();
        if (availability == LatencyAvailability.Unavailable)
            notes.Add("The ETL has no scheduling data for this thread and interval. It needs context-switch events and process/thread identity, and can't show a wait that lasts until the recording ends.");
        else if (unknown > 0)
            notes.Add("Some of the interval has no attributable scheduling data. Unknown time is not treated as waiting.");
        if (overlaps)
            notes.Add("Overlapping native scheduling observations are reported as Unknown rather than attributed to either state.");
        if (!hasReadyEvents) notes.Add("Ready-thread evidence is missing for this interval; off-CPU attribution may be incomplete.");
        if (lostEvents > 0 || lostBuffers > 0)
            notes.Add($"The ETL lost {lostEvents} events and {lostBuffers} buffers; scheduling attribution may be incomplete.");
        return new(availability, notes.Count == 0 ? null : string.Join(" ", notes),
            Sum(LatencyState.Running), Sum(LatencyState.Ready), Sum(LatencyState.Waiting), unknown,
            lostEvents, lostBuffers, segments);
    }
}
