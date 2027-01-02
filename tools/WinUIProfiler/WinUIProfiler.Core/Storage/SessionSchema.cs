// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Storage;

// The session file: one event database per connection or recorded trace, with CPU data in a companion (CpuSchema).
// Its views are the shared queries: the app, the
// CLI and AI agents read the same rows from them (see the README). Each view's comment, inside its definition, is kept
// in sqlite_master; QueryCatalog lists them. Times are in ms from the start of the recording.
internal static class SessionSchema
{
    // Version 1 stored CPU data inline; readers still accept it.
    internal const int Version = 2;
    internal const int LegacyVersion = 1;

    // What a snapshot's GPU memory is read from. Like the ledger's, these take space even when empty, so the writer adds them
    // with the first event that needs them.
    internal const string CreateGpuMemory = """
        -- The state Windows charges GPU memory by. Trimming keeps what was true at the cutoff, so these don't refer to Events.
        CREATE TABLE GpuResidency (
            Seq INTEGER PRIMARY KEY,
            Qpc INTEGER NOT NULL,
            Handle TEXT NOT NULL,      -- a device allocation's hVidMmAlloc, as GraphicsObjects.Handle
            ResidencyCount INTEGER NOT NULL); -- resident, and charged to the process, while above 0
        CREATE INDEX GpuResidencyByHandle ON GpuResidency (Handle, Qpc, Seq);
        CREATE TABLE GpuUsage (
            Seq INTEGER PRIMARY KEY,
            Qpc INTEGER NOT NULL,
            Adapter TEXT NOT NULL,     -- pDxgAdapter
            PhysicalAdapter INTEGER NOT NULL,
            SegmentGroup INTEGER NOT NULL, -- 0 local, 1 non-local
            UsageBytes INTEGER NOT NULL); -- what QueryVideoMemoryInfo returns as CurrentUsage
        CREATE INDEX GpuUsageByAdapter ON GpuUsage (Adapter, PhysicalAdapter, SegmentGroup, Qpc, Seq);
        CREATE INDEX GraphicsKernelResources ON GraphicsObjects (hKMResource) WHERE hKMResource IS NOT NULL;
        CREATE VIEW SnapshotGpuUsage AS
        -- The GPU memory Windows charged the process for at each snapshot, by adapter and memory segment group (0 local, 1 non-local).
        SELECT s.CaptureId, u.Adapter, u.PhysicalAdapter, u.SegmentGroup, u.UsageBytes, u.Qpc AS ChangedQpc
        FROM TreeSnapshots s JOIN GpuUsage u ON u.Qpc <= s.EndQpc
        WHERE NOT EXISTS (SELECT 1 FROM GpuUsage n WHERE n.Adapter = u.Adapter AND n.PhysicalAdapter = u.PhysicalAdapter
            AND n.SegmentGroup = u.SegmentGroup AND n.Qpc <= s.EndQpc AND (n.Qpc, n.Seq) > (u.Qpc, u.Seq));
        CREATE VIEW SnapshotGpuAllocations AS
        -- The allocations behind SnapshotGpuUsage. Windows charges a process for each device allocation it made resident, so memory
        -- that two Direct3D devices of a process opened counts twice: OtherDevice is 1 for all but the first. SizeBytes is null when
        -- it is unknown. A resource is only named when it is the only live one with the allocation's kernel handle.
        WITH Resident AS (
            SELECT s.CaptureId, s.EndQpc, d.*, COALESCE(d.StartQpc, d.KnownFromQpc) AS FromQpc
            FROM TreeSnapshots s JOIN GraphicsObjects d ON d.Kind = 'DeviceAllocation'
                AND COALESCE(d.StartQpc, d.KnownFromQpc) <= s.EndQpc AND (d.EndQpc IS NULL OR d.EndQpc > s.EndQpc)
            WHERE (SELECT r.ResidencyCount FROM GpuResidency r
                WHERE r.Handle = d.Handle AND r.Qpc <= s.EndQpc
                    -- A rundown can report the residency just before the allocation, so only an earlier allocation there is a limit.
                    AND r.Qpc >= COALESCE(d.StartQpc, (SELECT MAX(p.EndQpc) FROM GraphicsObjects p WHERE p.Kind = d.Kind
                        AND p.Handle = d.Handle AND p.EndQpc <= d.KnownFromQpc), 0)
                ORDER BY r.Qpc DESC, r.Seq DESC LIMIT 1) > 0),
        Sized AS (
            SELECT d.*, (SELECT a.GraphicsObjectId FROM GraphicsObjects a
                WHERE a.Kind = 'AdapterAllocation' AND a.Handle = d.hVidMmGlobalAlloc AND a.Qualifier = d.pDxgAdapter
                    AND COALESCE(a.StartQpc, a.KnownFromQpc) <= d.EndQpcAt AND (a.EndQpc IS NULL OR a.EndQpc > d.EndQpcAt)
                ORDER BY COALESCE(a.StartQpc, a.KnownFromQpc) DESC LIMIT 1) AS AdapterAllocationId,
                (SELECT CASE WHEN COUNT(*) = 1 THEN MIN(r.GraphicsObjectId) END FROM GraphicsObjects r
                WHERE r.hKMResource = d.hThunkResource AND r.Kind IN ('Buffer', 'Texture1D', 'Texture2D', 'Texture3D')
                    AND COALESCE(r.StartQpc, r.KnownFromQpc) <= d.EndQpcAt AND (r.EndQpc IS NULL OR r.EndQpc > d.EndQpcAt)) AS ResourceId
            FROM (SELECT CaptureId, EndQpc AS EndQpcAt, FromQpc, GraphicsObjectId, Handle, hDevice, pDxgAdapter, hVidMmGlobalAlloc,
                hThunkResource, pVirtualAddress, Trimmed FROM Resident) d)
        SELECT z.CaptureId, z.GraphicsObjectId AS DeviceAllocationId, z.Handle AS Allocation, z.hDevice AS Device, z.pDxgAdapter AS Adapter,
            z.hVidMmGlobalAlloc AS GlobalAllocation, CAST(a.SizeBytes AS INTEGER) AS SizeBytes, a.Flags, z.pVirtualAddress AS Address, z.hThunkResource AS KernelResource,
            r.GraphicsObjectId AS ResourceId, r.Kind AS ResourceKind, r.Handle AS ResourceHandle,
            z.hVidMmGlobalAlloc IS NOT NULL AND ROW_NUMBER() OVER (PARTITION BY z.CaptureId, z.pDxgAdapter, z.hVidMmGlobalAlloc
                ORDER BY z.FromQpc, z.GraphicsObjectId) > 1 AS OtherDevice, z.Trimmed
        FROM Sized z
        LEFT JOIN GraphicsObjects a ON a.GraphicsObjectId = z.AdapterAllocationId
        LEFT JOIN GraphicsObjects r ON r.GraphicsObjectId = z.ResourceId;
        """;

    // The memory ledger tables and views. They take about 44 KB even when empty, which counts in a recording with a small
    // limit, so the writer adds them with the first ledger.
    internal const string CreateMemoryLedger = """
        CREATE TABLE MemoryLedgers (
            LedgerId INTEGER PRIMARY KEY,
            CaptureId TEXT NOT NULL UNIQUE, -- the tree snapshot it was saved with
            StoredDetail TEXT NOT NULL,     -- blocks, regions (no blocks), rows (neither) or summary (only the top rows)
            Status TEXT NOT NULL,
            Reason TEXT,
            HeapDetail TEXT NOT NULL,
            HeapDetailReason TEXT,
            Phase TEXT NOT NULL,
            StartUtc TEXT NOT NULL,
            StartQpc INTEGER NOT NULL,
            EndQpc INTEGER NOT NULL,
            SuspendedMs REAL NOT NULL,
            CounterBefore INTEGER,
            CounterAfter INTEGER,
            VisibleBytes INTEGER NOT NULL,
            TotalBytes INTEGER NOT NULL,
            DifferenceBytes INTEGER,
            NonResidentLiveBytes INTEGER NOT NULL,
            PagesFaultedByRead INTEGER NOT NULL,
            RegionCount INTEGER NOT NULL,   -- regions and blocks found; StoredDetail tells whether they were kept
            BlockCount INTEGER NOT NULL,
            BlocksStored INTEGER NOT NULL,
            ObjectStatus TEXT);             -- complete or partial; null when the app did not say which objects use its memory
        CREATE TABLE MemoryLedgerRows (
            LedgerId INTEGER NOT NULL,
            RowId TEXT NOT NULL,
            ParentId TEXT,
            Position INTEGER NOT NULL,
            Level TEXT NOT NULL,
            Kind TEXT NOT NULL,
            Name TEXT NOT NULL,
            Bytes INTEGER NOT NULL,
            Heuristic INTEGER NOT NULL,
            TagId INTEGER,                  -- TagId, StackId and ObjectId are not used yet
            StackId INTEGER,
            ObjectId INTEGER,
            PRIMARY KEY (LedgerId, RowId)) WITHOUT ROWID;
        CREATE TABLE MemoryBreakdownRows (  -- the same bytes grouped in several ways
            LedgerId INTEGER NOT NULL,
            Grouping TEXT NOT NULL,         -- layer, type, element or dll
            RowId TEXT NOT NULL,
            ParentId TEXT,
            Position INTEGER NOT NULL,
            Kind TEXT NOT NULL,             -- layer, name, object, element, site, range, module, group or smaller
            Name TEXT NOT NULL,
            Bytes INTEGER NOT NULL,
            Count INTEGER NOT NULL,         -- heap blocks, or ranges outside the heaps
            Inferred INTEGER NOT NULL,
            ObjectId INTEGER,               -- the object in MemoryObjects
            Address INTEGER,
            Length INTEGER,
            Nearby TEXT,                    -- the DLLs next to an unnamed range
            TreeNode INTEGER,               -- the element's Id in the snapshot's xamlNodes
            Source TEXT,                    -- tag, heapStack, region or none; null for a mix
            PRIMARY KEY (LedgerId, Grouping, RowId)) WITHOUT ROWID;
        CREATE TABLE MemoryRegions (
            LedgerId INTEGER NOT NULL,
            Address INTEGER NOT NULL,
            Bytes INTEGER NOT NULL,
            Allocation INTEGER NOT NULL,
            Owner INTEGER NOT NULL,         -- the thread of a stack, the heap of heap memory, otherwise the allocation
            PrivateResidentBytes INTEGER NOT NULL,
            ResidentBytes INTEGER NOT NULL,
            Protection INTEGER NOT NULL,    -- PAGE_ and MEM_ values
            Type INTEGER NOT NULL,
            Category TEXT NOT NULL,
            Path TEXT,
            PRIMARY KEY (LedgerId, Address)) WITHOUT ROWID;
        CREATE TABLE MemoryBlocks (
            LedgerId INTEGER NOT NULL,
            Address INTEGER NOT NULL,
            RequestedBytes INTEGER NOT NULL,
            ResidentBytes INTEGER NOT NULL,
            Heap INTEGER NOT NULL,
            Backend TEXT NOT NULL,
            TagId INTEGER,                  -- NameId in MemoryNames; null for a block outside the working set
            StackId INTEGER,
            ObjectId INTEGER,               -- the object in MemoryObjects that its bytes count for; null if there is none
            ObjectUse TEXT,                 -- its Use in MemoryObjects; one object can have several
            PRIMARY KEY (LedgerId, Address)) WITHOUT ROWID;
        CREATE TABLE MemoryObjects (
            LedgerId INTEGER NOT NULL,
            ObjectId INTEGER NOT NULL,      -- its address
            Use TEXT NOT NULL,              -- element, oneUser, shared or noUser; none when no bytes count for the object itself
            Layer TEXT NOT NULL,
            Kind TEXT NOT NULL,             -- element, encodedImage, texture and so on
            TypeName TEXT,
            Name TEXT,
            ResidentBytes INTEGER NOT NULL,
            Bytes INTEGER NOT NULL,         -- the size asked for
            Blocks INTEGER NOT NULL,
            UserCount INTEGER NOT NULL,     -- elements that use it
            PRIMARY KEY (LedgerId, ObjectId, Use)) WITHOUT ROWID;
        CREATE TABLE MemoryObjectLinks (
            LedgerId INTEGER NOT NULL,
            ToId INTEGER NOT NULL,
            FromId INTEGER NOT NULL,        -- uses ToId
            Kind TEXT NOT NULL,
            Owns INTEGER NOT NULL,          -- 1 when ToId goes away with FromId
            PRIMARY KEY (LedgerId, ToId, FromId, Kind, Owns)) WITHOUT ROWID;
        CREATE TABLE MemoryNames (
            LedgerId INTEGER NOT NULL,
            NameId INTEGER NOT NULL,
            Layer TEXT NOT NULL,            -- app, xaml, compositor and so on; shared or unknown if it has none
            Kind TEXT NOT NULL,             -- type, function, callSite, category or unnamed
            Name TEXT NOT NULL,
            Site TEXT,
            Source TEXT NOT NULL,           -- tag, heapStack or region
            Heuristic INTEGER NOT NULL,
            Bytes INTEGER NOT NULL,
            Blocks INTEGER NOT NULL,
            PRIMARY KEY (LedgerId, NameId)) WITHOUT ROWID;
        CREATE VIEW MemorySummary AS
        -- One row for each snapshot that measured the private working set. TotalBytes is the sum of the top rows.
        SELECT CaptureId, Status, Reason, StoredDetail, Phase, StartUtc, StartQpc, EndQpc, SuspendedMs,
            CounterBefore, CounterAfter, VisibleBytes, TotalBytes, DifferenceBytes,
            CASE WHEN Status <> 'failed' AND CounterBefore > 0
                THEN 100.0 * (VisibleBytes - CounterBefore) / CounterBefore END AS VisibleDifferencePercent,
            NonResidentLiveBytes, PagesFaultedByRead, HeapDetail, HeapDetailReason, RegionCount, BlockCount, BlocksStored, ObjectStatus
        FROM MemoryLedgers;
        CREATE VIEW MemoryRows AS
        -- Each resident private byte is in one row per level: rows without a ParentId sum to the total, children to their parent.
        SELECT l.CaptureId, r.RowId, r.ParentId, r.Level, r.Kind, r.Name, r.Bytes, r.Heuristic, r.Position
        FROM MemoryLedgerRows r JOIN MemoryLedgers l USING (LedgerId);
        CREATE VIEW MemoryBreakdownList AS
        -- What the Memory tab shows. In each Grouping, rows without a ParentId sum to the total and children to their parent. Never add groupings.
        SELECT l.CaptureId, b.Grouping, b.RowId, b.ParentId, b.Kind, b.Name, b.Bytes, b.Count, b.Inferred,
            CASE WHEN b.ObjectId IS NOT NULL THEN printf('0x%X', b.ObjectId) END AS Object,
            CASE WHEN b.Address IS NOT NULL THEN printf('0x%X', b.Address) END AS Address, b.Length, b.Nearby, b.TreeNode, b.Source, b.Position
        FROM MemoryBreakdownRows b JOIN MemoryLedgers l USING (LedgerId);
        CREATE VIEW MemoryRegionList AS
        SELECT l.CaptureId, printf('0x%X', r.Address) AS Address, r.Bytes, r.PrivateResidentBytes, r.ResidentBytes, r.Category,
            printf('0x%X', r.Allocation) AS Allocation,
            CASE WHEN r.Category = 'stack' THEN CAST(r.Owner AS TEXT) ELSE printf('0x%X', r.Owner) END AS Owner,
            printf('0x%X', r.Protection) AS Protection, printf('0x%X', r.Type) AS Type, r.Path
        FROM MemoryRegions r JOIN MemoryLedgers l USING (LedgerId);
        CREATE VIEW MemoryBlockList AS
        -- Heap blocks in use, also those outside the working set (ResidentBytes 0). A freed block can still be listed.
        SELECT l.CaptureId, printf('0x%X', b.Address) AS Address, b.RequestedBytes, b.ResidentBytes,
            printf('0x%X', b.Heap) AS Heap, b.Backend, n.Layer, n.Kind, n.Name, n.Site, n.Source,
            CASE WHEN b.ObjectId IS NOT NULL THEN printf('0x%X', b.ObjectId) END AS Object, b.ObjectUse
        FROM MemoryBlocks b JOIN MemoryLedgers l USING (LedgerId)
            LEFT JOIN MemoryNames n ON n.LedgerId = b.LedgerId AND n.NameId = b.TagId;
        CREATE VIEW MemoryNameList AS
        -- Who uses the memory. Each resident private byte is in one row, so Bytes sums to TotalBytes. Kind unnamed is memory without a name.
        SELECT l.CaptureId, n.NameId, n.Layer, n.Kind, n.Name, n.Site, n.Source, n.Heuristic, n.Bytes, n.Blocks
        FROM MemoryNames n JOIN MemoryLedgers l USING (LedgerId);
        CREATE VIEW MemoryObjectList AS
        -- The elements and resources that use memory. Each byte counts for one object. A shared object counts once, so its bytes are never
        -- added to its users. An object with Use none counts for its owner, or has no memory that was found. Links: MemoryObjectLinks.
        SELECT l.CaptureId, printf('0x%X', o.ObjectId) AS Object, o.Use, o.Layer, o.Kind, o.TypeName, o.Name, o.ResidentBytes, o.Bytes,
            o.Blocks, o.UserCount, o.LedgerId, o.ObjectId
        FROM MemoryObjects o JOIN MemoryLedgers l USING (LedgerId);
        """;

