// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using Microsoft.Diagnostics.Tracing;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Processing;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Engine.Ingestion;

public enum TraceReplayState
{
    Reading,
    Stopping,
    // The trace was read to its end and every event of the process was stored; as in a live session, the session file's
    // size limit may have deleted the oldest since (RecordingStatus.CompleteFromSeconds).
    Finished,
    // Stop ended the reading; the session file holds the process's events read before it.
    Stopped,
    // The trace could not be read to its end, as when the file is damaged or cut off, or an event could not be processed
    // or stored. The session file holds the events stored before.
    Failed
}

// ReadMilliseconds is the trace time of the last event read, of any process, and DurationMilliseconds the trace's length
// (0 when its header has none), so Progress is how much of the file has been read. OutOfOrderEvents counts the process's
// events whose timestamp is earlier than the process's event before them; they keep the file's order.
public sealed record TraceReplayStatus(TraceReplayState State, long XamlEvents, long ProfilerEvents, long GpuMemoryEvents,
    int LostEvents, long OutOfOrderEvents, double ReadMilliseconds, double DurationMilliseconds)
{
    public double? Progress => DurationMilliseconds > 0 ? Math.Clamp(ReadMilliseconds / DurationMilliseconds, 0, 1) : null;
}

// Reads one process's events from a recorded trace (.etl) into a new session file, through the pipeline and processors
// a live session uses. A reader thread reads the file in its order, which is time order, and posts the process's
// events. An event waits while the pipeline is full instead of being dropped, so every event of the process is stored,
// in the file's order, unless the session file's size limit deletes the oldest. Stop ends the reading early.
public sealed class TraceReplay : IAsyncDisposable
{
    // A process name read from the trace can be as long as any file name; the session file's name has to fit the rest.
    private const int MaxNameLength = 64;
    private static readonly TimeSpan ChangedInterval = TimeSpan.FromMilliseconds(250);

    private readonly ETWTraceEventSource source;
    private readonly SessionWriter writer;
    private readonly EventCounter counter = new();
    private readonly EventPipeline pipeline;
    private readonly TaskCompletionSource completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly Timer changed;
    private readonly double durationMilliseconds;
    private readonly TraceClock? clock;
    private readonly LaunchWatcher launch;
    private readonly StackSampleCollector stacks;
    private readonly TraceKernelFlags kernelFlags;
    private readonly ReplacedEvents replacedEvents;

    // Used only on the reader thread.
    private long lastQpc = long.MinValue;
    // When the last event read was, of any process.
    private long readQpc;
    private bool halted;
    // Set while the samples read before Stop are given to the writer, after the reading halted.
    private bool draining;

    private int state;
    private int lostEvents;
    private long outOfOrderEvents;
    private double readMilliseconds;
    private volatile Exception? failure;

    private TraceReplay(string etlPath, int processId, string? processName, TraceClock? clock, ETWTraceEventSource source,
        SessionWriter writer, IReadOnlyCollection<MarkerProviderSettings> markers)
    {
        EtlPath = etlPath;
        ProcessId = processId;
        ProcessName = processName;
        this.clock = clock;
        this.source = source;
        this.writer = writer;
        lostEvents = source.EventsLost;
        var duration = source.SessionDuration.TotalMilliseconds;
        durationMilliseconds = double.IsFinite(duration) && duration > 0 ? duration : 0;
        // Queues as many events as a live session's pipeline holds, so the reader runs through a launch's burst of events
        // while the processors catch up and doesn't wait for them. With a queue of 16,384 events, reading a WinUI 3
        // Gallery launch took about 3% longer.
        pipeline = EventPipeline.ForTrace([counter, writer]);
        try
        {
            source.AllEvents += OnAnyEvent;
            // Times the launch timeline from the process's creation, and reads the events its launcher wrote.
            launch = new(source, processId, start =>
            {
                if (!halted)
                {
                    writer.SetProcessStart(start);
                }
            }, PostLauncherEvent);
            XamlEventSubscription.Match(source, processId, markers, OnEvent, OnOtherProcessEvent);
            // The process's sampled CPU stacks, when the trace has them (a WPR CPU profile).
            stacks = new(source, (id, _) => id == processId, OnSample, managedProcessId: processId);
            DllEventSubscription.SubscribeKernel(source, (id, _) => id == processId, OnCapturedEvent, includeImages: true);
            kernelFlags = new(source);
            replacedEvents = new(source);
            changed = new(_ => OnInterval(), null, ChangedInterval, ChangedInterval);
            new Thread(Read) { IsBackground = true, Name = "WinUIProfiler trace reader" }.Start();
        }
        catch
        {
            // Start closes the session file and the trace.
            changed?.Dispose();
            pipeline.Dispose();
            throw;
        }
    }

