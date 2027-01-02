// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Diagnostics.Tracing;
using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Ingestion;

// Delivers one process's events from the XAML, Direct3D11, DirectComposition and marker providers, and the kernel's GPU memory, allocation
// and window focus events for it, from a TraceEvent source (an .etl file or a live session), and the launcher providers'
// events of the process that launched it, when that is known. TraceLogging events carry their own field names and
// types. Manifest events are decoded with the manifest Windows registers for their provider: system XAML's for
// Microsoft-Windows-XAML and Microsoft-Windows-XAML-Diagnostics, whose events WinUI shares, and the kernel's for
// graphics providers and Win32k. An event that manifest does not describe is not delivered. WinUI's FrameInfo is the one shared
// event whose fields differ, so it is decoded here. A marker provider's events are decoded the same ways, or with the
// manifest an EventSource writes into the trace.
internal static class XamlEventSubscription
{
    // WINEVENT_CHANNEL_TRACELOGGING (winmeta.h). Manifest events on the same providers use other channels.
    private const int TraceLoggingChannel = 11;

    // The ID of the events an EventSource writes its manifest in; they describe its other events and are not delivered.
    private const int EventSourceManifest = 0xFFFE;

    // Microsoft-Windows-DxgKrnl VidMmProcessBudgetChange and VidMmProcessUsageChange: a process's GPU memory budget
    // and usage on one adapter and memory segment group, the values DXGI's QueryVideoMemoryInfo returns.
    private const int VidMmProcessBudgetChange = 366;
    private const int VidMmProcessUsageChange = 367;

    // Direct3D11: Device Start/Stop/DCStart (3-5), Buffer and Texture1D/2D/3D Start/Stop/DCStart (6-17),
    // and D3D11CoreCreateDevice, KMDDeviceCreate and UMDDeviceCreate Start/Stop (20-25).
    internal static bool IsDirect3D11Event(int eventId) => eventId is >= 3 and <= 17 or >= 20 and <= 25;

    // Both native creation paths use ID 1; the proxy-slot release uses ID 30. Keep each observation, not a deduplicated object.
    internal static bool IsDirectCompositionEvent(int eventId) => eventId is 1 or 30;

    // DxgKrnl AdapterAllocation Start/Stop/DCStart (33-35) and DeviceAllocation Start/Stop/DCStart (36-38)
    // name a process in hProcessId. A Stop often names the System process or DWM instead of the allocation's owner;
    // GpuAllocationOwners gives it to the owner.
    internal static string? DxgKrnlProcessField(int eventId) => eventId switch
    {
        VidMmProcessBudgetChange or VidMmProcessUsageChange => "ProcessId",
        >= 33 and <= 38 => "hProcessId",
        _ => null
    };

    internal static bool IsAllocationEvent(int eventId) => eventId is >= 33 and <= 38;

    // DxgKrnl MakeResident Start and DCStart (320, 374) and Evict (321): how often a device allocation is resident now.
    // VidMm charges a process for each device allocation it made resident, so these explain its usage (367).
    internal static bool IsResidencyEvent(int eventId) => eventId is 320 or 321 or ResidencyRundown;

    private const int ResidencyRundown = 374;

    // Whether a DxgKrnl event is about a process's GPU memory as a whole, not one allocation. Those are the events that are counted.
    internal static bool IsMemoryTotalEvent(int? eventId) =>
        eventId is not { } id || !IsAllocationEvent(id) && !IsResidencyEvent(id);

    // The fields that identify an allocation across its events, as GraphicsIndex keys its lifetime.
    internal static (string Handle, string Qualifier) AllocationIdentityFields(int eventId) =>
        eventId >= 36 ? ("hVidMmAlloc", "hDevice") : ("hVidMmGlobalAlloc", "pDxgAdapter");