    internal const string Create = $"""
        CREATE TABLE SessionInfo (
            SessionId TEXT NOT NULL,
            ProcessId INTEGER NOT NULL,
            ProcessName TEXT,
            ProcessCreatedUtc TEXT,
            QpcFrequency INTEGER,      -- for a recorded trace, derived from the events
            StartQpc INTEGER,          -- time zero of the recording; for a recorded trace, the target's first event (the
                                       -- launcher's events can be earlier)
            StartedUtc TEXT NOT NULL,
            StartedQpc INTEGER,        -- QPC read with StartedUtc, to place UTC times such as ProcessCreatedUtc on the QPC clock (live)
            Source TEXT NOT NULL,      -- Live or Trace
            EtlPath TEXT,
            Coverage TEXT NOT NULL,    -- ProcessStart, Connection or Trace
            LimitBytes INTEGER NOT NULL,
            CompleteFromSeq INTEGER,   -- set when older events were dropped to stay within LimitBytes
            CompleteFromQpc INTEGER,
            EndedUtc TEXT,
            EndReason TEXT,
            LostByEtw INTEGER,
            DroppedByProfiler INTEGER,
            ProcessStartQpc INTEGER,   -- a recorded trace's process creation, from the kernel's process start event, if recorded
            LauncherProcessId INTEGER, -- the process that created the target, when known: its parent for a launch from
                                       -- the app, or for a recorded trace the parent the kernel's process start event names
            LauncherName TEXT,         -- its executable name without .exe, when known
            CpuDatabaseVersion INTEGER, -- null without CPU data; otherwise the required .sqlite.cpu companion version
            HardFaultCaptureEnabled INTEGER NOT NULL DEFAULT 0);
        CREATE TABLE ProcessMetricInfo (
            Id INTEGER PRIMARY KEY CHECK (Id = 1),
            ProcessId INTEGER NOT NULL,
            CreationTimeFileTime INTEGER,
            InstanceId TEXT NOT NULL,
            QpcFrequency INTEGER NOT NULL,
            FirstQpc INTEGER NOT NULL, -- first acquisition, even after retention deletes it
            TotalSamples INTEGER NOT NULL,
            Trimmed INTEGER NOT NULL DEFAULT 0,
            PercentUnit TEXT NOT NULL CHECK (PercentUnit = 'Percent'),
            MemoryUnit TEXT NOT NULL CHECK (MemoryUnit = 'MiB'));
        CREATE TABLE ProcessMetricReadings (
            SampleId INTEGER PRIMARY KEY,
            Qpc INTEGER NOT NULL,
            Payload TEXT NOT NULL);    -- Versioned JSON with stable metric names, values, sources and missing reasons.
                                       -- CPU/GPU use Percent; working sets and private commit use MiB.
        CREATE INDEX ProcessMetricsByTime ON ProcessMetricReadings (Qpc);
        CREATE TABLE EventTypes (
            TypeId INTEGER PRIMARY KEY,
            Provider TEXT NOT NULL,    -- a XamlProvider name, such as Xaml, XamlDiagnostics or DxgKrnl; Marker for a marker provider
            Name TEXT NOT NULL,
            Opcode INTEGER NOT NULL,
            FieldNames TEXT NOT NULL,  -- comma-separated names; the Nth names the Nth value in Events.Payload
            FieldTypes TEXT NOT NULL,  -- comma-separated .NET type names (FieldType), one per value
            TraceLogging INTEGER NOT NULL, -- 1 for a TraceLogging event, 0 for a manifest event
            ProviderName TEXT NOT NULL, -- the ETW provider's name, such as Microsoft.UI.Xaml, or a marker provider's
            ProviderId TEXT NOT NULL,  -- the ETW provider's GUID
            Launcher INTEGER NOT NULL, -- 1 for a marker event of the launcher (SessionInfo.LauncherProcessId), 0 for the target's
            EventId INTEGER,           -- original ETW event ID, not the database-local TypeId; null when unknown
            Version INTEGER);          -- original ETW event version; null when unknown
        CREATE TABLE Events (
            Seq INTEGER PRIMARY KEY,   -- arrival order: 1, 2, 3...
            Qpc INTEGER NOT NULL,
            ThreadId INTEGER NOT NULL,
            TypeId INTEGER NOT NULL REFERENCES EventTypes (TypeId),
            Payload TEXT NOT NULL);    -- JSON array of the field values
        CREATE TABLE Objects (         -- UI elements and composition visuals the events mention (ObjectIndex)
            ObjectId INTEGER PRIMARY KEY,
            Kind TEXT NOT NULL,        -- Element or Visual (ObjectKind)
            Address INTEGER NOT NULL,  -- a visual's is its IVisual pointer
            Type TEXT,                 -- an element's from DependencyObject_Enter, a visual's from its insertion, once seen
            Name TEXT);                -- an element's x:Name, when set; a visual's owner element's label, when known
        CREATE TABLE ObjectEvents (    -- one row per mention: an event field that holds an object's address
            Seq INTEGER NOT NULL REFERENCES Events (Seq),
            ObjectId INTEGER NOT NULL REFERENCES Objects (ObjectId),
            Field INTEGER NOT NULL,    -- index of the field in the event; -1 - i when field i holds its parent (cleared children)
            PRIMARY KEY (Seq, ObjectId, Field)) WITHOUT ROWID;
        CREATE INDEX ObjectTimeline ON ObjectEvents (ObjectId, Seq);
        CREATE TABLE Frames (          -- UI-thread ticks (FrameIndex)
            FrameId INTEGER PRIMARY KEY,
            ThreadId INTEGER NOT NULL,
            FrameNumber INTEGER NOT NULL, -- the UI thread's frame counter, which advances after a tick that draws
            StartQpc INTEGER,          -- null when the tick started before the recording, or trimming deleted its start
            EndQpc INTEGER);           -- null while the tick runs
        CREATE TABLE FrameEvents (     -- the tick each UI-thread event belongs to
            Seq INTEGER PRIMARY KEY REFERENCES Events (Seq),
            FrameId INTEGER NOT NULL REFERENCES Frames (FrameId),
            Bucket TEXT NOT NULL);     -- Xaml, Composition or Other
        CREATE INDEX FrameContents ON FrameEvents (FrameId);
        CREATE TABLE DllImageEvents (  -- the target's image loads and unloads (DllIndex)
            Seq INTEGER PRIMARY KEY REFERENCES Events (Seq),
            Qpc INTEGER NOT NULL,
            IsLoad INTEGER NOT NULL,
            Source TEXT NOT NULL,      -- KernelImage (the classic kernel's events) or KernelProcess (Kernel-Process's)
            ImageBase INTEGER NOT NULL,
            ImageSize INTEGER NOT NULL,
            DllPath TEXT);
        CREATE INDEX DllImagesByBase ON DllImageEvents (ImageBase, Qpc);
        CREATE TABLE HardFaults (      -- the target's hard page faults (DllIndex); Seq can be later than Qpc's order
            Seq INTEGER PRIMARY KEY REFERENCES Events (Seq),
            Qpc INTEGER NOT NULL,
            Address INTEGER NOT NULL); -- user-mode addresses only
        CREATE INDEX HardFaultsByAddress ON HardFaults (Address, Qpc);
        -- The events the InterestingRows view reads, found by type instead of a scan of every event.
        CREATE INDEX EventsByType ON Events (TypeId);
        CREATE INDEX EventsByThreadTime ON Events (ThreadId, Qpc, Seq);
        CREATE TABLE GraphicsObjects (
            GraphicsObjectId INTEGER PRIMARY KEY,
            Kind TEXT NOT NULL,        -- Device, Buffer, Texture1D/2D/3D, DeviceAllocation, AdapterAllocation or CompositionResource
            Handle TEXT NOT NULL,      -- original unsigned handle, as 0x plus 16 hex digits; never a SQLite REAL
            Qualifier TEXT NOT NULL,   -- kernel device for a device allocation, adapter for an adapter allocation, empty otherwise
            FirstSeq INTEGER NOT NULL,
            FirstQpc INTEGER NOT NULL,
            KnownFromSeq INTEGER NOT NULL,
            KnownFromQpc INTEGER NOT NULL, -- earliest accepted observation, not an inferred creation time
            LastSeq INTEGER NOT NULL,
            LastQpc INTEGER NOT NULL,
            FirstObservation TEXT NOT NULL, -- Start, Rundown, Reference or Stop
            StartSeq INTEGER,          -- only an observed Start establishes creation
            StartQpc INTEGER,
            StopSeq INTEGER,           -- an observed Stop; CompositionResource means native resource/proxy release, not COM destruction
            StopQpc INTEGER,
            EndSeq INTEGER,            -- also bounds a lifetime when handle reuse reveals a missing Stop
            EndQpc INTEGER,
            EndReason TEXT,            -- Stop or HandleReuse; null means the end is unknown, not necessarily still alive
            Trimmed INTEGER NOT NULL DEFAULT 0, -- some original evidence is outside the retained recording
            DeviceId INTEGER REFERENCES GraphicsObjects (GraphicsObjectId), -- a resource's observed runtime-device lifetime
            -- Kind-specific metadata; unrelated or unobserved values stay null. Handle columns retain ETW field names.
            pIDXGIDevice TEXT,
            pIDXGIAdapter TEXT,
            hKMAdapter TEXT,
            hUMAdapter TEXT,
            hKMDevice TEXT,            -- D3D11 kernel-device handle, not DxgKrnl's hDevice
            hUMDevice TEXT,
            hKMResource TEXT,          -- D3D11 resource handle; correlates to hThunkResource within this process
            hUMResource TEXT,
            pDxgAdapter TEXT,
            hDevice TEXT,              -- DxgKrnl kernel-device pointer, not D3D11's hKMDevice
            hVidMmGlobalAlloc TEXT,
            hThunkAllocation TEXT,
            hThunkResource TEXT,
            hDxgResource TEXT,         -- not D3D11's hKMResource
            hDxgSharedResource TEXT,
            SizeBytes TEXT,            -- allocSize as exact unsigned decimal text; null when unknown
            Flags INTEGER,             -- an adapter allocation's D3DDDI flags; bit 0 is memory the CPU can access
            pVirtualAddress TEXT,      -- where a device allocation is in the process's address space, if it is
            -- CompositionResource: Handle is resourcePointer and Qualifier is resourceHandle, not channelHandle.
            channelHandle TEXT,        -- creation's channel ID
            releaseChannelHandle TEXT, -- release's channel pointer; deliberately not equated with channelHandle
            resourceType INTEGER,
            createShared INTEGER,
            openShared INTEGER,
            externalHandleAndChannel TEXT);
        CREATE INDEX GraphicsIdentity ON GraphicsObjects (Kind, Handle, Qualifier);
        CREATE INDEX GraphicsEnds ON GraphicsObjects (EndSeq);
        CREATE INDEX GraphicsResourceDevices ON GraphicsObjects (DeviceId);
        CREATE TABLE GraphicsObjectEvents (
            Seq INTEGER NOT NULL REFERENCES Events (Seq),
            GraphicsObjectId INTEGER NOT NULL REFERENCES GraphicsObjects ON DELETE CASCADE,
            Role TEXT NOT NULL,        -- Start, Stop, Rundown or Reference
            PRIMARY KEY (Seq, GraphicsObjectId)) WITHOUT ROWID;
        CREATE INDEX GraphicsObjectTimeline ON GraphicsObjectEvents (GraphicsObjectId, Seq);
        CREATE TABLE WinUICompositionCreations (
            Seq INTEGER PRIMARY KEY REFERENCES Events (Seq),
            Qpc INTEGER NOT NULL,
            ThreadId INTEGER NOT NULL,
            ResourceKind INTEGER,
            ResourceName TEXT NOT NULL); -- creation-only GraphicsResourceCreated counters, never wrapper destructions
        CREATE INDEX WinUICompositionThread ON WinUICompositionCreations (ThreadId, Qpc, Seq);
        CREATE TABLE GraphicsLinks (
            SourceId INTEGER NOT NULL REFERENCES GraphicsObjects ON DELETE CASCADE,
            TargetId INTEGER NOT NULL REFERENCES GraphicsObjects ON DELETE CASCADE,
            Kind TEXT NOT NULL,        -- ResourceAllocation (hKMResource = hThunkResource) or AllocationGlobal
            Handle TEXT NOT NULL,      -- original bridge handle for this interval, even if later observations change it
            Qualifier TEXT NOT NULL,   -- adapter for AllocationGlobal, empty for ResourceAllocation
            StartSeq INTEGER NOT NULL, -- observed correlation interval [StartSeq, EndSeq), not a creation time
            EndSeq INTEGER,
            EndReason TEXT,
            Trimmed INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (SourceId, TargetId, Kind, StartSeq)) WITHOUT ROWID;
        CREATE INDEX GraphicsLinkTargets ON GraphicsLinks (TargetId, SourceId);
        CREATE INDEX GraphicsLinkEnds ON GraphicsLinks (EndSeq);
        CREATE TABLE TreeSnapshots (
            CaptureId TEXT PRIMARY KEY,
            SavedUtc TEXT NOT NULL,
            JsonPath TEXT NOT NULL,    -- the independent JSON export; not needed to read the stored capture
            StartQpc INTEGER NOT NULL,
            EndQpc INTEGER NOT NULL,
            Document TEXT NOT NULL);  -- the complete validated JSON, including unknown properties and exact UInt64 tokens
        CREATE INDEX TreeSnapshotsByTime ON TreeSnapshots (EndQpc, CaptureId);
        CREATE VIEW SnapshotSummary AS
        -- Captures retained in this recording. All nodes and counters are read from Document, never from later ETW state.
        SELECT CaptureId, SavedUtc, JsonPath, StartQpc, EndQpc,
            Document ->> '$.schemaVersion' AS SchemaVersion,
            Document ->> '$.processId' AS ProcessId,
            Document ->> '$.creationTimeFileTime' AS CreationTimeFileTime,
            Document ->> '$.qpcFrequency' AS QpcFrequency,
            json_array_length(Document, '$.roots') AS Roots,
            json_array_length(Document, '$.xamlNodes') AS XamlNodes,
            json_array_length(Document, '$.compositionNodes') AS CompositionNodes,
            json_array_length(Document, '$.correlations') AS Correlations,
            Document -> '$.limitations' AS Limitations,
            Document ->> '$.resourceSnapshot.status' AS ResourceStatus,
            Document ->> '$.resourceSnapshot.hResult' AS ResourceHResult,
            Document ->> '$.resourceSnapshot.startQpc' AS ResourceStartQpc,
            Document ->> '$.resourceSnapshot.endQpc' AS ResourceEndQpc,
            Document ->> '$.resourceSnapshot.values.allocCount' AS AllocCount,
            Document ->> '$.resourceSnapshot.values.allocSize' AS AllocSize,
            Document ->> '$.resourceSnapshot.values.allocatedMemory' AS AllocatedMemory,
            Document ->> '$.resourceSnapshot.values.outstandingAllocCount' AS OutstandingAllocCount,
            Document ->> '$.resourceSnapshot.values.outstandingAllocSize' AS OutstandingAllocSize
        FROM TreeSnapshots;
        CREATE VIEW SnapshotRoots AS
        -- Root IDs are capture-local decimal text. ThreadId and XamlRootAddress identify roots across captures.
        SELECT s.CaptureId, r.value -> '$.id' AS RootId, r.value ->> '$.threadId' AS ThreadId,
            r.value ->> '$.startQpc' AS StartQpc, r.value ->> '$.endQpc' AS EndQpc,
            r.value ->> '$.xamlRootAddress' AS XamlRootAddress
        FROM TreeSnapshots s, json_each(s.Document, '$.roots') r;
        CREATE VIEW SnapshotNodes AS
        -- IDs are exact decimal text, scoped by CaptureId and Tree, not persistent object identities.
        -- Properties stays JSON so UInt64 values, nested values and explicit nulls are not coerced to SQLite REAL.
        SELECT s.CaptureId, 'Xaml' AS Tree, n.value -> '$.id' AS NodeId, n.value -> '$.rootId' AS RootId,
            CASE WHEN n.value ->> '$.parentId' IS NOT NULL THEN n.value -> '$.parentId' END AS ParentId,
            n.value ->> '$.childIndex' AS ChildIndex, n.value ->> '$.type' AS Type, n.value ->> '$.name' AS Name,
            n.value ->> '$.objectAddress' AS ObjectAddress, n.value ->> '$.diagnosticsHandle' AS DiagnosticsHandle,
            NULL AS VisualAddress, n.value -> '$.properties' AS Properties
        FROM TreeSnapshots s, json_each(s.Document, '$.xamlNodes') n
        UNION ALL
        SELECT s.CaptureId, 'Composition', n.value -> '$.id', n.value -> '$.rootId',
            CASE WHEN n.value ->> '$.parentId' IS NOT NULL THEN n.value -> '$.parentId' END,
            n.value ->> '$.childIndex', n.value ->> '$.type', NULL,
            n.value ->> '$.objectAddress', NULL, n.value ->> '$.visualAddress', n.value -> '$.properties'
        FROM TreeSnapshots s, json_each(s.Document, '$.compositionNodes') n;
        CREATE VIEW SnapshotCorrelations AS
        -- Captured XAML-to-Composition links; both node IDs are capture-local decimal text.
        SELECT s.CaptureId, c.value -> '$.xamlNodeId' AS XamlNodeId, c.value -> '$.visualNodeId' AS VisualNodeId
        FROM TreeSnapshots s, json_each(s.Document, '$.correlations') c;
        CREATE VIEW SnapshotResources AS
        -- Graphics counters are exact unsigned decimal text. Empty/missing captures do not imply measured zero.
        SELECT s.CaptureId, r.value ->> '$.index' AS ResourceIndex,
            r.value -> '$.totalCreated' AS TotalCreated, r.value -> '$.totalDestroyed' AS TotalDestroyed,
            r.value -> '$.liveCount' AS LiveCount
        FROM TreeSnapshots s, json_each(s.Document, '$.resourceSnapshot.values.resources') r;
        CREATE VIEW EventDetails AS
        -- Every event, readable: its type, its fields by name, the tick it belongs to (TickId, Bucket) and the UI elements and
        -- visuals it mentions. An event outside every tick is in bucket Other.
        SELECT e.Seq, e.Qpc, e.ThreadId, (e.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS Ms, e.TypeId, t.Provider, t.Name, t.Opcode,
            t.EventId, t.Version,
            -- Keep the original JSON tokens: converting a UInt64 handle through a SQLite value can round it to REAL.
            (SELECT json_group_object(n.value, json(e.Payload -> n.key))
                FROM json_each(e.Payload) p
                JOIN json_each('["' || replace(t.FieldNames, ',', '","') || '"]') n ON n.key = p.key) AS Fields,
            r.FrameId AS TickId, COALESCE(r.Bucket, 'Other') AS Bucket,
            (SELECT json_group_array(json_object('ObjectId', m.ObjectId, 'Kind', o.Kind, 'Type', o.Type, 'Name', o.Name, 'Field',
                    CASE WHEN m.Field >= 0 THEN json_extract('["' || replace(t.FieldNames, ',', '","') || '"]', '$[' || m.Field || ']')
                        ELSE 'child of ' || json_extract('["' || replace(t.FieldNames, ',', '","') || '"]', '$[' || (-1 - m.Field) || ']') END))
                FROM ObjectEvents m JOIN Objects o ON o.ObjectId = m.ObjectId WHERE m.Seq = e.Seq) AS Mentions,
            e.Payload
        FROM Events e JOIN EventTypes t ON t.TypeId = e.TypeId CROSS JOIN SessionInfo s LEFT JOIN FrameEvents r ON r.Seq = e.Seq;
        CREATE VIEW DllLoads AS
        -- One row per observed DLL mapping. LoadTimeMs is a timestamp, not a duration. FaultCount counts retained hard
        -- faults in this mapping's address range and lifetime, or is null if capture is unknown or unavailable.
        -- A trace can have both the classic kernel's image events and Kernel-Process's. Each source's mapping lasts
        -- from its load to that source's next event at the same base; a Kernel-Process mapping that overlaps a classic
        -- one at the same base is the same mapping and is not listed again.
        WITH Mappings AS MATERIALIZED (
            SELECT *, LEAD(Qpc) OVER (PARTITION BY Source, ImageBase ORDER BY Qpc, Seq) AS EndQpc
            FROM DllImageEvents WHERE ImageBase > 0
        )
        SELECT m.Seq, m.Qpc, (m.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS LoadTimeMs, m.DllPath,
            CASE WHEN s.HardFaultCaptureEnabled OR EXISTS (SELECT 1 FROM HardFaults) THEN (
                SELECT COUNT(*) FROM HardFaults f
                WHERE f.Address >= m.ImageBase AND f.Address < m.ImageBase + m.ImageSize
                    AND f.Qpc >= m.Qpc AND (m.EndQpc IS NULL OR f.Qpc < m.EndQpc)
            ) END AS FaultCount
        FROM Mappings m CROSS JOIN SessionInfo s
        WHERE m.IsLoad AND m.ImageSize > 0 AND m.DllPath LIKE '%.dll' AND NOT (m.Source = 'KernelProcess' AND EXISTS (
            SELECT 1 FROM Mappings c
            WHERE c.Source = 'KernelImage' AND c.IsLoad AND c.ImageBase = m.ImageBase
                AND (m.EndQpc IS NULL OR c.Qpc < m.EndQpc) AND (c.EndQpc IS NULL OR m.Qpc < c.EndQpc)));
        CREATE VIEW TickEvents AS
        -- The events of each tick (EventDetails' columns), read through the tick's index: a tick's events are
        -- SELECT ... FROM TickEvents WHERE TickId = :tick ORDER BY Seq.
        SELECT r.FrameId AS TickId, d.Seq, d.Qpc, d.ThreadId, d.Ms, d.TypeId, d.Provider, d.Name, d.Opcode, d.EventId, d.Version,
            d.Fields, d.Bucket, d.Mentions, d.Payload
        FROM FrameEvents r CROSS JOIN EventDetails d
        WHERE d.Seq = r.Seq;
        CREATE VIEW Ticks AS
        -- Every UI-thread tick with stored events. Drew: whether the thread's next tick has a higher frame number (null for the
        -- thread's latest tick). Slow: the tick took more than a 60 Hz frame, 1000 / 60 ms. StartMs is null when the tick
        -- started before the recording, EndMs while it runs. FirstSeq and LastSeq are its first and last stored events.
        WITH
        Counts AS (
            SELECT FrameId, COUNT(*) AS Events, SUM(Bucket = 'Xaml') AS Xaml, SUM(Bucket = 'Composition') AS Composition,
                SUM(Bucket = 'Other') AS Other, MIN(Seq) AS FirstSeq, MAX(Seq) AS LastSeq
            FROM FrameEvents GROUP BY FrameId),
        Times AS (
            SELECT f.FrameId, f.ThreadId, f.FrameNumber,
                (f.StartQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS StartMs,
                (f.EndQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS EndMs,
                LEAD(f.FrameNumber) OVER (PARTITION BY f.ThreadId ORDER BY f.FrameId) > f.FrameNumber AS Drew
            FROM Frames f CROSS JOIN SessionInfo s)
        SELECT t.FrameId AS TickId, t.ThreadId, t.FrameNumber, t.StartMs, t.EndMs, t.EndMs - t.StartMs AS TickMs, t.Drew,
            COALESCE(t.EndMs - t.StartMs > 1000.0 / 60, 0) AS Slow, c.Events, c.Xaml, c.Composition, c.Other, c.FirstSeq, c.LastSeq
        FROM Times t JOIN Counts c ON c.FrameId = t.FrameId;
        CREATE VIEW InterestingRows AS
        -- The regions of interest and the interesting rows, by these rules (see the README):
        -- - A region starts on a thread at a navigation, the start of a PerfXamlEvent operation or a window focus change, and
        --   ends at the end of that thread's next tick. A trigger during a tick moves the start back to the tick's start. A
        --   trigger while a region is open is ignored. A focus change before the thread's first row is held, and the next
        --   trigger's region starts at it. A region still open at the end of the recording is not listed.
        -- - The rows are ticks (Frame), UpdateLayout passes, operations, navigations, focus changes and graphics device
        --   creations. A tick or layout pass is listed when it starts in a region; the others always are.
        -- RegionId: the region the row starts in, by the region's StartSeq; a region's is its own. TickId: for a region, the
        -- tick it ends with; for a Frame row, its tick (Ticks.TickId). Times are in ms; StartSeq and StopSeq are in Events.
        WITH
        -- The event types the rules read, and where each field they use sits in Payload.
        Types AS MATERIALIZED (
            SELECT t.TypeId, t.Provider, t.Name,
                (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'IsStart') AS IsStartAt,
                (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'FrameNumber') AS FrameNumberAt,
                (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'ObjectPointer') AS PointerAt,
                (SELECT f.key FROM json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f WHERE f.value = 'EventName') AS EventNameAt
            FROM EventTypes t
            WHERE (t.Provider = 'Xaml' AND t.Name IN ('CoreServices_Frame', 'Layout/Start', 'Layout/Stop', 'CreateGraphicsDevice/Start',
                    'CreateGraphicsDevice/Stop', 'FrameNavigating', 'FrameNavigated', 'PerfXamlEvent'))
                OR t.Provider = 'Win32k'),
        -- Those events, with the fields the rules use. A Win32k focus event's second value is the thread that got focus.
        Ev AS MATERIALIZED (
            SELECT e.Seq, e.ThreadId, y.Provider, y.Name,
                (e.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS Ms,
                json_extract(e.Payload, '$[' || y.IsStartAt || ']') AS IsStart,
                json_extract(e.Payload, '$[' || y.FrameNumberAt || ']') AS FrameNumber,
                json_extract(e.Payload, '$[' || y.PointerAt || ']') AS Pointer,
                json_extract(e.Payload, '$[' || y.EventNameAt || ']') AS EventName,
                CASE WHEN y.Provider = 'Win32k' THEN json_extract(e.Payload, '$[1]') END AS Gained
            FROM Types y CROSS JOIN Events e CROSS JOIN SessionInfo s WHERE e.TypeId = y.TypeId),
        -- Starts and stops of ticks, UpdateLayout passes and graphics device creations.
        Marks AS MATERIALIZED (
            SELECT Seq, ThreadId, Ms, FrameNumber,
                CASE WHEN Name = 'CoreServices_Frame' THEN 'Frame' WHEN Name GLOB 'Layout/*' THEN 'UpdateLayout' ELSE 'CreateGraphicsDevice' END AS Type,
                CASE WHEN Name = 'CoreServices_Frame' THEN COALESCE(IsStart, 0) = 1 ELSE Name GLOB '*/Start' END AS Starts
            FROM Ev
            WHERE Provider = 'Xaml' AND Name IN ('CoreServices_Frame', 'Layout/Start', 'Layout/Stop', 'CreateGraphicsDevice/Start', 'CreateGraphicsDevice/Stop')),
        -- A stop ends the first start after the previous stop of its kind on its thread. Later starts before the stop are
        -- ignored (one is already open), and so is a stop without a start.
        MarkGroups AS (
            SELECT *, COALESCE(MAX(CASE WHEN NOT Starts THEN Seq END) OVER (PARTITION BY ThreadId, Type ORDER BY Seq
                ROWS BETWEEN UNBOUNDED PRECEDING AND 1 PRECEDING), 0) AS AfterStop
            FROM Marks),
        Pairs AS MATERIALIZED (
            SELECT Type, ThreadId, MIN(CASE WHEN Starts THEN Seq END) AS StartSeq, MIN(CASE WHEN NOT Starts THEN Seq END) AS StopSeq
            FROM MarkGroups GROUP BY ThreadId, Type, AfterStop),
        Spans AS MATERIALIZED (
            SELECT p.Type, p.ThreadId, p.StartSeq, p.StopSeq, a.Ms AS StartMs, b.Ms AS StopMs, a.FrameNumber
            FROM Pairs p JOIN Marks a ON a.Seq = p.StartSeq JOIN Marks b ON b.Seq = p.StopSeq),
        -- PerfXamlEvent operations. One object's operations nest: a stop ends the innermost open one of its thread and object,
        -- and a stop with none open is ignored. Depth is the running count, kept from going below zero.
        OpMarks AS MATERIALIZED (
            SELECT Seq, ThreadId, Ms, COALESCE(Pointer, 0) AS Pointer, COALESCE(IsStart, 0) = 1 AS Starts,
                CASE WHEN EventName IS NULL OR EventName = '' THEN 'PerfXamlEvent' ELSE EventName END AS OpName
            FROM Ev WHERE Provider = 'Xaml' AND Name = 'PerfXamlEvent'),
        OpTotals AS (
            SELECT *, SUM(CASE WHEN Starts THEN 1 ELSE -1 END) OVER (PARTITION BY ThreadId, Pointer ORDER BY Seq ROWS UNBOUNDED PRECEDING) AS Total
            FROM OpMarks),
        OpDepths AS (
            SELECT *, Total - MIN(0, MIN(Total) OVER (PARTITION BY ThreadId, Pointer ORDER BY Seq ROWS UNBOUNDED PRECEDING)) AS DepthAfter
            FROM OpTotals),
        OpLevels AS (
            SELECT *, CASE WHEN Starts THEN DepthAfter
                ELSE LAG(DepthAfter, 1, 0) OVER (PARTITION BY ThreadId, Pointer ORDER BY Seq) END AS Level
            FROM OpDepths),
        OpNext AS (
            SELECT *, LEAD(Seq) OVER v AS NextSeq, LEAD(Ms) OVER v AS NextMs, LEAD(Starts) OVER v AS NextStarts
            FROM OpLevels WHERE Level > 0
            WINDOW v AS (PARTITION BY ThreadId, Pointer, Level ORDER BY Seq)),
        Ops AS MATERIALIZED (
            SELECT ThreadId, Seq AS StartSeq, Ms AS StartMs, NextSeq AS StopSeq, NextMs AS StopMs, OpName
            FROM OpNext WHERE Starts AND NextSeq IS NOT NULL AND NOT NextStarts),
        Navs AS MATERIALIZED (
            SELECT Seq, ThreadId, Ms,
                CASE Name WHEN 'FrameNavigating' THEN 'Navigating' ELSE 'Navigated' END AS Type,
                CASE Name WHEN 'FrameNavigating' THEN 'Frame::Navigating' ELSE 'Frame::Navigated' END AS RowName
            FROM Ev WHERE Provider = 'Xaml' AND Name IN ('FrameNavigating', 'FrameNavigated')),
        -- When each thread got its first row, interesting or not: the first completed tick, layout pass, graphics device
        -- creation or operation, or the first navigation.
        FirstRows AS MATERIALIZED (
            SELECT ThreadId, MIN(Seq) AS FirstRowSeq FROM (
                SELECT ThreadId, StopSeq AS Seq FROM Spans
                UNION ALL SELECT ThreadId, Seq FROM Navs
                UNION ALL SELECT ThreadId, StopSeq FROM Ops)
            GROUP BY ThreadId),
        -- Focus changes, by the thread that got focus. One on a thread that has rows is a row and a trigger right away; one
        -- before is held, and the next trigger's region starts at it.
        Focus AS MATERIALIZED (
            SELECT f.Seq, CAST(f.Gained AS INTEGER) AS ThreadId, f.Ms, r.FirstRowSeq,
                r.FirstRowSeq IS NOT NULL AND f.Seq > r.FirstRowSeq AS Immediate
            FROM Ev f LEFT JOIN FirstRows r ON r.ThreadId = CAST(f.Gained AS INTEGER)
            WHERE f.Provider = 'Win32k' AND f.Gained > 0),
        Triggers AS MATERIALIZED (
            SELECT ThreadId, Seq, Ms, RowName AS Trigger FROM Navs
            UNION ALL SELECT ThreadId, Seq, Ms, OpName FROM OpMarks WHERE Starts
            UNION ALL SELECT ThreadId, Seq, Ms, 'Hwnd Focus' FROM Focus WHERE Immediate),
        -- A region ends at the end of the next tick on its thread. Every trigger before that end, after the previous tick's
        -- end, falls into the same region, which opened at the first of them; the others are ignored.
        Closes AS MATERIALIZED (
            SELECT ThreadId, StopSeq AS Seq, StopMs AS Ms, StartSeq AS TickStartSeq, StartMs AS TickStartMs FROM Spans WHERE Type = 'Frame'),
        Opened AS MATERIALIZED (
            SELECT ThreadId, CloseSeq, MIN(Seq) AS OpenSeq FROM (
                SELECT t.ThreadId, t.Seq, (SELECT MIN(c.Seq) FROM Closes c WHERE c.ThreadId = t.ThreadId AND c.Seq > t.Seq) AS CloseSeq
                FROM Triggers t)
            GROUP BY ThreadId, CloseSeq),
        -- A region starts at a held focus change, at the start of the tick in progress, or at its trigger.
        Regions AS MATERIALIZED (
            SELECT o.ThreadId, o.OpenSeq, o.CloseSeq, t.Ms AS OpenMs, t.Trigger AS OpenTrigger, c.TickStartSeq, c.TickStartMs, c.Ms AS CloseMs,
                (SELECT MAX(f.Seq) FROM Focus f WHERE f.ThreadId = o.ThreadId AND NOT f.Immediate AND f.Seq < o.OpenSeq
                    AND (f.FirstRowSeq IS NULL OR o.OpenSeq <= f.FirstRowSeq)) AS HeldSeq
            FROM Opened o
            JOIN Triggers t ON t.ThreadId = o.ThreadId AND t.Seq = o.OpenSeq
            LEFT JOIN Closes c ON c.ThreadId = o.ThreadId AND c.Seq = o.CloseSeq),
        -- The rows found, before they are linked to their regions and ticks.
        Found AS MATERIALIZED (
            SELECT 'Region' AS Type, 'Region of Interest' AS Name, r.ThreadId,
                CASE WHEN r.HeldSeq IS NOT NULL THEN r.HeldSeq WHEN r.TickStartSeq < r.OpenSeq THEN r.TickStartSeq ELSE r.OpenSeq END AS StartSeq,
                r.CloseSeq AS StopSeq,
                CASE WHEN r.HeldSeq IS NOT NULL THEN (SELECT f.Ms FROM Focus f WHERE f.Seq = r.HeldSeq)
                    WHEN r.TickStartSeq < r.OpenSeq THEN r.TickStartMs ELSE r.OpenMs END AS StartMs,
                r.CloseMs AS StopMs, NULL AS FrameNumber,
                CASE WHEN r.HeldSeq IS NOT NULL THEN 'Hwnd Focus' ELSE r.OpenTrigger END AS Trigger
            FROM Regions r WHERE r.CloseSeq IS NOT NULL
            UNION ALL
            -- A tick is interesting when a region was open at its start, or a region opened during it (unless at a held focus).
            SELECT 'Frame', 'Frame', s.ThreadId, s.StartSeq, s.StopSeq, s.StartMs, s.StopMs, s.FrameNumber, NULL
            FROM Spans s WHERE s.Type = 'Frame' AND EXISTS (
                SELECT 1 FROM Regions r WHERE r.ThreadId = s.ThreadId AND r.CloseSeq = s.StopSeq
                    AND (r.OpenSeq < s.StartSeq OR r.HeldSeq IS NULL))
            UNION ALL
            -- A layout pass is interesting when a region was open at its start.
            SELECT 'UpdateLayout', 'UpdateLayout', s.ThreadId, s.StartSeq, s.StopSeq, s.StartMs, s.StopMs, NULL, NULL
            FROM Spans s WHERE s.Type = 'UpdateLayout' AND EXISTS (
                SELECT 1 FROM Regions r WHERE r.ThreadId = s.ThreadId AND r.OpenSeq < s.StartSeq AND (r.CloseSeq IS NULL OR r.CloseSeq > s.StartSeq))
            UNION ALL
            SELECT 'CreateGraphicsDevice', 'Create graphics device', ThreadId, StartSeq, StopSeq, StartMs, StopMs, NULL, NULL
            FROM Spans WHERE Type = 'CreateGraphicsDevice'
            UNION ALL
            SELECT 'Operation', OpName, ThreadId, StartSeq, StopSeq, StartMs, StopMs, NULL, NULL FROM Ops
            UNION ALL
            SELECT Type, RowName, ThreadId, Seq, Seq, Ms, Ms, NULL, NULL FROM Navs
            UNION ALL
            -- Focus changes on a thread with rows, and each thread's latest held focus change, logged with its first row.
            SELECT 'FocusChange', 'Hwnd Focus', ThreadId, Seq, Seq, Ms, Ms, NULL, NULL FROM Focus WHERE Immediate
            UNION ALL
            SELECT 'FocusChange', 'Hwnd Focus', f.ThreadId, f.Seq, f.Seq, f.Ms, f.Ms, NULL, NULL
            FROM Focus f WHERE NOT f.Immediate AND f.FirstRowSeq IS NOT NULL
                AND f.Seq = (SELECT MAX(g.Seq) FROM Focus g WHERE g.ThreadId = f.ThreadId AND NOT g.Immediate))
        SELECT r.Type, r.Name, r.Trigger, r.ThreadId, r.StartSeq, r.StopSeq, r.StartMs, r.StopMs, r.StopMs - r.StartMs AS DurationMs,
            r.FrameNumber,
            (SELECT MIN(g.StartSeq) FROM Found g
                WHERE g.Type = 'Region' AND g.ThreadId = r.ThreadId AND r.StartSeq BETWEEN g.StartSeq AND g.StopSeq) AS RegionId,
            -- The tick whose last stored event is the row's stop: the Frames tab lists a region right above it.
            CASE WHEN r.Type IN ('Region', 'Frame') THEN (
                SELECT fe.FrameId FROM FrameEvents fe JOIN Frames f ON f.FrameId = fe.FrameId
                WHERE fe.Seq = r.StopSeq AND f.ThreadId = r.ThreadId
                    AND NOT EXISTS (SELECT 1 FROM FrameEvents x WHERE x.FrameId = fe.FrameId AND x.Seq > fe.Seq)) END AS TickId
        FROM Found r;
        CREATE VIEW InterestingRowEvents AS
        -- The events of each interesting row: its thread's events from StartSeq to StopSeq. For a region, RowType is 'Region'
        -- and RowStartSeq is its RegionId. A focus change that another thread wrote is not among them, nor are the kernel's
        -- image and hard fault events, which arrive out of order (see DllLoads).
        SELECT r.Type AS RowType, r.StartSeq AS RowStartSeq, r.RegionId, d.*
        FROM InterestingRows r JOIN EventDetails d ON d.ThreadId = r.ThreadId AND d.Seq BETWEEN r.StartSeq AND r.StopSeq
        WHERE d.Provider NOT IN ('KernelProcess', 'KernelImage', 'KernelMemory');
        CREATE VIEW FrameList AS
        -- The Frames tab's list, in order (ListIndex). ItemType Tick: every tick, with the region that ends with it (RegionId).
        -- Region: every region, right above the tick it ends with, or by its start when no tick has its stop as last event.
        -- Row: the interesting rows outside every region; a Frame row is not listed, because its tick is. The Show filter:
        -- All shows every item, Interesting the items with InInteresting, Slow the items with InSlow. A tick's Events, Xaml,
        -- Composition and Other are its event counts (Ticks).
        WITH
        Rows AS MATERIALIZED (SELECT * FROM InterestingRows),
        TickList AS MATERIALIZED (SELECT * FROM Ticks),
        Items AS (
            SELECT 'Tick' AS ItemType, k.TickId, g.StartSeq AS RegionId, NULL AS RowType, NULL AS Name, NULL AS Trigger, k.ThreadId,
                k.FrameNumber, k.FirstSeq AS StartSeq, k.LastSeq AS StopSeq, k.StartMs, k.EndMs AS StopMs, k.TickMs AS DurationMs, k.Drew,
                k.Slow, k.Events, k.Xaml, k.Composition, k.Other, COALESCE(k.StartMs, k.EndMs, 1e308) AS SortMs, k.TickId AS SortTick
            FROM TickList k LEFT JOIN Rows g ON g.Type = 'Region' AND g.TickId = k.TickId
            UNION ALL
            SELECT 'Region', g.TickId, g.StartSeq, 'Region', g.Name, g.Trigger, g.ThreadId, NULL, g.StartSeq, g.StopSeq,
                g.StartMs, g.StopMs, g.DurationMs, NULL, NULL, NULL, NULL, NULL, NULL, COALESCE(k.StartMs, k.EndMs, g.StartMs), g.TickId
            FROM Rows g LEFT JOIN TickList k ON k.TickId = g.TickId
            WHERE g.Type = 'Region'
            UNION ALL
            SELECT 'Row', NULL, NULL, r.Type, r.Name, r.Trigger, r.ThreadId, NULL, r.StartSeq, r.StopSeq, r.StartMs, r.StopMs,
                r.DurationMs, NULL, NULL, NULL, NULL, NULL, NULL, r.StartMs, NULL
            FROM Rows r WHERE r.Type NOT IN ('Region', 'Frame') AND r.RegionId IS NULL)
        -- By start; a region sorts with its tick, right above it. A tick whose start is not stored sorts by its end.
        SELECT ROW_NUMBER() OVER (ORDER BY SortMs, SortTick IS NULL, SortTick, ItemType = 'Tick', StartSeq) AS ListIndex,
            ItemType, TickId, RegionId, RowType, Name, Trigger, ThreadId, FrameNumber, StartSeq, StopSeq, StartMs, StopMs, DurationMs,
            Drew, Slow, Events, Xaml, Composition, Other,
            ItemType <> 'Tick' OR RegionId IS NOT NULL AS InInteresting, COALESCE(ItemType = 'Tick' AND Slow, 0) AS InSlow
        FROM Items
        ORDER BY ListIndex;
        CREATE VIEW LaunchSummary AS
        -- The first 10 ticks that drew on the first UI thread (the thread of the first tick), and when each ended: from process
        -- start when the recording saw it (Coverage ProcessStart, or a recorded trace with the kernel's process start event),
        -- otherwise from the start of the recording. Empty for a trimmed file (CompleteFromSeq set), which no longer has them.
        WITH
        TickList AS MATERIALIZED (SELECT * FROM Ticks),
        -- When the process started, in ms from the start of the recording. A recorded trace has it on the events' clock
        -- (ProcessStartQpc). For a launch, StartedQpc was read with StartedUtc, so the creation time (100 ns ticks, parsed
        -- from the ISO 8601 text) maps onto the QPC clock. A connection to a running process did not see it start.
        Info AS (
            SELECT s.CompleteFromSeq,
                CASE WHEN s.Coverage = 'Connection' THEN NULL
                WHEN s.ProcessStartQpc IS NOT NULL THEN (s.ProcessStartQpc - s.StartQpc) * 1000.0 / s.QpcFrequency
                WHEN s.StartedQpc IS NOT NULL AND s.ProcessCreatedUtc IS NOT NULL THEN
                    (s.StartedQpc - s.StartQpc) * 1000.0 / s.QpcFrequency - (
                        (CAST(strftime('%s', substr(s.StartedUtc, 1, 19)) AS INTEGER) * 10000000 + CASE WHEN instr(s.StartedUtc, '.') > 0
                            THEN CAST(substr(rtrim(substr(s.StartedUtc, instr(s.StartedUtc, '.') + 1), 'Z') || '0000000', 1, 7) AS INTEGER) ELSE 0 END)
                        - (CAST(strftime('%s', substr(s.ProcessCreatedUtc, 1, 19)) AS INTEGER) * 10000000 + CASE WHEN instr(s.ProcessCreatedUtc, '.') > 0
                            THEN CAST(substr(rtrim(substr(s.ProcessCreatedUtc, instr(s.ProcessCreatedUtc, '.') + 1), 'Z') || '0000000', 1, 7) AS INTEGER) ELSE 0 END)
                    ) / 10000.0 END AS ProcessStartMs
            FROM SessionInfo s)
        SELECT ROW_NUMBER() OVER (ORDER BY k.TickId) AS Position, k.TickId, k.ThreadId, k.FrameNumber, k.EndMs,
            k.EndMs - COALESCE(i.ProcessStartMs, 0) AS Ms,
            CASE WHEN i.ProcessStartMs IS NULL THEN 'RecordingStart' ELSE 'ProcessStart' END AS MeasuredFrom
        FROM TickList k CROSS JOIN Info i
        WHERE i.CompleteFromSeq IS NULL AND k.Drew = 1 AND k.EndMs IS NOT NULL
            AND k.ThreadId = (SELECT ThreadId FROM TickList ORDER BY TickId LIMIT 1)
        ORDER BY k.TickId
        LIMIT 10;
        CREATE VIEW GraphicsLifetimes AS
        -- Observed DirectX lifetimes, scoped to SessionInfo.ProcessId. Null starts/stops are unknown, not time zero.
        -- EndMs can be an upper bound from handle reuse; DurationMs requires actual, ordered Start and Stop events.
        -- Trimmed means some evidence has left the rolling recording. Capture loss applies to every derived row.
        SELECT g.*, s.ProcessId,
            (g.FirstQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS FirstMs,
            (g.LastQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS LastMs,
            (g.StartQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS StartMs,
            (g.StopQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS StopMs,
            (g.EndQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS EndMs,
            g.StartSeq IS NOT NULL AS StartKnown, g.StopSeq IS NOT NULL AS StopKnown,
            CASE WHEN g.StopQpc >= g.StartQpc THEN (g.StopQpc - g.StartQpc) * 1000.0 / s.QpcFrequency END AS DurationMs,
            s.LostByEtw, s.DroppedByProfiler
        FROM GraphicsObjects g CROSS JOIN SessionInfo s;
        CREATE VIEW CompositionLifetimes AS
        -- Native creation/release observations keyed by process, resourcePointer and resourceHandle, with a new
        -- NativeResourceId per lifetime generation. Channel representations are retained separately, not joined.
        -- EndNotObserved includes reuse bounds; neither a missing release nor ReleaseObserved proves COM/GPU lifetime.
        SELECT g.GraphicsObjectId AS NativeResourceId, s.ProcessId, g.Handle AS ResourcePointer,
            g.Qualifier AS ResourceHandle, g.resourceType AS ResourceType, g.createShared AS CreateShared,
            g.openShared AS OpenShared, g.channelHandle AS CreationChannel, g.releaseChannelHandle AS ReleaseChannel,
            g.externalHandleAndChannel AS ExternalHandleAndChannel,
            g.StartSeq AS CreationSeq, g.StartQpc AS CreationQpc, g.StopSeq AS ReleaseSeq, g.StopQpc AS ReleaseQpc,
            (g.StartQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS CreationMs,
            (g.StopQpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS ReleaseMs,
            CASE WHEN g.StopQpc >= g.StartQpc THEN (g.StopQpc - g.StartQpc) * 1000.0 / s.QpcFrequency END AS ObservedDurationMs,
            CASE WHEN g.StopSeq IS NOT NULL AND g.StartSeq IS NOT NULL THEN 'ReleaseObserved'
                WHEN g.StopSeq IS NOT NULL THEN 'ReleaseObservedCreationUnknown' ELSE 'EndNotObserved' END AS Status,
            g.EndSeq AS BoundSeq, g.EndQpc AS BoundQpc, g.EndReason AS BoundReason, g.Trimmed,
            s.LostByEtw, s.DroppedByProfiler
        FROM GraphicsObjects g CROSS JOIN SessionInfo s
        WHERE g.Kind = 'CompositionResource';
        CREATE VIEW WinUICompositionCandidates AS
        -- Heuristic, not an identity bridge: native creations on the same thread, after the preceding WinUI
        -- creation counter and at most 1 ms before this one. All candidates remain visible; rank 1 is only nearest.
        -- Raw creation evidence must still be retained, and its native generation must not have ended before WinUI.
        WITH WinUI AS (
            SELECT *, LAG(Qpc) OVER (PARTITION BY ThreadId ORDER BY Qpc, Seq) AS PreviousQpc,
                LAG(Seq) OVER (PARTITION BY ThreadId ORDER BY Qpc, Seq) AS PreviousSeq
            FROM WinUICompositionCreations),
        Candidates AS (
            SELECT w.Seq AS WinUISeq, g.GraphicsObjectId AS NativeResourceId, n.Seq AS NativeCreationSeq, n.Qpc AS NativeCreationQpc,
                (w.Qpc - n.Qpc) * 1000.0 / s.QpcFrequency AS GapMs
            -- CROSS JOIN keeps the indexed thread/time seek ahead of native identity lookup.
            FROM WinUI w CROSS JOIN SessionInfo s
            CROSS JOIN Events n ON n.ThreadId = w.ThreadId
                AND n.Qpc BETWEEN w.Qpc - s.QpcFrequency / 1000 AND w.Qpc
            CROSS JOIN GraphicsObjectEvents ge ON ge.Seq = n.Seq AND ge.Role = 'Start'
            CROSS JOIN GraphicsObjects g ON g.GraphicsObjectId = ge.GraphicsObjectId AND g.Kind = 'CompositionResource'
            WHERE (n.Qpc < w.Qpc OR (n.Qpc = w.Qpc AND n.Seq < w.Seq))
                AND (w.PreviousQpc IS NULL OR n.Qpc > w.PreviousQpc OR
                    (n.Qpc = w.PreviousQpc AND n.Seq > w.PreviousSeq))
                AND (w.Qpc - n.Qpc) * 1000.0 / s.QpcFrequency <= 1.0
                AND (g.EndQpc IS NULL OR w.Qpc <= g.EndQpc))
        SELECT *, ROW_NUMBER() OVER (PARTITION BY WinUISeq ORDER BY NativeCreationQpc DESC, NativeCreationSeq DESC) AS CandidateRank,
            COUNT(*) OVER (PARTITION BY WinUISeq) AS CandidateCount
        FROM Candidates;
        CREATE VIEW WinUICompositionLifetimes AS
        -- One row per WinUI creation-only Composition counter. A single candidate is InferredSequence, never confirmed
        -- ownership; multiple candidates stay Ambiguous, with no selected ID. Native release status remains independent.
        SELECT w.Seq AS WinUISeq, s.ProcessId, w.ThreadId, w.ResourceKind, w.ResourceName,
            (w.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS WinUIMs, COALESCE(c.CandidateCount, 0) AS CandidateCount,
            CASE WHEN c.CandidateCount = 1 THEN 'InferredSequence' WHEN c.CandidateCount > 1 THEN 'Ambiguous'
                ELSE 'Unattributed' END AS Correlation,
            g.NativeResourceId, g.ResourcePointer, g.ResourceHandle, g.ResourceType, g.CreationSeq, g.ReleaseSeq,
            g.CreationMs, g.ReleaseMs, CASE WHEN c.CandidateCount = 1 THEN c.GapMs END AS GapMs,
            g.Status AS NativeStatus, g.Trimmed AS NativeTrimmed
        FROM WinUICompositionCreations w CROSS JOIN SessionInfo s
        LEFT JOIN WinUICompositionCandidates c ON c.WinUISeq = w.Seq AND c.CandidateRank = 1
        LEFT JOIN CompositionLifetimes g ON g.NativeResourceId = c.NativeResourceId AND c.CandidateCount = 1;
        CREATE VIEW GraphicsResourceAllocations AS
        -- Resource -> device allocation -> adapter allocation, only while the observed links overlap. A missing adapter
        -- allocation stays null (for example a shared allocation owned by another process); it is not fabricated.
        -- Historical bridge values come from links, not the objects' mutable latest metadata.
        WITH ResourceLinks AS (
            SELECT * FROM GraphicsLinks WHERE Kind = 'ResourceAllocation' AND (EndSeq IS NULL OR StartSeq < EndSeq)),
        Boundaries AS (
            SELECT SourceId, TargetId, StartSeq AS ResourceStart, StartSeq AS Seq FROM ResourceLinks
            UNION
            SELECT rd.SourceId, rd.TargetId, rd.StartSeq, da.StartSeq
            FROM ResourceLinks rd JOIN GraphicsLinks da ON da.SourceId = rd.TargetId AND da.Kind = 'AllocationGlobal'
            WHERE (da.EndSeq IS NULL OR da.StartSeq < da.EndSeq)
                AND da.StartSeq > rd.StartSeq AND (rd.EndSeq IS NULL OR da.StartSeq < rd.EndSeq)
            UNION
            SELECT rd.SourceId, rd.TargetId, rd.StartSeq, da.EndSeq
            FROM ResourceLinks rd JOIN GraphicsLinks da ON da.SourceId = rd.TargetId AND da.Kind = 'AllocationGlobal'
            WHERE da.StartSeq < da.EndSeq
                AND da.EndSeq > rd.StartSeq AND (rd.EndSeq IS NULL OR da.EndSeq < rd.EndSeq)),
        Intervals AS (
            SELECT b.SourceId, b.TargetId, b.ResourceStart, b.Seq AS StartSeq,
                LEAD(b.Seq, 1, rd.EndSeq) OVER (PARTITION BY b.SourceId, b.TargetId, b.ResourceStart ORDER BY b.Seq) AS EndSeq
            FROM Boundaries b JOIN ResourceLinks rd
                ON rd.SourceId = b.SourceId AND rd.TargetId = b.TargetId AND rd.StartSeq = b.ResourceStart)
        SELECT s.ProcessId, r.GraphicsObjectId AS ResourceId, r.DeviceId, r.Kind AS ResourceKind, r.Handle AS ResourceHandle,
            rd.Handle AS KernelResource, d.GraphicsObjectId AS DeviceAllocationId, d.Handle AS DeviceAllocationHandle,
            d.hDevice AS KernelDevice, da.Handle AS GlobalAllocation, da.Qualifier AS Adapter,
            a.GraphicsObjectId AS AdapterAllocationId, a.SizeBytes,
            i.StartSeq, i.EndSeq,
            rd.Trimmed OR COALESCE(da.Trimmed, 0) OR r.Trimmed OR d.Trimmed OR COALESCE(a.Trimmed, 0) AS Trimmed
        FROM Intervals i
        JOIN ResourceLinks rd ON rd.SourceId = i.SourceId AND rd.TargetId = i.TargetId AND rd.StartSeq = i.ResourceStart
        JOIN GraphicsObjects r ON r.GraphicsObjectId = rd.SourceId
        JOIN GraphicsObjects d ON d.GraphicsObjectId = rd.TargetId AND d.Kind = 'DeviceAllocation'
        LEFT JOIN GraphicsLinks da ON da.SourceId = d.GraphicsObjectId AND da.Kind = 'AllocationGlobal'
            AND da.StartSeq <= i.StartSeq AND (da.EndSeq IS NULL OR i.StartSeq < da.EndSeq)
        LEFT JOIN GraphicsObjects a ON a.GraphicsObjectId = da.TargetId AND a.Kind = 'AdapterAllocation'
        CROSS JOIN SessionInfo s
        WHERE r.Kind IN ('Buffer', 'Texture1D', 'Texture2D', 'Texture3D');
        {ElementSurfacesView};
        {ElementTexturesView};
        {TextureElementsView};
        {AnimationRecordFieldsView};
        {AnimationRecordsView};
        {AnimationTimelinesView};
        {StoryboardStatesView};
        {ActiveStoryboardsView};
        CREATE VIEW QueryCatalog (Name, Shows, RowsAreIdentifiedBy, Example) AS
        -- What each view shows, how its rows are identified, and an example. Start here.
        -- The Memory and SnapshotGpu views are created with their first data, so they are listed only when they exist.
        SELECT * FROM (VALUES
            ('EventDetails', 'Every event with its fields by name, its tick and bucket, and the objects it mentions', 'Seq',
                'SELECT Seq, Ms, Name, Bucket, Fields FROM EventDetails WHERE ThreadId = :thread AND Seq BETWEEN :first AND :last ORDER BY Seq'),
            ('TickEvents', 'The events of each tick, fast by TickId', 'TickId, then Seq',
                'SELECT Seq, Ms, Name, Bucket, Fields FROM TickEvents WHERE TickId = :tick ORDER BY Seq'),
            ('Ticks', 'Every UI-thread tick: times, whether it drew, whether it was slow, event counts by bucket', 'TickId',
                'SELECT * FROM Ticks WHERE Slow ORDER BY TickMs DESC'),
            ('InterestingRows', 'Regions of interest and the interesting rows, with the region each starts in and its tick',
                'Type and StartSeq; a region by RegionId (its StartSeq)',
                'SELECT * FROM InterestingRows WHERE RegionId = :region ORDER BY StartSeq'),
            ('InterestingRowEvents', 'The events of each interesting row (its thread, from its start to its stop)',
                'RowType and RowStartSeq, then Seq',
                'SELECT Seq, Ms, Name, Bucket, Fields FROM InterestingRowEvents WHERE RowType = ''Region'' AND RowStartSeq = :region ORDER BY Seq'),
            ('FrameList', 'The Frames tab list in order, with the Show filter of each item', 'ListIndex',
                'SELECT * FROM FrameList WHERE InInteresting ORDER BY ListIndex'),
            ('LaunchSummary', 'When the first 10 ticks that drew ended, from process start or recording start', 'Position',
                'SELECT * FROM LaunchSummary'),
            ('DllLoads', 'Observed DLL paths, load timestamps, and attributed hard page faults', 'Seq',
                'SELECT LoadTimeMs, FaultCount, DllPath FROM DllLoads ORDER BY Qpc, Seq'),
            ('CpuSampleDetails', 'Every CPU sample of the target''s threads: its time, thread and the frame it was in', 'SampleId',
                'SELECT Ms, Frame, StackId FROM CpuSampleDetails WHERE ThreadId = :thread AND Ms BETWEEN :from AND :to ORDER BY Ms'),
            ('HotFunctions', 'CPU samples by thread and the frame they were in, most first', 'ThreadId, then Frame',
                'SELECT Frame, Samples, Ms FROM HotFunctions WHERE ThreadId = :thread LIMIT 20'),
            ('CpuFrames', 'The sampled call stacks: each node''s frame and its caller''s node', 'StackId',
                'WITH RECURSIVE s (Node, Depth) AS (SELECT :stack, 0 UNION ALL SELECT f.ParentId, s.Depth + 1 FROM s JOIN CpuFrames f ON f.StackId = s.Node WHERE f.ParentId IS NOT NULL) SELECT s.Depth, f.Frame FROM s JOIN CpuFrames f ON f.StackId = s.Node ORDER BY s.Depth'),
            ('GraphicsLifetimes', 'Observed DirectX lifetimes, unknown endpoints, handle reuse and capture completeness', 'GraphicsObjectId',
                'SELECT * FROM GraphicsLifetimes WHERE Kind = ''Texture2D'' ORDER BY FirstSeq'),
            ('CompositionLifetimes', 'Native composition resource/proxy releases, generation identities and unknown endpoints',
                'NativeResourceId (a GraphicsObjectId, not a COM object ID)',
                'SELECT * FROM CompositionLifetimes ORDER BY CreationQpc, NativeResourceId'),
            ('WinUICompositionCandidates', 'All same-thread sequence candidates within 1 ms; never confirmed WinUI ownership',
                'WinUISeq, NativeCreationSeq',
                'SELECT * FROM WinUICompositionCandidates WHERE WinUISeq = :seq ORDER BY CandidateRank'),
            ('WinUICompositionLifetimes', 'WinUI creation counters with inferred, ambiguous or missing native associations',
                'WinUISeq',
                'SELECT * FROM WinUICompositionLifetimes ORDER BY WinUISeq'),
            ('GraphicsResourceAllocations', 'Time-bounded process-local resource and allocation correlations',
                'ResourceId, DeviceAllocationId, AdapterAllocationId, StartSeq',
                'SELECT * FROM GraphicsResourceAllocations WHERE ResourceId = :resource ORDER BY StartSeq'),
            ('SnapshotGpuUsage', 'GPU memory Windows charged the process for at each snapshot, by adapter and segment group (0 local, 1 non-local)',
                'CaptureId, Adapter, PhysicalAdapter, SegmentGroup',
                'SELECT Adapter, SegmentGroup, UsageBytes FROM SnapshotGpuUsage WHERE CaptureId = :capture'),
            ('SnapshotGpuAllocations', 'The allocations that make up a snapshot''s GPU memory, with the Direct3D resource of each if known',
                'CaptureId, DeviceAllocationId',
                'SELECT ResourceKind, OtherDevice, COUNT(*), SUM(SizeBytes) FROM SnapshotGpuAllocations WHERE CaptureId = :capture GROUP BY 1, 2'),
            ('ElementSurfaces', 'Which surface each element''s visual showed as its brush or mask, with the element''s peer and comp node',
                'BindingSeq', 'SELECT * FROM ElementSurfaces WHERE ElementId = :element ORDER BY StartQpc, BindingSeq'),
            ('ElementTextures', 'Element-to-texture links with their allocations; a texture can be shared by many elements',
                'BindingSeq, ObservationSeq, DeviceAllocationId',
                'SELECT * FROM ElementTextures WHERE ElementId = :element ORDER BY ObservationQpc, BindingSeq'),
            ('TextureElements', 'Each linked texture with the elements that showed it; its bytes are shared, never per element',
                'TextureGraphicsObjectId, TextureHandle', 'SELECT * FROM TextureElements ORDER BY ElementCount DESC'),
            ('SnapshotSummary', 'Stored tree captures, resource status and signed allocator counters', 'CaptureId',
                'SELECT * FROM SnapshotSummary ORDER BY EndQpc'),
            ('SnapshotRoots', 'Captured XamlRoots and their thread identities and time intervals', 'CaptureId, RootId',
                'SELECT * FROM SnapshotRoots WHERE CaptureId = :capture'),
            ('SnapshotNodes', 'Captured XAML and Composition nodes with complete JSON properties', 'CaptureId, Tree, NodeId',
                'SELECT * FROM SnapshotNodes WHERE CaptureId = :capture AND Tree = ''Xaml'''),
            ('SnapshotCorrelations', 'Captured object-to-visual links', 'CaptureId, XamlNodeId, VisualNodeId',
                'SELECT * FROM SnapshotCorrelations WHERE CaptureId = :capture'),
            ('SnapshotResources', 'Captured graphics counters as exact unsigned decimal text', 'CaptureId, ResourceIndex',
                'SELECT * FROM SnapshotResources WHERE CaptureId = :capture'),
            ('MemorySummary', 'Private working set measured with each snapshot, against the Windows counter', 'CaptureId',
                'SELECT * FROM MemorySummary ORDER BY EndQpc'),
            ('MemoryRows', 'Where the private working set went; children sum to their parent', 'CaptureId, RowId',
                'SELECT * FROM MemoryRows WHERE CaptureId = :capture AND ParentId IS NULL ORDER BY Bytes DESC'),
            ('MemoryBreakdownList', 'Private working set grouped by layer, type, element or dll; children sum to their parent', 'CaptureId, Grouping, RowId',
                'SELECT * FROM MemoryBreakdownList WHERE CaptureId = :capture AND Grouping = ''layer'' AND ParentId IS NULL ORDER BY Bytes DESC'),
            ('MemoryRegionList', 'Address ranges with their category and resident private bytes', 'CaptureId, Address',
                'SELECT * FROM MemoryRegionList WHERE CaptureId = :capture ORDER BY PrivateResidentBytes DESC'),
            ('MemoryBlockList', 'Heap blocks in use, with requested and resident private bytes', 'CaptureId, Address',
                'SELECT * FROM MemoryBlockList WHERE CaptureId = :capture ORDER BY ResidentBytes DESC'),
            ('MemoryNameList', 'Private working set by layer, type or call site', 'CaptureId, NameId',
             'SELECT * FROM MemoryNameList WHERE CaptureId = :capture ORDER BY Bytes DESC'),
            ('MemoryObjectList', 'Elements and shared resources with the memory that counts for them', 'CaptureId, ObjectId, Use',
             'SELECT * FROM MemoryObjectList WHERE CaptureId = :capture AND Use <> ''none'' ORDER BY ResidentBytes DESC'),
            ('ActiveStoryboards', 'Storyboards whose latest state is Active, longest running first', 'StoryboardId',
                'SELECT Name, StoryboardId, Run, ActiveForMs, SinceObservedMs FROM ActiveStoryboards ORDER BY ActiveForMs DESC'),
            ('StoryboardStates', 'Each storyboard: latest run and state, when it became Active, its latest observation', 'StoryboardId',
                'SELECT * FROM StoryboardStates ORDER BY FirstMs'),
            ('AnimationTimelines', 'Each storyboard or timeline: its parent and root, target and property, latest operation', 'TimelineId',
                'SELECT * FROM AnimationTimelines WHERE RootTimelineId = :storyboard'),
            ('AnimationRecords', 'Each StoryboardActivity and AnimationActivity record, in recording order', 'Seq',
                'SELECT Ms, Source, Operation, State FROM AnimationRecords WHERE TimelineId = :timeline ORDER BY Seq'),
            ('QueryCatalog', 'This list', 'Name', 'SELECT * FROM QueryCatalog'))
        WHERE column1 NOT LIKE 'Memory%' AND column1 NOT LIKE 'SnapshotGpu%' OR column1 IN (SELECT name FROM sqlite_master WHERE type = 'view');
        """;

