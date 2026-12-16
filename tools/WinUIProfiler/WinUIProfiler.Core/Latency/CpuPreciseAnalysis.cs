// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Windows.EventTracing;
using Microsoft.Windows.EventTracing.Cpu;
using Microsoft.Windows.EventTracing.Processes;
using Microsoft.Windows.EventTracing.Symbols;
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
        if (symbolPath is not null) trace.UseSymbols();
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
        using var names = new StackNames(symbolPath, token);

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
        return names.Incomplete ? result with
        {
            Note = (result.Note is null ? "" : result.Note + " ") +
                "Some stack functions could not be named from the explicit symbol path; image/RVA frames are preserved."
        } : result;

        void Add(LatencyState state, TraceTimestamp begin, TraceTimestamp end, string? reason = null,
            IReadyThreadEvent2? readying = null, IStackSnapshot? switchIn = null)
        {
            if (!begin.HasValue || !end.HasValue || begin.IsPartial || end.IsPartial) return;
            var from = Math.Max(0, Relative(begin));
            var to = Math.Min(duration, Relative(end));
            if (to <= from) return;
            segments.Add(new(state, from, to, reason, readying?.ReadyingProcess?.Id,
                readying?.ReadyingThreadId, names.Read(switchIn), names.Read(readying?.Stack)));
        }

        double Relative(TraceTimestamp timestamp) =>
            (double)((decimal)timestamp.Value.RawValue - origin) * 1000 / interval.QpcFrequency;
    }

    // The public tracing API's LoadSymbolsAsync has no cancellation contract. Reuse the profiler's
    // cancellable resolver for only the switch-in/readying frames selected by this analysis.
    private sealed class StackNames(string? symbolPath, CancellationToken token) : IDisposable
    {
        private readonly Dictionary<IImage, ModuleSymbols> modules = new(ReferenceEqualityComparer.Instance);
        private SymbolResolver? resolver;
        private bool ownsGate;
        internal bool Incomplete { get; private set; }

        internal IReadOnlyList<string>? Read(IStackSnapshot? stack)
        {
            if (stack is null) return null;
            var frames = new List<string>(stack.Frames.Count);
            foreach (var frame in stack.Frames)
            {
                token.ThrowIfCancellationRequested();
                var image = frame.Image;
                var name = frame.Symbol?.FunctionName;
                if (name is null && symbolPath is not null && image is not null)
                {
                    if (!modules.TryGetValue(image, out var symbols))
                    {
                        if (resolver is null)
                        {
                            SessionSymbolizer.Gate.Wait(token);
                            ownsGate = true;
                            resolver = new SymbolResolver(symbolPath,
                                warning => System.Diagnostics.Trace.TraceWarning(warning), cancellationToken: token);
                        }
                        var identity = image.Pdb is { Path: { Length: > 0 } pdbPath, Id: var id, Age: var age } && id != Guid.Empty
                            ? new PdbIdentity(Path.GetFileName(pdbPath), id, age)
                            : ReadImageIdentity(image.Path, image.Timestamp, image.Size.Bytes);
                        symbols = resolver.Open(identity, token);
                        modules.Add(image, symbols);
                    }

                    var rva = frame.RelativeVirtualAddress.Value;
                    name = rva is >= 0 and <= uint.MaxValue ? symbols.FindName?.Invoke((uint)rva) : null;
                }
                Incomplete |= symbolPath is not null && name is null;
                frames.Add(name is not null ? $"{image?.FileName ?? "unknown"}!{name}"
                    : $"{image?.FileName ?? "unknown"}!{frame.RelativeVirtualAddress}");
            }
            return frames;
        }

        public void Dispose()
        {
            try { resolver?.Dispose(); }
            finally { if (ownsGate) SessionSymbolizer.Gate.Release(); }
        }
    }

    internal static PdbIdentity? ReadImageIdentity(string path, long timestamp, long imageSize) =>
        timestamp is > 0 and <= uint.MaxValue && imageSize is > 0 and <= int.MaxValue
            ? PeIdentity.Read(path, unchecked((int)(uint)timestamp), (int)imageSize)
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
            notes.Add("No scheduling coverage was found for this UI thread and interval. The ETL needs context-switch events and process/thread identity.");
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