    // Gives each DxgKrnl allocation Stop to the target processes whose allocation it frees. Windows writes the Stop in
    // the process that frees the allocation, which is seldom the one that created it: when a process releases an
    // allocation the GPU may still be using, the kernel frees it later on a System thread, and DWM frees an allocation
    // shared with it when it lets go of it. Such a Stop names System (4) or DWM in hProcessId, as its event header
    // does.
    // So this keeps a timeline of each allocation identity's events: every process's Starts and Stops, and the targets'
    // DCStarts (rundown). Another process's DCStart isn't kept, as it may report a target's allocation that it shares.
    // A Stop frees the allocation the identity held just before it, which the latest Start or Stop before it tells: a
    // Start began it, and the Stop goes to the Start's process if that's a target, and to the targets whose DCStarts
    // since reported it, whichever process wrote the Stop; after a Stop, or with no earlier event, only those DCStarts
    // tell who held it. A Stop that goes to no target keeps the process it names. Handles are reused once freed, so
    // another process's Start bounds the target's allocation before it. At one timestamp, a Stop comes before a Start
    // (a handle is freed before it's reused), and a DCStart after both.
    // A live session gets the kernel's buffers out of time order, by up to ReorderWindowMilliseconds (as
    // KernelSampleSession allows), so nothing is decided until a Stop is read, and each event is kept until it's older
    // than the window: a Stop is matched with every earlier event of its identity read before it. One read after it,
    // such as its allocation's Start or another process's Start that bounds the allocation, can't change the match, so
    // the Stop may be missed or go to an earlier holder of the identity. Every half window, the events older than the
    // window are forgotten unless they can still decide a later Stop: of those, an identity keeps the last Start or
    // Stop only if it's a target's Start, and one DCStart per target after it.
    // Not thread-safe: TraceEvent calls it on the thread that reads the events.
    internal sealed class GpuAllocationOwners
    {
        internal const double ReorderWindowMilliseconds = 2_000;

        private enum Phase { Start, Stop, Rundown }

        private readonly record struct Identity(bool Device, ulong Handle, ulong Qualifier);

        // Process is the process a Start or DCStart names, and Target whether it's a target.
        private readonly record struct Observation(double Time, Phase Phase, int? Process, bool Target);

        private readonly Dictionary<Identity, List<Observation>> timelines = [];

        // The identities with events not yet older than the window, which the next sweep looks at.
        private readonly HashSet<Identity> recent = [];
        private readonly List<Identity> swept = [];
        private double latest = double.MinValue;
        private double nextSweep = double.MinValue;

        internal int Identities => timelines.Count;

        internal int Observations => timelines.Values.Sum(timeline => timeline.Count);

        // Fills owners with the processes an allocation event (33-38) at milliseconds belongs to: for a Stop, the
        // targets that held the allocation it frees, if any; otherwise the process the event names (processId, its
        // hProcessId), if valid. target is whether that process is a target. handle and qualifier are the values of
        // AllocationIdentityFields; an event without a handle is not matched, as GraphicsIndex doesn't key it.
        internal void Owners(int eventId, int? processId, bool target, ulong handle, ulong qualifier,
            double milliseconds, List<int> owners)
        {
            owners.Clear();
            if (handle != 0)
            {
                latest = Math.Max(latest, milliseconds);
                if (latest >= nextSweep)
                {
                    Sweep();
                    nextSweep = latest + ReorderWindowMilliseconds / 2;
                }

                var identity = new Identity(eventId >= 36, handle, qualifier);
                var phase = (Phase)((eventId - 33) % 3);
                if (phase == Phase.Stop)
                {
                    Holders(identity, milliseconds, owners);
                }

                if (phase != Phase.Rundown || target && processId is not null)
                {
                    Record(identity, new(milliseconds, phase, processId, target && processId is not null));
                }
            }

            if (owners.Count == 0 && processId is { } named)
            {
                owners.Add(named);
            }
        }

        // The targets that held the identity's allocation just before stop.
        private void Holders(Identity identity, double stop, List<int> holders)
        {
            if (!timelines.TryGetValue(identity, out var timeline))
            {
                return;
            }

            var index = timeline.Count - 1;
            while (index >= 0 && timeline[index].Time >= stop)
            {
                index--;
            }

            for (; index >= 0; index--)
            {
                var observation = timeline[index];
                if (observation.Phase == Phase.Rundown)
                {
                    if (!holders.Contains(observation.Process!.Value))
                    {
                        holders.Add(observation.Process.Value);
                    }

                    continue;
                }

                if (observation is { Phase: Phase.Start, Target: true, Process: { } creator })
                {
                    holders.Remove(creator);
                    holders.Insert(0, creator);
                }

                return;
            }
        }

        // At one timestamp, a Stop comes before a Start, and a DCStart after both.
        private static int Rank(Phase phase) => phase switch
        {
            Phase.Stop => 0,
            Phase.Start => 1,
            _ => 2
        };

