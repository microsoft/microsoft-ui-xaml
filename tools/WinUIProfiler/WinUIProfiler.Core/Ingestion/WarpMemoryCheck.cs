// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using Microsoft.Win32.SafeHandles;
using WinUIProfiler.Contracts;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

namespace WinUIProfiler.Engine.Ingestion;

// How many C++ objects on the heaps point into an allocation without a tag: objects of WARP, and objects of other DLLs.
internal readonly record struct WarpRegion(ulong Allocation, ulong Reserved, int WarpObjects, int OtherObjects);

// WARP, the software Direct3D device, gets its texture memory from the kernel, so no tag or call stack names it. What shows whose it is
// are the WARP objects that point into it. They are read after the walk, while the process runs, and only from pages that were resident.
internal static class WarpMemoryCheck
{
    internal delegate bool Reader(ulong address, Span<byte> buffer);
    internal delegate ulong Reservation(ulong allocation); // its reserved bytes, or 0 if it isn't private read/write memory

    internal const ulong ReservedBytes = 32UL << 20;
    internal const int MinimumObjects = 8; // fewer could be left over from freed memory
    private const int HeaderWords = 2; // WARP's allocator puts these before each object
    private const int MaximumBlock = 1 << 20;
    private const long MaximumBytes = 256L << 20;

    // The allocation that holds WARP's textures. Unclear has the allocations that WARP uses, but not clearly enough to say so.
    internal static (ulong? Found, IReadOnlySet<ulong> Unclear) Choose(IReadOnlyList<WarpRegion> regions)
    {
        var fits = regions.Where(region => region.Reserved == ReservedBytes && region.WarpObjects >= MinimumObjects).ToArray();
        ulong? found = fits is [var one] && one.WarpObjects > one.OtherObjects ? one.Allocation : null;
        return (found, regions.Where(region => region.WarpObjects > 0 && region.Allocation != found).Select(region => region.Allocation).ToHashSet());
    }

    internal static WarpRegion[] Run(NativeLedgerCapture native, Reader read, Reservation reservation, CancellationToken token)
    {
        var bases = native.Regions.Where(region => region.Category == LedgerCategory.Image).Select(region => region.Allocation).ToHashSet();
        var images = native.Mappings.Where(mapping => bases.Contains(mapping.Address))
            .Select(mapping => (mapping.Address, End: mapping.Address + mapping.Bytes, Warp: IsWarp(mapping))).OrderBy(image => image.Address).ToArray();
        if (!images.Any(image => image.Warp)) return [];

        var known = native.Tags.Entries.Select(entry => entry.Address).Concat(native.Tags.Memory.Select(memory => memory.Address)).ToHashSet();
        var candidates = native.Regions.Where(region => region.Category == LedgerCategory.Other && region.PrivateResidentBytes != 0 && !known.Contains(region.Allocation))
            .Select(region => region.Allocation).Distinct().Order().Where(allocation => reservation(allocation) == ReservedBytes).ToArray();
        if (candidates.Length == 0) return [];

        var counts = new (int Warp, int Other)[candidates.Length];
        var left = MaximumBytes;
        var buffer = new byte[MaximumBlock];
        foreach (var block in native.Blocks)
        {
            token.ThrowIfCancellationRequested();
            if (block.RequestedBytes is < (HeaderWords + 1) * sizeof(ulong) or > MaximumBlock || block.ResidentBytes != block.RequestedBytes) continue;
            var data = buffer.AsSpan(0, (int)block.RequestedBytes);
            if ((left -= data.Length) < 0) return []; // part of the evidence could mislead
            if (!read(block.Address, data)) continue;
            var words = MemoryMarshal.Cast<byte, ulong>(data);
            // An object with virtual functions starts with a pointer to its DLL's table of them.
            var own = ImageOf(words[HeaderWords]) is { Warp: true };
            if (!own && ImageOf(words[0]) is null or { Warp: true }) continue;
            for (var i = 0; i < candidates.Length; i++)
            {
                if (words.IndexOfAnyInRange(candidates[i], candidates[i] + ReservedBytes - 1) < 0) continue;
                if (own) counts[i].Warp++;
                else counts[i].Other++;
            }
        }

        (ulong Address, ulong End, bool Warp)? ImageOf(ulong address)
        {
            var i = Array.FindLastIndex(images, item => item.Address <= address);
            return i >= 0 && address < images[i].End ? images[i] : null;
        }

        // An allocation that was freed in the meantime, and maybe replaced by a smaller one, says nothing.
        return [.. candidates.Select((allocation, i) => new WarpRegion(allocation, reservation(allocation), counts[i].Warp, counts[i].Other))];
    }

    private static unsafe bool IsWarp(LedgerMapping mapping) =>
        Path.GetFileName(new string(mapping.Path)).Equals("d3d10warp.dll", StringComparison.OrdinalIgnoreCase);

    [SupportedOSPlatform("windows")]
    internal static unsafe WarpRegion[] Read(ProcessInstanceKey target, NativeLedgerCapture native, CancellationToken token)
    {
        const uint VmRead = 0x10, QueryInformation = 0x400;
        using var process = OpenProcess(VmRead | QueryInformation, false, target.ProcessId);
        if (process.IsInvalid) throw new Win32Exception(Marshal.GetLastWin32Error(), "The process could not be opened.");
        if (!GetProcessTimes(process, out var created, out _, out _, out _)) throw new Win32Exception(Marshal.GetLastWin32Error());
        if (target.CreationTimeFileTime is { } expected && expected != created) throw new InvalidOperationException("The process exited.");
        return Run(native, (address, buffer) =>
        {
            fixed (byte* data = buffer)
            {
                return ReadProcessMemory(process, (nuint)address, data, (nuint)buffer.Length, out var done) && done == (nuint)buffer.Length;
            }
        }, allocation => Reserved(process, allocation), token);
    }

    private static unsafe ulong Reserved(SafeProcessHandle process, ulong allocation)
    {
        const uint Private = 0x20000, ReadWrite = 4;
        var bytes = 0UL;
        while (bytes <= ReservedBytes && VirtualQueryEx(process, (nuint)(allocation + bytes), out var part, (nuint)sizeof(RegionInformation)) != 0 &&
            part.AllocationBase == allocation && part is { Type: Private, AllocationProtect: ReadWrite })
        {
            bytes += part.RegionSize;
        }

        return bytes;
    }

    // MEMORY_BASIC_INFORMATION of a 64-bit process
    [StructLayout(LayoutKind.Sequential)]
    private struct RegionInformation
    {
        internal ulong BaseAddress, AllocationBase;
        internal uint AllocationProtect;
        internal uint Partition;
        internal ulong RegionSize;
        internal uint State, Protect, Type, Reserved;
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
    private static extern nuint VirtualQueryEx(SafeProcessHandle process, nuint address, out RegionInformation information, nuint size);

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern unsafe bool ReadProcessMemory(SafeProcessHandle process, nuint address, void* buffer, nuint size, out nuint read);
}
