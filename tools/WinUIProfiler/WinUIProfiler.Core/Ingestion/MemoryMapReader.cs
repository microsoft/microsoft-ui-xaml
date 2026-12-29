// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using Microsoft.Diagnostics.Tracing;
using Microsoft.Diagnostics.Tracing.Session;
using Microsoft.Win32.SafeHandles;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Ingestion;

// Asks the DLLs of a process which objects use their memory. This must come after the walk: it turns on their events, which allocate.
// The events come to a trace session of their own, so what the live session records does not change, and they stop with it.
[SupportedOSPlatform("windows")]
internal static class MemoryMapReader
{
    private const uint VmRead = 0x10, QueryLimitedInformation = 0x1000, Synchronize = 0x100000;
    private static readonly TimeSpan MaximumWait = TimeSpan.FromSeconds(5); // a UI thread that is busy for longer does not answer
    private const int MaximumEvents = 500_000;
    private const long MaximumEventBytes = 64L << 20;

    // The DLLs that have allocation tags and so must describe their objects. The profiler asks no others.
    internal static unsafe string[] Tagged(NativeLedgerCapture native)
    {
        var tables = native.Tags.Tables.Select(table => table.Module).ToHashSet();
        var files = new List<string>();
        foreach (var mapping in native.Mappings.Where(mapping => tables.Contains(mapping.Address))) files.Add(Path.GetFileName(new string(mapping.Path)));
        return [.. files.Where(file => MemoryMap.Producers.Contains(file, StringComparer.OrdinalIgnoreCase))
            .Distinct(StringComparer.OrdinalIgnoreCase)];
    }

    internal static async Task<MemoryObjectCapture> ReadAsync(ProcessInstanceKey target, NativeTags tags, string[] tagged, CancellationToken token)
    {
        using var process = OpenProcess(VmRead | QueryLimitedInformation | Synchronize, false, target.ProcessId);
        if (process.IsInvalid) throw new Win32Exception(Marshal.GetLastWin32Error(), "The process could not be opened.");
        if (!GetProcessTimes(process, out var created, out _, out _, out _)) throw new Win32Exception(Marshal.GetLastWin32Error());
        if (target.CreationTimeFileTime is { } expected && expected != created) throw new InvalidOperationException("The process exited.");

        var (events, request, problems) = await CollectAsync(process, checked((int)target.ProcessId), tagged, token).ConfigureAwait(false);
        // Only now, so that a block freed while the objects were read is not counted for its old object.
        var (changed, unreadable) = MemoryTagCheck.Run(tags, (address, buffer) => Read(process, address, buffer), token);
        var graph = MemoryMapAssembler.Assemble(events, tagged, request, token: token);
        if (problems.Length != 0) graph = graph with { Notes = [.. graph.Notes, .. problems] };
        if (unreadable != 0)
        {
            graph = graph with { Notes = [.. graph.Notes, $"{unreadable:N0} parts of the allocation tag tables could not be read again. Their memory is not counted for objects."] };
        }

        return new(graph, changed);
    }