    // The views over the runtime's animation bookkeeping (StoryboardActivity and AnimationActivity), in creation order. A
    // file written before them, or with an earlier version of them, gets the current ones as TEMP views when read
    // (SessionFile.EnsureAnimationViews).
    internal static readonly (string Name, string Sql)[] AnimationViews =
    [
        ("AnimationRecordFields", AnimationRecordFieldsView),
        ("AnimationRecords", AnimationRecordsView),
        ("AnimationTimelines", AnimationTimelinesView),
        ("StoryboardStates", StoryboardStatesView),
        ("ActiveStoryboards", ActiveStoryboardsView),
    ];

    // The views that link elements to the surfaces, textures and allocations they showed, in creation order. A file
    // written before they were added gets them as TEMP views when read (SessionFile.EnsureGpuViews).
    internal static readonly (string Name, string Sql)[] GpuViews =
    [
        ("ElementSurfaces", ElementSurfacesView),
        ("ElementTextures", ElementTexturesView),
        ("TextureElements", TextureElementsView),
    ];

    // The value of json_each row f of e.Payload at full precision. JSON functions return an integer above long.MaxValue
    // as a rounded REAL, so such a token (an unsigned 64-bit field) is rebuilt from its digits as the two's-complement
    // value ObjectIndex stores, which keeps pointers exact. With H its digits before the last nine and L the last nine,
    // that is v - 2^64 = (H - 18446744073) * 10^9 + L - 709551616, with 10^9 moved across so the product fits at 2^63.
    private const string ExactField = """
        CASE WHEN f.type = 'integer' AND typeof(f.atom) = 'real'
            THEN (CAST(substr(e.Payload -> f.key, 1, length(e.Payload -> f.key) - 9) AS INTEGER) - 18446744072) * 1000000000
                + CAST(substr(e.Payload -> f.key, -9) AS INTEGER) - 1709551616
            ELSE f.atom END
        """;