        private void Record(Identity identity, Observation observation)
        {
            if (!timelines.TryGetValue(identity, out var timeline))
            {
                timelines[identity] = timeline = [];
            }

            var index = timeline.Count;
            while (index > 0 && (timeline[index - 1].Time > observation.Time ||
                timeline[index - 1].Time == observation.Time &&
                Rank(timeline[index - 1].Phase) > Rank(observation.Phase)))
            {
                index--;
            }

            timeline.Insert(index, observation);
            recent.Add(identity);
        }

        // Every event that can still be read is at or after cutoff, so the last Start or Stop before it ends what an
        // earlier event can decide.
        private void Sweep()
        {
            var cutoff = latest - ReorderWindowMilliseconds;
            swept.Clear();
            swept.AddRange(recent);
            foreach (var identity in swept)
            {
                if (!timelines.TryGetValue(identity, out var timeline))
                {
                    recent.Remove(identity);
                    continue;
                }

                var old = 0;
                while (old < timeline.Count && timeline[old].Time < cutoff)
                {
                    old++;
                }

                var last = old - 1;
                while (last >= 0 && timeline[last].Phase == Phase.Rundown)
                {
                    last--;
                }

                // Keeps the last Start or Stop if it's a target's Start, and one DCStart per target after it.
                var kept = 0;
                for (var index = last >= 0 && timeline[last] is { Phase: Phase.Start, Target: true } ? last : last + 1;
                    index < old; index++)
                {
                    var observation = timeline[index];
                    if (observation.Phase == Phase.Rundown && Reported(timeline, kept, observation.Process))
                    {
                        continue;
                    }

                    timeline[kept++] = observation;
                }

                timeline.RemoveRange(kept, old - kept);
                if (timeline.Count == 0)
                {
                    timelines.Remove(identity);
                }

                if (timeline.Count == kept)
                {
                    recent.Remove(identity);
                }
            }
        }

        private static bool Reported(List<Observation> timeline, int count, int? process)
        {
            for (var index = 0; index < count; index++)
            {
                if (timeline[index] is { Phase: Phase.Rundown } reported && reported.Process == process)
                {
                    return true;
                }
            }

            return false;
        }
    }

    // Finds the target process of each residency rundown event (374). Its header names the process that asked for the rundown
    // and it has no process field, so the allocation's own rundown event (38) tells the owner. Its creation (36) doesn't: CSRSS
    // makes a window's surface in the app's name and is charged for it. After a creation, 320 and 321 tell all there is to
    // know, so rundown events are dropped until a 38 names the owner. Kernel buffers can arrive out of order, so an event whose allocation isn't known yet is kept for the reorder window.
    // Not thread-safe: TraceEvent calls it on the thread that reads the events.
    internal sealed class ResidencyOwners<T>
    {
        // Null drops the events: the process isn't a target, or only the creation was seen.
        private readonly Dictionary<ulong, (int? Target, double Time)> owners = [];
        private readonly Dictionary<ulong, (T Event, double Time)> waiting = [];
        private double nextSweep = double.MinValue;

        internal int Waiting => waiting.Count;

        // An allocation was created or reported. Returns whether an event was waiting for it.
        internal bool Allocated(ulong allocation, int? target, double milliseconds, out T? waited)
        {
            waited = default;
            if (allocation == 0 || owners.TryGetValue(allocation, out var known) && known.Time > milliseconds) return false;
            owners[allocation] = (target, milliseconds);
            if (!waiting.Remove(allocation, out var found) || target is null) return false;
            waited = found.Event;
            return true;
        }

        internal void Freed(ulong allocation, double milliseconds)
        {
            if (owners.TryGetValue(allocation, out var known) && known.Time <= milliseconds) owners.Remove(allocation);
        }

        // The process to give the event to, or null. copy is called when the event has to wait.
        internal int? Reported(ulong allocation, double milliseconds, Func<T> copy)
        {
            if (allocation == 0) return null;
            if (milliseconds >= nextSweep)
            {
                foreach (var old in waiting.Where(item => item.Value.Time < milliseconds - GpuAllocationOwners.ReorderWindowMilliseconds)
                    .Select(item => item.Key).ToArray()) waiting.Remove(old);
                nextSweep = milliseconds + GpuAllocationOwners.ReorderWindowMilliseconds / 2;
            }

            if (owners.TryGetValue(allocation, out var known)) return known.Target;
            waiting[allocation] = (copy(), milliseconds);
            return null;
        }
    }