    // Raised every 250 ms while reading, and when the reading ends; may be raised on any thread.
    public event EventHandler? Changed;

    public string EtlPath { get; }

    public int ProcessId { get; }

    public string? ProcessName { get; }

    public TraceReplayState State => (TraceReplayState)Volatile.Read(ref state);

    private bool StopRequested => State == TraceReplayState.Stopping;

    // Why the reading failed: the trace could not be read, or an event could not be processed or stored.
    public Exception? Failure => failure;

    // Completes, never faulted, once the session file is closed.
    public Task Completion => completion.Task;

    // The counts are final once State is.
    public TraceReplayStatus Status => new(State, counter.XamlEvents, counter.ProfilerEvents, counter.GpuMemoryEvents,
        Volatile.Read(ref lostEvents), Interlocked.Read(ref outOfOrderEvents), Volatile.Read(ref readMilliseconds),
        durationMilliseconds);

    public RecordingStatus Recording => writer.Status;

    public string? RecordingError => writer.Failure is { } error ? $"Recording stopped: {error.Message}" : null;

    // Reads processId's events from the trace at etlPath into a new session file in sessionDirectory, named like a live
    // session's file after processName, or after the trace when the name is not known. Markers are the marker providers
    // whose events are read too.
    public static TraceReplay Start(string etlPath, int processId, string? processName, string sessionDirectory,
        long limitBytes = SessionWriter.DefaultLimitBytes, IReadOnlyCollection<MarkerProviderSettings>? markers = null)
    {
        ArgumentException.ThrowIfNullOrEmpty(etlPath);
        ArgumentException.ThrowIfNullOrEmpty(sessionDirectory);
        var path = Path.GetFullPath(etlPath);
        if (!File.Exists(path))
        {
            throw new FileNotFoundException("The .etl file was not found.", path);
        }

        // Readers of the session file time its events with the frequency it stores, or this machine's while it has none,
        // so the trace's is stored before any event. It is read before the trace is opened for reading, so the file is
        // never open twice at once.
        var clock = TraceClock.Read(path);
        var frequency = clock?.Frequency ?? OfflineEtlSource.ReadQpcFrequency(path);
        // Opened before the session file is created, so a file that is not a trace leaves no session file.
        var source = new ETWTraceEventSource(path);
        SessionWriter? writer = null;
        try
        {
            writer = SessionWriter.Create(SessionPath(sessionDirectory, processName ?? Path.GetFileNameWithoutExtension(path), processId),
                new(processId, processName, null, frequency, null, SessionCoverage.Trace, path, TraceStartQpc: clock?.StartQpc,
                    TraceClockIsQpc: clock?.IsQpc), limitBytes);
            return new(path, processId, processName, clock, source, writer, markers ?? []);
        }
        catch
        {
            try
            {
                writer?.Close("Opening the trace failed");
            }
            catch (Exception error)
            {
                Trace.TraceError($"Closing the session file of a trace that could not be read failed: {error}");
            }

            source.Dispose();
            throw;
        }
    }

