// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using WinUIProfiler.Contracts;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

namespace WinUIProfiler.Engine.Ingestion;

internal sealed record NativeLedgerCapture(ProcessInstanceKey Target, LedgerSummary Summary, string Reason, string HeapReason,
    LedgerRegion[] Regions, LedgerHeap[] Heaps, LedgerBlock[] Blocks, LedgerThread[] Threads, LedgerMapping[] Mappings,
    LedgerUnknownRange[] Unknown, NativeTags Tags);

// What modules' allocation tag tables listed. Complete is false when a limit ended the search for tables early.
// Unsearched: a table may have been missed because its pages were outside the working set.
internal sealed record NativeTags(bool Complete, LedgerTagTable[] Tables, LedgerTagEntry[] Entries, LedgerTagSite[] Sites,
    LedgerTagMemory[] Memory, bool Unsearched = false);

// Windows did not confirm that the target was resumed. Nothing more may be sent to it.
internal sealed class TargetNotResumedException(string message) : IOException(message);

// Walks a process's pages while it is briefly suspended. See WupLedger* in WinUIProfiler.Native\Exports.h.
internal static unsafe class NativeMemoryLedger
{
    internal const uint SuspendLimitMs = 2000;
    internal const ulong CopyLimitBytes = 1UL << 30;

    // Returns only after the target was resumed. Cancelling ends the walk early and then throws.
    internal static NativeLedgerCapture Capture(string libraryPath, ProcessInstanceKey target, string? ntdllPdb,
        CancellationToken token)
    {
        target.Validate();
        if (target.ProcessId == Environment.ProcessId)
        {
            throw new ArgumentException("The profiler cannot suspend itself.", nameof(target));
        }

        var identity = Request(target, LedgerVersion).Process;
        using var module = new NativeMetricLibrary(libraryPath);
        var create = module.Export<CreateLedger>("WupLedgerCreate");
        var capture = module.Export<CaptureLedger>("WupLedgerCapture");
        var abort = module.Export<LedgerAction>("WupLedgerAbort");
        var read = module.Export<ReadLedger>("WupLedgerRead");
        var close = module.Export<LedgerAction>("WupLedgerClose");
        Throw(create(out var ledger));
        try
        {
            LedgerSummary summary = default;
            fixed (char* pdb = ntdllPdb)
            {
                var request = new LedgerRequest
                {
                    Size = SizeOf<LedgerRequest>(),
                    Version = LedgerVersion,
                    Process = identity,
                    NtdllPdb = pdb,
                    CopyLimitBytes = CopyLimitBytes,
                    SuspendLimitMs = SuspendLimitMs
                };
                // Disposing the registration waits for a running abort, so the ledger is never closed under it.
                using var registration = token.Register(() => abort(ledger));
                Throw(capture(ledger, in request, &summary, SizeOf<LedgerSummary>()));
            }
            if (summary.ReleaseFailed != 0)
            {
                throw new TargetNotResumedException(
                    $"Windows did not confirm that process {target.ProcessId} was resumed after its memory was measured.");
            }

            token.ThrowIfCancellationRequested();
            if (summary.Size != SizeOf<LedgerSummary>() || summary.Version != LedgerVersion || summary.Status > 2)
            {
                throw new InvalidDataException("The native memory ledger returned an unknown format.");
            }

            RequireProcess(in summary.Process, target);
            return new(target, summary, Text(summary.Reason, LedgerSummary.TextLength),
                Text(summary.HeapReason, LedgerSummary.TextLength),
                Records<LedgerRegion>(LedgerRecordKind.Regions), Records<LedgerHeap>(LedgerRecordKind.Heaps),
                Records<LedgerBlock>(LedgerRecordKind.Blocks), Records<LedgerThread>(LedgerRecordKind.Threads),
                Records<LedgerMapping>(LedgerRecordKind.Mappings), Records<LedgerUnknownRange>(LedgerRecordKind.Unknown),
                new(summary.TagsRead != 0, Records<LedgerTagTable>(LedgerRecordKind.TagTables),
                    Records<LedgerTagEntry>(LedgerRecordKind.TagEntries), Records<LedgerTagSite>(LedgerRecordKind.TagSites),
                    Records<LedgerTagMemory>(LedgerRecordKind.TagMemory), summary.TagsRead == 2));
        }
        finally
        {
            close(ledger);
            GC.KeepAlive(module);
        }

        T[] Records<T>(LedgerRecordKind kind) where T : unmanaged
        {
            Throw(read(ledger, kind, out var records, out var count, out var size));
            if (size != Unsafe.SizeOf<T>())
            {
                throw new InvalidDataException($"The native memory ledger returned {kind} records of an unknown size.");
            }

            return count == 0 ? [] : new ReadOnlySpan<T>(records, checked((int)count)).ToArray();
        }
    }

    internal static string Text(char* text, int capacity)
    {
        var span = new ReadOnlySpan<char>(text, capacity);
        var end = span.IndexOf('\0');
        return new(end < 0 ? span : span[..end]);
    }

    internal static string Text(byte* text, int capacity)
    {
        var span = new ReadOnlySpan<byte>(text, capacity);
        var end = span.IndexOf((byte)0);
        return System.Text.Encoding.ASCII.GetString(end < 0 ? span : span[..end]);
    }

    // \Device\HarddiskVolume3\... to C:\... for each drive letter. Other paths are returned unchanged.
    internal static Func<string, string> DosPaths()
    {
        var volumes = new List<(string Device, string Drive)>();
        var buffer = stackalloc char[1024];
        foreach (var root in Environment.GetLogicalDrives())
        {
            var drive = root.TrimEnd('\\');
            if (QueryDosDevice(drive, buffer, 1024) != 0)
            {
                volumes.Add((Text(buffer, 1024) + "\\", drive + "\\"));
            }
        }

        return path =>
        {
            foreach (var (device, drive) in volumes)
            {
                if (path.StartsWith(device, StringComparison.OrdinalIgnoreCase))
                {
                    return drive + path[device.Length..];
                }
            }

            return path;
        };
    }

    private static void Throw(uint result)
    {
        if (result != 0)
        {
            throw new COMException("The native memory ledger rejected its request.", unchecked((int)result));
        }
    }

    [DllImport("kernel32.dll", EntryPoint = "QueryDosDeviceW", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern uint QueryDosDevice(string device, char* target, uint capacity);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate uint CreateLedger(out nint ledger);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate uint CaptureLedger(nint ledger, in LedgerRequest request, LedgerSummary* output, uint size);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void LedgerAction(nint ledger);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate uint ReadLedger(nint ledger, LedgerRecordKind kind, out void* records, out ulong count, out uint size);
}
