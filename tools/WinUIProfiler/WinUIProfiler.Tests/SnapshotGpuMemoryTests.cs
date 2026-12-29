// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.Data.Sqlite;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Storage;

internal static class SnapshotGpuMemoryTests
{
    private const ulong Adapter = 20, Texture = 0x5000;
    private static readonly DateTime Created = new(2026, 7, 25, 1, 2, 3, DateTimeKind.Utc);

    internal static void Run()
    {
        ResidencyOwnership();
        TablesOnDemand();
        Ledger();
        ReusedHandle();
        TrimKeepsState();
        Console.WriteLine("Passed: GPU memory of a snapshot: residency owners, tables on demand, sums, reused handles and trimming.");
    }

    // Only a rundown of an allocation says whose residency a rundown reports, and it can come just after it.
    private static void ResidencyOwnership()
    {
        var owners = new XamlEventSubscription.ResidencyOwners<string>();
        Expect(owners.Reported(1, 10, () => "early") is null && owners.Waiting == 1 &&
            owners.Allocated(1, 42, 10.03, out var waited) && waited == "early" && owners.Waiting == 0,
            "A residency report must wait for the allocation's report and then go to its process.");
        Expect(owners.Reported(1, 11, () => "later") == 42, "A report after the allocation's must go to its process at once.");
        owners.Allocated(2, null, 20, out _);
        Expect(owners.Reported(2, 21, () => "created") is null && owners.Waiting == 0,
            "A report must be dropped when the allocation's creation was seen, because its own events cover it.");
        owners.Freed(1, 30);
        Expect(owners.Reported(1, 31, () => "reused") is null && owners.Waiting == 1, "A freed allocation must lose its owner.");
        owners.Reported(3, 40_000, () => "sweep");
        Expect(owners.Waiting == 1 && !owners.Allocated(1, 42, 40_001, out _), "A report that nothing claimed must not wait for ever.");
    }