    private static string SessionPath(string directory, string name, int processId)
    {
        var length = Math.Min(name.Length, MaxNameLength);
        if (length < name.Length && char.IsHighSurrogate(name[length - 1]))
        {
            length--;
        }

        var invalid = Path.GetInvalidFileNameChars();
        var fileName = string.Concat(name[..length].Select(character => Array.IndexOf(invalid, character) < 0 ? character : '_'));
        var stem = Path.Combine(directory, $"{DateTime.Now:yyyyMMdd-HHmmss}-{fileName}-{processId}");
        var path = stem + ".sqlite";
        for (var number = 2; File.Exists(path); number++)
        {
            path = $"{stem}-{number}.sqlite";
        }

        return path;
    }

    // Ends the reading at the next event; the session file keeps the process's events read before it. Completes once the
    // file is closed.
    public Task StopAsync()
    {
        if (Interlocked.CompareExchange(ref state, (int)TraceReplayState.Stopping, (int)TraceReplayState.Reading) ==
            (int)TraceReplayState.Reading)
        {
            RaiseChanged();
        }

        return completion.Task;
    }

    public async ValueTask DisposeAsync() => await StopAsync().ConfigureAwait(false);

    private void Read()
    {
        var readAll = false;
        try
        {
            try
            {
                source.Process();
            }
            catch (Exception error)
            {
                // A damaged or cut-off file; the events read before the damage are still stored.
                failure ??= error;
            }

            if (!halted)
            {
                // The launcher's events that waited for whether they are part of the launch.
                launch.Complete();
            }

            // The samples whose stacks were still awaited.
            if (FlushesPendingSamples(halted, StopRequested, failure is not null || pipeline.Failure is not null || writer.Failure is not null))
            {
                draining = true;
                try
                {
                    stacks.Flush();
                }
                finally
                {
                    draining = false;
                }
            }

            // The trace was read to its end unless Stop, damage or a failure ended the reading.
            readAll = failure is null && !halted;
            Volatile.Write(ref lostEvents, source.EventsLost);
        }
        catch (Exception error)
        {
            failure ??= error;
        }
        finally
        {
            Finish(readAll);
        }
    }

    // TraceEvent calls these on the reader thread, from ProcessTrace, so they must not throw.
    private void OnAnyEvent(TraceEvent data)
    {
        if (halted)
        {
            return;
        }

        Volatile.Write(ref readMilliseconds, data.TimeStampRelativeMSec);
#pragma warning disable CS0618 // The raw timestamp is the clock the process's events are stored with.
        readQpc = Math.Max(readQpc, data.TimeStampQPC);
#pragma warning restore CS0618
        if (StopRequested)
        {
            Halt();
        }
    }

    private void OnEvent(TraceEvent data, XamlProvider provider, MarkerProvider? marker, int processId)
    {
        if (halted)
        {
            return;
        }

        try
        {
            var profilerEvent = XamlEventSubscription.Capture(data, provider, marker, processId);
            PostInTimeOrder(profilerEvent);
            // Not an event another process wrote about it, such as the System process's GPU memory event.
            if (!halted && data.ProcessID == ProcessId && provider != XamlProvider.KernelProcess)
            {
                launch.ProcessEvent(data.TimeStampRelativeMSec);
            }
        }
        catch (Exception error)
        {
            failure ??= error;
            Halt();
        }
    }

    // DLL events go straight to the pipeline: a hard fault held until its thread's process was known arrives after later
    // events, and the DLLs tab orders them by Qpc, so they are not counted as out of order.
    private void OnCapturedEvent(ProfilerEvent profilerEvent)
    {
        if (halted) return;
        try
        {
            Post(profilerEvent);
        }
        catch (Exception error)
        {
            failure ??= error;
            Halt();
        }
    }

    private void PostInTimeOrder(ProfilerEvent profilerEvent)
    {
        if (profilerEvent.TimestampQpc < lastQpc)
        {
            Interlocked.Increment(ref outOfOrderEvents);
        }

        lastQpc = profilerEvent.TimestampQpc;
        Post(profilerEvent);
    }

