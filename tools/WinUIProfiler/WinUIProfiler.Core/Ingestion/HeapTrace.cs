// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using Microsoft.Diagnostics.Tracing.Parsers.Kernel;
using Microsoft.Diagnostics.Tracing.Session;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Ingestion;

// Records the call stack of every heap allocation of one process. The process must be suspended at its start, or the blocks
// allocated before this have no stack. Turning this on by PID changes no setting that outlives the process and the ETW session.
[SupportedOSPlatform("windows")]
internal sealed class HeapTrace : IDisposable
{
    private static readonly TimeSpan MaximumWait = TimeSpan.FromSeconds(4);
    private readonly TraceEventSession session;
    private readonly HeapAllocationMap map = new();
    private readonly Task pump;
    private volatile string? failure;

    // Windows runs one heap trace at a time; a second one fails with ERROR_ALREADY_EXISTS.
    internal static bool IsBusy(Exception error) => error.HResult == unchecked((int)0x800700B7);

    internal static string StartProblem(Exception error) => error switch
    {
        UnauthorizedAccessException => "Recording call stacks needs an administrator or a member of the Performance Log Users group.",
        _ when IsBusy(error) => "Another program is recording heap call stacks, and Windows allows only one at a time.",
        _ => $"Recording call stacks could not start: {error.Message}"
    };

    internal HeapTrace(int processId)
    {
        LiveEtwSource.StopAbandonedSessions();
        session = new($"{LiveEtwSource.SessionPrefix}{Environment.ProcessId}-{Guid.NewGuid():N}") { StopOnDispose = true, BufferSizeMB = 128 };
        try
        {
            session.EnableWindowsHeapProvider(processId); // must come before Source, which starts the session
            var source = session.Source;
            var heap = new HeapTraceProviderTraceEventParser(source);
#pragma warning disable CS0618 // Stack events name their allocation by its raw QPC time.
            heap.HeapTraceAlloc += item =>
            {
                if (item.ProcessID == processId) map.Allocated(item.ThreadID, item.TimeStampQPC, (ulong)item.AllocAddress, (ulong)item.AllocSize);
            };
            heap.HeapTraceReAlloc += item =>
            {
                if (item.ProcessID != processId) return;
                map.Freed(item.TimeStampQPC, (ulong)item.OldAllocAddress);
                map.Allocated(item.ThreadID, item.TimeStampQPC, (ulong)item.NewAllocAddress, (ulong)item.NewAllocSize);
            };
            heap.HeapTraceFree += item =>
            {
                if (item.ProcessID == processId) map.Freed(item.TimeStampQPC, (ulong)item.FreeAddress);
            };
#pragma warning restore CS0618
            source.Kernel.StackWalkStack += item =>
            {
                if (item.ProcessID != processId) return;
                var frames = new ulong[item.FrameCount];
                for (var index = 0; index < frames.Length; index++) frames[index] = item.InstructionPointer(index);
                map.Stack(item.ThreadID, item.EventTimeStampQPC, frames);
            };
            pump = Task.Factory.StartNew(() =>
            {
                try
                {
                    source.Process();
                }
                catch (Exception error) when (error is not OutOfMemoryException)
                {
                    Trace.TraceError($"Reading heap events stopped: {error}");
                    failure = $"Reading heap events stopped: {error.Message}";
                }
            }, CancellationToken.None, TaskCreationOptions.LongRunning, TaskScheduler.Default);
        }
        catch
        {
            session.Dispose();
            throw;
        }
    }

    internal void Hold() => map.Hold();
    internal void Release() => map.Release();

    // The blocks as they were at qpc, a time at which the target was suspended.
    internal async Task<HeapStackSnapshot> TakeAsync(long qpc, CancellationToken token)
    {
        var started = Stopwatch.GetTimestamp();
        var quiet = 0;
        var seen = map.Events;
        // A later event proves that all earlier ones have arrived. An idle app may not write one, so silence also ends the wait.
        while (map.LatestQpc <= qpc && quiet < 3 && failure is null && Stopwatch.GetElapsedTime(started) < MaximumWait)
        {
            session.Flush();
            await Task.Delay(250, token).ConfigureAwait(false);
            quiet = map.Events == seen ? quiet + 1 : 0;
            seen = map.Events;
        }

        var snapshot = map.Take(qpc, session.EventsLost);
        return failure is { } problem ? snapshot with { Problem = problem } : snapshot;
    }

    public void Dispose()
    {
        session.Dispose();
        if (!pump.Wait(TimeSpan.FromSeconds(5))) Trace.TraceWarning("Reading heap events did not stop in time.");
    }
}