    // The value of field s (an integer slot of e's type) of e.Payload at full precision, as ExactField reads it, with an
    // Int32 as the unsigned value GraphicsIndex stores: an hKMResource of -1 is the handle 0xffffffff.
    private const string SlotValue = """
        CASE WHEN typeof(e.Payload ->> s.At) = 'real'
            THEN (CAST(substr(e.Payload -> s.At, 1, length(e.Payload -> s.At) - 9) AS INTEGER) - 18446744072) * 1000000000
                + CAST(substr(e.Payload -> s.At, -9) AS INTEGER) - 1709551616
            WHEN s.Type = 'Int32' AND e.Payload ->> s.At < 0 THEN (e.Payload ->> s.At) & 4294967295
            ELSE e.Payload ->> s.At END
        """;

    // The CTEs the GPU views share: each XamlProfiler event type's field positions, and every DCompSurfaceInit
    // numbered per surface pointer (InitIndex). Pointers are read with ExactField.
    private const string GpuEventFields = $"""
        Positions AS MATERIALIZED (
            SELECT t.TypeId, t.Name,
                MAX(CASE f.value WHEN 'VisualId' THEN f.key END) AS VisualAt,
                MAX(CASE f.value WHEN 'SurfaceId' THEN f.key END) AS SurfaceAt,
                MAX(CASE f.value WHEN 'Role' THEN f.key END) AS RoleAt,
                MAX(CASE f.value WHEN 'UIElementId' THEN f.key END) AS UIElementAt,
                MAX(CASE f.value WHEN 'CompNodeId' THEN f.key END) AS CompNodeAt,
                MAX(CASE WHEN f.value = CASE t.Name WHEN 'PeerAssociated' THEN 'ElementId' WHEN 'ElementEnteredTree' THEN 'ElementId'
                    WHEN 'ContentChanged' THEN 'NewContentId' WHEN 'CompPeerLinked' THEN 'UIElementId' ELSE 'ChildId' END
                    THEN f.key END) AS PeerElementAt,
                MAX(CASE WHEN f.value IN ('PeerHandle', 'ChildPeerHandle', 'NewContentPeerHandle', 'UIElementPeerHandle')
                    THEN f.key END) AS PeerAt,
                MAX(CASE f.value WHEN 'NativeSurfaceId' THEN f.key END) AS NativeAt,
                MAX(CASE f.value WHEN 'ResourceId' THEN f.key END) AS ResourceAt,
                MAX(CASE f.value WHEN 'Width' THEN f.key END) AS WidthAt,
                MAX(CASE f.value WHEN 'Height' THEN f.key END) AS HeightAt,
                MAX(CASE f.value WHEN 'Format' THEN f.key END) AS FormatAt,
                MAX(CASE f.value WHEN 'MipLevels' THEN f.key END) AS MipLevelsAt,
                MAX(CASE f.value WHEN 'ArraySize' THEN f.key END) AS ArraySizeAt,
                MAX(CASE f.value WHEN 'SampleCount' THEN f.key END) AS SampleCountAt,
                MAX(CASE f.value WHEN 'OffsetX' THEN f.key END) AS OffsetXAt,
                MAX(CASE f.value WHEN 'OffsetY' THEN f.key END) AS OffsetYAt,
                MAX(CASE f.value WHEN 'IsVirtual' THEN f.key END) AS VirtualAt,
                MAX(CASE f.value WHEN 'RequestAtlas' THEN f.key END) AS AtlasAt
            FROM EventTypes t, json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f
            WHERE t.Provider = 'XamlProfiler' AND t.TraceLogging AND NOT t.Launcher AND t.Name IN ('VisualSurfaceChanged',
                'DCompSurfaceInit', 'DCompSurfaceTextureObserved', 'PeerAssociated', 'ElementEnteredTree', 'ChildAdded',
                'ChildInserted', 'ContentChanged', 'PopupOpened', 'CompPeerLinked', 'CompPeerUnlinked')
            GROUP BY t.TypeId),
        Inits AS MATERIALIZED (
            SELECT i.*, ROW_NUMBER() OVER (PARTITION BY i.Surface ORDER BY i.Qpc, i.Seq) AS InitIndex
            FROM (
                SELECT e.Seq, e.Qpc, (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.SurfaceAt) AS Surface,
                    (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.NativeAt) AS Native,
                    json_extract(e.Payload, '$[' || p.WidthAt || ']') AS Width,
                    json_extract(e.Payload, '$[' || p.HeightAt || ']') AS Height,
                    json_extract(e.Payload, '$[' || p.FormatAt || ']') AS Format,
                    json_extract(e.Payload, '$[' || p.VirtualAt || ']') AS IsVirtual,
                    json_extract(e.Payload, '$[' || p.AtlasAt || ']') AS RequestAtlas
                FROM Positions p JOIN Events e ON e.TypeId = p.TypeId
                WHERE p.Name = 'DCompSurfaceInit') i)
        """;

