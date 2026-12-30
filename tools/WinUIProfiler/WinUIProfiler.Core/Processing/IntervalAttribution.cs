// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;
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
// PerfXamlEvent operation. Occurrences are those open during the interval with a recorded start and stop, including those
// that began before it or ended after it, which Clipped counts and which are cut at its boundaries. Unpaired counts the
// occurrences in the interval whose start or stop wasn't recorded (lost, trimmed or outside the recording): their time isn't
// known, so it isn't attributed to the phase. Inclusive is the time any occurrence was open, nested repeats counted once.
// Exclusive is the time it was the innermost open phase, so the phases' exclusive times and Unphased add up to the elapsed
// time. Samples are the UI thread's CPU samples in its exclusive time, null when the CPU samples are unavailable, and
// SampledCpuMilliseconds the time they stand for. Scheduling splits its exclusive time by CPU Precise state, when read.
public sealed record RuntimePhase(string Provider, string Name, RuntimePhaseKind Kind, int Occurrences, int Clipped, int Unpaired,
    double InclusiveMilliseconds, double ExclusiveMilliseconds, long? Samples, double? SampledCpuMilliseconds,
    ScheduledTime? Scheduling);

// The interval's time outside every runtime phase, with its samples and CPU Precise states as a phase has them.
public sealed record UnphasedTime(double Milliseconds, long? Samples, double? SampledCpuMilliseconds, ScheduledTime? Scheduling);

// The UI thread's CPU samples in the interval (CPU Usage (Sampled)). OnCpuMilliseconds is the time the samples stand for, and
// NotObservedRunningMilliseconds the rest of the elapsed time: waiting, ready to run or between samples. Both are null when
// the sampling interval isn't known. Unavailable means the samples aren't known (none recorded, unreadable or trimmed),
// not that there were none. Exclusive and Inclusive are the frames with the most samples in the interval; an inclusive one
// is Enclosing when it's on at least 95% of them and on the thread's nearest samples around the interval, up to 5 on each side.
public sealed record SampledCpuAttribution(LatencyAvailability Availability, string? Note, double? SampleIntervalMilliseconds,
    long? Samples, double? OnCpuMilliseconds, double? NotObservedRunningMilliseconds,
    IReadOnlyList<CpuFrameSamples> Exclusive, IReadOnlyList<CpuFrameSamples> Inclusive);

// The UI thread's waiting time by wait reason and by the thread that readied it, from CPU Precise. ReadyingByInterrupt is true
// for the waits that a timer or device ended, whatever process and thread the CPU happened to run then.
public sealed record WaitCause(string? Reason, int? ReadyingProcessId, int? ReadyingThreadId, int Count, double Milliseconds,
    string? ReadyingProcessName = null, bool? ReadyingByInterrupt = null);

// CPU Precise for the interval, read from the original ETL when asked for.
public sealed record SchedulingAttribution(LatencyAvailability Availability, string? Note, ScheduledTime? Time,
    IReadOnlyList<WaitCause> Waits);

// Where a slow tick's or region's elapsed time went on its UI thread: sampled CPU, runtime phases and, from the original
// ETL when asked for, scheduling with wait reasons. Start and End are milliseconds from the start of the recording;
// phase times are durations within the interval. SchedulingIntervalId is the CPU Precise interval ('latency --interval')
// when the session keeps its ETL. RuntimeWaitMilliseconds is the time in Wait phases, overlaps counted once. Notes say
// what the attribution can and can't establish; CaptureWarnings are the recording's event loss, drops and trimming.
// Provisional is true while the session is still being recorded: samples and events stored later can change the result.
public sealed record IntervalAttributionResult(string Path, AttributionScope Scope, long Id, int ThreadId, string? Trigger,
    double StartMilliseconds, double EndMilliseconds, double ElapsedMilliseconds, SampledCpuAttribution Cpu,
    IReadOnlyList<RuntimePhase> Phases, UnphasedTime Unphased, double RuntimeWaitMilliseconds,
    SchedulingAttribution? Scheduling, string? SchedulingIntervalId, IReadOnlyList<string> Notes,
    IReadOnlyList<string> CaptureWarnings, bool Provisional);

