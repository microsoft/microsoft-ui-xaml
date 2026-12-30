// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using Microsoft.Diagnostics.Tracing;
using Microsoft.Diagnostics.Tracing.Parsers.Kernel;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Engine.Ingestion;

// HardFaultsRecorded and ImagesRecorded are whether the kernel was asked to record hard page faults and image loads in the
// trace (every process's). LastEventQpc is when the trace's last event was, of any process, on its events' clock.
// EventsReplaced is whether newer events replaced the oldest ones (ReplacedEvents).
public sealed record EtlReadResult(long EventsDelivered, int EventsLost, TimeSpan SessionDuration, bool HardFaultsRecorded = false,
    bool ImagesRecorded = false, long LastEventQpc = 0, bool EventsReplaced = false);

// A process with XAML events in a trace. Name is its executable's name without .exe, from the trace's kernel process
// events; null when the trace has none, as in a trace recorded with logman. The times are the trace times of its first
// and last event.
public sealed record TraceProcess(int ProcessId, string? Name, long XamlEvents, long ProfilerEvents, long GpuMemoryEvents,
    double FirstMilliseconds, double LastMilliseconds)
{
    public long Events => XamlEvents + ProfilerEvents + GpuMemoryEvents;
}

public sealed record TraceContents(IReadOnlyList<TraceProcess> Processes, int EventsLost, TimeSpan Duration);

// Reads a recorded .etl through the same subscription a live session will use.
public static class OfflineEtlSource
{
    private const int MaxFrequencyEvents = 100_000;

    // The frequency of the clock that timed the trace's events, for a trace whose header can't be read (TraceClock), or
    // null when it can't be worked out. An event's milliseconds are (timestamp - trace start) * 1000 / frequency,
    // whatever clock the trace used. So the frequency is the ratio of the change in timestamp to the change in
    // milliseconds between events at least a millisecond apart. TraceEvent learns the trace's start from its header
    // event, so two ratios in a row must agree. Reads the first milliseconds of the trace without decoding any event.
    public static long? ReadQpcFrequency(string path)
    {
        try
        {
            using var source = new ETWTraceEventSource(path);
            (long Qpc, double Milliseconds)? previous = null;
            double estimate = 0, frequency = 0;
            var read = 0;
            source.AllEvents += data =>
            {
                // TraceEvent times an event stamped before the trace started at its start, 0 ms.
                var milliseconds = data.TimeStampRelativeMSec;
                if (frequency == 0 && milliseconds > 0)
                {
#pragma warning disable CS0618 // The raw timestamp is what the frequency converts.
                    var qpc = data.TimeStampQPC;
#pragma warning restore CS0618
                    if (previous is not { } last)
                    {
                        previous = (qpc, milliseconds);
                    }
                    else if (Math.Abs(milliseconds - last.Milliseconds) >= 1)
                    {
                        var ratio = Math.Round((qpc - last.Qpc) * 1000.0 / (milliseconds - last.Milliseconds));
                        if (ratio > 0 && Math.Abs(ratio - estimate) <= ratio / 1_000_000)
                        {
                            frequency = ratio;
                            source.StopProcessing();
                        }

                        estimate = ratio;
                        previous = (qpc, milliseconds);
                    }
                }

                if (++read == MaxFrequencyEvents)
                {
                    source.StopProcessing();
                }
            };
            source.Process();
            return frequency is > 0 and < long.MaxValue ? (long)frequency : null;
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            Trace.TraceWarning($"Could not read the clock frequency of '{path}': {error.Message}");
            return null;
        }
    }