    private const string ElementSurfacesView = $"""
        CREATE VIEW ElementSurfaces AS
        -- One row per observed binding of a composition visual's brush or mask to a DCompSurface (VisualSurfaceChanged),
        -- with the UI element that rendered it, identified by BindingSeq (its first report; identical reports extend it).
        -- EndReason is SurfaceChanged or SurfaceCleared when that role changes, ElementChanged or ElementUnlinked when the
        -- visual's element changes (ending both roles), and VisualReused or SurfaceReused when a new object reuses the
        -- visual's or the surface's pointer; a null end was not observed. QPC ties are ordered by Seq.
        -- ElementState is Reported, Unattributed (the event named no element) or NotRecorded (a WinUI build whose event
        -- lacks UIElementId): an element is never inferred. PeerHandle is the element's latest reported peer at the
        -- binding's start (PeerSeq): null when none was recorded, 0x0000000000000000 when the element reported having
        -- none. CompNodeId is the comp node of the element's latest CompPeerLinked or CompPeerUnlinked at the start
        -- (CompNodeSeq): null when none was recorded or the latest was an unlink. A comp node is never a visual.
        -- SurfaceInitSeq is the DCompSurfaceInit of the surface the binding showed. A DCompSurface initializes once, so
        -- another DCompSurfaceInit of its pointer is a new surface: it ends the binding (SurfaceReused), and the visual's
        -- next report of the pointer, even an identical one, starts a new binding. The exception is a pointer's first
        -- DCompSurfaceInit when the pointer was bound before it but not drawn, in a recording of the process's whole
        -- history (Coverage ProcessStart, or a recorded trace with the kernel's process start event, not trimmed and with
        -- no lost events): that is the bound surface's late initialization (SurfaceInitAfterBinding 1). Without that
        -- history it can be a new surface reusing the pointer of one the recording never saw initialized, so it ends the
        -- binding like any other, and SurfaceInitAfterBinding is null: unknown.
        WITH {GpuEventFields},
        Changes AS MATERIALIZED (
            SELECT e.Seq, e.Qpc, (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.VisualAt) AS Visual,
                (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.SurfaceAt) AS Surface,
                json_extract(e.Payload, '$[' || p.RoleAt || ']') AS Role,
                (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.UIElementAt) AS Element,
                (SELECT m.ObjectId FROM ObjectEvents m WHERE m.Seq = e.Seq AND m.Field = p.VisualAt) AS VisualObjectId,
                (SELECT m.ObjectId FROM ObjectEvents m WHERE m.Seq = e.Seq AND m.Field = p.UIElementAt) AS ElementObjectId
            FROM Positions p JOIN Events e ON e.TypeId = p.TypeId
            WHERE p.Name = 'VisualSurfaceChanged'),
        Draws AS MATERIALIZED (
            SELECT (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.SurfaceAt) AS Surface, e.Qpc, e.Seq
            FROM Positions p JOIN Events e ON e.TypeId = p.TypeId WHERE p.Name = 'DCompSurfaceTextureObserved'),
        LazyInits AS MATERIALIZED (
            SELECT i.Surface FROM Inits i WHERE i.InitIndex = 1 AND NOT EXISTS (SELECT 1 FROM Draws d
                WHERE d.Surface = i.Surface AND (d.Qpc < i.Qpc OR d.Qpc = i.Qpc AND d.Seq < i.Seq))),
        History AS (
            SELECT (s.Coverage IS 'ProcessStart' OR s.Coverage IS 'Trace' AND s.ProcessStartQpc IS NOT NULL)
                AND s.CompleteFromSeq IS NULL AND COALESCE(s.LostByEtw, 0) = 0 AND COALESCE(s.DroppedByProfiler, 0) = 0
                AS Complete
            FROM SessionInfo s),
        Counted AS (
            SELECT c.*, (SELECT COUNT(*) FROM Inits i WHERE i.Surface = c.Surface
                    AND (i.Qpc < c.Qpc OR i.Qpc = c.Qpc AND i.Seq <= c.Seq)) AS PriorInits,
                EXISTS (SELECT 1 FROM LazyInits z WHERE z.Surface = c.Surface) AS LazySurface
            FROM Changes c),
        Keyed AS (
            SELECT c.*, COALESCE(c.VisualObjectId, -c.Visual) AS VisualKey,
                CASE WHEN c.Element IS NOT NULL THEN COALESCE(c.ElementObjectId, -c.Element) END AS OwnerKey,
                CASE WHEN c.PriorInits > 0 OR NOT c.LazySurface THEN 0 WHEN h.Complete THEN 1 END AS LateInit,
                c.PriorInits + (c.PriorInits = 0 AND c.LazySurface AND h.Complete) AS Generation
            FROM Counted c CROSS JOIN History h),
        Flagged AS (
            SELECT k.*, LAG(k.Seq) OVER v IS NOT NULL AND k.OwnerKey IS NOT NULL
                AND k.OwnerKey IS NOT LAG(k.OwnerKey) OVER v AS OwnerChanged
            FROM Keyed k WINDOW v AS (PARTITION BY k.VisualKey ORDER BY k.Qpc, k.Seq)),
        Epochs AS (
            SELECT f.*, SUM(f.OwnerChanged) OVER (PARTITION BY f.VisualKey ORDER BY f.Qpc, f.Seq
                ROWS UNBOUNDED PRECEDING) AS OwnerEpoch
            FROM Flagged f),
        Runs AS (
            SELECT e.*, LAG(e.Seq) OVER r IS NULL OR LAG(e.Surface) OVER r IS NOT e.Surface
                OR LAG(e.OwnerEpoch) OVER r <> e.OwnerEpoch OR LAG(e.Generation) OVER r <> e.Generation AS Starts
            FROM Epochs e WINDOW r AS (PARTITION BY e.VisualKey, e.Role ORDER BY e.Qpc, e.Seq)),
        Starts AS (
            SELECT r.*, LEAD(r.Qpc) OVER s AS NextQpc, LEAD(r.Seq) OVER s AS NextSeq, LEAD(r.Surface) OVER s AS NextSurface
            FROM Runs r WHERE r.Starts WINDOW s AS (PARTITION BY r.VisualKey, r.Role ORDER BY r.Qpc, r.Seq)),
        Bindings AS MATERIALIZED (SELECT s.* FROM Starts s WHERE s.Surface <> 0),
        VisualEnds AS MATERIALIZED (
            SELECT g.ObjectId, (SELECT e.Seq FROM ObjectEvents m JOIN Events e ON e.Seq = m.Seq
                WHERE m.ObjectId = g.NextObjectId ORDER BY e.Qpc, e.Seq LIMIT 1) AS Seq
            FROM (SELECT o.ObjectId, LEAD(o.ObjectId) OVER (PARTITION BY o.Address ORDER BY o.ObjectId) AS NextObjectId
                FROM Objects o WHERE o.Kind = 'Visual' AND o.Address IN (SELECT Visual FROM Changes)) g
            WHERE g.NextObjectId IS NOT NULL),
        Ends AS (
            SELECT b.Seq AS BindingSeq, b.NextQpc AS Qpc, b.NextSeq AS Seq,
                CASE WHEN b.NextSurface = 0 THEN 'SurfaceCleared' ELSE 'SurfaceChanged' END AS Reason, 1 AS Rank
            FROM Bindings b WHERE b.NextSeq IS NOT NULL
            UNION ALL
            SELECT b.Seq, o.Qpc, o.Seq, CASE WHEN o.Element = 0 THEN 'ElementUnlinked' ELSE 'ElementChanged' END, 0
            FROM Bindings b JOIN Epochs o ON o.VisualKey = b.VisualKey AND o.OwnerEpoch = b.OwnerEpoch + 1 AND o.OwnerChanged
            UNION ALL
            SELECT b.Seq, e.Qpc, e.Seq, 'VisualReused', 2
            FROM Bindings b JOIN VisualEnds v ON v.ObjectId = b.VisualObjectId JOIN Events e ON e.Seq = v.Seq
            UNION ALL
            SELECT b.Seq, i.Qpc, i.Seq, 'SurfaceReused', 3
            FROM Bindings b JOIN Inits i ON i.Surface = b.Surface AND i.InitIndex = b.Generation + 1),
        FirstEnds AS MATERIALIZED (
            SELECT * FROM (
                SELECT x.*, ROW_NUMBER() OVER (PARTITION BY x.BindingSeq ORDER BY x.Qpc, x.Seq, x.Rank) AS EndRank
                FROM Ends x JOIN Bindings b ON b.Seq = x.BindingSeq
                WHERE x.Qpc > b.Qpc OR x.Qpc = b.Qpc AND x.Seq > b.Seq)
            WHERE EndRank = 1),
        -- Each bound element's peer and comp node reports (marks) and bindings, in time order. A report starts a group of
        -- the rows that follow it, so a binding's group holds the element's latest report at its start.
        Marks AS (
            SELECT x.*, SUM(x.IsPeer) OVER w AS PeerIndex, SUM(x.IsComp) OVER w AS CompIndex
            FROM (
                SELECT m.ObjectId, e.Qpc, e.Seq, NULL AS BindingSeq,
                    m.Field IS p.PeerElementAt AND p.PeerAt IS NOT NULL AS IsPeer,
                    m.Field IS p.UIElementAt AND p.Name IN ('CompPeerLinked', 'CompPeerUnlinked') AS IsComp
                FROM ObjectEvents m JOIN Events e ON e.Seq = m.Seq JOIN Positions p ON p.TypeId = e.TypeId
                WHERE m.ObjectId IN (SELECT ElementObjectId FROM Bindings WHERE ElementObjectId IS NOT NULL)
                    AND (m.Field IS p.PeerElementAt AND p.PeerAt IS NOT NULL
                        OR m.Field IS p.UIElementAt AND p.Name IN ('CompPeerLinked', 'CompPeerUnlinked'))
                UNION ALL
                SELECT ElementObjectId, Qpc, Seq, Seq, 0, 0 FROM Bindings WHERE ElementObjectId IS NOT NULL) x
            WINDOW w AS (PARTITION BY x.ObjectId ORDER BY x.Qpc, x.Seq ROWS UNBOUNDED PRECEDING)),
        Latest AS MATERIALIZED (
            SELECT * FROM (
                SELECT m.BindingSeq,
                    MAX(CASE WHEN m.IsPeer THEN m.Seq END) OVER (PARTITION BY m.ObjectId, m.PeerIndex) AS PeerSeq,
                    MAX(CASE WHEN m.IsComp THEN m.Seq END) OVER (PARTITION BY m.ObjectId, m.CompIndex) AS CompNodeSeq
                FROM Marks m)
            WHERE BindingSeq IS NOT NULL),
        Linked AS (
            SELECT b.*, l.PeerSeq, l.CompNodeSeq FROM Bindings b LEFT JOIN Latest l ON l.BindingSeq = b.Seq),
        Comp AS (
            SELECT l.*,
                (SELECT {ExactField} FROM Events e JOIN Positions p ON p.TypeId = e.TypeId, json_each(e.Payload) f
                    WHERE e.Seq = l.PeerSeq AND f.key = p.PeerAt) AS Peer,
                (SELECT {ExactField} FROM Events e JOIN Positions p ON p.TypeId = e.TypeId, json_each(e.Payload) f
                    WHERE e.Seq = l.CompNodeSeq AND p.Name = 'CompPeerLinked' AND f.key = p.CompNodeAt) AS CompNode
            FROM Linked l)
        SELECT b.Seq AS BindingSeq, b.Qpc AS StartQpc, (b.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS StartMs,
            x.Seq AS EndSeq, x.Qpc AS EndQpc, (x.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS EndMs, x.Reason AS EndReason,
            CASE WHEN b.Element IS NULL THEN 'NotRecorded' WHEN b.Element = 0 THEN 'Unattributed' ELSE 'Reported' END
                AS ElementState,
            b.ElementObjectId, CASE WHEN b.Element <> 0 THEN printf('0x%016x', b.Element) END AS ElementId,
            eo.Type AS ElementType, eo.Name AS ElementName,
            CASE WHEN b.Peer IS NOT NULL THEN printf('0x%016x', b.Peer) END AS PeerHandle, b.PeerSeq,
            CASE WHEN b.CompNode IS NOT NULL THEN printf('0x%016x', b.CompNode) END AS CompNodeId, b.CompNodeSeq,
            b.VisualObjectId, CASE WHEN b.Visual IS NOT NULL THEN printf('0x%016x', b.Visual) END AS VisualId,
            vo.Type AS VisualType, CASE b.Role WHEN 0 THEN 'Brush' WHEN 1 THEN 'Mask' ELSE CAST(b.Role AS TEXT) END AS Role,
            printf('0x%016x', b.Surface) AS SurfaceId, i.Seq AS SurfaceInitSeq, b.LateInit AS SurfaceInitAfterBinding,
            CASE WHEN i.Native IS NOT NULL THEN printf('0x%016x', i.Native) END AS NativeSurfaceId,
            i.Width AS SurfaceWidth, i.Height AS SurfaceHeight, i.Format AS SurfaceFormat, i.IsVirtual AS SurfaceIsVirtual,
            i.RequestAtlas AS SurfaceRequestsAtlas, s.LostByEtw, s.DroppedByProfiler, s.CompleteFromSeq
        FROM Comp b CROSS JOIN SessionInfo s
        LEFT JOIN FirstEnds x ON x.BindingSeq = b.Seq
        LEFT JOIN Objects eo ON eo.ObjectId = b.ElementObjectId
        LEFT JOIN Objects vo ON vo.ObjectId = b.VisualObjectId
        LEFT JOIN Inits i ON i.Surface = b.Surface AND i.InitIndex = b.Generation
        """;