    // Microsoft-Windows-Win32k's one event with the Focus keyword (0x2000): a window focus change, with the thread
    // that lost focus and the one that got it.
    internal const int FocusChange = 2;

    // Microsoft-Windows-XAML FrameInfo, version 0. WinUI writes one 4-byte Boolean, Value, which is whether the frame
    // drew (TraceFrameInfo in xcpcore.cpp). System XAML's manifest describes four UInt32 fields instead.
    private const int FrameInfo = 64;

    // LauncherProcessId is the process that launched the target, whose events from the launcher providers
    // (MarkerProviderSettings.Launcher) are delivered too.
    internal static void Subscribe(TraceEventDispatcher source, int? processId, IReadOnlyCollection<MarkerProviderSettings> markers,
        Action<ProfilerEvent> sink, int? launcherProcessId = null)
    {
        ArgumentNullException.ThrowIfNull(sink);
        Match(source, processId, markers, (data, provider, marker, owner) => sink(Capture(data, provider, marker, owner)),
            launcherProcessId is not { } launcher ? null : (data, marker) =>
            {
                if (data.ProcessID == launcher)
                {
                    sink(Capture(data, XamlProvider.Marker, marker, launcher));
                }
            });
    }

    internal static void SubscribeProcesses(TraceEventDispatcher source, IReadOnlyDictionary<int, long?> processes,
        IReadOnlyCollection<MarkerProviderSettings> markers, Action<ProfilerEvent> sink, int? launcherProcessId)
    {
        var launcherProviders = markers.Where(marker => marker.Launcher).Select(marker => marker.Provider.Id).ToHashSet();
        Match(source, null, markers, (data, provider, marker, owner) =>
        {
            if (MatchesProcess(processes, owner, data.TimeStamp.ToFileTimeUtc()) ||
                owner == launcherProcessId && marker is not null && launcherProviders.Contains(marker.Id))
            {
                sink(Capture(data, provider, marker, owner));
            }
        }, targets: (owner, data) => MatchesProcess(processes, owner, data.TimeStamp.ToFileTimeUtc()));
    }

    internal static bool MatchesProcess(IReadOnlyDictionary<int, long?> processes, int processId, long eventFileTime) =>
        processes.TryGetValue(processId, out var created) && (created is null || eventFileTime >= created);