    // An event of a launcher provider from another process: LaunchWatcher delivers it if it's the launcher's and part of
    // the launch.
    private void OnOtherProcessEvent(TraceEvent data, MarkerProvider marker)
    {
        if (halted)
        {
            return;
        }

        try
        {
            launch.OtherProcessEvent(data, marker);
        }
        catch (Exception error)
        {
            failure ??= error;
            Halt();
        }
    }

    // LaunchWatcher delivers the launcher's events also from the kernel's process events and Complete.
    private void PostLauncherEvent(ProfilerEvent profilerEvent)
    {
        try
        {
            Post(profilerEvent);
        }
        catch (Exception error)
        {
            failure ??= error;
            Halt();
        }
    }

    // Whether the samples still awaiting their stacks are stored when the reading ends: at the trace's end or its damage,
    // and on Stop, which keeps the samples read before it as it keeps the events, but not after a failure.
    internal static bool FlushesPendingSamples(bool halted, bool stopRequested, bool failed) => !halted || (stopRequested && !failed);

    // A CPU sample of the process with its stack. Waits while the writer is behind, as events do.
    private void OnSample(CompletedSample sample)
    {
        if (halted && !draining)
        {
            return;
        }

        try
        {
            writer.PostSample(sample, wait: true);
        }
        catch (Exception error)
        {
            failure ??= error;
            draining = false;
            Halt();
        }
    }

    // Waits while the pipeline is full, also after Stop: the events already queued are processed before the file is
    // closed anyway. An event that could not be processed or stored ends the reading.
    private void Post(ProfilerEvent profilerEvent)
    {
        if (!halted && (writer.Failure is not null || !pipeline.PostBlocking(profilerEvent)))
        {
            Halt();
        }
    }

    // TraceEvent skips the rest of the events it has read and returns from Process.
    private void Halt()
    {
        halted = true;
        source.StopProcessing();
    }

    private void Finish(bool readAll)
    {
        try
        {
            changed.Dispose();
            source.Dispose();
        }
        catch (Exception error)
        {
            failure ??= error;
        }

        try
        {
            // Processes the events already queued, so no event posted is discarded.
            pipeline.Dispose();
        }
        catch (Exception error)
        {
            failure ??= error;
        }

        failure ??= pipeline.Failure ?? writer.Failure;
        var final = failure is not null ? TraceReplayState.Failed : readAll ? TraceReplayState.Finished : TraceReplayState.Stopped;
        try
        {
            var sampling = stacks.Summary;
            writer.SetCpuSampling(sampling, StackSampleCollector.TraceNote(sampling));
            if (kernelFlags.ImagesRecorded)
            {
                writer.MarkImageCaptureEnabled();
            }

            if (kernelFlags.HardFaultsRecorded)
            {
                writer.MarkHardFaultCaptureEnabled();
            }

            writer.Close(final switch
            {
                TraceReplayState.Finished => "End of trace",
                TraceReplayState.Stopped => "Stopped",
                _ => "Reading the trace failed"
            }, Volatile.Read(ref lostEvents), 0,
                final == TraceReplayState.Finished && !replacedEvents.Any ? clock?.EndQpc(readQpc) : null);
        }
        catch (Exception error)
        {
            failure ??= error;
        }

        failure ??= writer.Failure;
        if (failure is not null)
        {
            final = TraceReplayState.Failed;
        }
        else if (final == TraceReplayState.Finished)
        {
            Volatile.Write(ref readMilliseconds, Math.Max(Volatile.Read(ref readMilliseconds), durationMilliseconds));
        }

        Volatile.Write(ref state, (int)final);
        try
        {
            RaiseChanged();
        }
        finally
        {
            completion.TrySetResult();
        }
    }

    private void OnInterval()
    {
        if (State is TraceReplayState.Reading or TraceReplayState.Stopping)
        {
            RaiseChanged();
        }
    }

    // Changed is raised on the timer and reader threads, where an exception would end the process.
    private void RaiseChanged()
    {
        try
        {
            Changed?.Invoke(this, EventArgs.Empty);
        }
        catch (Exception error)
        {
            Trace.TraceError($"A trace reading Changed handler failed: {error}");
        }
    }
}