    // The processes with XAML events, most events first. Reads the whole trace without copying any event's fields.
    // Duration is the trace's length from its header, or the time of its last event when that is later, as when the
    // header has no end time because the recording was not stopped cleanly.
    public static TraceContents ListProcesses(string path, CancellationToken cancellationToken = default)
    {
        ArgumentException.ThrowIfNullOrEmpty(path);
        if (!File.Exists(path))
        {
            throw new FileNotFoundException("The .etl file was not found.", path);
        }

        cancellationToken.ThrowIfCancellationRequested();
        using var source = new ETWTraceEventSource(path);
        // A process ID can be reused within a trace, so a process takes the name its ID had at its first event.
        var names = new Dictionary<int, string>();
        void OnProcess(ProcessTraceData data)
        {
            if (ExecutableName(data) is { } name)
            {
                names[data.ProcessID] = name;
            }
        }

        source.Kernel.ProcessStartGroup += OnProcess;
        source.Kernel.ProcessEndGroup += OnProcess;
        var tallies = new Dictionary<int, ProcessTally>();
        var order = new List<ProcessTally>();
        XamlEventSubscription.Match(source, null, [], (data, provider, _, processId) =>
        {
            var time = data.TimeStampRelativeMSec;
            if (!tallies.TryGetValue(processId, out var tally))
            {
                tallies[processId] = tally = new(processId, names.GetValueOrDefault(processId), time);
                order.Add(tally);
            }

            tally.Count(provider, time, (int)data.ID);
        });
        var lastMilliseconds = 0.0;
        source.AllEvents += data =>
        {
            var time = data.TimeStampRelativeMSec;
            if (time > lastMilliseconds)
            {
                lastMilliseconds = time;
            }

            // Process clears a StopProcessing call made before it starts, so the token is checked as events are read.
            if (cancellationToken.IsCancellationRequested)
            {
                source.StopProcessing();
            }
        };

        source.Process();
        cancellationToken.ThrowIfCancellationRequested();
        // Every process that uses the GPU has GPU memory events; only those with XAML events are listed. The sort is
        // stable, so processes with as many events stay in the order they first appear.
        var processes = order
            .Where(tally => tally.XamlEvents + tally.ProfilerEvents > 0)
            .Select(tally => new TraceProcess(tally.ProcessId, tally.Name ?? names.GetValueOrDefault(tally.ProcessId),
                tally.XamlEvents, tally.ProfilerEvents, tally.GpuMemoryEvents, tally.FirstMilliseconds, tally.LastMilliseconds))
            .OrderByDescending(process => process.Events)
            .ToList();
        var header = source.SessionDuration.TotalMilliseconds;
        var length = double.IsFinite(header) && header > 0 ? Math.Max(header, lastMilliseconds) : lastMilliseconds;
        return new(processes, source.EventsLost,
            length < TimeSpan.MaxValue.TotalMilliseconds ? TimeSpan.FromMilliseconds(length) : TimeSpan.MaxValue);
    }

    internal static string? ExecutableName(ProcessTraceData data)
    {
        var name = Path.GetFileNameWithoutExtension(data.ImageFileName);
        return string.IsNullOrEmpty(name) ? null : name;
    }

