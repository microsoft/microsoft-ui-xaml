// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Latency;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Engine.Processing;

public enum AttributionScope { Tick, Region }

// Wait: a phase in which the runtime says the UI thread waits (for the GPU, rasterization or a job queue). Work: any other.
public enum RuntimePhaseKind { Work, Wait }

// CPU Precise time: running, ready to run but not scheduled, waiting, and time without scheduling evidence.
public sealed record ScheduledTime(double RunningMilliseconds, double ReadyMilliseconds, double WaitingMilliseconds,
    double UnknownMilliseconds);

// A runtime phase of the interval's UI thread, over all its occurrences: a Start/Stop task of a XAML or marker provider, or a
// PerfXamlEvent operation. Inclusive is the time any occurrence was open, nested repeats counted once. Exclusive is the time
// it was the innermost open phase, so the phases' exclusive times and Unphased add up to the elapsed time. Samples are the
// UI thread's CPU samples in its exclusive time, null when the CPU samples are unavailable, and SampledCpuMilliseconds the
// time they stand for. Scheduling splits its exclusive time by CPU Precise state, when that was read. Clipped counts the
// occurrences cut at the interval's start or end: they began before it or ended after it, or their start or stop wasn't
// recorded.
public sealed record RuntimePhase(string Provider, string Name, RuntimePhaseKind Kind, int Occurrences, int Clipped,
    double InclusiveMilliseconds, double ExclusiveMilliseconds, long? Samples, double? SampledCpuMilliseconds,
    ScheduledTime? Scheduling);

// The interval's time outside every runtime phase, with its samples and CPU Precise states as a phase has them.
public sealed record UnphasedTime(double Milliseconds, long? Samples, double? SampledCpuMilliseconds, ScheduledTime? Scheduling);

// The UI thread's CPU samples in the interval (CPU Usage (Sampled)). OnCpuMilliseconds is the time the samples stand for, and
// NotObservedRunningMilliseconds the rest of the elapsed time: waiting, ready to run or between samples. Both are null when
// the sampling interval isn't known. Unavailable means the samples aren't known (none recorded, unreadable or trimmed),
// not that there were none. Exclusive and Inclusive are the frames with the most samples in the interval.
public sealed record SampledCpuAttribution(LatencyAvailability Availability, string? Note, double? SampleIntervalMilliseconds,
    long? Samples, double? OnCpuMilliseconds, double? NotObservedRunningMilliseconds,
    IReadOnlyList<CpuFrameSamples> Exclusive, IReadOnlyList<CpuFrameSamples> Inclusive);

// The UI thread's waiting time by wait reason and by the thread that readied it, from CPU Precise.
public sealed record WaitCause(string? Reason, int? ReadyingProcessId, int? ReadyingThreadId, int Count, double Milliseconds);

// CPU Precise for the interval, read from the original ETL when asked for.
public sealed record SchedulingAttribution(LatencyAvailability Availability, string? Note, ScheduledTime? Time,
    IReadOnlyList<WaitCause> Waits);

// Where a slow tick's or region's elapsed time went on its UI thread: sampled CPU, runtime phases and, from the original
// ETL when asked for, scheduling with wait reasons. Start and End are milliseconds from the start of the recording;
// phase times are durations within the interval. SchedulingIntervalId is the CPU Precise interval ('latency --interval')
// when the session keeps its ETL. RuntimeWaitMilliseconds is the time in Wait phases, overlaps counted once. Notes say
// what the attribution can and can't establish; CaptureWarnings are the recording's event loss, drops and trimming.
public sealed record IntervalAttributionResult(string Path, AttributionScope Scope, long Id, int ThreadId, string? Trigger,
    double StartMilliseconds, double EndMilliseconds, double ElapsedMilliseconds, SampledCpuAttribution Cpu,
    IReadOnlyList<RuntimePhase> Phases, UnphasedTime Unphased, double RuntimeWaitMilliseconds,
    SchedulingAttribution? Scheduling, string? SchedulingIntervalId, IReadOnlyList<string> Notes,
    IReadOnlyList<string> CaptureWarnings);

public static class IntervalAttribution
{
    public const int DefaultTop = 10;