public static class IntervalAttribution
{
    public const int DefaultTop = 10;

    // The XAML tasks in which the runtime says the UI thread waits. CompositorLock wraps the commit's work, not a wait.
    private static readonly HashSet<string> WaitTasks = new(StringComparer.Ordinal)
    {
        "UIThreadWaitGPUWork", "UIThreadSoftwareRasterizeWait", "UIThreadTextRasterizeWait", "BlockOnGPU",
        "ThreadedJobQueueWait", "ThreadedJobQueueShutdownWait",
    };

    // A tick by its Ticks.TickId, or a completed region by its RegionId. top bounds the hot frames and wait causes; every
    // phase is returned. groupUnnamed counts a module's functions without a name as one frame.
    public static IntervalAttributionResult Analyze(string path, AttributionScope scope, long id, bool scheduling = false,
        int top = DefaultTop, CancellationToken cancellationToken = default, bool groupUnnamed = false)
    {
        if (!Enum.IsDefined(scope)) throw new ArgumentOutOfRangeException(nameof(scope));
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(id);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(top);
        cancellationToken.ThrowIfCancellationRequested();
        path = Path.GetFullPath(path);
        AttributionInterval interval;
        if (scope == AttributionScope.Tick)
        {
            interval = SessionFile.ReadTickInterval(path, id);
        }
        else
        {
            var row = SessionFile.ReadInterestingRows(path, id).FirstOrDefault(item => item.Type == InterestingRowType.Region)
                ?? throw new InvalidDataException(string.Create(CultureInfo.InvariantCulture,
                    $"Region {id} was not found. Region IDs are the completed regions' RegionId ('frames --list' or 'interesting')."));
            interval = SessionFile.ReadRegionInterval(path, row);
        }

        return Analyze(path, scope, id, interval, scheduling, top, groupUnnamed, cancellationToken);
    }

    // A region a caller already read from the InterestingRows view, such as the Frames tab's selected row. Its endpoints are
    // checked against the file's events instead of reading the view again.
    public static IntervalAttributionResult Analyze(string path, InterestingRow region, bool scheduling = false,
        int top = DefaultTop, CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(region);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(top);
        cancellationToken.ThrowIfCancellationRequested();
        path = Path.GetFullPath(path);
        var interval = SessionFile.ReadRegionInterval(path, region);
        return Analyze(path, AttributionScope.Region, region.RegionId ?? region.StartSeq, interval, scheduling, top,
            groupUnnamed: false, cancellationToken);
    }

    private static IntervalAttributionResult Analyze(string path, AttributionScope scope, long id, AttributionInterval interval,
        bool scheduling, int top, bool groupUnnamed, CancellationToken cancellationToken)
    {
        var info = SessionFile.ReadInfo(path);
        double Relative(long qpc) => (double)((decimal)qpc - interval.StartQpc) * 1000 / interval.Frequency;
        double FromZero(long qpc) => (double)((decimal)qpc - interval.ZeroQpc) * 1000 / interval.Frequency;
        var duration = Relative(interval.EndQpc);
        var timeline = Timeline.Read(path, interval, duration, Relative, cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();

        var (cpu, sampleQpcs) = ReadCpu(path, interval, duration, top, groupUnnamed, info.EndedUtc is not null, FromZero, cancellationToken);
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
        if (info.EndedUtc is null)
        {
            notes.Add("The session is still being recorded: CPU samples and events stored later can change this attribution.");
        }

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
                phase.Occurrences, phase.Clipped, phase.Unpaired, Timeline.Union(phase.Spans), timeline.Exclusive[index + 1],
                Samples(phaseSamples[index + 1]), Sampled(phaseSamples[index + 1]), phaseScheduling?[index + 1]))
            .OrderByDescending(phase => phase.ExclusiveMilliseconds).ThenByDescending(phase => phase.InclusiveMilliseconds)
            .ThenBy(phase => phase.Provider, StringComparer.Ordinal).ThenBy(phase => phase.Name, StringComparer.Ordinal)
            .ToList();
        var unphased = new UnphasedTime(timeline.Exclusive[0], Samples(phaseSamples[0]), Sampled(phaseSamples[0]),
            phaseScheduling?[0]);

