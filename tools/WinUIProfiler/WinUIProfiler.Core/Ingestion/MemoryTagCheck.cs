// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Buffers.Binary;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

namespace WinUIProfiler.Engine.Ingestion;

// Reads the allocation tags again after the process has described its objects. A block that was freed in between, even if another one
// took its address, has no tag or a different one. The process keeps running, so each part is read until it is the same twice.
// The layout is version 1 of the allocation tag format, see TagTables.cpp in WinUIProfiler.Native.
internal static class MemoryTagCheck
{
    // False if any of it is outside the working set or can't be read.
    internal delegate bool Reader(ulong address, Span<byte> buffer);

    private const ulong Magic = 0x3142415447415441; // "ATAGTAB1"
    private const int HeaderBytes = 128, ShardBytes = 40, Attempts = 8, Page = 4096;
    private const uint IndexedFlag = 1, MibFlag = 2, InnerKind = 3;
    private const long MaximumBytes = 256L << 20;

    // An item for each entry of the walk: true if the tag is not there anymore, is different or could not be read.
    internal static (bool[] Changed, long Unreadable) Run(NativeTags tags, Reader read, CancellationToken token)
    {
        var left = MaximumBytes;
        var unreadable = 0L;
        var current = new HashSet<(uint Table, ulong Address, ulong Bytes, bool Indexed, uint Site)>();
        for (var i = 0; i < tags.Tables.Length; i++) unreadable += ReadTable((uint)i, tags.Tables[i].Address, read, current, ref left, token);

        var firstSites = new Dictionary<uint, uint>();
        for (var i = 0; i < tags.Sites.Length; i++) firstSites.TryAdd(tags.Sites[i].Table, (uint)i);
        var changed = new bool[tags.Entries.Length];
        for (var i = 0; i < changed.Length; i++)
        {
            var entry = tags.Entries[i];
            var indexed = entry.Site != LedgerTagEntry.NoSite;
            var site = indexed ? entry.Site - firstSites.GetValueOrDefault(entry.Table) :
                entry.Caller == 0 ? 0 : unchecked((uint)(entry.Caller - tags.Tables[entry.Table].Module));
            changed[i] = !current.Contains((entry.Table, entry.Address, entry.Bytes, indexed, site));
        }

        return (changed, unreadable);
    }

    // Returns how many shards could not be read, at least 1 for a table without a valid header.
    private static long ReadTable(uint index, ulong address, Reader read, HashSet<(uint, ulong, ulong, bool, uint)> result, ref long left, CancellationToken token)
    {
        Span<byte> header = stackalloc byte[HeaderBytes];
        if (address == 0 || !read(address, header) || BinaryPrimitives.ReadUInt64LittleEndian(header) != Magic ||
            BinaryPrimitives.ReadUInt16LittleEndian(header[8..]) != 1) return 1;
        var (size, count, stride, entrySize) = (Int(header, 12), Int(header, 24), Int(header, 28), Int(header, 32));
        if (size is < HeaderBytes or > 4096 || count is 0 or > 4096 || stride is < 64 or > 4096 || entrySize is < 16 or > 4096) return 1;
        var failed = 0L;
        for (uint i = 0; i < count; i++)
        {
            token.ThrowIfCancellationRequested();
            if (!ReadShard(index, address + size + i * (ulong)stride, (int)entrySize, read, result, ref left)) failed++;
        }

        return failed;
    }

    private static bool ReadShard(uint table, ulong address, int entrySize, Reader read, HashSet<(uint, ulong, ulong, bool, uint)> result, ref long left)
    {
        Span<byte> before = stackalloc byte[ShardBytes], after = stackalloc byte[ShardBytes];
        for (var attempt = 0; attempt < Attempts; attempt++)
        {
            if (attempt != 0) Thread.Sleep(1);
            if (!read(address, before)) return false;
            var active = Int(before, 4);
            if ((Int(before, 0) & 1) != 0 || active > 1) continue;
            var buffer = before[(8 + 16 * (int)active)..];
            var entries = BinaryPrimitives.ReadUInt64LittleEndian(buffer);
            var length = Int(buffer, 8) * (long)entrySize;
            if (entries == 0 || length == 0) return true;
            if (length > left) return false;
            left -= length;
            var data = new byte[length];
            // Pages outside the working set stay zero: the walk has no entries from them, or they left since and count as changed.
            // The buffer can be freed while it is read. The shard shows this.
            for (var offset = 0; offset < data.Length;)
            {
                var part = data.AsSpan(offset, (int)Math.Min(data.Length - offset, Page - (long)((entries + (ulong)offset) % Page)));
                if (!read(entries + (ulong)offset, part)) part.Clear();
                offset += part.Length;
            }

            if (!read(address, after) || !before.SequenceEqual(after)) continue;
            for (var offset = 0; offset < data.Length; offset += entrySize)
            {
                var entry = data.AsSpan(offset, 16);
                var tagged = BinaryPrimitives.ReadUInt64LittleEndian(entry);
                var flags = (uint)(tagged & 15);
                if (tagged == 0 || flags >> 2 == InnerKind) continue;
                result.Add((table, tagged & ~15UL, (flags & MibFlag) != 0 ? (ulong)Int(entry, 8) << 20 : Int(entry, 8), (flags & IndexedFlag) != 0, Int(entry, 12)));
            }

            return true;
        }

        return false;
    }

    private static uint Int(ReadOnlySpan<byte> data, int offset) => BinaryPrimitives.ReadUInt32LittleEndian(data[offset..]);
}