    // Calls match for each event Subscribe delivers, with its provider (and for a marker event, the marker provider) and
    // the process it belongs to, without copying it. TraceEvent reuses the event object after the call. A marker provider
    // that is a built-in provider is not read again. For one process, otherProcess, if given, gets the
    // events of the launcher providers (MarkerProviderSettings.Launcher) from every other process. A GPU allocation's
    // Stop goes to the targets that held the allocation, whichever process wrote it (GpuAllocationOwners). The targets
    // are processId, or when reading every process, those targets accepts (every process, without targets).
    internal static void Match(TraceEventDispatcher source, int? processId, IReadOnlyCollection<MarkerProviderSettings> markers,
        Action<TraceEvent, XamlProvider, MarkerProvider?, int> match, Action<TraceEvent, MarkerProvider>? otherProcess = null,
        Func<int, TraceEvent, bool>? targets = null)
    {
        ArgumentNullException.ThrowIfNull(source);
        ArgumentNullException.ThrowIfNull(markers);
        ArgumentNullException.ThrowIfNull(match);

        var allocations = new GpuAllocationOwners();
        var owners = new List<int>();
        var residency = new ResidencyOwners<TraceEvent>();
        bool IsTarget(int process, TraceEvent data) =>
            processId is { } target ? process == target : targets?.Invoke(process, data) ?? true;

        var markerIds = new Dictionary<Guid, MarkerProviderSettings>();
        foreach (var marker in markers.Where(marker => !XamlProviders.IsBuiltIn(marker.Provider.Id)))
        {
            markerIds.TryAdd(marker.Provider.Id, marker);
        }

        IgnoreOtherProviders(source, markerIds);
        source.Dynamic.All += data =>
        {
            if (data.ProviderGuid == XamlProviders.DirectComposition)
            {
                if (IsDirectCompositionEvent((int)data.ID) && (processId is null || data.ProcessID == processId))
                {
                    match(data, XamlProvider.DirectComposition, null, data.ProcessID);
                }

                return;
            }

            if (data.ProviderGuid == XamlProviders.Direct3D11)
            {
                if (IsDirect3D11Event((int)data.ID) && (processId is null || data.ProcessID == processId))
                {
                    match(data, XamlProvider.Direct3D11, null, data.ProcessID);
                }

                return;
            }

            if (data.ProviderGuid == XamlProviders.DxgKrnl)
            {
                // The System process writes some of a process's rows, such as those written when it exits, so the
                // payload names the process, not the event header; a missing or invalid one doesn't fall back to the
                // writer's PID. An allocation's Stop goes to the targets that held the allocation, whichever process
                // wrote it; the stored event keeps its hProcessId, the writer.
                var eventId = (int)data.ID;
                if (IsResidencyEvent(eventId))
                {
                    // The header of 320 and 321 names the process that is charged, which can differ from the allocation's:
                    // CSRSS makes a window's surface resident. In a rundown, it names the process that asked for it.
                    var charged = eventId != ResidencyRundown ? data.ProcessID
                        : residency.Reported(PayloadHandle(data, "pVidMmAlloc"), data.TimeStampRelativeMSec, data.Clone);
                    if (charged is { } resident && IsTarget(resident, data)) match(data, XamlProvider.DxgKrnl, null, resident);
                    return;
                }

                if (DxgKrnlProcessField(eventId) is not { } field)
                {
                    return;
                }

                var named = PayloadProcessId(data, field);
                owners.Clear();
                if (IsAllocationEvent(eventId))
                {
                    var (handle, qualifier) = AllocationIdentityFields(eventId);
                    allocations.Owners(eventId, named, named is { } writer && IsTarget(writer, data),
                        PayloadHandle(data, handle), PayloadHandle(data, qualifier), data.TimeStampRelativeMSec, owners);
                }
                else if (named is { } process)
                {
                    owners.Add(process);
                }

                foreach (var owner in owners)
                {
                    if (processId is null || owner == processId)
                    {
                        match(data, XamlProvider.DxgKrnl, null, owner);
                    }
                }

                if (eventId is 36 or 38 && named is { } holder)
                {
                    if (residency.Allocated(PayloadHandle(data, "hVidMmAlloc"), eventId == 38 && IsTarget(holder, data) ? holder : null,
                        data.TimeStampRelativeMSec, out var waited))
                    {
                        match(waited!, XamlProvider.DxgKrnl, null, holder);
                    }
                }
                else if (eventId == 37)
                {
                    residency.Freed(PayloadHandle(data, "hVidMmAlloc"), data.TimeStampRelativeMSec);
                }

                return;
            }

            if (data.ProviderGuid == XamlProviders.Win32k)
            {
                // Matched to the process by the event header's process ID.
                if ((int)data.ID == FocusChange && (processId is null || data.ProcessID == processId))
                {
                    match(data, XamlProvider.Win32k, null, data.ProcessID);
                }

                return;
            }

            if (data.ProviderGuid == XamlProviders.KernelProcess)
            {
                if ((int)data.ID is 5 or 6 && PayloadProcessId(data, "ProcessID") is { } owner &&
                    (processId is null || owner == processId))
                {
                    match(data, XamlProvider.KernelProcess, null, owner);
                }

                // A marker configuration may list Kernel-Process too; its events then reach it as marker events.
                if (!markerIds.ContainsKey(XamlProviders.KernelProcess))
                {
                    return;
                }
            }

            MarkerProviderSettings? marker = null;
            if (!XamlProviders.TryGet(data.ProviderGuid, out var provider))
            {
                if (!markerIds.TryGetValue(data.ProviderGuid, out marker) || (int)data.ID == EventSourceManifest)
                {
                    return;
                }

                provider = XamlProvider.Marker;
            }

            if (processId is { } targetProcessId && data.ProcessID != targetProcessId)
            {
                if (marker is { Launcher: true } && otherProcess is not null)
                {
                    otherProcess(data, marker.Provider);
                }

                return;
            }

            match(data, provider, marker?.Provider, data.ProcessID);
        };
    }