        if (phases.Count == 0)
        {
            notes.Add("No runtime Start/Stop phase was open on the UI thread in this interval, so its time isn't attributed to runtime work.");
        }
        else
        {
            notes.Add("Phases come from the runtime's Start/Stop events on the UI thread, including those already open when the " +
                "interval started. Exclusive time is the time a phase was the innermost one open; the phases' exclusive times " +
                "and the time outside every phase add up to the elapsed time.");
            var clipped = phases.Sum(phase => phase.Clipped);
            if (clipped > 0)
            {
                notes.Add(string.Create(CultureInfo.InvariantCulture,
                    $"{clipped} phase occurrence{(clipped == 1 ? "" : "s")} began before the interval or ended after it, and " +
                    $"{(clipped == 1 ? "is" : "are")} cut at its boundaries."));
            }

            var unpaired = phases.Sum(phase => phase.Unpaired);
            if (unpaired > 0)
            {
                notes.Add(string.Create(CultureInfo.InvariantCulture,
                    $"{unpaired} phase occurrence{(unpaired == 1 ? "" : "s")} in this interval had no recorded start or stop " +
                    $"(lost, trimmed or outside the recording), so {(unpaired == 1 ? "its" : "their")} time isn't known and isn't " +
                    $"attributed to the phase; it counts toward the enclosing phase or the time outside every phase."));
                if (timeline.LookAheadCut)
                {
                    notes.Add(string.Create(CultureInfo.InvariantCulture,
                        $"The stops of the phases still open at the interval's end were looked for in the next {Timeline.LookAhead:N0} " +
                        $"of their events only; one not found there is counted as having no recorded stop."));
                }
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
            withoutEtl is null ? schedulingId : null, notes, RunComparison.HealthWarnings(info), info.EndedUtc is null);
    }

    private static string Scope(AttributionScope scope) => scope == AttributionScope.Tick ? "tick" : "region";