    // Allocations follow SessionFile.ReadTextureSnapshots, except that times are ordered by (QPC, Seq), a link whose
    // start was trimmed still holds, and a device allocation keeps an adapter allocation only when exactly one qualifies.
    private const string ElementTexturesView = $"""
        CREATE VIEW ElementTextures AS
        -- The element/texture link: one row per ElementSurfaces binding, DCompSurfaceTextureObserved update of its surface
        -- and allocation of that texture at the update, identified by BindingSeq, ObservationSeq and DeviceAllocationId.
        -- Many elements can link to one texture, such as an atlas: TextureElements lists each texture's elements.
        -- ObservationTiming is DuringBinding, or BeforeBinding for the surface's last update before the binding (the
        -- content it then showed). TextureResolution is ObservedLifetime when exactly one recorded Direct3D11 lifetime held
        -- the handle at the update (TextureGraphicsObjectId), AddressOnly when none did, AmbiguousLifetime otherwise.
        -- Allocations are resolved at the update's QPC, with Seq breaking ties, as the texture is, from each object's
        -- latest Start or rundown values then rather than the order its links arrived in: each device allocation alive
        -- then whose ResourceAllocation link from the texture held then, when the texture's nonzero hKMResource equals the
        -- link's handle and the allocation's hThunkResource, no other live buffer or texture had that hKMResource, and
        -- every live one whose history was trimmed had a known hKMResource. Its adapter allocation is the one alive and
        -- linked to it by AllocationGlobal then, with the link's hVidMmGlobalAlloc and pDxgAdapter on both ends, when
        -- exactly one was. A link holds from the QPC of the event at its StartSeq (or from before the recording kept,
        -- once trimmed) to that of the event at its EndSeq. Missing ones stay null. AllocationBytes is the adapter
        -- allocation's allocSize then (at most 2^63-1), shared by every element linked to the texture: never sum it per
        -- element. Updates are recorded only at the XamlProfiler provider's verbose level.
        WITH {GpuEventFields},
        Updates AS (
            SELECT e.Seq, e.Qpc, (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.SurfaceAt) AS Surface,
                (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.ResourceAt) AS Resource,
                json_extract(e.Payload, '$[' || p.WidthAt || ']') AS Width,
                json_extract(e.Payload, '$[' || p.HeightAt || ']') AS Height,
                json_extract(e.Payload, '$[' || p.MipLevelsAt || ']') AS MipLevels,
                json_extract(e.Payload, '$[' || p.ArraySizeAt || ']') AS ArraySize,
                json_extract(e.Payload, '$[' || p.FormatAt || ']') AS Format,
                json_extract(e.Payload, '$[' || p.SampleCountAt || ']') AS SampleCount,
                json_extract(e.Payload, '$[' || p.OffsetXAt || ']') AS OffsetX,
                json_extract(e.Payload, '$[' || p.OffsetYAt || ']') AS OffsetY
            FROM Positions p JOIN Events e ON e.TypeId = p.TypeId
            WHERE p.Name = 'DCompSurfaceTextureObserved'),
        Observations AS MATERIALIZED (
            SELECT u.Seq, u.Qpc, printf('0x%016x', u.Surface) AS SurfaceId,
                CASE WHEN u.Resource IS NOT NULL THEN printf('0x%016x', u.Resource) END AS TextureHandle,
                u.Width, u.Height, u.MipLevels, u.ArraySize, u.Format, u.SampleCount, u.OffsetX, u.OffsetY,
                (SELECT i.Seq FROM Inits i WHERE i.Surface = u.Surface
                    AND (i.Qpc < u.Qpc OR i.Qpc = u.Qpc AND i.Seq <= u.Seq) ORDER BY i.Qpc DESC, i.Seq DESC LIMIT 1) AS InitSeq
            FROM Updates u),
        Resolved AS MATERIALIZED (
            SELECT o.*, (SELECT COUNT(*) FROM GraphicsObjects g
                    WHERE g.Kind IN ('Buffer', 'Texture1D', 'Texture2D', 'Texture3D') AND g.Handle = o.TextureHandle
                        AND (COALESCE(g.StartQpc, g.KnownFromQpc) < o.Qpc OR COALESCE(g.StartQpc, g.KnownFromQpc) = o.Qpc
                            AND COALESCE(g.StartSeq, g.KnownFromSeq) <= o.Seq)
                        AND (g.EndQpc IS NULL OR o.Qpc < g.EndQpc OR o.Qpc = g.EndQpc AND o.Seq < g.EndSeq)) AS Lifetimes,
                (SELECT g.GraphicsObjectId FROM GraphicsObjects g
                    WHERE g.Kind IN ('Texture1D', 'Texture2D', 'Texture3D') AND g.Handle = o.TextureHandle
                        AND (COALESCE(g.StartQpc, g.KnownFromQpc) < o.Qpc OR COALESCE(g.StartQpc, g.KnownFromQpc) = o.Qpc
                            AND COALESCE(g.StartSeq, g.KnownFromSeq) <= o.Seq)
                        AND (g.EndQpc IS NULL OR o.Qpc < g.EndQpc OR o.Qpc = g.EndQpc AND o.Seq < g.EndSeq)) AS Texture
            FROM Observations o),
        Bindings AS MATERIALIZED (SELECT * FROM ElementSurfaces),
        Linked AS MATERIALIZED (
            SELECT b.BindingSeq, o.Seq AS ObservationSeq, 'DuringBinding' AS ObservationTiming
            FROM Bindings b JOIN Observations o ON o.SurfaceId = b.SurfaceId AND o.InitSeq IS b.SurfaceInitSeq
                AND (o.Qpc > b.StartQpc OR o.Qpc = b.StartQpc AND o.Seq >= b.BindingSeq)
                AND (b.EndSeq IS NULL OR o.Qpc < b.EndQpc OR o.Qpc = b.EndQpc AND o.Seq < b.EndSeq)
            UNION ALL
            SELECT b.BindingSeq, o.Seq, 'BeforeBinding'
            FROM Bindings b JOIN Observations o ON o.Seq = (
                    SELECT p.Seq FROM Observations p WHERE p.SurfaceId = b.SurfaceId
                        AND (p.Qpc < b.StartQpc OR p.Qpc = b.StartQpc AND p.Seq < b.BindingSeq)
                    ORDER BY p.Qpc DESC, p.Seq DESC LIMIT 1)
                AND o.InitSeq IS b.SurfaceInitSeq),
        Slots AS MATERIALIZED (
            -- Each Direct3D11 or DxgKrnl event type's integer hKMResource and allocation fields, by position. Other
            -- providers' field names may not form valid JSON.
            SELECT * FROM (
                SELECT t.TypeId, n.value AS Name, n.key AS At,
                    json_extract('["' || replace(t.FieldTypes, ',', '","') || '"]', '$[' || n.key || ']') AS Type
                FROM EventTypes t, json_each('["' || replace(t.FieldNames, ',', '","') || '"]') n
                WHERE t.Provider IN ('Direct3D11', 'DxgKrnl')
                    AND n.value IN ('hKMResource', 'hThunkResource', 'hVidMmGlobalAlloc', 'pDxgAdapter', 'allocSize'))
            WHERE Type IN ('Int32', 'UInt32', 'Int64', 'UInt64')),
        Resources AS MATERIALIZED (
            SELECT GraphicsObjectId AS Id, Trimmed, COALESCE(StartQpc, KnownFromQpc) AS FromQpc,
                COALESCE(StartSeq, KnownFromSeq) AS FromSeq, EndQpc, EndSeq
            FROM GraphicsObjects WHERE Kind IN ('Buffer', 'Texture1D', 'Texture2D', 'Texture3D')),
        Kernel AS MATERIALIZED (
            -- Each buffer or texture's hKMResource from each of its Starts and rundowns until the next, with its lifetime.
            SELECT v.*, CASE WHEN v.Value <> 0 THEN printf('0x%016x', v.Value) END AS Hex,
                LEAD(v.Qpc) OVER w AS NextQpc, LEAD(v.Seq) OVER w AS NextSeq, ROW_NUMBER() OVER w AS Revision
            FROM (
                SELECT r.Id, r.FromQpc, r.FromSeq, r.EndQpc, r.EndSeq, e.Qpc, e.Seq, {SlotValue} AS Value
                FROM Resources r
                JOIN GraphicsObjectEvents ge ON ge.GraphicsObjectId = r.Id AND ge.Role IN ('Start', 'Rundown')
                JOIN Events e ON e.Seq = ge.Seq JOIN Slots s ON s.TypeId = e.TypeId AND s.Name = 'hKMResource') v
            WINDOW w AS (PARTITION BY v.Id ORDER BY v.Qpc, v.Seq)),
        Fields AS MATERIALIZED (
            -- Each device and adapter allocation's allocation fields from each of its Starts and rundowns until the next.
            SELECT v.*, CASE WHEN v.Value <> 0 THEN printf('0x%016x', v.Value) END AS Hex,
                LEAD(v.Qpc) OVER w AS NextQpc, LEAD(v.Seq) OVER w AS NextSeq
            FROM (
                SELECT ge.GraphicsObjectId AS Id, s.Name, e.Qpc, e.Seq,
                    CASE WHEN s.Name = 'allocSize' THEN CAST(e.Payload -> s.At AS INTEGER) ELSE {SlotValue} END AS Value
                FROM GraphicsObjectEvents ge JOIN Events e ON e.Seq = ge.Seq
                JOIN Slots s ON s.TypeId = e.TypeId AND s.Name <> 'hKMResource'
                WHERE ge.Role IN ('Start', 'Rundown') AND ge.GraphicsObjectId IN (SELECT GraphicsObjectId FROM GraphicsObjects
                        WHERE Kind IN ('DeviceAllocation', 'AdapterAllocation'))
                    AND (s.Name <> 'allocSize' OR e.Payload -> s.At NOT LIKE '-%')) v
            WINDOW w AS (PARTITION BY v.Id, v.Name ORDER BY v.Qpc, v.Seq)),
        Keyed AS MATERIALIZED (
            -- Each update of an observed texture whose hKMResource then was nonzero, with it.
            SELECT r.Seq, r.Qpc, r.Texture, c.Value AS Km, c.Hex
            FROM Resolved r JOIN Kernel c ON c.Id = r.Texture AND (c.Qpc, c.Seq) <= (r.Qpc, r.Seq)
                AND (c.NextSeq IS NULL OR (r.Qpc, r.Seq) < (c.NextQpc, c.NextSeq))
            WHERE r.Lifetimes = 1 AND c.Value <> 0),
        Blind AS (
            -- Each span in which a buffer or texture whose history was trimmed was alive without a known hKMResource.
            SELECT * FROM (
                SELECT r.FromQpc, r.FromSeq,
                    CASE WHEN c.Seq IS NOT NULL AND (r.EndQpc IS NULL OR (c.Qpc, c.Seq) < (r.EndQpc, r.EndSeq))
                        THEN c.Qpc ELSE r.EndQpc END AS ToQpc,
                    CASE WHEN c.Seq IS NOT NULL AND (r.EndQpc IS NULL OR (c.Qpc, c.Seq) < (r.EndQpc, r.EndSeq))
                        THEN c.Seq ELSE r.EndSeq END AS ToSeq
                FROM Resources r LEFT JOIN Kernel c ON c.Id = r.Id AND c.Revision = 1
                WHERE r.Trimmed)
            WHERE ToSeq IS NULL OR (FromQpc, FromSeq) < (ToQpc, ToSeq)),
        Sole AS MATERIALIZED (
            -- The keyed updates outside every such span, where no unknown hKMResource could match the texture's, at which
            -- no other live buffer or texture had it. The CASTs restore the INTEGER affinity that the UNION ALL loses, so
            -- that later joins on Seq can use an automatic index.
            SELECT CAST(k.Seq AS INTEGER) AS Seq, CAST(k.Qpc AS INTEGER) AS Qpc, k.Texture, k.Hex
            FROM (
                SELECT * FROM (
                    SELECT *, SUM(Delta) OVER (ORDER BY Qpc, Seq, Kind ROWS UNBOUNDED PRECEDING) AS Unknown
                    FROM (SELECT FromQpc AS Qpc, FromSeq AS Seq, 0 AS Kind, 1 AS Delta, NULL AS Texture, NULL AS Km,
                            NULL AS Hex FROM Blind
                        UNION ALL SELECT ToQpc, ToSeq, 0, -1, NULL, NULL, NULL FROM Blind WHERE ToSeq IS NOT NULL
                        UNION ALL SELECT Qpc, Seq, 1, 0, Texture, Km, Hex FROM Keyed))
                WHERE Kind = 1 AND Unknown = 0) k
            JOIN Kernel c ON c.Value = k.Km AND (c.Qpc, c.Seq) <= (k.Qpc, k.Seq)
                AND (c.NextSeq IS NULL OR (k.Qpc, k.Seq) < (c.NextQpc, c.NextSeq))
                AND (c.FromQpc, c.FromSeq) <= (k.Qpc, k.Seq) AND (c.EndQpc IS NULL OR (k.Qpc, k.Seq) < (c.EndQpc, c.EndSeq))
            GROUP BY k.Seq HAVING COUNT(DISTINCT c.Id) = 1),
        Devices AS MATERIALIZED (
            -- The device allocations alive at the update whose link from the texture held then, with the texture's
            -- hKMResource as their hThunkResource then, and their hVidMmGlobalAlloc and pDxgAdapter then.
            SELECT u.Seq, u.Qpc, k.TargetId AS DeviceAllocationId, MAX(k.Trimmed OR d.Trimmed OR t.Trimmed) AS Trimmed,
                MAX(fg.Hex) AS GlobalHandle, MAX(fa.Hex) AS AdapterHandle
            FROM Sole u JOIN GraphicsObjects t ON t.GraphicsObjectId = u.Texture
            JOIN GraphicsLinks k ON k.SourceId = u.Texture AND k.Kind = 'ResourceAllocation' AND k.Handle = u.Hex
            JOIN GraphicsObjects d ON d.GraphicsObjectId = k.TargetId AND d.Kind = 'DeviceAllocation'
            JOIN Fields ft ON ft.Id = k.TargetId AND ft.Name = 'hThunkResource' AND ft.Hex = u.Hex
                AND (ft.Qpc, ft.Seq) <= (u.Qpc, u.Seq) AND (ft.NextSeq IS NULL OR (u.Qpc, u.Seq) < (ft.NextQpc, ft.NextSeq))
            LEFT JOIN Fields fg ON fg.Id = k.TargetId AND fg.Name = 'hVidMmGlobalAlloc'
                AND (fg.Qpc, fg.Seq) <= (u.Qpc, u.Seq) AND (fg.NextSeq IS NULL OR (u.Qpc, u.Seq) < (fg.NextQpc, fg.NextSeq))
            LEFT JOIN Fields fa ON fa.Id = k.TargetId AND fa.Name = 'pDxgAdapter'
                AND (fa.Qpc, fa.Seq) <= (u.Qpc, u.Seq) AND (fa.NextSeq IS NULL OR (u.Qpc, u.Seq) < (fa.NextQpc, fa.NextSeq))
            LEFT JOIN Events ks ON ks.Seq = k.StartSeq
            LEFT JOIN Events ke ON ke.Seq = k.EndSeq
            WHERE (ks.Qpc IS NULL OR (ks.Qpc, k.StartSeq) <= (u.Qpc, u.Seq))
                AND (k.EndSeq IS NULL OR (u.Qpc, u.Seq) < (ke.Qpc, k.EndSeq))
                AND (COALESCE(d.StartQpc, d.KnownFromQpc), COALESCE(d.StartSeq, d.KnownFromSeq)) <= (u.Qpc, u.Seq)
                AND (d.EndQpc IS NULL OR (u.Qpc, u.Seq) < (d.EndQpc, d.EndSeq))
            GROUP BY u.Seq, k.TargetId),
        Globals AS MATERIALIZED (
            -- Each one's adapter allocation, when exactly one alive then was linked to it by AllocationGlobal then, with
            -- the link's hVidMmGlobalAlloc and pDxgAdapter on both, and its allocSize then. The CROSS JOINs fix the
            -- order to device allocation, link, adapter allocation; the planner otherwise starts from every
            -- adapter allocation or field revision, which is quadratic in the number of allocations.
            SELECT v.Seq, v.DeviceAllocationId, MIN(k.TargetId) AS AdapterAllocationId, MIN(k.Qualifier) AS Adapter,
                MIN(fs.Value) AS Bytes, MAX(k.Trimmed OR a.Trimmed) AS Trimmed
            FROM Devices v
            CROSS JOIN GraphicsLinks k ON k.SourceId = v.DeviceAllocationId AND k.Kind = 'AllocationGlobal'
                AND k.Handle = v.GlobalHandle AND k.Qualifier = v.AdapterHandle
            CROSS JOIN GraphicsObjects a ON a.GraphicsObjectId = k.TargetId AND a.Kind = 'AdapterAllocation'
            CROSS JOIN Fields fg ON fg.Id = k.TargetId AND fg.Name = 'hVidMmGlobalAlloc' AND fg.Hex = k.Handle
                AND (fg.Qpc, fg.Seq) <= (v.Qpc, v.Seq) AND (fg.NextSeq IS NULL OR (v.Qpc, v.Seq) < (fg.NextQpc, fg.NextSeq))
            CROSS JOIN Fields fa ON fa.Id = k.TargetId AND fa.Name = 'pDxgAdapter' AND fa.Hex = k.Qualifier
                AND (fa.Qpc, fa.Seq) <= (v.Qpc, v.Seq) AND (fa.NextSeq IS NULL OR (v.Qpc, v.Seq) < (fa.NextQpc, fa.NextSeq))
            LEFT JOIN Fields fs ON fs.Id = k.TargetId AND fs.Name = 'allocSize'
                AND (fs.Qpc, fs.Seq) <= (v.Qpc, v.Seq) AND (fs.NextSeq IS NULL OR (v.Qpc, v.Seq) < (fs.NextQpc, fs.NextSeq))
            LEFT JOIN Events ks ON ks.Seq = k.StartSeq
            LEFT JOIN Events ke ON ke.Seq = k.EndSeq
            WHERE (ks.Qpc IS NULL OR (ks.Qpc, k.StartSeq) <= (v.Qpc, v.Seq))
                AND (k.EndSeq IS NULL OR (v.Qpc, v.Seq) < (ke.Qpc, k.EndSeq))
                AND (COALESCE(a.StartQpc, a.KnownFromQpc), COALESCE(a.StartSeq, a.KnownFromSeq)) <= (v.Qpc, v.Seq)
                AND (a.EndQpc IS NULL OR (v.Qpc, v.Seq) < (a.EndQpc, a.EndSeq))
            GROUP BY v.Seq, v.DeviceAllocationId
            HAVING COUNT(DISTINCT k.TargetId) = 1)
        SELECT b.BindingSeq, b.ElementState, b.ElementObjectId, b.ElementId, b.ElementType, b.ElementName, b.PeerHandle,
            b.CompNodeId, b.VisualObjectId, b.VisualId, b.VisualType, b.Role, b.SurfaceId, b.SurfaceInitSeq,
            b.StartMs AS BindingStartMs, b.EndMs AS BindingEndMs, b.EndReason AS BindingEndReason,
            r.Seq AS ObservationSeq, r.Qpc AS ObservationQpc, (r.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS ObservationMs,
            l.ObservationTiming, r.TextureHandle,
            CASE WHEN r.Lifetimes = 1 THEN r.Texture END AS TextureGraphicsObjectId,
            CASE WHEN r.Lifetimes = 1 AND r.Texture IS NOT NULL THEN 'ObservedLifetime' WHEN r.Lifetimes = 0 THEN 'AddressOnly'
                ELSE 'AmbiguousLifetime' END AS TextureResolution,
            r.Width, r.Height, r.MipLevels, r.ArraySize, r.Format, r.SampleCount, r.OffsetX, r.OffsetY,
            v.DeviceAllocationId, g.AdapterAllocationId, g.Adapter, g.Bytes AS AllocationBytes,
            v.Trimmed OR COALESCE(g.Trimmed, 0) AS AllocationTrimmed, s.LostByEtw, s.DroppedByProfiler, s.CompleteFromSeq
        FROM Linked l JOIN Bindings b ON b.BindingSeq = l.BindingSeq JOIN Resolved r ON r.Seq = l.ObservationSeq
        CROSS JOIN SessionInfo s
        LEFT JOIN Devices v ON v.Seq = r.Seq
        LEFT JOIN Globals g ON g.Seq = v.Seq AND g.DeviceAllocationId = v.DeviceAllocationId
        """;