    // The XAML tasks in which the runtime says the UI thread waits. CompositorLock wraps the commit's work, not a wait.
    private static readonly HashSet<string> WaitTasks = new(StringComparer.Ordinal)
    {
        "UIThreadWaitGPUWork", "UIThreadSoftwareRasterizeWait", "UIThreadTextRasterizeWait", "BlockOnGPU",
        "ThreadedJobQueueWait", "ThreadedJobQueueShutdownWait",
    };

    // top bounds the hot frames and wait causes; every phase is returned.
    public static IntervalAttributionResult Analyze(string path, AttributionScope scope, long id, bool scheduling = false,
        int top = DefaultTop, CancellationToken cancellationToken = default)
    {
        if (!Enum.IsDefined(scope)) throw new ArgumentOutOfRangeException(nameof(scope));
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(id);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(top);
        cancellationToken.ThrowIfCancellationRequested();
        path = Path.GetFullPath(path);
        var info = SessionFile.ReadInfo(path);
        var interval = SessionFile.ReadAttributionInterval(path, scope == AttributionScope.Region, id);
        double Relative(long qpc) => (double)((decimal)qpc - interval.StartQpc) * 1000 / interval.Frequency;
        double FromZero(long qpc) => (double)((decimal)qpc - interval.ZeroQpc) * 1000 / interval.Frequency;
        var duration = Relative(interval.EndQpc);
        var timeline = Timeline.Build(SessionFile.ReadPhaseEvents(path, interval.ThreadId, interval.StartQpc, interval.EndQpc,
            cancellationToken), duration, Relative);
        cancellationToken.ThrowIfCancellationRequested();

        var (cpu, sampleQpcs) = ReadCpu(path, interval, duration, top, info.EndedUtc is not null, FromZero, cancellationToken);
        var phaseSamples = new long[timeline.Phases.Count + 1];
        foreach (var qpc in sampleQpcs)
        {
            phaseSamples[timeline.PhaseAt(Relative(qpc)) + 1]++;
        }

        var schedulingId = scope == AttributionScope.Tick
            ? string.Create(CultureInfo.InvariantCulture, $"frame:{id}")
            : string.Create(CultureInfo.InvariantCulture, $"scenario:{id}");
        var withoutEtl = info.Coverage != SessionCoverage.Trace ? "live recordings don't keep an ETL"
            : info.EtlPath is null ? "the session doesn't name its ETL"
            : info.EndedUtc is null ? "the ETL import hasn't finished" : null;
        var notes = new List<string>
        {
            string.Create(CultureInfo.InvariantCulture,
                $"Elapsed time is wall-clock time on UI thread {interval.ThreadId} from the {Scope(scope)}'s start to its end, not CPU time."),
        };
        CpuPreciseResult? precise = null;
        SchedulingAttribution? schedulingResult = null;
        if (scheduling)
        {
            (schedulingResult, precise) = ReadScheduling(info, withoutEtl, schedulingId, scope, id, interval, FromZero, top,
                cancellationToken);
        }
        else
        {
            notes.Add(withoutEtl is null
                ? $"CPU Precise can split this time into running, ready and waiting, with wait reasons and readying threads, from the original ETL ({schedulingId})."
                : $"Wait reasons and readying threads need CPU Precise from the original ETL with context-switch events; {withoutEtl}.");
        }

        var phaseScheduling = precise is { Availability: not LatencyAvailability.Unavailable }
            ? timeline.Schedule(precise.Segments) : null;
        double? Sampled(long samples) => samples * cpu.SampleIntervalMilliseconds;
        long? Samples(long samples) => cpu.Availability == LatencyAvailability.Unavailable ? null : samples;
        var phases = timeline.Phases.Select((phase, index) => new RuntimePhase(phase.Provider, phase.Name, phase.Kind,
                phase.Occurrences, phase.Clipped, Timeline.Union(phase.Spans), timeline.Exclusive[index + 1],
                Samples(phaseSamples[index + 1]), Sampled(phaseSamples[index + 1]), phaseScheduling?[index + 1]))
            .OrderByDescending(phase => phase.ExclusiveMilliseconds).ThenByDescending(phase => phase.InclusiveMilliseconds)
            .ThenBy(phase => phase.Provider, StringComparer.Ordinal).ThenBy(phase => phase.Name, StringComparer.Ordinal)
            .ToList();
        var unphased = new UnphasedTime(timeline.Exclusive[0], Samples(phaseSamples[0]), Sampled(phaseSamples[0]),
            phaseScheduling?[0]);

        if (phases.Count == 0)
        {
            notes.Add("The UI thread recorded no runtime Start/Stop events in this interval, so its time isn't attributed to runtime work.");
        }
        else
        {
            notes.Add("Phases come from the runtime's Start/Stop events on the UI thread. Exclusive time is the time a phase was " +
                "the innermost one open; the phases' exclusive times and the time outside every phase add up to the elapsed time.");
            var clipped = phases.Sum(phase => phase.Clipped);
            if (clipped > 0)
            {
                notes.Add(string.Create(CultureInfo.InvariantCulture,
                    $"{clipped} phase occurrence{(clipped == 1 ? "" : "s")} began before the interval or ended after it, or " +
                    $"had no recorded start or stop, and {(clipped == 1 ? "is" : "are")} cut at its boundaries."));
            }
        }

        if (unphased.Milliseconds > 0)
        {
            notes.Add("Time outside every phase has no runtime event to explain it, such as app code or waits the runtime doesn't mark.");
        }

        if (scope == AttributionScope.Tick)
        {
            notes.Add("A tick's events include those between the previous tick and this one, but its elapsed time doesn't; " +
                "a region of interest also covers the time from its trigger.");
        }

        return new(path, scope, id, interval.ThreadId, interval.Trigger, FromZero(interval.StartQpc), FromZero(interval.EndQpc),
            duration, cpu, phases, unphased, Timeline.Union(timeline.WaitSpans), schedulingResult,
            withoutEtl is null ? schedulingId : null, notes, RunComparison.HealthWarnings(info));
    }

