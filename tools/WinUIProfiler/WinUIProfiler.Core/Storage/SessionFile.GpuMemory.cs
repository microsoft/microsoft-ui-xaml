// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Processing;

namespace WinUIProfiler.Engine.Storage;

public static partial class SessionFile
{
    // The document needs only the snapshot's identity and times. A null path means that the snapshot has no session.
    public static GpuMemory ReadGpuMemory(string? path, TreeSnapshotDocument snapshot, CancellationToken token = default)
    {
        ArgumentNullException.ThrowIfNull(snapshot);
        static GpuMemory Missing(string reason) => new(reason, [], []);
        if (path is null || !File.Exists(path)) return Missing(GpuMemory.NoSession);
        using var connection = Open(path);
        using var transaction = connection.BeginTransaction(deferred: true);
        if (!HasView(connection, transaction, "SnapshotGpuAllocations")) return Missing(GpuMemory.NotRecorded);
        var textures = ReadTextures(connection, transaction, snapshot, token);
        switch (textures.Status)
        {
            case SnapshotTextureStatus.DifferentProcess: return Missing("The session is of another process than the snapshot.");
            case SnapshotTextureStatus.DifferentClock: return Missing("The session has another clock than the snapshot, so the two can't be matched.");
            case SnapshotTextureStatus.OutsideRecording: return Missing("The snapshot was taken before the session started.");
            case SnapshotTextureStatus.HistoryTrimmed: return Missing("The session no longer has the time of the snapshot: its oldest events were removed to stay below the size limit.");
        }

        string captureId;
        using (var command = Command(connection, transaction, "SELECT CaptureId FROM TreeSnapshots WHERE CaptureId = $id COLLATE NOCASE",
            ("$id", snapshot.CaptureId.ToString("D"))))
        {
            if (command.ExecuteScalar() is not string stored) return Missing("The session does not have this snapshot.");
            captureId = stored;
        }

        var usage = new List<GpuAdapterUsage>();
        using (var command = Command(connection, transaction, """
            SELECT Adapter, PhysicalAdapter, SegmentGroup, UsageBytes FROM SnapshotGpuUsage
            WHERE CaptureId = $id AND UsageBytes > 0
            ORDER BY UsageBytes DESC, Adapter, PhysicalAdapter, SegmentGroup
            """, ("$id", captureId)))
        {
            using var reader = command.ExecuteReader();
            while (reader.Read()) usage.Add(new(reader.GetString(0), reader.GetInt64(1), reader.GetInt64(2), reader.GetInt64(3)));
        }

        var regions = ReadPrivateRegions(connection, transaction, captureId, token);
        var descriptors = textures.Textures.ToDictionary(texture => texture.Id, texture => texture.Descriptor);
        var allocations = new List<GpuAllocation>();
        using (var command = Command(connection, transaction, """
            SELECT DeviceAllocationId, Allocation, Adapter, GlobalAllocation, CAST(SizeBytes AS INTEGER), Flags, Address, KernelResource IS NOT NULL,
                ResourceId, ResourceKind, ResourceHandle, OtherDevice
            FROM SnapshotGpuAllocations WHERE CaptureId = $id ORDER BY DeviceAllocationId
            """, ("$id", captureId)))
        {
            using var reader = command.ExecuteReader();
            while (reader.Read())
            {
                token.ThrowIfCancellationRequested();
                string? Text(int column) => reader.IsDBNull(column) ? null : reader.GetString(column);
                long? Number(int column) => reader.IsDBNull(column) ? null : reader.GetInt64(column);
                var bytes = Number(4);
                ulong? address = Text(6) is { } text ? ulong.Parse(text.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture) : null;
                var resource = Number(8);
                allocations.Add(new(reader.GetInt64(0), reader.GetString(1), Text(2) ?? "", Text(3), bytes, Number(5),
                    address, reader.GetInt64(7) != 0, resource, Text(9), Text(10),
                    resource is { } id ? descriptors.GetValueOrDefault(id) : null, reader.GetInt64(11) != 0,
                    address is { } start && bytes is > 0 and var length ? ResidentIn(regions, start, length) : 0));
            }
        }

        if (usage.Count == 0 && allocations.Count == 0) return Missing(GpuMemory.NoUsage);
        using var later = Command(connection, transaction, "SELECT EXISTS (SELECT 1 FROM Events WHERE Qpc > $qpc)", ("$qpc", snapshot.EndQpc));
        return new(null, usage, allocations)
        {
            Trimmed = textures.Trimmed,
            StillArriving = textures.RecordingActive && (long)later.ExecuteScalar()! == 0,
            LostEvents = (textures.LostByEtw ?? 0) + (textures.DroppedByProfiler ?? 0)
        };
    }

    private static List<(ulong Address, long Bytes, long Private)> ReadPrivateRegions(SqliteConnection connection, SqliteTransaction transaction,
        string captureId, CancellationToken token)
    {
        var regions = new List<(ulong, long, long)>();
        if (Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'MemoryRegions'", transaction) == 0) return regions;
        using var command = Command(connection, transaction, """
            SELECT r.Address, r.Bytes, r.PrivateResidentBytes FROM MemoryRegions r JOIN MemoryLedgers l USING (LedgerId)
            WHERE l.CaptureId = $id AND r.PrivateResidentBytes > 0
            """, ("$id", captureId));
        using var reader = command.ExecuteReader();
        while (reader.Read())
        {
            token.ThrowIfCancellationRequested();
            regions.Add((unchecked((ulong)reader.GetInt64(0)), reader.GetInt64(1), reader.GetInt64(2)));
        }
        return regions;
    }

    // The least that must be resident in the range. A region that is only partly in it can have its other pages outside of it.
    private static long ResidentIn(List<(ulong Address, long Bytes, long Private)> regions, ulong start, long length)
    {
        var end = start + (ulong)length;
        long total = 0;
        foreach (var region in regions)
        {
            var from = Math.Max(start, region.Address);
            var to = Math.Min(end, region.Address + (ulong)region.Bytes);
            if (to > from) total += Math.Max(0, region.Private - (region.Bytes - (long)(to - from)));
        }
        return total;
    }
}