    private static void TablesOnDemand()
    {
        WithRecording([Allocation(33, 1000, 1000, 210, 4096)], [250], (path, snapshots) =>
        {
            using (var connection = SessionFile.Open(path))
                Expect(Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE name LIKE '%Gpu%'") == 0 &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM QueryCatalog WHERE Name LIKE 'SnapshotGpu%'") == 0,
                    "A session without GPU memory events must not pay for the tables or list the views.");
            var gpu = SessionFile.ReadGpuMemory(path, snapshots[0]);
            Expect(gpu.Missing == GpuMemory.NotRecorded && new SnapshotMemoryData(gpu, null) is { Missing: not null, Groupings.Count: 0 },
                "A session without GPU memory must say so instead of showing zero.");
        });
        WithRecording([Usage(210, 5)], [250], (path, _) =>
        {
            using var connection = SessionFile.Open(path);
            Expect(Sql.Scalar(connection, "SELECT COUNT(*) FROM QueryCatalog WHERE Name LIKE 'SnapshotGpu%'") == 2, "The views must be listed once they exist.");
        });
    }

    private static void Ledger()
    {
        WithRecording([
            Resource(200, 11),
            Allocation(33, 1000, 1000, 210, 4096, 11), Allocation(36, 100, 1000, 220, resource: 11), Residency(320, 100, 1, 221),
            Allocation(36, 101, 1000, 230, resource: 12, device: 13), Residency(320, 101, 1, 231), // a second device opens it
            Allocation(33, 2000, 2000, 240, 8192), Allocation(36, 102, 2000, 241), Residency(320, 102, 1, 242),
            Allocation(33, 3000, 3000, 250, 65536), Allocation(36, 103, 3000, 251), // never resident
            Usage(260, 20000), Usage(261, 100, group: 1),
            Residency(321, 102, 0, 300), Usage(301, 8192),
            Allocation(37, 101, 1000, 400, device: 13), Usage(401, 4000)
        ], [270, 350, 450], (path, snapshots) =>
        {
            using (var connection = SessionFile.Open(path))
                Expect(Sql.Scalar(connection, "SELECT COUNT(*) FROM SnapshotGpuAllocations WHERE SizeBytes > 5000") == 1, "Queries must be able to compare sizes as numbers.");
            var first = SessionFile.ReadGpuMemory(path, snapshots[0]);
            Expect(first.Missing is null && first.Usage.Select(usage => (usage.SegmentGroup, usage.Bytes)).SequenceEqual([(0L, 20000L), (1L, 100L)]) &&
                first.Allocations.Select(allocation => allocation.Bytes).Order().SequenceEqual([4096L, 4096L, 8192L]) &&
                first.Allocations.Count(allocation => allocation.OtherDevice) == 1,
                "A snapshot must have what was resident then, with shared memory once for each device.");
            var before = new SnapshotMemoryData(first, null);
            Expect(before is { GpuUsageBytes: 20100, GpuUnknownBytes: 20100 - 16384, GpuResourceBytes: 4096, GpuDriverBytes: 8192 + 4096 } &&
                before.Groupings.Count == 3 && before.Groupings.All(grouping => Top(grouping) == 20100),
                $"Every grouping must add up to what Windows charged for: {before.GpuUnknownBytes}, {before.GpuResourceBytes}, {before.GpuDriverBytes}.");

            var second = new SnapshotMemoryData(SessionFile.ReadGpuMemory(path, snapshots[1]), null);
            Expect(second is { GpuUsageBytes: 8292, GpuUnknownBytes: 100 } && second.Gpu!.Allocations.Count == 2, "Evicted memory must leave the snapshot.");
            var third = new SnapshotMemoryData(SessionFile.ReadGpuMemory(path, snapshots[2]), null);
            Expect(third.Gpu!.Allocations.Count == 1 && third.GpuUnknownBytes == 4100 - 4096, "A freed allocation must leave the snapshot.");
        });
    }

    // The next allocation with the same handle isn't resident because the one before it was.
    private static void ReusedHandle()
    {
        WithRecording([
            Allocation(33, 1000, 1000, 210, 4096), Allocation(36, 100, 1000, 220), Residency(320, 100, 1, 230), Usage(231, 4096),
            Allocation(37, 100, 1000, 300), Allocation(36, 100, 1000, 310), Usage(311, 1)
        ], [250, 350], (path, snapshots) => Expect(SessionFile.ReadGpuMemory(path, snapshots[0]).Allocations.Count == 1 &&
            SessionFile.ReadGpuMemory(path, snapshots[1]).Allocations.Count == 0, "Residency must not pass to a new allocation with the same handle."));
    }

    private static void TrimKeepsState()
    {
        var padding = new string('x', 256);
        var events = new List<ProfilerEvent>
        {
            Allocation(33, 1000, 1000, 210, 4096), Allocation(36, 100, 1000, 220), Residency(320, 100, 1, 230), Usage(240, 9999), Usage(241, 4096)
        };
        for (var i = 0; i < 6000; i++) events.Add(new(1000 + i, 0, 42, 1, XamlProvider.Xaml, true, "Padding", 0, [new("Text", padding)]));
        WithRecording(events, [7500], (path, snapshots) =>
        {
            using (var connection = SessionFile.Open(path))
            {
                var (oldest, usages) = (Sql.Scalar(connection, "SELECT MIN(Seq) FROM Events"), Sql.Scalar(connection, "SELECT COUNT(*) FROM GpuUsage"));
                Expect(oldest > 5 && usages == 1, $"The first events must be trimmed, keeping only the latest usage: oldest event {oldest}, {usages} usages.");
            }
            var gpu = SessionFile.ReadGpuMemory(path, snapshots[0]);
            Expect(gpu is { Trimmed: true, Usage: [{ Bytes: 4096 }], Allocations: [{ Bytes: 4096 }] }, "Trimming must keep what is still resident.");
        }, 1024 * 1024);
    }

    private static long Top(SnapshotMemoryGrouping grouping) => grouping.Roots.Sum(item => item.Bytes);

    private static ProfilerEvent Resource(long qpc, uint kernel) => new(qpc, qpc, 42, 7, XamlProvider.Direct3D11, false, "Texture2D/Start", 1,
        [new("pID3D11Resource", Texture), new("pID3D11Device", 10UL), new("hKMResource", kernel), new("Width", 64U), new("Height", 16U), new("Format", 28U)],
        EventId: 12, Version: 0);

    private static ProfilerEvent Allocation(int id, ulong handle, ulong global, long qpc, ulong size = 0, uint resource = 0, ulong device = 10) =>
        new(qpc, qpc, 42, 7, XamlProvider.DxgKrnl, false, id < 36 ? "AdapterAllocation" : "DeviceAllocation", (id - 33) % 3 + 1,
            [new("hProcessId", 42UL), new("hVidMmAlloc", handle), new("hVidMmGlobalAlloc", global), new("hDevice", device), new("pDxgAdapter", Adapter),
                new("hThunkResource", (ulong)resource), new("allocSize", size)], EventId: id, Version: id < 36 ? 3 : 2);

    private static ProfilerEvent Residency(int id, ulong handle, uint count, long qpc) => new(qpc, qpc, 42, 7, XamlProvider.DxgKrnl, false,
        id == 320 ? "MakeResident" : "Evict", 0, [new("pVidMmAlloc", handle), new("ResidencyCount", count)], EventId: id, Version: 0);

    private static ProfilerEvent Usage(long qpc, ulong bytes, uint group = 0) => new(qpc, qpc, 42, 7, XamlProvider.DxgKrnl, false, "Usage", 0,
        [new("ProcessId", 42UL), new("pDxgAdapter", Adapter), new("PhysicalAdapterIndex", 0U), new("MemorySegmentGroup", group), new("NewUsage", bytes)],
        EventId: 367, Version: 0);

    private static void WithRecording(IEnumerable<ProfilerEvent> events, long[] times, Action<string, TreeSnapshotDocument[]> inspect,
        long limitBytes = SessionWriter.DefaultLimitBytes)
    {
        var path = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-GpuMemory-{Guid.NewGuid():N}.sqlite");
        try
        {
            using (var writer = SessionWriter.Create(path, new(42, "GpuMemory", Created, 1000, 100, SessionCoverage.Connection), limitBytes))
            {
                long sequence = 0;
                foreach (var item in events) writer.Process(++sequence, item);
                writer.Close("Test complete", lostByEtw: 0, droppedByProfiler: 0);
                if (writer.Failure is { } failure) throw new InvalidOperationException("The GPU memory recording failed.", failure);
            }

            var snapshots = times.Select(qpc => new TreeSnapshotDocument(1, Guid.NewGuid(), 42, Created.ToFileTimeUtc(), 1000, qpc, qpc, [], [], [], [], [])).ToArray();
            using (var connection = SessionFile.Open(path, mode: SqliteOpenMode.ReadWrite))
                foreach (var snapshot in snapshots)
                    Sql.Execute(connection, "INSERT INTO TreeSnapshots (CaptureId, SavedUtc, JsonPath, StartQpc, EndQpc, Document) VALUES ($id, '', '', $qpc, $qpc, '{}')",
                        null, ("$id", snapshot.CaptureId.ToString("D")), ("$qpc", snapshot.EndQpc));
            inspect(path, snapshots);
        }
        finally
        {
            foreach (var file in new[] { path, path + "-wal", path + "-shm" }) File.Delete(file);
        }
    }

    private static void Expect(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