    private const string TextureElementsView = """
        CREATE VIEW TextureElements AS
        -- One row per texture that ElementTextures links to elements, with the distinct elements whose surfaces showed it:
        -- a shared texture, such as an atlas, has several. A texture without TextureGraphicsObjectId is grouped by its
        -- handle, which can stand for several textures over time. SurfaceCount counts surface generations: a surface
        -- pointer reused by a new surface counts again. AllocationBytes adds each distinct adapter allocation once, at the
        -- largest size an update saw, and caps the total at 2^63-1: the elements share that memory, so never sum or divide
        -- it per element.
        WITH Links AS MATERIALIZED (SELECT * FROM ElementTextures),
        -- ObjectIndex records every element that a VisualSurfaceChanged names, so ElementObjectId is null only on the
        -- links that name no element.
        PerElement AS (
            SELECT TextureGraphicsObjectId, TextureHandle, ElementObjectId,
                json_object('ElementId', ElementId, 'ElementType', ElementType, 'ElementName', ElementName,
                    'ElementObjectId', ElementObjectId, 'Roles', group_concat(DISTINCT Role),
                    'Bindings', COUNT(DISTINCT BindingSeq)) AS Element
            FROM Links WHERE ElementObjectId IS NOT NULL
            GROUP BY TextureGraphicsObjectId, TextureHandle, ElementObjectId),
        Elements AS MATERIALIZED (
            SELECT TextureGraphicsObjectId, TextureHandle, COUNT(*) AS ElementCount,
                json_group_array(json(Element)) AS Elements
            FROM PerElement GROUP BY TextureGraphicsObjectId, TextureHandle),
        -- SUM fails when a total of integers overflows, so the sizes' high and low 32 bits are added apart, neither of
        -- which can: a total above 2^63-1 then becomes a REAL, which MIN caps, and a smaller one stays exact.
        Memory AS MATERIALIZED (
            SELECT TextureGraphicsObjectId, TextureHandle, COUNT(*) AS AllocationCount,
                MIN(SUM(AllocationBytes >> 32) * 4294967296 + SUM(AllocationBytes & 4294967295), 9223372036854775807)
                    AS AllocationBytes
            FROM (SELECT TextureGraphicsObjectId, TextureHandle, AdapterAllocationId, MAX(AllocationBytes) AS AllocationBytes
                FROM Links WHERE AdapterAllocationId IS NOT NULL
                GROUP BY TextureGraphicsObjectId, TextureHandle, AdapterAllocationId)
            GROUP BY TextureGraphicsObjectId, TextureHandle),
        Textures AS (
            SELECT TextureGraphicsObjectId, TextureHandle, group_concat(DISTINCT TextureResolution) AS TextureResolution,
                MAX(Width) AS Width, MAX(Height) AS Height, MAX(Format) AS Format,
                COUNT(DISTINCT json_array(SurfaceId, SurfaceInitSeq)) AS SurfaceCount,
                COUNT(DISTINCT BindingSeq) AS BindingCount, COUNT(DISTINCT ObservationSeq) AS ObservationCount,
                MIN(ObservationMs) AS FirstObservationMs, MAX(ObservationMs) AS LastObservationMs
            FROM Links GROUP BY TextureGraphicsObjectId, TextureHandle)
        SELECT t.TextureHandle, t.TextureGraphicsObjectId, t.TextureResolution, t.Width, t.Height, t.Format,
            COALESCE(e.ElementCount, 0) AS ElementCount, t.SurfaceCount, t.BindingCount, t.ObservationCount,
            t.FirstObservationMs, t.LastObservationMs, m.AllocationCount, m.AllocationBytes,
            COALESCE(e.Elements, json_array()) AS Elements
        FROM Textures t
        LEFT JOIN Elements e ON e.TextureGraphicsObjectId IS t.TextureGraphicsObjectId AND e.TextureHandle IS t.TextureHandle
        LEFT JOIN Memory m ON m.TextureGraphicsObjectId IS t.TextureGraphicsObjectId AND m.TextureHandle IS t.TextureHandle
        """;