    private static string Scope(AttributionScope scope) => scope == AttributionScope.Tick ? "tick" : "region";

    private static (SampledCpuAttribution Cpu, IReadOnlyList<long> Qpcs) ReadCpu(string path, AttributionInterval interval,
        double duration, int top, bool ended, Func<long, double> fromZero, CancellationToken cancellationToken)
    {
        const string NoSamples = "The session has no CPU samples. A live session samples CPU only while the profiler runs " +
            "elevated; a trace needs a CPU profile with stacks (see 'CPU sampling and symbols' in the README).";
        CpuIntervalSamples? read;
        try
        {
            read = CpuProfileReader.ReadInterval(path, interval.ThreadId, interval.StartQpc, interval.EndQpc, top,
                cancellationToken);
        }
        catch (Exception error) when (error is FileNotFoundException or InvalidDataException or SqliteException or IOException
            or UnauthorizedAccessException)
        {
            return (Unavailable($"The session's CPU samples couldn't be read: {error.Message}"), []);
        }

        if (read is null)
        {
            return (Unavailable(NoSamples), []);
        }

        var sampling = read.Sampling;
        // A recording whose sampling didn't start, or a trace without a CPU profile, still stores its sampling row, with no
        // samples and the reason. Its intervals' CPU time is unknown, not zero.
        if (sampling.Samples == 0)
        {
            return (Unavailable(string.IsNullOrWhiteSpace(sampling.Note) ? NoSamples
                : $"The session stored no CPU samples: {sampling.Note}"), []);
        }

        var samples = read.Qpcs.Count;
        var availability = LatencyAvailability.Available;
        var notes = new List<string>();
        if (read.FirstKeptQpc is { } first && first > interval.StartQpc)
        {
            if (first > interval.EndQpc)
            {
                return (Unavailable(string.Create(CultureInfo.InvariantCulture,
                    $"Trimming deleted this interval's CPU samples: the file keeps samples from {fromZero(first):F3} ms.")), []);
            }

            availability = LatencyAvailability.Partial;
            notes.Add(string.Create(CultureInfo.InvariantCulture,
                $"Trimming deleted the CPU samples before {fromZero(first):F3} ms, which may include some of this interval's."));
        }

        if (sampling.Dropped > 0)
        {
            availability = LatencyAvailability.Partial;
            notes.Add(string.Create(CultureInfo.InvariantCulture,
                $"The recording couldn't store {sampling.Dropped} CPU samples in time; some of this interval's may be missing."));
        }

        if (sampling.IntervalMs is not { } intervalMs)
        {
            availability = LatencyAvailability.Partial;
            notes.Add(ended
                ? "The recording didn't store its sampling interval, so the time the samples stand for isn't known."
                : "The sampling interval is stored when the recording ends, so the time the samples stand for isn't known yet.");
        }
        else
        {
            notes.Add(string.Create(CultureInfo.InvariantCulture,
                $"A sample is taken every {intervalMs:0.###} ms while the thread runs, so on-CPU time is an estimate, to about a " +
                $"sample at each end. Time not observed running is waiting, ready to run or between samples; samples don't say which, or why."));
        }

        if (samples == 0)
        {
            notes.Add("The UI thread wasn't observed running in this interval.");
        }

        if (sampling.CompressedStacks)
        {
            notes.Add("The trace compressed its stacks, so each sample has only its leaf frame.");
        }

        var recorded = sampling.Note?.Replace(CpuSampleIndex.TrimmedNote, "", StringComparison.Ordinal)
            .Replace(CpuProfileReader.FilteredNote, "", StringComparison.Ordinal).Trim();
        if (!string.IsNullOrEmpty(recorded))
        {
            notes.Add(recorded);
        }

        double? onCpu = samples * sampling.IntervalMs;
        return (new(availability, string.Join(" ", notes), sampling.IntervalMs, samples, onCpu,
            onCpu is { } ms ? Math.Max(0, duration - ms) : null, read.Exclusive, read.Inclusive), read.Qpcs);

        static SampledCpuAttribution Unavailable(string note) =>
            new(LatencyAvailability.Unavailable, note, null, null, null, null, [], []);
    }

