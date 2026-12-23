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

    // The fields that identify an allocation across its events, as GraphicsIndex keys its lifetime.
    internal static (string Handle, string Qualifier) AllocationIdentityFields(int eventId) =>
        eventId >= 36 ? ("hVidMmAlloc", "hDevice") : ("hVidMmGlobalAlloc", "pDxgAdapter");

    // Gives each DxgKrnl allocation Stop to the target process whose allocation it frees. Windows writes the Stop in the
    // process that frees the allocation, which is seldom the one that created it: when a process releases an allocation
    // the GPU may still be using, the kernel frees it later on a System thread, and DWM frees an allocation shared with
    // it when it lets go of it. Such a Stop names System (4) or DWM in hProcessId, as its event header does. So this
    // keeps the identity of each allocation a target created (Start) or reported in rundown (DCStart) until its Stop,
    // and gives that Stop to the target, whichever process wrote it. A Stop of an allocation no target owns keeps the
    // process it names. Handles are reused once freed, so another process's Start of an identity a target still owns
    // ends the target's ownership, as GraphicsIndex ends the lifetime; its DCStart doesn't, as it may report the same
    // allocation. A Stop delivered before its allocation's Start, as a live session can deliver the kernel's buffers
    // out of time order, isn't matched. Not thread-safe: TraceEvent calls it on the thread that reads the events.
    internal sealed class GpuAllocationOwners
    {
        private readonly Dictionary<(bool Device, ulong Handle, ulong Qualifier), int> owners = [];

        internal int Count => owners.Count;

        // The process an allocation event (33-38) belongs to, or null when it names none. processId is the process it
        // names (hProcessId), and target whether that process's allocations are kept. handle and qualifier are the
        // values of AllocationIdentityFields; an event without a handle is not matched, as GraphicsIndex doesn't key it.
        internal int? Owner(int eventId, int? processId, bool target, ulong handle, ulong qualifier)
        {
            if (handle == 0)
            {
                return processId;
            }

            var identity = (eventId >= 36, handle, qualifier);
            if (eventId is 34 or 37)
            {
                return owners.Remove(identity, out var owner) ? owner : processId;
            }

            if (target && processId is { } creator)
            {
                owners[identity] = creator;
            }
            else if (eventId is 33 or 36)
            {
                owners.Remove(identity);
            }

            return processId;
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
    // Stop goes to the process that owns the allocation, whichever process wrote it (GpuAllocationOwners). The owners
    // kept are processId, or when reading every process, those targets accepts at the allocation's Start or DCStart
    // (every process, without targets).
    internal static void Match(TraceEventDispatcher source, int? processId, IReadOnlyCollection<MarkerProviderSettings> markers,
        Action<TraceEvent, XamlProvider, MarkerProvider?, int> match, Action<TraceEvent, MarkerProvider>? otherProcess = null,
        Func<int, TraceEvent, bool>? targets = null)
    {
        ArgumentNullException.ThrowIfNull(source);
        ArgumentNullException.ThrowIfNull(markers);
        ArgumentNullException.ThrowIfNull(match);

        var allocations = new GpuAllocationOwners();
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
                // writer's PID. An allocation's Stop goes to the target that owns the allocation, whichever process
                // wrote it; the stored event keeps its hProcessId, the writer.
                var eventId = (int)data.ID;
                if (DxgKrnlProcessField(eventId) is not { } field)
                {
                    return;
                }

                var owner = PayloadProcessId(data, field);
                if (IsAllocationEvent(eventId))
                {
                    var (handle, qualifier) = AllocationIdentityFields(eventId);
                    owner = allocations.Owner(eventId, owner, owner is { } named && IsTarget(named, data),
                        PayloadHandle(data, handle), PayloadHandle(data, qualifier));
                }

                if (owner is { } process && (processId is null || process == processId))
                {
                    match(data, XamlProvider.DxgKrnl, null, process);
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