    private const string AnimationRecordFieldsView = """
        CREATE VIEW AnimationRecordFields AS
        -- The positions of the fields the animation views read, per StoryboardActivity and AnimationActivity event type: the
        -- Nth position is the Nth value of Events.Payload.
        SELECT t.TypeId, t.Name,
            MAX(CASE f.value WHEN 'StoryboardId' THEN f.key END) AS StoryboardIdAt,
            MAX(CASE f.value WHEN 'TimelineId' THEN f.key END) AS TimelineIdAt,
            MAX(CASE f.value WHEN 'ParentTimelineId' THEN f.key END) AS ParentTimelineIdAt,
            MAX(CASE f.value WHEN 'RootTimelineId' THEN f.key END) AS RootTimelineIdAt,
            MAX(CASE f.value WHEN 'RunId' THEN f.key END) AS RunIdAt,
            MAX(CASE f.value WHEN 'RunGeneration' THEN f.key END) AS RunGenerationAt,
            MAX(CASE f.value WHEN 'Operation' THEN f.key END) AS OperationAt,
            MAX(CASE f.value WHEN 'State' THEN f.key END) AS StateAt,
            MAX(CASE f.value WHEN 'IsPaused' THEN f.key END) AS IsPausedAt,
            MAX(CASE f.value WHEN 'HasIndependentAnimation' THEN f.key END) AS HasIndependentAnimationAt,
            MAX(CASE f.value WHEN 'IsInTimeManager' THEN f.key END) AS IsInTimeManagerAt,
            MAX(CASE f.value WHEN 'ChildCount' THEN f.key END) AS ChildCountAt,
            MAX(CASE f.value WHEN 'Name' THEN f.key END) AS NameAt,
            MAX(CASE f.value WHEN 'TargetName' THEN f.key END) AS TargetNameAt,
            MAX(CASE f.value WHEN 'PropertyPath' THEN f.key END) AS PropertyPathAt,
            MAX(CASE f.value WHEN 'AnimationKind' THEN f.key END) AS AnimationKindAt,
            MAX(CASE f.value WHEN 'OmittedEvents' THEN f.key END) AS OmittedEventsAt,
            -- A StoryboardActivity has StoryboardId and RunId; an AnimationActivity TimelineId and RunGeneration.
            COALESCE(MAX(CASE f.value WHEN 'StoryboardId' THEN f.key END), MAX(CASE f.value WHEN 'TimelineId' THEN f.key END))
                AS IdAt,
            COALESCE(MAX(CASE f.value WHEN 'RunId' THEN f.key END), MAX(CASE f.value WHEN 'RunGeneration' THEN f.key END))
                AS RunAt
        FROM EventTypes t, json_each('["' || replace(t.FieldNames, ',', '","') || '"]') f
        WHERE t.Provider = 'XamlProfiler' AND t.TraceLogging AND NOT t.Launcher
            AND t.Name IN ('StoryboardActivity', 'AnimationActivity')
        GROUP BY t.TypeId
        """;

    // A UInt64 field of an animation record at full precision. ->> returns one above long.MaxValue as a rounded REAL, which
    // would merge distinct IDs, so only then is it read with ExactField: as its two's-complement INTEGER, as the GPU views
    // store pointers. The readers return it as ulong.
    private const string ExactId = $"""
        CASE WHEN typeof(e.Payload ->> p.IdAt) = 'real'
            THEN (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.IdAt) ELSE e.Payload ->> p.IdAt END
        """;

    private const string ExactParentTimelineId = $"""
        CASE WHEN typeof(e.Payload ->> p.ParentTimelineIdAt) = 'real'
            THEN (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.ParentTimelineIdAt)
            ELSE e.Payload ->> p.ParentTimelineIdAt END
        """;

    private const string ExactRootTimelineId = $"""
        CASE WHEN typeof(e.Payload ->> p.RootTimelineIdAt) = 'real'
            THEN (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.RootTimelineIdAt)
            ELSE e.Payload ->> p.RootTimelineIdAt END
        """;

    private const string ExactRun = $"""
        CASE WHEN typeof(e.Payload ->> p.RunAt) = 'real'
            THEN (SELECT {ExactField} FROM json_each(e.Payload) f WHERE f.key = p.RunAt) ELSE e.Payload ->> p.RunAt END
        """;

    private const string AnimationRecordsView = $"""
        CREATE VIEW AnimationRecords AS
        -- One row per StoryboardActivity and AnimationActivity record: the runtime's bookkeeping of storyboards and the
        -- timelines in them. Storyboards and timelines share one ID space (TimelineId); ParentTimelineId and RootTimelineId
        -- place a timeline in its storyboard tree (0 for none, and after it was destroyed). IDs and Run are unsigned 64-bit
        -- values, exact: one above 2^63-1 is its two's-complement INTEGER. Run is a storyboard's run (RunId) or the run
        -- generation of a timeline's root (RunGeneration). State is a storyboard's: NotStarted, Active, Paused, Filling,
        -- Stopped or Destroyed. A running storyboard reports an Observed record about once a second. OmittedEvents counts the
        -- records of the timeline the runtime's limits dropped so far (512 a second over all timelines, the last 64 of them
        -- kept for records after which a storyboard stops ticking and teardown; 64 lifecycle records a run other than
        -- those). Ms is null while the session's QPC frequency is unknown; Qpc is the record's timestamp.
        SELECT e.Seq, e.Qpc, (e.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS Ms, p.Name AS Source,
            {ExactId} AS TimelineId, {ExactParentTimelineId} AS ParentTimelineId, {ExactRootTimelineId} AS RootTimelineId,
            {ExactRun} AS Run,
            e.Payload ->> p.OperationAt AS Operation, e.Payload ->> p.StateAt AS State, e.Payload ->> p.IsPausedAt AS IsPaused,
            e.Payload ->> p.HasIndependentAnimationAt AS HasIndependentAnimation,
            e.Payload ->> p.IsInTimeManagerAt AS IsInTimeManager, e.Payload ->> p.ChildCountAt AS ChildCount,
            NULLIF(e.Payload ->> p.NameAt, '') AS Name, NULLIF(e.Payload ->> p.TargetNameAt, '') AS TargetName,
            NULLIF(e.Payload ->> p.PropertyPathAt, '') AS PropertyPath, e.Payload ->> p.AnimationKindAt AS AnimationKind,
            e.Payload ->> p.OmittedEventsAt AS OmittedEvents
        FROM AnimationRecordFields p JOIN Events e ON e.TypeId = p.TypeId CROSS JOIN SessionInfo s
        """;

    private const string AnimationTimelinesView = """
        CREATE VIEW AnimationTimelines AS
        -- One row per storyboard or timeline in AnimationActivity: its place in its storyboard tree, its name, what it
        -- animates (TargetName, PropertyPath), its kind, its first and latest records and the latest operation, and
        -- OmittedEvents, its records the runtime's limits dropped. Parent and root are its latest record's other than at
        -- teardown (Destroyed and WucStopped report none), so a later 0, as for a nested storyboard then started on its own,
        -- clears them; null for none. Target and property come together from its latest record that names either, so a
        -- target name cleared on retargeting stays cleared. FirstQpc and LastQpc are the timestamps of FirstMs and LastMs.
        -- LastRun is its root's run generation at that latest non-teardown record: a timeline is in its storyboard's
        -- current run when their RootTimelineId and LastRun both match, and one removed before a restart, or left behind
        -- when its storyboard moved to another root, keeps an earlier run's.
        SELECT TimelineId, NULLIF(ParentTimelineId, 0) AS ParentTimelineId, NULLIF(RootTimelineId, 0) AS RootTimelineId, Name,
            TargetName, PropertyPath, AnimationKind, Operation AS LastOperation, FirstMs, Ms AS LastMs, Records, OmittedEvents,
            FirstQpc, Qpc AS LastQpc, LastRun
        FROM (
            SELECT TimelineId, Operation, Ms, Qpc, AnimationKind,
                ROW_NUMBER() OVER (PARTITION BY TimelineId ORDER BY Seq DESC) AS Position,
                FIRST_VALUE(ParentTimelineId) OVER (PARTITION BY TimelineId
                    ORDER BY COALESCE(Operation IN ('Destroyed', 'WucStopped'), 0) OR ParentTimelineId IS NULL, Seq DESC)
                    AS ParentTimelineId,
                FIRST_VALUE(RootTimelineId) OVER (PARTITION BY TimelineId
                    ORDER BY COALESCE(Operation IN ('Destroyed', 'WucStopped'), 0) OR RootTimelineId IS NULL, Seq DESC)
                    AS RootTimelineId,
                FIRST_VALUE(Run) OVER (PARTITION BY TimelineId
                    ORDER BY COALESCE(Operation IN ('Destroyed', 'WucStopped'), 0) OR Run IS NULL, Seq DESC) AS LastRun,
                FIRST_VALUE(Name) OVER (PARTITION BY TimelineId ORDER BY Name IS NULL, Seq DESC) AS Name,
                FIRST_VALUE(TargetName) OVER (PARTITION BY TimelineId
                    ORDER BY TargetName IS NULL AND PropertyPath IS NULL, Seq DESC) AS TargetName,
                FIRST_VALUE(PropertyPath) OVER (PARTITION BY TimelineId
                    ORDER BY TargetName IS NULL AND PropertyPath IS NULL, Seq DESC) AS PropertyPath,
                MIN(Ms) OVER (PARTITION BY TimelineId) AS FirstMs, COUNT(*) OVER (PARTITION BY TimelineId) AS Records,
                COALESCE(MAX(OmittedEvents) OVER (PARTITION BY TimelineId), 0) AS OmittedEvents,
                MIN(Qpc) OVER (PARTITION BY TimelineId) AS FirstQpc
            FROM AnimationRecords WHERE Source = 'AnimationActivity')
        WHERE Position = 1
        """;

    private const string StoryboardStatesView = """
        CREATE VIEW StoryboardStates AS
        -- One row per storyboard in StoryboardActivity: its name, its latest run, state and operation (at StateMs), and
        -- whether it was paused, has an independent (composition) animation and is in the time manager, and its child count.
        -- ActiveSinceMs is the first record of its latest run that saw it Active: later than its start when the recording
        -- began after it. LastObservedMs is its latest observation. LastLiveState is its latest state other than Destroyed:
        -- Active for a storyboard destroyed without being stopped, as when its page or the app went away while it ran.
        -- ParentTimelineId, RootTimelineId and OmittedEvents come from AnimationTimelines. StateQpc, FirstQpc, ActiveSinceQpc
        -- and LastObservedQpc are the timestamps of the Ms columns, which are null while the QPC frequency is unknown.
        -- A nested storyboard's own state can stay Active while an ancestor holds its clock: HeldByStoryboardId is its
        -- nearest ancestor storyboard whose latest state isn't Active (Paused, Stopped, Filling...), with that InheritedState.
        WITH RECURSIVE
        Records AS MATERIALIZED (SELECT * FROM AnimationRecords WHERE Source = 'StoryboardActivity'),
        Latest AS MATERIALIZED (
            SELECT * FROM (
                SELECT *, ROW_NUMBER() OVER (PARTITION BY TimelineId ORDER BY Seq DESC) AS Position,
                    FIRST_VALUE(Name) OVER (PARTITION BY TimelineId ORDER BY Name IS NULL, Seq DESC) AS LatestName,
                    FIRST_VALUE(State) OVER (PARTITION BY TimelineId ORDER BY COALESCE(State = 'Destroyed', 0), Seq DESC)
                        AS LastLiveState,
                    MIN(Ms) OVER (PARTITION BY TimelineId) AS FirstMs, MIN(Qpc) OVER (PARTITION BY TimelineId) AS FirstQpc,
                    MAX(CASE WHEN Operation IN ('Observed', 'ObservedActive') THEN Ms END)
                        OVER (PARTITION BY TimelineId) AS LastObservedMs,
                    MAX(CASE WHEN Operation IN ('Observed', 'ObservedActive') THEN Qpc END)
                        OVER (PARTITION BY TimelineId) AS LastObservedQpc
                FROM Records)
            WHERE Position = 1),
        ActiveSince AS MATERIALIZED (
            SELECT r.TimelineId, MIN(r.Ms) AS ActiveSinceMs, MIN(r.Qpc) AS ActiveSinceQpc
            FROM Records r JOIN Latest l ON l.TimelineId = r.TimelineId AND r.Run IS l.Run
            WHERE r.State = 'Active' GROUP BY r.TimelineId),
        Timelines AS MATERIALIZED (SELECT * FROM AnimationTimelines),
        -- Each storyboard's ancestors through any timelines, nearest first. A walk ends at its nearest holder, the first
        -- storyboard not Active, or where an inconsistent recording would revisit an ID (Path), never at a fixed depth.
        Ancestors(StoryboardId, AncestorId, Depth, Path) AS (
            SELECT l.TimelineId, t.ParentTimelineId, 1, ',' || l.TimelineId || ',' || t.ParentTimelineId || ','
            FROM Latest l JOIN Timelines t ON t.TimelineId = l.TimelineId WHERE t.ParentTimelineId IS NOT NULL
            UNION ALL
            SELECT a.StoryboardId, t.ParentTimelineId, a.Depth + 1, a.Path || t.ParentTimelineId || ','
            FROM Ancestors a JOIN Timelines t ON t.TimelineId = a.AncestorId
            WHERE t.ParentTimelineId IS NOT NULL AND instr(a.Path, ',' || t.ParentTimelineId || ',') = 0
                AND NOT EXISTS (SELECT 1 FROM Latest h WHERE h.TimelineId = a.AncestorId AND h.State IS NOT 'Active')),
        Held AS MATERIALIZED (
            SELECT StoryboardId, HeldByStoryboardId, InheritedState FROM (
                SELECT a.StoryboardId, p.TimelineId AS HeldByStoryboardId, p.State AS InheritedState,
                    ROW_NUMBER() OVER (PARTITION BY a.StoryboardId ORDER BY a.Depth) AS Nearest
                FROM Ancestors a JOIN Latest p ON p.TimelineId = a.AncestorId WHERE p.State IS NOT 'Active')
            WHERE Nearest = 1)
        SELECT l.TimelineId AS StoryboardId, COALESCE(l.LatestName, t.Name) AS Name, l.Run, l.State, l.Operation,
            l.Ms AS StateMs, l.IsPaused, l.HasIndependentAnimation, l.IsInTimeManager, l.ChildCount, l.FirstMs,
            a.ActiveSinceMs, l.LastObservedMs, t.ParentTimelineId, t.RootTimelineId, COALESCE(t.OmittedEvents, 0) AS OmittedEvents,
            l.LastLiveState, l.Qpc AS StateQpc, l.FirstQpc, a.ActiveSinceQpc, l.LastObservedQpc, h.HeldByStoryboardId,
            h.InheritedState
        FROM Latest l LEFT JOIN ActiveSince a ON a.TimelineId = l.TimelineId
        LEFT JOIN Timelines t ON t.TimelineId = l.TimelineId
        LEFT JOIN Held h ON h.StoryboardId = l.TimelineId
        """;

    private const string ActiveStoryboardsView = """
        CREATE VIEW ActiveStoryboards AS
        -- The storyboards running: their latest state is Active and no ancestor storyboard holds their clock
        -- (HeldByStoryboardId). They are candidates to investigate for a VSync leak, not causes: the bookkeeping doesn't
        -- record which storyboard, if any, made the UI thread request a frame. EndMs is the end of the recording (its latest
        -- event, at EndQpc); ActiveForMs how long since ActiveSinceMs and SinceObservedMs how long since its latest
        -- observation, both to EndMs. A running storyboard is observed about once a second, so a larger SinceObservedMs means
        -- it hasn't ticked lately or its records were omitted (OmittedEvents). Unconfirmed is 1 when it wasn't observed for
        -- over 3 seconds (StoryboardState.UnconfirmedAfterMs): it may have stopped with its last records omitted by the
        -- runtime's limits, which then can't count them in its OmittedEvents. Null while the QPC frequency is unknown.
        SELECT b.*, x.EndMs, x.EndMs - b.ActiveSinceMs AS ActiveForMs, x.EndMs - b.LastObservedMs AS SinceObservedMs, x.EndQpc,
            b.LastObservedQpc IS NULL OR x.EndQpc - b.LastObservedQpc > 3 * x.QpcFrequency AS Unconfirmed
        FROM StoryboardStates b
        CROSS JOIN (SELECT (e.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS EndMs, e.Qpc AS EndQpc, s.QpcFrequency
            FROM Events e CROSS JOIN SessionInfo s ORDER BY e.Seq DESC LIMIT 1) x
        WHERE b.State = 'Active' AND b.HeldByStoryboardId IS NULL
        """;
}