    private static (SchedulingAttribution Result, CpuPreciseResult? Precise) ReadScheduling(SessionFileInfo info,
        string? withoutEtl, string schedulingId, AttributionScope scope, long id, AttributionInterval interval,
        Func<long, double> fromZero, int top, CancellationToken cancellationToken)
    {
        if (withoutEtl is not null)
        {
            return (Unavailable($"CPU Precise needs the original ETL with context-switch events; {withoutEtl}."), null);
        }

        if (!File.Exists(info.EtlPath))
        {
            return (Unavailable($"CPU Precise needs the original ETL, which was not found: {info.EtlPath}"), null);
        }

        CpuPreciseResult precise;
        try
        {
            var latency = new LatencyInterval(schedulingId,
                scope == AttributionScope.Tick ? LatencyIntervalKind.Frame : LatencyIntervalKind.Scenario,
                string.Create(CultureInfo.InvariantCulture, $"{(scope == AttributionScope.Tick ? "Tick" : "Region")} {id}"),
                interval.ThreadId, interval.StartQpc, interval.EndQpc, interval.Frequency, fromZero(interval.StartQpc),
                fromZero(interval.EndQpc), null);
            precise = CpuPreciseAnalysis.Analyze(info.EtlPath!, info.ProcessId, latency, null, cancellationToken);
        }
        catch (OperationCanceledException)
        {
            throw;
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            return (Unavailable($"CPU Precise couldn't analyze the original ETL: {error.Message}"), null);
        }

        var waits = precise.Segments.Where(segment => segment.State == LatencyState.Waiting)
            .GroupBy(segment => (segment.WaitReason, segment.ReadyingProcessId, segment.ReadyingThreadId))
            .Select(group => new WaitCause(group.Key.WaitReason, group.Key.ReadyingProcessId, group.Key.ReadyingThreadId,
                group.Count(), group.Sum(segment => segment.DurationMilliseconds)))
            .OrderByDescending(cause => cause.Milliseconds).ThenBy(cause => cause.Reason, StringComparer.Ordinal)
            .Take(top).ToList();
        return (new(precise.Availability, precise.Note, new(precise.RunningMilliseconds, precise.ReadyMilliseconds,
            precise.WaitingMilliseconds, precise.UnknownMilliseconds), waits), precise);

        static SchedulingAttribution Unavailable(string note) => new(LatencyAvailability.Unavailable, note, null, []);
    }