    // A null processId reads every process. Markers are the marker providers whose events are read too. For one process,
    // processStarted gets the kernel's event for its creation, when the trace has it, and the events of the launcher
    // providers (MarkerProviderSettings.Launcher) of the process that created it are read too, those that are part of the
    // launch (LaunchWatcher); they come after the process's first event, and some after later ones. With cpuSamples, the
    // process's CPU samples and their stacks are stored there too, with what the sampling recorded and the names of the C#
    // functions, when the trace has the .NET runtime's events (it needs a processId).
    // With dllEvents, the process's kernel image loads, unloads and hard page faults are delivered too (it needs a processId).
    // KnownLaunch is what the caller knows about the process's launch; with its creation time, the events of other
    // processes that had its ID are left out.
    public static EtlReadResult Read(string path, int? processId, IReadOnlyCollection<MarkerProviderSettings> markers,
        Action<ProfilerEvent> sink, Action<TraceProcessStart>? processStarted = null, CancellationToken cancellationToken = default,
        SessionWriter? cpuSamples = null, bool dllEvents = false, KnownLaunch? knownLaunch = null)
    {
        ArgumentException.ThrowIfNullOrEmpty(path);
        ArgumentNullException.ThrowIfNull(markers);
        ArgumentNullException.ThrowIfNull(sink);
        if (!File.Exists(path))
        {
            throw new FileNotFoundException("The .etl file was not found.", path);
        }

        using var source = new ETWTraceEventSource(path);
        long delivered = 0;
        LaunchWatcher? watcher = null;
        StackSampleCollector? stacks = null;
        TraceKernelFlags? kernelFlags = null;
        void Deliver(ProfilerEvent profilerEvent)
        {
            delivered++;
            sink(profilerEvent);
        }

        if (processId is { } id)
        {
            var launch = new LaunchWatcher(source, id, processStarted, Deliver, knownLaunch);
            watcher = launch;
            bool IsTarget(int pid, long fileTime) => pid == id && launch.IsProcessAtFileTime(fileTime);
            XamlEventSubscription.Match(source, id, markers, (data, provider, marker, owner) =>
                {
                    if (!launch.IsProcess(data.TimeStampRelativeMSec))
                    {
                        return;
                    }

                    Deliver(XamlEventSubscription.Capture(data, provider, marker, owner));
                    // Not an event another process wrote about it, such as the System process's GPU memory event, or
                    // the kernel's image events, which it writes from other processes too.
                    if (data.ProcessID == id && provider != XamlProvider.KernelProcess)
                    {
                        launch.ProcessEvent(data.TimeStampRelativeMSec);
                    }
                },
                launch.OtherProcessEvent);
            // The process's DLL mappings and hard page faults, for the DLLs tab of a recording.
            if (dllEvents)
            {
                DllEventSubscription.SubscribeKernel(source, IsTarget, Deliver, includeImages: true);
                kernelFlags = new(source);
            }
            if (cpuSamples is not null)
            {
                stacks = new(source, IsTarget, sample => cpuSamples.PostSample(sample, wait: true), managedProcessId: id);
            }
        }
        else
        {
            XamlEventSubscription.Subscribe(source, null, markers, Deliver);
        }

        var replaced = new ReplacedEvents(source);
        long lastQpc = 0;
#pragma warning disable CS0618 // The raw timestamp is the clock the process's events are stored with.
        source.AllEvents += data => lastQpc = Math.Max(lastQpc, data.TimeStampQPC);
#pragma warning restore CS0618
        using (cancellationToken.Register(source.StopProcessing))
        {
            source.Process();
        }

        cancellationToken.ThrowIfCancellationRequested();
        watcher?.Complete();
        if (stacks is not null)
        {
            stacks.Flush();
            var sampling = stacks.Summary;
            cpuSamples!.SetCpuSampling(sampling, StackSampleCollector.TraceNote(sampling));
        }

        return new(delivered, source.EventsLost, source.SessionDuration, kernelFlags?.HardFaultsRecorded ?? false,
            kernelFlags?.ImagesRecorded ?? false, lastQpc, replaced.Any);
    }

    internal sealed class ProcessTally(int processId, string? name, double firstMilliseconds)
    {
        public int ProcessId { get; } = processId;
        public string? Name { get; } = name;
        public double FirstMilliseconds { get; private set; } = firstMilliseconds;
        public double LastMilliseconds { get; private set; } = firstMilliseconds;
        public long XamlEvents { get; private set; }
        public long ProfilerEvents { get; private set; }
        public long GpuMemoryEvents { get; private set; }

        // Grouped as EventCounter groups them.
        public void Count(XamlProvider provider, double milliseconds, int? eventId)
        {
            switch (provider)
            {
                case XamlProvider.XamlProfiler:
                    ProfilerEvents++;
                    break;
                case XamlProvider.DxgKrnl:
                    if (eventId is not (>= 33 and <= 38)) GpuMemoryEvents++;
                    break;
                case XamlProvider.Win32k:
                case XamlProvider.KernelProcess:
                    return;
                case XamlProvider.Direct3D11:
                case XamlProvider.DirectComposition:
                    // Track time without making graphics-only processes eligible for the XAML process list.
                    break;
                default:
                    XamlEvents++;
                    break;
            }

            FirstMilliseconds = Math.Min(FirstMilliseconds, milliseconds);
            LastMilliseconds = Math.Max(LastMilliseconds, milliseconds);
        }
    }
}