    // The dynamic parser asks TDH to describe each type of event that no template handles, once per type, and TDH asks
    // WMI about a classic event, such as the kernel's in a WPR trace: seconds the first time a process reads such a
    // trace. Every later event of a type TDH described is then decoded and passed to Dynamic.All. Instead, this handler
    // gives each type from another provider a template that does nothing, so the parser never sees it. It relies on how
    // TraceEvent 3.2.8 (pinned in Directory.Packages.props) works; check these when updating it:
    // - Handlers for unhandled events run in the order they were registered, so this one must be registered before
    //   anything uses source.Dynamic, which registers the parser's.
    // - A classic event's template is looked up by its task GUID and its ID plus opcode: the key of a template whose
    //   provider is that GUID and whose ID is that sum.
    // - AllEvents still sees the events of a template that does nothing; TraceReplay and ListProcesses count on it.
    // If either of the first two changes, each type goes to TDH as it did without this handler.
    private static void IgnoreOtherProviders(TraceEventDispatcher source, IReadOnlyDictionary<Guid, MarkerProviderSettings> markers)
    {
        var services = (ITraceParserServices)source;
        var ignored = new HashSet<(Guid, ushort)>();
        services.RegisterUnhandledEvent(unknown =>
        {
            // This runs inside ETW's callback, which an exception must not leave; returning false leaves the type to TDH.
            try
            {
                var classic = unknown.IsClassicProvider;
                var provider = classic ? unknown.TaskGuid : unknown.ProviderGuid;
                if (XamlProviders.IsBuiltIn(provider) || provider == XamlProviders.KernelProcess || markers.ContainsKey(provider))
                {
                    return false;
                }

                var id = (ushort)((int)unknown.ID + (classic ? (int)unknown.Opcode : 0));
                if (id == (ushort)TraceEventID.Illegal || !ignored.Add((provider, id)))
                {
                    return false;
                }

                services.RegisterEventTemplate(new IgnoredEvent(provider, id));
                return true;
            }
            catch (Exception)
            {
                return false;
            }
        });
    }

    private sealed class IgnoredEvent(Guid provider, ushort id)
        : TraceEvent(id, 0, null, Guid.Empty, 0, null, provider, null)
    {
        public override string[] PayloadNames => [];

        public override object? PayloadValue(int index) => null;

        protected override Delegate? Target
        {
            get => null;
            set { }
        }
    }

    internal static int? ProcessIdFromPayload(object? value) => value switch
    {
        int id when id > 0 => id,
        uint id when id is > 0 and <= int.MaxValue => (int)id,
        long id when id is > 0 and <= int.MaxValue => (int)id,
        ulong id when id is > 0 and <= int.MaxValue => (int)id,
        _ => null
    };

    private static int? PayloadProcessId(TraceEvent data, string field)
    {
        try
        {
            var index = data.PayloadIndex(field);
            return index < 0 ? null : ProcessIdFromPayload(data.PayloadValue(index));
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            return null;
        }
    }

    // A pointer-sized field, read as GraphicsIndex reads it; 0 when missing.
    private static ulong PayloadHandle(TraceEvent data, string field)
    {
        try
        {
            var index = data.PayloadIndex(field);
            return index < 0 ? 0 : data.PayloadValue(index) switch
            {
                ulong value => value,
                uint value => value,
                long value => unchecked((ulong)value),
                int value => unchecked((uint)value),
                _ => 0
            };
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            return 0;
        }
    }

    internal static ProfilerEvent Capture(TraceEvent data, XamlProvider provider, MarkerProvider? marker, int processId)
    {
#pragma warning disable CS0618 // The raw QPC timestamp is the clock shared by live sessions and .etl files.
        var timestampQpc = data.TimeStampQPC;
#pragma warning restore CS0618
        return new(timestampQpc, data.TimeStampRelativeMSec, processId, data.ThreadID, provider,
            (int)data.Channel == TraceLoggingChannel, data.EventName, (int)data.Opcode, CopyFields(data, provider), marker,
            (int)data.ID, data.Version);
    }

    private static EventField[] CopyFields(TraceEvent data, XamlProvider provider)
    {
        if (provider == XamlProvider.Xaml && (int)data.ID == FrameInfo && data.Version == 0 &&
            data.EventDataLength == sizeof(int))
        {
            return [new("Value", BitConverter.ToInt32(data.EventData()) != 0)];
        }

        var names = data.PayloadNames;
        var fields = new EventField[names.Length];
        for (var i = 0; i < names.Length; i++)
        {
            object? value;
            try
            {
                value = data.PayloadValue(i);
            }
            catch (Exception error) when (error is not OutOfMemoryException)
            {
                value = null;
            }

            fields[i] = new(names[i], value);
        }

        return fields;
    }
}