    // The interval's runtime phases and, for each moment of it, the innermost one open.
    private sealed class Timeline
    {
        private readonly List<(double Start, double End, int Phase)> slices = [];

        private Timeline(List<PhaseState> phases, double[] exclusive)
        {
            Phases = phases;
            Exclusive = exclusive;
        }

        internal List<PhaseState> Phases { get; }

        // Exclusive time by phase index + 1; index 0 is the time outside every phase.
        internal double[] Exclusive { get; }

        internal List<(double Start, double End)> WaitSpans { get; } = [];

        // Pairs each Stop with the latest open Start of the same phase (and, for a PerfXamlEvent, the same object). A Stop
        // without a Start began before the interval; a Start without a Stop ends after it.
        internal static Timeline Build(IReadOnlyList<PhaseEvent> events, double duration, Func<long, double> relative)
        {
            var phases = new List<PhaseState>();
            var byName = new Dictionary<(string Provider, string Name), int>();
            var open = new Dictionary<(int Phase, string? Pointer), Stack<(double Start, int Order)>>();
            var spans = new List<Span>();
            var order = 0;
            foreach (var item in events)
            {
                var perfXaml = item.Provider == nameof(XamlProvider.Xaml) && item.Name == "PerfXamlEvent";
                bool? starts = perfXaml ? item.IsStart : item.Opcode switch { 1 => true, 2 => false, _ => null };
                if (starts is not { } isStart)
                {
                    continue;
                }

                var provider = item.Provider == nameof(XamlProvider.Marker) ? item.ProviderName ?? item.Provider
                    : Enum.TryParse<XamlProvider>(item.Provider, out var known) ? XamlProviders.NameOf(known) : item.Provider;
                var name = perfXaml ? (string.IsNullOrEmpty(item.EventName) ? "PerfXamlEvent" : $"PerfXamlEvent {item.EventName}")
                    : BaseName(item.Name);
                if (!byName.TryGetValue((provider, name), out var phase))
                {
                    byName[(provider, name)] = phase = phases.Count;
                    phases.Add(new(provider, name, item.Provider == nameof(XamlProvider.Xaml) && WaitTasks.Contains(name)
                        ? RuntimePhaseKind.Wait : RuntimePhaseKind.Work));
                }

                var key = (phase, perfXaml ? item.Pointer : null);
                var time = Math.Clamp(relative(item.Qpc), 0, duration);
                if (isStart)
                {
                    if (!open.TryGetValue(key, out var stack))
                    {
                        open[key] = stack = new();
                    }

                    stack.Push((time, order++));
                }
                else if (open.TryGetValue(key, out var stack) && stack.Count > 0)
                {
                    var (start, startOrder) = stack.Pop();
                    spans.Add(new(phase, start, time, startOrder, false));
                }
                else
                {
                    // Before every Start in the interval.
                    spans.Add(new(phase, 0, time, -1, true));
                }
            }

            foreach (var ((phase, _), stack) in open)
            {
                foreach (var (start, startOrder) in stack)
                {
                    spans.Add(new(phase, start, duration, startOrder, true));
                }
            }

            foreach (var span in spans)
            {
                var state = phases[span.Phase];
                state.Occurrences++;
                state.Clipped += span.Clipped ? 1 : 0;
                state.Spans.Add((span.Start, span.End));
            }

            var timeline = new Timeline(phases, new double[phases.Count + 1]);
            timeline.Sweep(spans, duration);
            foreach (var span in spans.Where(span => phases[span.Phase].Kind == RuntimePhaseKind.Wait))
            {
                timeline.WaitSpans.Add((span.Start, span.End));
            }

            return timeline;
        }

        // The phase index open innermost at a time in the interval, or -1 outside every phase.
        internal int PhaseAt(double time)
        {
            if (slices.Count == 0)
            {
                return -1;
            }

            int low = 0, high = slices.Count - 1;
            while (low < high)
            {
                var middle = (low + high + 1) / 2;
                if (slices[middle].Start <= time) low = middle;
                else high = middle - 1;
            }

            return slices[low].Phase;
        }