    private static async Task<(MemoryMapEvent[] Events, long Request, string[] Problems)> CollectAsync(SafeProcessHandle process, int processId, string[] tagged,
        CancellationToken token)
    {
        using var session = new TraceEventSession($"{LiveEtwSource.SessionPrefix}{Environment.ProcessId}-{Guid.NewGuid():N}") { StopOnDispose = true, BufferSizeMB = 64 };
        Guid[] providers = [.. new[]
        {
            (Id: MemoryMap.XamlProvider, Wanted: tagged.Any(IsXaml)), (Id: MemoryMap.CompositorProvider, Wanted: tagged.Any(file => !IsXaml(file)))
        }.Where(item => item.Wanted).Select(item => item.Id)];
        void Enable(Guid provider) => session.EnableProvider(provider, TraceEventLevel.Informational, MemoryMap.Keyword,
            new TraceEventProviderOptions { ProcessIDFilter = [processId] });

        foreach (var provider in providers) Enable(provider);
        var events = new List<MemoryMapEvent>();
        var request = Stopwatch.GetTimestamp();
        var progress = new MemoryMapAssembler.Progress(tagged, request);
        long bytes = 0, malformed = 0;
        var full = false;
        string? failure = null;
        var source = session.Source;
        source.Dynamic.All += data =>
        {
            if (data.ProcessID != processId || !providers.Contains(data.ProviderGuid) || !data.EventName.StartsWith(MemoryMap.EventPrefix, StringComparison.Ordinal)) return;
#pragma warning disable CS0618 // The request is compared with the raw QPC time.
            var time = data.TimeStampQPC;
#pragma warning restore CS0618
            var name = data.EventName.Split('/')[0];
            if (!MemoryMap.IsKnown(name)) return;
            // Not data.PayloadByName: it can read past the end of an event whose text has no end.
            var item = MemoryMap.Decode(name, time, data.EventData());
            lock (events)
            {
                if (full) return;
                if (item is null)
                {
                    malformed++;
                    return;
                }

                bytes += data.EventDataLength;
                full = events.Count == MaximumEvents || bytes > MaximumEventBytes;
                if (full) return;
                events.Add(item);
                progress.Add(item);
            }
        };
        var pump = Task.Factory.StartNew(() =>
        {
            try
            {
                source.Process();
            }
            catch (Exception error) when (error is not OutOfMemoryException)
            {
                Trace.TraceError($"Reading memory objects stopped: {error}");
                Volatile.Write(ref failure, $"Reading the objects stopped: {error.Message}");
            }
        }, CancellationToken.None, TaskCreationOptions.LongRunning, TaskScheduler.Default);
        var problems = new List<string>();
        try
        {
            foreach (var provider in providers)
            {
                try
                {
                    session.CaptureState(provider, MemoryMap.Keyword);
                }
                finally
                {
                    Enable(provider); // the request drops the filter
                }
            }

            var started = Stopwatch.GetTimestamp();
            while (true)
            {
                session.Flush();
                await Task.Delay(50, token).ConfigureAwait(false);
                lock (events)
                {
                    if (progress.Done || full) break;
                }

                var problem = Volatile.Read(ref failure) ?? (WaitForSingleObject(process, 0) == 0 ? "The process exited." :
                    Stopwatch.GetElapsedTime(started) > MaximumWait ? $"Not everything answered within {MaximumWait.TotalSeconds:0} seconds." : null);
                if (problem is null) continue;
                problems.Add(problem);
                break;
            }

            if (session.EventsLost is > 0 and var lost) problems.Add($"Windows lost {lost:N0} events.");
        }
        finally
        {
            session.Dispose(); // ends the pump
            if (!pump.Wait(TimeSpan.FromSeconds(5), CancellationToken.None)) Trace.TraceWarning("Reading memory objects did not stop in time.");
        }

        lock (events)
        {
            if (malformed != 0) problems.Add($"{malformed:N0} events could not be read.");
            if (full) problems.Add($"There were too many events. Only the first {events.Count:N0} were used.");
            return ([.. events], request, [.. problems]);
        }
    }

    private static bool IsXaml(string file) => file.Equals("Microsoft.ui.xaml.dll", StringComparison.OrdinalIgnoreCase);

    private static unsafe bool Read(SafeProcessHandle process, ulong address, Span<byte> buffer)
    {
        fixed (byte* data = buffer)
        {
            return ReadProcessMemory(process, (nuint)address, data, (nuint)buffer.Length, out var read) && read == (nuint)buffer.Length;
        }
    }

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern SafeProcessHandle OpenProcess(uint access, [MarshalAs(UnmanagedType.Bool)] bool inheritHandle, uint processId);

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetProcessTimes(SafeProcessHandle process, out long creation, out long exit, out long kernel, out long user);

    [DllImport("kernel32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern uint WaitForSingleObject(SafeProcessHandle handle, uint milliseconds);

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern unsafe bool ReadProcessMemory(SafeProcessHandle process, nuint address, void* buffer, nuint size, out nuint read);
}