    private static (SampledCpuAttribution Cpu, IReadOnlyList<long> Qpcs) ReadCpu(string path, AttributionInterval interval,
        double duration, int top, bool groupUnnamed, bool ended, Func<long, double> fromZero, CancellationToken cancellationToken)
    {
        const string NoSamples = "The session has no CPU samples. A live session samples CPU only while the profiler runs " +
            "elevated; a trace needs a CPU profile with stacks (see 'CPU sampling and symbols' in the README).";
        CpuIntervalSamples? read;
        try
        {
            read = CpuProfileReader.ReadInterval(path, interval.ThreadId, interval.StartQpc, interval.EndQpc, top,
                groupUnnamed, cancellationToken);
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
        // Trimming deletes the samples from before the recorded cutoff with the events, and others only from before the
        // first event kept, which no interval starts before.
        if (read.KeptFromQpc is { } kept && kept > interval.StartQpc)
        {
            if (kept > interval.EndQpc)
            {
                return (Unavailable(string.Create(CultureInfo.InvariantCulture,
                    $"Trimming deleted this interval's CPU samples: the file keeps samples from {fromZero(kept):F3} ms.")), []);
            }

            availability = LatencyAvailability.Partial;
            notes.Add(string.Create(CultureInfo.InvariantCulture,
                $"Trimming deleted the CPU samples before {fromZero(kept):F3} ms, part of this interval."));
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

        // What else the recording noted, such as lost events, samples left out or sampling that stopped early, means
        // samples may be missing anywhere. Trimming is judged above; compressed stacks lose frames, not samples.
        var recorded = sampling.Note;
        foreach (var known in new[] { CpuSampleIndex.TrimmedNote, CpuProfileReader.FilteredNote, StackSampleCollector.CompressedNote })
        {
            recorded = recorded?.Replace(known, "", StringComparison.Ordinal);
        }

        if (!string.IsNullOrWhiteSpace(recorded))
        {
            availability = LatencyAvailability.Partial;
            notes.Add($"The recording noted incomplete CPU sampling: {recorded.Trim()}");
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

        return (new(precise.Availability, precise.Note, new(precise.RunningMilliseconds, precise.ReadyMilliseconds,
            precise.WaitingMilliseconds, precise.UnknownMilliseconds), WaitCauses(precise.Segments, top)), precise);

        static SchedulingAttribution Unavailable(string note) => new(LatencyAvailability.Unavailable, note, null, []);
    }

    internal static List<WaitCause> WaitCauses(IEnumerable<LatencySegment> segments, int top) =>
        segments.Where(segment => segment.State == LatencyState.Waiting)
            .Select(segment => segment.ReadyingByInterrupt == true
                ? segment with { ReadyingProcessId = null, ReadyingThreadId = null }
                : segment)
            .GroupBy(segment => (segment.WaitReason, segment.ReadyingProcessId, segment.ReadyingThreadId,
                segment.ReadyingProcessName, segment.ReadyingByInterrupt))
            .Select(group => new WaitCause(group.Key.WaitReason, group.Key.ReadyingProcessId, group.Key.ReadyingThreadId,
                group.Count(), group.Sum(segment => segment.DurationMilliseconds), group.Key.ReadyingProcessName,
                group.Key.ReadyingByInterrupt))
            .OrderByDescending(cause => cause.Milliseconds).ThenBy(cause => cause.Reason, StringComparer.Ordinal)
            .Take(top).ToList();

    // The interval's runtime phases and, for each moment of it, the innermost one open.
    private sealed class Timeline
    {
        // How many of a phase's events after the interval are read for the stops of its occurrences still open at its end.
        internal const int LookAhead = 1024;

        // How many of each phase's latest Starts before the interval, with the events after them, are replayed on its thread,
        // however the older events look (ReplayFrom).
        internal const int LookBehind = 1024;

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

        // Whether an occurrence open at the interval's end was counted as Unpaired because its stop wasn't among the next
        // LookAhead of its phase's events.
        internal bool LookAheadCut { get; private init; }

        // Pairs each Stop with the latest open Start of its phase (and, for a PerfXamlEvent, of its object) on the interval's
        // thread, over the interval and the events around it that decide its phases:
        // - Before it, the thread's events of the phases that may have been open when it started (ReplayFrom).
        // - After it, for the occurrences still open at its end, their stops, read a batch at a time until each is found or
        //   LookAhead of the phase's events were read.
        // An occurrence in the interval without a recorded start (a Stop with none open) or stop (none found after the
        // interval) is Unpaired: its time isn't known. An earlier Start whose stop isn't found either, such as one whose Stop
        // was lost or written on another thread, isn't known to be open, so it's left out rather than reported in every later
        // interval. The others are cut at the interval's boundaries.
        internal static Timeline Read(string path, AttributionInterval interval, double duration, Func<long, double> relative,
            CancellationToken token)
        {
            using var reader = SessionFile.OpenPhases(path);
            var phases = new List<PhaseState>();
            var byName = new Dictionary<(string Provider, string Name), int>();
            var open = new Dictionary<Key, Stack<(double Start, int Order)>>();
            var spans = new List<Span>();
            var order = 0;
            var lookAheadCut = false;

            int Phase(Key key)
            {
                if (!byName.TryGetValue((key.Provider, key.Name), out var index))
                {
                    byName[(key.Provider, key.Name)] = index = phases.Count;
                    phases.Add(new(key.Provider, key.Name, key.Perf || !WaitTasks.Contains(key.Name) ||
                        key.Provider != XamlProviders.NameOf(XamlProvider.Xaml) ? RuntimePhaseKind.Work : RuntimePhaseKind.Wait));
                }

                return index;
            }

            void Add(PhaseEvent item, bool inside)
            {
                if (Decode(reader.Types[item.TypeId], item) is not { } decoded)
                {
                    return;
                }

                var (key, isStart) = decoded;
                if (!open.TryGetValue(key, out var stack))
                {
                    open[key] = stack = new();
                }

                var time = relative(item.Qpc);
                if (isStart)
                {
                    stack.Push((time, order++));
                }
                else if (stack.Count > 0)
                {
                    var (start, startOrder) = stack.Pop();
                    if (inside)
                    {
                        spans.Add(new(Phase(key), Math.Max(0, start), Math.Min(duration, time), startOrder, start < 0));
                    }
                }
                else if (inside)
                {
                    phases[Phase(key)].Unpaired++;
                }
            }

            foreach (var item in reader.Before(ReplayFrom(reader, interval), interval.ThreadId, interval.StartQpc, interval.EndSeq, token))
            {
                Add(item, inside: false);
            }

            foreach (var item in reader.Between(interval.ThreadId, interval.StartQpc, interval.EndQpc, token))
            {
                Add(item, inside: true);
            }

            foreach (var (key, stack) in open.Where(pair => pair.Value.Count > 0))
            {
                // The innermost close first.
                var (closed, cut) = ClosedAfter(reader, interval, key, stack.Count, token);
                foreach (var (start, startOrder) in stack)
                {
                    if (closed-- > 0)
                    {
                        spans.Add(new(Phase(key), Math.Max(0, start), duration, startOrder, true));
                    }
                    else if (start >= 0)
                    {
                        phases[Phase(key)].Unpaired++;
                        lookAheadCut |= cut;
                    }
                }
            }

            foreach (var span in spans)
            {
                var state = phases[span.Phase];
                state.Occurrences++;
                state.Clipped += span.Clipped ? 1 : 0;
                state.Spans.Add((span.Start, span.End));
            }

            var timeline = new Timeline(phases, new double[phases.Count + 1]) { LookAheadCut = lookAheadCut };
            timeline.Sweep(spans, duration);
            foreach (var span in spans.Where(span => phases[span.Phase].Kind == RuntimePhaseKind.Wait))
            {
                timeline.WaitSpans.Add((span.Start, span.End));
            }

            return timeline;
        }

        // The phase event types to read on the interval's thread before it, each from the Seq it's read from. Nothing is read
        // for a phase without a Start before the interval: none can be open.
        // - The events from each phase's LookBehind-th latest Start before the interval are read and replayed on the thread,
        //   so a Start among them is found open or closed from the thread's own events, also when another thread wrote events
        //   of the phase or a Stop lost its Start. A phase with fewer Starts than that is read whole, and is exact.
        // - Its older events are skipped when, over all threads, as many Starts as Stops were recorded before them (not
        //   counting Stops recorded before every Start, where the recording or its trimming began inside the phase), and the
        //   last of them was a Stop: the type index alone tells, so the whole history isn't read. Otherwise the phase may
        //   still be open from then, and its whole history is read. An older Start can be missed only when the counts
        //   balance on other threads' events: one still open on this thread while another thread recorded a Stop it didn't
        //   pair, more than LookBehind of the phase's Starts before the interval.
        // PerfXamlEvent operations, which are rare and pair by object, are always read whole.
        private static Dictionary<long, long> ReplayFrom(SessionFile.PhaseReader reader, AttributionInterval interval)
        {
            var counts = reader.CountBefore(interval.StartSeq, LookBehind).ToDictionary(count => count.TypeId);
            var from = new Dictionary<long, long>();
            var truncated = new List<(List<PhaseTypeCount> Starts, List<PhaseTypeCount> Stops, long Bound)>();
            foreach (var phase in reader.Types.Values.GroupBy<PhaseEventType, (string Provider, string Name)?>(
                type => type.PerfXaml ? null : KeyOf(type)))
            {
                var present = phase.Where(type => counts.ContainsKey(type.TypeId)).ToList();
                if (phase.Key is null)
                {
                    present.ForEach(type => from[type.TypeId] = 0);
                    continue;
                }

                var starts = present.Where(type => type.Opcode == 1).Select(type => counts[type.TypeId]).ToList();
                var stops = present.Where(type => type.Opcode == 2).Select(type => counts[type.TypeId]).ToList();
                if (starts.Count == 0)
                {
                    continue;
                }

                // The window starts at a Start, so it doesn't split a pair that follows the ones before it.
                var bound = starts.Where(count => count.RecentSeq is not null).Select(count => count.RecentSeq!.Value)
                    .DefaultIfEmpty(0).Min();
                // Without a Start before the window, nothing older can be open.
                if (bound > starts.Min(count => count.FirstSeq))
                {
                    truncated.Add((starts, stops, bound));
                }
                else
                {
                    starts.Concat(stops).ToList().ForEach(count => from[count.TypeId] = bound);
                }
            }

            if (truncated.Count == 0)
            {
                return from;
            }

            var windows = reader.Window([.. truncated.SelectMany(phase => phase.Starts.Concat(phase.Stops)
                .Select(count => (count.TypeId, phase.Bound)))], interval.StartSeq).ToDictionary(window => window.TypeId);
            foreach (var (starts, stops, bound) in truncated)
            {
                long Older(PhaseTypeCount count) => count.Count - windows[count.TypeId].Count;
                long LastOlder(PhaseTypeCount count) => windows[count.TypeId].LastBefore ?? 0;
                var net = starts.Sum(Older) - stops.Sum(Older);
                var firstStart = starts.Min(count => count.FirstSeq);
                if (stops.Any(count => count.FirstSeq < firstStart))
                {
                    net += reader.CountBefore([.. stops.Select(count => count.TypeId)], firstStart);
                }

                var closed = net == 0 && starts.Max(LastOlder) < stops.Select(LastOlder).DefaultIfEmpty(0).Max();
                starts.Concat(stops).ToList().ForEach(count => from[count.TypeId] = closed ? bound : 0);
            }

            return from;
        }

        // How many of the count occurrences of a phase still open at the interval's end have a recorded stop after it, looking
        // at most LookAhead of the phase's later events on the thread; cut is whether that ended the search.
        private static (int Closed, bool Cut) ClosedAfter(SessionFile.PhaseReader reader, AttributionInterval interval, Key key,
            int count, CancellationToken token)
        {
            var types = reader.Types.Values.Where(type => key.Perf ? type.PerfXaml : !type.PerfXaml && KeyOf(type) == (key.Provider, key.Name))
                .Select(type => type.TypeId).ToList();
            int nested = 0, closed = 0, read = 0;
            foreach (var item in reader.After(types, interval.ThreadId, interval.EndSeq, token))
            {
                if (++read > LookAhead)
                {
                    return (closed, true);
                }

                if (Decode(reader.Types[item.TypeId], item) is not { } decoded || decoded.Key != key)
                {
                    continue;
                }

                if (decoded.IsStart)
                {
                    nested++;
                }
                else if (nested > 0)
                {
                    nested--;
                }
                else if (++closed == count)
                {
                    break;
                }
            }

            return (closed, false);
        }

        private static (Key Key, bool IsStart)? Decode(PhaseEventType type, PhaseEvent item)
        {
            if (type.PerfXaml)
            {
                return item.IsStart is { } starts
                    ? (new(XamlProviders.NameOf(XamlProvider.Xaml),
                        string.IsNullOrEmpty(item.EventName) ? "PerfXamlEvent" : $"PerfXamlEvent {item.EventName}", item.Pointer, true), starts)
                    : null;
            }

            var (provider, name) = KeyOf(type);
            return type.Opcode switch { 1 => (new(provider, name, null, false), true), 2 => (new(provider, name, null, false), false), _ => null };
        }

        private static (string Provider, string Name) KeyOf(PhaseEventType type) =>
            (type.Provider == nameof(XamlProvider.Marker) ? type.ProviderName ?? type.Provider
                : Enum.TryParse<XamlProvider>(type.Provider, out var known) ? XamlProviders.NameOf(known) : type.Provider,
            BaseName(type.Name));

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

        // A phase's occurrences pair within one key: its provider and name, and for a PerfXamlEvent, its object.
        private readonly record struct Key(string Provider, string Name, string? Pointer, bool Perf);

        private sealed record Span(int Phase, double Start, double End, int Order, bool Clipped);
    }

    private sealed class PhaseState(string provider, string name, RuntimePhaseKind kind)
    {
        internal string Provider { get; } = provider;
        internal string Name { get; } = name;
        internal RuntimePhaseKind Kind { get; } = kind;
        internal int Occurrences { get; set; }
        internal int Clipped { get; set; }
        internal int Unpaired { get; set; }
        internal List<(double Start, double End)> Spans { get; } = [];
    }
}