        // CPU Precise time by phase index + 1, as Exclusive.
        internal ScheduledTime[] Schedule(IReadOnlyList<LatencySegment> segments)
        {
            var times = new double[Phases.Count + 1, 4];
            var slice = 0;
            foreach (var segment in segments.OrderBy(segment => segment.StartMilliseconds))
            {
                while (slice < slices.Count && slices[slice].End <= segment.StartMilliseconds) slice++;
                for (var index = slice; index < slices.Count && slices[index].Start < segment.EndMilliseconds; index++)
                {
                    var overlap = Math.Min(slices[index].End, segment.EndMilliseconds) -
                        Math.Max(slices[index].Start, segment.StartMilliseconds);
                    if (overlap > 0) times[slices[index].Phase + 1, (int)segment.State] += overlap;
                }
            }

            return [.. Enumerable.Range(0, Phases.Count + 1).Select(phase => new ScheduledTime(
                times[phase, (int)LatencyState.Running], times[phase, (int)LatencyState.Ready],
                times[phase, (int)LatencyState.Waiting], times[phase, (int)LatencyState.Unknown]))];
        }

        // The time any of the spans covers, overlaps counted once.
        internal static double Union(IEnumerable<(double Start, double End)> spans)
        {
            double total = 0, end = double.NegativeInfinity;
            foreach (var (start, stop) in spans.OrderBy(span => span.Start))
            {
                if (stop <= end) continue;
                total += stop - Math.Max(start, end);
                end = stop;
            }

            return total;
        }

        // Cuts the interval at every span's start and end, and gives each piece to the innermost span open over it: the one
        // that started last; of those that started together, the one that ends first.
        private void Sweep(List<Span> spans, double duration)
        {
            var active = new SortedSet<int>(Comparer<int>.Create((left, right) =>
            {
                var (a, b) = (spans[left], spans[right]);
                var compare = a.Start.CompareTo(b.Start);
                if (compare == 0) compare = a.Order.CompareTo(b.Order);
                if (compare == 0) compare = b.End.CompareTo(a.End);
                return compare != 0 ? compare : left.CompareTo(right);
            }));
            var byStart = Enumerable.Range(0, spans.Count).OrderBy(index => spans[index].Start).ToArray();
            var byEnd = Enumerable.Range(0, spans.Count).OrderBy(index => spans[index].End).ToArray();
            var cuts = spans.SelectMany(span => new[] { span.Start, span.End }).Append(0).Append(duration)
                .Where(time => time >= 0 && time <= duration).Distinct().Order().ToArray();
            int started = 0, ended = 0;
            for (var cut = 0; cut + 1 < cuts.Length; cut++)
            {
                var (from, to) = (cuts[cut], cuts[cut + 1]);
                for (; ended < byEnd.Length && spans[byEnd[ended]].End <= from; ended++) active.Remove(byEnd[ended]);
                for (; started < byStart.Length && spans[byStart[started]].Start <= from; started++)
                {
                    if (spans[byStart[started]].End > from) active.Add(byStart[started]);
                }

                var phase = active.Count == 0 ? -1 : spans[active.Max].Phase;
                Exclusive[phase + 1] += to - from;
                if (slices.Count > 0 && slices[^1].Phase == phase && slices[^1].End == from)
                {
                    slices[^1] = (slices[^1].Start, to, phase);
                }
                else
                {
                    slices.Add((from, to, phase));
                }
            }
        }

        private static string BaseName(string name) =>
            name.EndsWith("/Start", StringComparison.Ordinal) ? name[..^"/Start".Length]
            : name.EndsWith("/Stop", StringComparison.Ordinal) ? name[..^"/Stop".Length]
            : name;

        private sealed record Span(int Phase, double Start, double End, int Order, bool Clipped);
    }

    private sealed class PhaseState(string provider, string name, RuntimePhaseKind kind)
    {
        internal string Provider { get; } = provider;
        internal string Name { get; } = name;
        internal RuntimePhaseKind Kind { get; } = kind;
        internal int Occurrences { get; set; }
        internal int Clipped { get; set; }
        internal List<(double Start, double End)> Spans { get; } = [];
    }
}
