using System.Text;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Target;

internal static class SnapshotStorageTests
{
    private static readonly DateTime Created = new(2026, 1, 1, 0, 0, 0, DateTimeKind.Utc);

    internal static async Task RunAsync()
    {
        var directory = Path.Combine(Path.GetTempPath(), $"WinUIProfiler-SnapshotStorage-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            await RoundTripAsync(Path.Combine(directory, "roundtrip.sqlite"));
            await RetentionAsync(Path.Combine(directory, "retention.sqlite"));
            await RetentionFailureAsync(Path.Combine(directory, "retention-failure.sqlite"));
            await AtomicRetentionAsync(Path.Combine(directory, "insert-rollback.sqlite"), failInsert: true);
            await AtomicRetentionAsync(Path.Combine(directory, "fit-rollback.sqlite"), failInsert: false);
            await CpuRetentionAsync(Path.Combine(directory, "cpu-retention.sqlite"));
            await CpuCommitFailureAsync(Path.Combine(directory, "cpu-commit-failure.sqlite"), failCpu: true);
            await CpuCommitFailureAsync(Path.Combine(directory, "main-commit-failure.sqlite"), failCpu: false);
            await EscapedDocumentAsync(Path.Combine(directory, "escaped.sqlite"));
            await ProcessRoutingAsync(directory);
            await StartupFailureAsync(directory);
            await MemoryLedgerAsync(Path.Combine(directory, "ledger.sqlite"));
            await MemoryObjectsAsync(Path.Combine(directory, "objects.sqlite"));
            await MemoryLedgerRetentionAsync(Path.Combine(directory, "ledger-retention.sqlite"));
            await MemoryLedgerSizeAsync(Path.Combine(directory, "ledger-size.sqlite"));
            await MemoryLedgerRollbackAsync(Path.Combine(directory, "ledger-rollback.sqlite"));
        }
        finally
        {
            foreach (var file in Directory.GetFiles(directory)) File.Delete(file);
            Directory.Delete(directory);
        }
        Console.WriteLine("Passed: SQLite snapshots, escaped documents, comparisons, atomic retention, JSON-only startup fallback and memory ledgers.");
    }

    internal static SessionStart Source(int pid = 42) => new(pid, $"Snapshots{pid}", Created, 1000, 0, SessionCoverage.Connection);

    private static async Task RoundTripAsync(string path)
    {
        var before = Capture(100);
        var after = Capture(200, changed: true);
        var queries = new List<SessionQuery>();
        using (var writer = SessionWriter.Create(path, Source()))
        {
            await writer.SaveSnapshotAsync(before, path + ".json");
            using (SessionQueries.Observe(queries.Add))
            {
                Require(SessionFile.ReadTreeSnapshots(path).Single() is { Roots: 1, XamlNodes: 2, CompositionNodes: 2, Correlations: 2 },
                    "A completed save must be visible to a live reader before the writer closes.");
                var stored = SessionFile.ReadTreeSnapshot(path, before.CaptureId);
                Require(TreeSnapshotCodec.Encode(stored).SequenceEqual(TreeSnapshotCodec.Encode(before)),
                    "The database must retain the entire capture independently of its JSON export.");
            }
            Require(!File.Exists(path + ".json") && queries.Count == 2,
                "Snapshot reads must not require the export and must report their shared SQL queries.");
            await writer.SaveSnapshotAsync(after, path + ".json");
            await ThrowsAsync<IOException>(() => writer.SaveSnapshotAsync(before, path + ".json"));
            await ThrowsAsync<InvalidDataException>(() => writer.SaveSnapshotAsync(after with { ProcessId = 43 }, path + ".json"));
            await ThrowsAsync<InvalidDataException>(() => writer.SaveSnapshotAsync(after with
                { CreationTimeFileTime = Created.AddSeconds(1).ToFileTimeUtc() }, path + ".json"));
            await ThrowsAsync<InvalidDataException>(() => writer.SaveSnapshotAsync(after with { QpcFrequency = 2000 }, path + ".json"));
            using var cancelled = new CancellationTokenSource();
            cancelled.Cancel();
            await ThrowsAsync<OperationCanceledException>(() => writer.SaveSnapshotAsync(Capture(300), path + ".json", cancelled.Token));
            writer.Process(1, new(50, 50, 42, 7, XamlProvider.Xaml, true, "Tick", 0, []));
            writer.Close("Test complete");
            Require(writer.Failure is null, "Invalid, duplicate or cancelled captures must not stop event recording.");
            await ThrowsAsync<ObjectDisposedException>(() => writer.SaveSnapshotAsync(Capture(400), path + ".json"));
        }
        Require(SessionFile.ReadInfo(path).StoredEvents == 1 &&
            SessionFile.ReadTreeSnapshots(path).Select(row => row.CaptureId).SequenceEqual([before.CaptureId, after.CaptureId]),
            "Only successful snapshots must survive reopening, alongside the session's events.");
        var diff = new SnapshotDiffData(SnapshotViewerData.FromDocument(SessionFile.ReadTreeSnapshot(path, before.CaptureId)),
            SnapshotViewerData.FromDocument(SessionFile.ReadTreeSnapshot(path, after.CaptureId)));
        Require(diff.Xaml.Count(SnapshotChange.Properties) == 1 && diff.Composition.Count(SnapshotChange.Properties) == 1,
            "Database-only snapshots must remain usable by the existing comparison engine.");
        using (var connection = SessionFile.Open(path))
        {
            using var command = connection.CreateCommand();
            command.CommandText = """
                SELECT NodeId, RootId, ParentId, Properties -> '$.unknown.counter', Properties -> '$.explicitNull'
                FROM SnapshotNodes WHERE CaptureId = $id AND Tree = 'Xaml' AND Name = 'Child'
                """;
            command.Parameters.AddWithValue("$id", before.CaptureId.ToString("D"));
            using (var reader = command.ExecuteReader())
            {
                Require(reader.Read() && reader.GetString(0) == (ulong.MaxValue - 2).ToString() &&
                    reader.GetString(1) == ulong.MaxValue.ToString() && reader.GetString(2) == (ulong.MaxValue - 1).ToString() &&
                    reader.GetString(3) == ulong.MaxValue.ToString() && reader.GetString(4) == "null",
                    "SQL views must preserve full unsigned IDs, nested counters and explicit JSON null.");
            }
            Require(Sql.Scalar(connection, "SELECT COUNT(*) FROM SnapshotRoots") == 2 &&
                Sql.Scalar(connection, """
                    SELECT COUNT(*) FROM SnapshotCorrelations c
                    JOIN SnapshotNodes x ON x.CaptureId = c.CaptureId AND x.Tree = 'Xaml' AND x.NodeId = c.XamlNodeId
                    JOIN SnapshotNodes v ON v.CaptureId = c.CaptureId AND v.Tree = 'Composition' AND v.NodeId = c.VisualNodeId
                    """) == 4, "Root and correlation views must retain capture-local identities in both trees.");
            command.CommandText = "SELECT TotalCreated, TotalDestroyed, LiveCount FROM SnapshotResources WHERE CaptureId = $id";
            using (var reader = command.ExecuteReader())
                Require(reader.Read() && reader.GetString(0) == ulong.MaxValue.ToString() &&
                    reader.GetString(1) == "0" && reader.GetString(2) == ulong.MaxValue.ToString(),
                    "Graphics counters must stay exact decimal text rather than SQLite REAL or wrapped signed integers.");
            Require(Sql.Scalar(connection, "SELECT AllocCount FROM SnapshotSummary WHERE CaptureId = $id",
                null, ("$id", before.CaptureId.ToString("D"))) == -1,
                "Unavailable signed allocator values must remain -1, not invented zeros.");
            Require(Sql.Scalar(connection, """
                WITH Nodes AS MATERIALIZED (
                    SELECT * FROM SnapshotNodes WHERE CaptureId IN ($before, $after)),
                Roots AS MATERIALIZED (
                    SELECT * FROM SnapshotRoots WHERE CaptureId IN ($before, $after))
                SELECT COUNT(*) FROM Nodes b
                JOIN Roots br ON br.CaptureId = b.CaptureId AND br.RootId = b.RootId
                JOIN Nodes a ON a.Tree = b.Tree AND a.ObjectAddress = b.ObjectAddress AND a.Type = b.Type
                JOIN Roots ar ON ar.CaptureId = a.CaptureId AND ar.RootId = a.RootId
                    AND ar.ThreadId = br.ThreadId AND ar.XamlRootAddress = br.XamlRootAddress
                WHERE b.CaptureId = $before AND a.CaptureId = $after
                    AND (b.Properties -> '$.opacity') IS NOT (a.Properties -> '$.opacity')
                """, null, ("$before", before.CaptureId.ToString("D")), ("$after", after.CaptureId.ToString("D"))) == 2,
                "SQLite must compare property changes using rooted object identity, not changing capture-local node IDs.");
        }
        using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
        {
            connection.Open();
            Sql.Execute(connection, """
                DROP VIEW SnapshotSummary; DROP VIEW SnapshotRoots; DROP VIEW SnapshotNodes;
                DROP VIEW SnapshotCorrelations; DROP VIEW SnapshotResources;
                """);
            Require(Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE name LIKE 'Memory%'") == 0,
                "A recording without a memory ledger must not carry its tables.");
            Require(SessionFile.ReadLatestMemoryLedger(path) is { Ledger: null, StoredDetail: null, BlocksStored: 0 } latest &&
                latest.CaptureId == after.CaptureId, "A recording from before memory was captured must open and say it has none.");
            Sql.Execute(connection, "DROP TABLE TreeSnapshots");
        }
        Require(SessionFile.ReadLatestMemoryLedger(path) is null, "A recording without snapshots must have no memory result.");
        Require(SessionFile.ReadTreeSnapshots(path).Count == 0, "Earlier databases must remain readable without snapshots.");
        await ThrowsAsync<InvalidDataException>(() =>
        {
            SessionFile.ReadTreeSnapshot(path, before.CaptureId);
            return Task.CompletedTask;
        });
    }

    private static async Task RetentionAsync(string path)
    {
        using (var writer = SessionWriter.Create(path, Source(), 1024 * 1024))
        {
            var captures = new List<TreeSnapshotDocument>();
            for (var i = 0; i < 8; i++)
            {
                var capture = Capture(i * 100, padding: new string('x', 48_000));
                captures.Add(capture);
                await writer.SaveSnapshotAsync(capture, path + ".json");
            }
            var retained = SessionFile.ReadTreeSnapshots(path);
            Require(retained.Count is > 0 and < 8 && retained.Last().CaptureId == captures.Last().CaptureId &&
                !retained.Any(row => row.CaptureId == captures[0].CaptureId),
                "Size retention must delete whole oldest captures, including a capture whose end QPC is zero.");
            foreach (var capture in retained) SessionFile.ReadTreeSnapshot(path, capture.CaptureId);
            var oversized = Capture(900, padding: new string('x', 48_000));
            oversized = oversized with
            {
                XamlNodes = oversized.XamlNodes.Concat(Enumerable.Range(1, 24).Select(i =>
                    oversized.XamlNodes[1] with { Id = (ulong)i, ChildIndex = i })).ToArray()
            };
            await ThrowsAsync<IOException>(() => writer.SaveSnapshotAsync(oversized, path + ".json"));
            Require(SessionFile.ReadTreeSnapshots(path).Select(row => row.CaptureId).SequenceEqual(retained.Select(row => row.CaptureId)),
                "An oversized snapshot must fail explicitly without evicting retained history.");
            writer.Close("Test complete");
            Require(writer.Failure is null && new FileInfo(path).Length <= 1024 * 1024,
                "Snapshot-only recordings must respect the existing session size limit.");
        }
        File.Delete(path);
        using (var writer = SessionWriter.Create(path, Source(), 1024 * 1024))
        {
            var capture = Capture(1_000_000);
            await writer.SaveSnapshotAsync(capture, path + ".json");
            for (var i = 1; i <= 10_000; i++)
                writer.Process(i, new(i, i, 42, 7, XamlProvider.Xaml, true, "Tick", 0, [new("Text", new string('x', 120))]));
            await writer.SaveSnapshotAsync(Capture(2_000_000, padding: new string('x', 48_000)), path + ".json");
            Require(writer.Status.StoredEvents == SessionFile.ReadInfo(path).StoredEvents &&
                writer.Status.CompleteFromSeconds is > 0,
                "Successful snapshot retention must publish its committed event count and cutoff.");
            writer.Close("Test complete");
            Require(writer.Failure is null && SessionFile.ReadInfo(path).CompleteFromSeq is not null &&
                SessionFile.ReadTreeSnapshots(path).Any(row => row.CaptureId == capture.CaptureId),
                "Trimming older ETW events must not invalidate a newer, self-contained stored snapshot.");
        }
    }

    private static async Task ProcessRoutingAsync(string directory)
    {
        using var group = new ProcessRecordingGroup([Source(), Source(43)], 42, null, directory);
        var capture = Capture(100);
        await group.SaveSnapshotAsync(capture, Path.Combine(directory, "capture.json"), default);
        group.Close("Test complete");
        Require(SessionFile.ReadTreeSnapshots(group.RecordingPaths[0]).Single().CaptureId == capture.CaptureId &&
            SessionFile.ReadTreeSnapshots(group.RecordingPaths[1]).Count == 0,
            "A startup recording group must save snapshots only in the connected target's database.");
        var closed = await ThrowsAsync<IOException>(() => group.SaveSnapshotAsync(Capture(200),
            Path.Combine(directory, "closed.json"), default));
        Require(closed.InnerException is ObjectDisposedException && closed.Message.Contains("closed.json"),
            "A recording closed after use must still report snapshot storage errors with the saved export path.");
    }

    private static async Task RetentionFailureAsync(string path)
    {
        using var writer = SessionWriter.Create(path, Source(), 1024 * 1024);
        for (var i = 1; i <= 1000; i++)
            writer.Process(i, new(i, i, 42, 7, XamlProvider.Xaml, true, "ElementEnteredTree", 0,
                [new("ElementId", (long)i), new("PeerHandle", 0x1000L + i), new("Text", new string('x', 256))]));
        await writer.SaveSnapshotAsync(Capture(1_000_000), path + ".json");
        var originalStatus = writer.Status;
        var capture = LargeCapture(2_000_000);
        using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
        {
            connection.Open();
            Require(SessionFile.ReadInfo(path).CompleteFromSeq is null &&
                Sql.Scalar(connection, "PRAGMA page_count") * Sql.Scalar(connection, "PRAGMA page_size") +
                    TreeSnapshotCodec.Encode(capture).LongLength > writer.LimitBytes * 0.9,
                "The fault must occur during snapshot-triggered retention, not while seeding events.");
            // Let the first pass advance status before a later Events delete fails.
            Sql.Execute(connection, """
                CREATE TRIGGER FailRetention BEFORE DELETE ON Events
                WHEN OLD.Seq >= 51
                BEGIN SELECT RAISE(ABORT, 'injected retention failure'); END
                """);
        }
        var error = await ThrowsAsync<SqliteException>(() => writer.SaveSnapshotAsync(capture, path + ".json")
            .WaitAsync(TimeSpan.FromSeconds(10)));
        Require(ReferenceEquals(writer.Failure, error) && error.Message.Contains("injected retention failure"),
            "Retention rollback must enter Run's fatal failure path before any producer can reuse stale index caches.");
        Require(writer.Status == originalStatus,
            "A failure during retention must restore the status from before its first trimming pass.");
        writer.Process(1001, new(1001, 1001, 42, 7, XamlProvider.Xaml, true, "ElementEnteredTree", 0,
            [new("ElementId", 1L), new("PeerHandle", 0x1001L)]));
        var subsequent = await ThrowsAsync<IOException>(() => writer.SaveSnapshotAsync(Capture(3_000_000), path + ".json"));
        Require(ReferenceEquals(subsequent.InnerException, error), "Later snapshot saves must expose the original writer failure.");
        writer.Close("Test complete");
        using var retained = SessionFile.Open(path);
        Require(Sql.Scalar(retained, "SELECT COUNT(*) FROM Events") == 1000 &&
            Sql.Scalar(retained, "SELECT COUNT(*) FROM Objects") == 1000 &&
            Sql.Scalar(retained, "SELECT COUNT(*) FROM TreeSnapshots") == 1,
            "Failed retention must roll back its rows and prevent further writes from stale cached state.");
    }

    private static async Task EscapedDocumentAsync(string path)
    {
        // Native JSON can contain raw icon/emoji text that System.Text.Json escapes even with relaxed encoding.
        var text = string.Concat(Enumerable.Repeat("\uE700\U0001F600", 7000));
        using var properties = JsonDocument.Parse("{\"text\":\"" + text + "\"}");
        var capture = Capture(100);
        capture = capture with
        {
            XamlNodes = capture.XamlNodes.Concat(Enumerable.Range(1, 540).Select(i =>
                capture.XamlNodes[1] with { Id = (ulong)i, ChildIndex = i + 1, ObjectAddress = $"0x{0x2000 + i:X}",
                    Properties = properties.RootElement })).ToArray()
        };
        var savedBytes = TreeSnapshotCodec.Encode(capture);
        var nativeBytes = Encoding.UTF8.GetBytes(Encoding.UTF8.GetString(savedBytes)
            .Replace("\\uE700", "\uE700", StringComparison.OrdinalIgnoreCase)
            .Replace("\\uD83D\\uDE00", "\U0001F600", StringComparison.OrdinalIgnoreCase));
        Require(nativeBytes.Length < TapProtocol.MaximumSnapshotBytes && savedBytes.Length > TapProtocol.MaximumSnapshotBytes,
            "The fixture must represent a valid transfer whose escaped saved document exceeds the transfer limit.");
        var native = TreeSnapshotCodec.Decode(nativeBytes);
        await ThrowsAsync<InvalidDataException>(() =>
        {
            TreeSnapshotCodec.Decode(savedBytes);
            return Task.CompletedTask;
        });
        var jsonPath = Path.ChangeExtension(path, ".json");
        await using (var output = File.Create(jsonPath)) await TreeSnapshotCodec.WriteAsync(output, native, default);
        using (var writer = SessionWriter.Create(path, Source()))
        {
            await writer.SaveSnapshotAsync(native, jsonPath);
            writer.Close("Test complete");
            Require(writer.Failure is null, "A valid escaped document must not stop snapshot recording.");
        }
        var fromFile = await SnapshotViewerData.LoadAsync(jsonPath);
        File.Delete(jsonPath);
        var fromDatabase = SnapshotViewerData.FromDocument(SessionFile.ReadTreeSnapshot(path, capture.CaptureId));
        Require(fromDatabase.Xaml.Nodes[1].Properties.GetProperty("text").GetString() == text &&
            new SnapshotDiffData(fromFile, fromDatabase).Xaml.Nodes.All(node => node.Change == SnapshotChange.None),
            "Expanded exports and database-only comparisons must validate stored documents, not transferred byte lengths.");
    }

    private static async Task AtomicRetentionAsync(string path, bool failInsert)
    {
        using var writer = SessionWriter.Create(path, Source(), 1024 * 1024);
        if (failInsert)
        {
            for (var i = 1; i <= 1000; i++)
                writer.Process(i, new(1000 + i, i, 42, 7, XamlProvider.Xaml, true, "ElementEnteredTree", 0,
                    [new("ElementId", (long)i), new("PeerHandle", 0x1000L + i), new("Text", new string('x', 256))]));
            for (var i = 1; i <= 10; i++)
                writer.PostSample(new(i, 42, 7, [new(null, 0x1234)]), wait: true);
        }
        else
        {
            // The last event cannot be trimmed. It fits alone, but not alongside the incoming snapshot.
            writer.Process(1, new(1000, 1, 42, 7, XamlProvider.Xaml, true, "Tick", 0, [new("Text", new string('x', 530_000))]));
        }
        var retained = Capture(0);
        await writer.SaveSnapshotAsync(retained, path + ".json");
        var originalStatus = writer.Status;
        var rejected = LargeCapture(2_000_000);
        using (var connection = new SqliteConnection($"Data Source={path};Pooling=False"))
        {
            connection.Open();
            Require((Sql.Scalar(connection, "PRAGMA page_count") - Sql.Scalar(connection, "PRAGMA freelist_count")) *
                Sql.Scalar(connection, "PRAGMA page_size") + TreeSnapshotCodec.Encode(rejected).LongLength > writer.LimitBytes * 0.9,
                "The rejected save must require retention, not just fail without deleting any history.");
            if (failInsert)
                Sql.Execute(connection, """
                    CREATE TRIGGER FailSnapshot BEFORE INSERT ON TreeSnapshots
                    BEGIN
                        SELECT CASE
                            WHEN (SELECT COUNT(*) FROM Events) = 1000 OR (SELECT COUNT(*) FROM TreeSnapshots) <> 0
                            THEN RAISE(ABORT, 'fixture did not trim snapshots and events')
                            ELSE RAISE(ABORT, 'injected atomic insertion failure')
                        END;
                    END
                    """);
        }
        Exception error = failInsert
            ? await ThrowsAsync<SqliteException>(() => writer.SaveSnapshotAsync(rejected, path + ".json")
                .WaitAsync(TimeSpan.FromSeconds(10)))
            : await ThrowsAsync<IOException>(() => writer.SaveSnapshotAsync(rejected, path + ".json")
                .WaitAsync(TimeSpan.FromSeconds(10)));
        Require(writer.Status == originalStatus,
            "A rejected snapshot must restore its exposed recording status before reporting failure.");
        writer.Close("Test complete");
        using var restored = SessionFile.Open(path, includeCpu: true);
        Require(SessionFile.ReadTreeSnapshots(path).SingleOrDefault()?.CaptureId == retained.CaptureId &&
            Sql.Scalar(restored, "SELECT COUNT(*) FROM Events") == (failInsert ? 1000 : 1) &&
            Sql.Scalar(restored, "SELECT COUNT(*) FROM Objects") == (failInsert ? 1000 : 0) &&
            (failInsert
                ? Sql.Scalar(restored, "SELECT COUNT(*) FROM CpuSamples") == 10 &&
                    Sql.Scalar(restored, "SELECT COUNT(*) FROM CallStacks") == 1 &&
                    Sql.Scalar(restored, "SELECT COUNT(*) FROM CodeAddresses") == 1 &&
                    Sql.Scalar(restored, "SELECT Trimmed FROM cpu.CpuSessionInfo") == 0
                : CpuProfileReader.ReadSampling(path) is null && !File.Exists(CpuSchema.PathFor(path))) &&
            SessionFile.ReadInfo(path).CompleteFromSeq is null,
            "An insertion or final-fit rejection must roll back all retention, including snapshots, events, objects and CPU stacks.");
        Require(ReferenceEquals(writer.Failure, error) &&
            error.Message.Contains(failInsert ? "injected atomic insertion failure" : "cannot fit"),
            "A rollback after retention must stop the writer rather than reuse its modified cached indexes.");
    }

    private static async Task CpuRetentionAsync(string path)
    {
        using var writer = SessionWriter.Create(path, Source(), 1024 * 1024);
        for (var index = 0; index < 5_000; index++)
            writer.PostSample(new(index + 1, 42, 7, [new(null, 0x10000UL + (ulong)index)]), wait: true);
        await writer.SaveSnapshotAsync(Capture(0), path + ".json");
        var before = CpuProfileReader.ReadSampling(path)!.Samples;
        var capture = LargeCapture(1_000_000);
        await writer.SaveSnapshotAsync(capture, path + ".json");
        writer.SetCpuSampling(new(1.0, false, 5_000, []), null);
        writer.Close("Test complete");
        var bytes = new FileInfo(path).Length + new FileInfo(CpuSchema.PathFor(path)).Length;
        Require(writer.Failure is null && bytes <= writer.LimitBytes && writer.Status.FileBytes == bytes &&
            SessionFile.ReadTreeSnapshots(path).Single().CaptureId == capture.CaptureId &&
            CpuProfileReader.ReadSampling(path) is { Samples: > 0, Note: CpuSampleIndex.TrimmedNote } sampling &&
            sampling.Samples < before,
            "Snapshot retention must reclaim CPU storage and respect the shared two-file budget without losing the saved capture.");
    }

    private static async Task CpuCommitFailureAsync(string path, bool failCpu)
    {
        using var fault = new CpuStorageFailureTests.WriteFault(path, cpu: failCpu);
        using var writer = SessionWriter.Create(path, Source(), 1024 * 1024);
        for (var i = 1; i <= 1000; i++)
            writer.Process(i, new(1000 + i, i, 42, 7, XamlProvider.Xaml, true, "Tick", 0,
                [new("Text", new string('x', 400))]));
        writer.PostSample(new(1001, 42, 7, [new(null, 0x1234)]), wait: true);
        writer.PostSample(new(5000, 42, 7, [new(null, 0x1234)]), wait: true);
        var retained = Capture(0);
        await writer.SaveSnapshotAsync(retained, path + ".json");
        var originalStatus = writer.Status;
        var capture = LargeCapture(2_000_000);
        fault.Arm();
        var error = await ThrowsAsync<SqliteException>(() => writer.SaveSnapshotAsync(capture, path + ".json")
            .WaitAsync(TimeSpan.FromSeconds(10)));
        Require(fault.Fired && error.SqliteErrorCode == 10 && ReferenceEquals(writer.Failure, error),
            "A snapshot commit failure must report the original WAL error and stop recording.");
        if (!failCpu)
            Require(writer.Status == originalStatus, "A failed main commit must restore the pre-retention status.");
        var failedStatus = writer.Status;
        writer.Close("Test complete");
        using var connection = SessionFile.Open(path, includeCpu: true);
        Require(Sql.Scalar(connection, "SELECT COUNT(*) FROM cpu.CpuSamples") == 2,
            "CPU cleanup must roll back when either commit fails.");
        if (failCpu)
        {
            var bytes = (Sql.Scalar(connection, "PRAGMA main.page_count") + Sql.Scalar(connection, "PRAGMA cpu.page_count")) *
                Sql.Scalar(connection, "PRAGMA main.page_size");
            Require(bytes != originalStatus.FileBytes, "The committed snapshot must change the combined storage size in this fixture.");
            Require(failedStatus.FileBytes == bytes && writer.Status.FileBytes == bytes,
                $"After CPU rollback, storage status must show {bytes} committed bytes, not {failedStatus.FileBytes}.");
            Require(SessionFile.ReadTreeSnapshots(path).Single().CaptureId == capture.CaptureId &&
                Sql.Scalar(connection, "SELECT CompleteFromQpc FROM SessionInfo") > 1001 &&
                writer.Status.StoredEvents == Sql.Scalar(connection, "SELECT COUNT(*) FROM Events") &&
                CpuProfileReader.ReadSampling(path) is { Samples: 1, Note: CpuProfileReader.FilteredNote },
                "A failed CPU commit must preserve main's committed capture/cutoff and hide stale CPU history after reopening.");
        }
        else
        {
            Require(SessionFile.ReadTreeSnapshots(path).Single().CaptureId == retained.CaptureId &&
                Sql.Scalar(connection, "SELECT COUNT(*) FROM Events") == 1000 &&
                SessionFile.ReadInfo(path).CompleteFromSeq is null &&
                CpuProfileReader.ReadSampling(path) is { Samples: 2, Note: null },
                "A failed main commit must preserve all original captures, events and CPU history.");
        }
    }

    private static async Task StartupFailureAsync(string directory)
    {
        using (var group = new ProcessRecordingGroup([Source() with { ProcessName = "StartupFailure" }], 42, null, directory))
        {
            var recordingPath = group.SnapshotRecordingPath!;
            group.AbortStartup();
            for (var i = 1; i <= 2; i++)
            {
                var capture = Capture(i * 100);
                var jsonPath = Path.Combine(directory, $"json-only-{i}.json");
                await using (var output = File.Create(jsonPath)) await TreeSnapshotCodec.WriteAsync(output, capture, default);
                await group.SaveSnapshotAsync(capture, jsonPath, default);
                Require((await SnapshotViewerData.LoadAsync(jsonPath)).Document.CaptureId == capture.CaptureId,
                    "Initial and subsequent JSON-only captures must remain usable after ETW startup fails.");
            }
            Require(group.SnapshotRecordingPath is null && SessionFile.ReadTreeSnapshots(recordingPath).Count == 0,
                "Failed-startup recording inventories may stay visible, but JSON-only captures must not claim database storage.");
        }
        using (var group = new ProcessRecordingGroup([Source() with { ProcessName = "ActiveFailure" }], 42, null, directory))
        {
            var jsonPath = Path.Combine(directory, "active-failure.json");
            var invalid = await ThrowsAsync<IOException>(() => group.SaveSnapshotAsync(Capture(100) with { ProcessId = 43 },
                jsonPath, default));
            Require(invalid.InnerException is InvalidDataException && invalid.Message.Contains(jsonPath),
                "Active-recording validation failures must report the saved JSON path instead of silently falling back.");
            using (var connection = new SqliteConnection($"Data Source={group.SnapshotRecordingPath};Pooling=False"))
            {
                connection.Open();
                Sql.Execute(connection, """
                    CREATE TRIGGER FailSnapshot BEFORE INSERT ON TreeSnapshots
                    BEGIN SELECT RAISE(ABORT, 'injected snapshot failure'); END
                    """);
            }
            var error = await ThrowsAsync<IOException>(() => group.SaveSnapshotAsync(Capture(200), jsonPath, default));
            Require(error.InnerException is SqliteException && error.Message.Contains(jsonPath),
                "Active-recording SQL failures must remain visible and identify the saved export.");
            using (var connection = new SqliteConnection($"Data Source={group.SnapshotRecordingPath};Pooling=False"))
            {
                connection.Open();
                Sql.Execute(connection, "DROP TRIGGER FailSnapshot");
            }
            await group.SaveSnapshotAsync(Capture(300), jsonPath, default);
            Require(SessionFile.ReadTreeSnapshots(group.SnapshotRecordingPath!).Count == 1,
                "An insertion failure without retention must remain recoverable.");
        }
    }

    private static async Task MemoryLedgerAsync(string path)
    {
        var (ledger, detail) = MemoryLedgerTests.Sample();
        var capture = TreeSnapshotCodec.WithMemory(Capture(100), ledger);
        var later = Capture(200);
        var jsonPath = Path.ChangeExtension(path, ".json");
        await using (var output = File.Create(jsonPath)) await TreeSnapshotCodec.WriteAsync(output, capture, default);
        using (var writer = SessionWriter.Create(path, Source()))
        {
            Require(await writer.SaveSnapshotAsync(capture, jsonPath, memory: detail) == "blocks", "A ledger that fits must be stored whole.");
            var stored = SessionFile.ReadLatestMemoryLedger(path)!;
            Require(stored is { StoredDetail: "blocks", BlocksStored: 3, Ledger: not null } && stored.CaptureId == capture.CaptureId &&
                JsonSerializer.Serialize(stored.Ledger) == JsonSerializer.Serialize(ledger), "A stored ledger must equal the measured one.");
            using (var connection = SessionFile.Open(path))
            {
                Require(Sql.Scalar(connection, "SELECT SUM(Bytes) FROM MemoryRows WHERE ParentId IS NULL") == ledger.TotalBytes &&
                    Sql.Scalar(connection, "SELECT TotalBytes FROM MemorySummary") == ledger.TotalBytes &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryRows") == ledger.Rows.Count &&
                    Sql.Scalar(connection, """
                        SELECT COUNT(*) FROM (SELECT p.RowId FROM MemoryRows p JOIN MemoryRows c ON c.CaptureId = p.CaptureId AND c.ParentId = p.RowId
                            GROUP BY p.RowId HAVING SUM(c.Bytes) <> MAX(p.Bytes))
                        """) == 0, "The SQL rows must sum at every level.");
                Require(Sql.Scalar(connection, "SELECT SUM(PrivateResidentBytes) FROM MemoryRegionList") == ledger.VisibleBytes &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryRegionList WHERE Category = $c AND Owner = $o", null,
                        ("$c", "stack"), ("$o", "7")) == 1 &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryBlockList WHERE Address = $a AND Heap = $h AND Backend = $b", null,
                        ("$a", "0x10100"), ("$h", "0x10000"), ("$b", "NT")) == 1, "The region and block views must be readable.");
                Require(Sql.Scalar(connection, "SELECT SUM(Bytes) FROM MemoryNameList") == ledger.TotalBytes &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryBlockList WHERE Kind = 'unnamed' AND Name LIKE 'Heap blocks without a tag%'") == 3,
                    "The names must sum to the total, and each block must have its name.");
            }

            foreach (var file in new[] { path, jsonPath })
            {
                using var json = JsonDocument.Parse(Cli(["snapshot", "memory", file, "--json"]));
                var rows = json.RootElement.GetProperty("ledger").GetProperty("rows").EnumerateArray().ToArray();
                Require(json.RootElement.GetProperty("status").GetString() == ledger.Status && rows.Length == ledger.Rows.Count &&
                    json.RootElement.GetProperty("ledger").GetProperty("totalBytes").GetInt64() == ledger.TotalBytes,
                    "The CLI must show the same ledger from the snapshot and from the recording.");
                Require(json.RootElement.GetProperty("ledger").GetProperty("attribution").GetProperty("rows").GetArrayLength() == ledger.Attribution!.Rows.Count,
                    "The CLI must show the names from both files.");
                Require((json.RootElement.GetProperty("storedDetail").ValueKind == JsonValueKind.Null) == (file == jsonPath),
                    "Only a recording can say which details it stored.");
                var text = Cli(["snapshot", "memory", file]);
                Require(text.Contains("app.exe", StringComparison.Ordinal) && text.Contains("(estimated)", StringComparison.Ordinal) &&
                    text.Contains("0x15000", StringComparison.Ordinal) && text.Contains("Heap headers and rounding", StringComparison.Ordinal) &&
                    text.Contains(ledger.Attribution!.HeapStacks.Reason!, StringComparison.Ordinal), $"The text must show files, estimates and unknown ranges: {text}");
            }

            Require(await writer.SaveSnapshotAsync(later, path + ".json") is null, "A snapshot without memory must store no ledger.");
            writer.Close("Test complete");
            Require(writer.Failure is null, "Storing a ledger must not stop the recording.");
        }
        Require(SessionFile.ReadLatestMemoryLedger(path) is { Ledger: null } latest && latest.CaptureId == later.CaptureId &&
            Cli(["snapshot", "memory", path]).Contains(MemoryLedger.NotCaptured, StringComparison.Ordinal),
            "An older ledger must not stand in for a later snapshot without one.");

        // Blocks go first, then regions, then the lower rows. The total always stays.
        var available = long.MaxValue;
        foreach (var tier in new[] { "blocks", "regions", "rows", "summary" })
        {
            var write = LedgerWrite.Choose(ledger, detail, available, long.MaxValue, 4096);
            Require(write.StoredDetail == tier && write.Ledger.TotalBytes == ledger.TotalBytes &&
                write.Ledger.Rows.Where(row => row.ParentId is null).Sum(row => row.Bytes) == ledger.TotalBytes &&
                (write.Detail?.Blocks.Length ?? 0) == (tier == "blocks" ? 3 : 0) && (write.Detail is null) == (tier is "rows" or "summary"),
                $"With {available} bytes left the ledger must be reduced to {tier}, not {write.StoredDetail}.");
            available = write.IncomingBytes - 1;
        }
        LedgerWrite Whole(MemoryLedger value, MemoryLedgerDetail with) => LedgerWrite.Choose(value, with, long.MaxValue, long.MaxValue, 4096);
        Require(Whole(ledger with { BlockCount = ledger.BlockCount + 1 }, detail!).StoredDetail == "regions",
            "An incomplete block list must not be stored as a complete one.");
        Require(Whole(ledger, detail! with { Blocks = [detail.Blocks[0], detail.Blocks[1], detail.Blocks[0]] }).StoredDetail == "regions",
            "A block list with one address twice must not be stored as a complete one.");
        var wide = detail! with { Paths = detail.Paths.ToDictionary(item => item.Key, item => new string('\u6F22', item.Value.Length)) };
        Require(Whole(ledger, wide).IncomingBytes > Whole(ledger, detail).IncomingBytes, "The size estimate must count bytes, not characters.");
    }

    private static async Task MemoryObjectsAsync(string path)
    {
        var (memory, ids) = MemoryMapTests.Sample();
        var (ledger, detail) = (memory.Ledger, memory.Detail!);
        var (first, image, unused) = (MemoryObjectMapper.Hex(ids[0]), MemoryObjectMapper.Hex(ids[2]), MemoryObjectMapper.Hex(ids[3]));
        var capture = TreeSnapshotCodec.WithMemory(Capture(100), ledger);
        var jsonPath = Path.ChangeExtension(path, ".json");
        await using (var output = File.Create(jsonPath)) await TreeSnapshotCodec.WriteAsync(output, capture, default);
        using (var writer = SessionWriter.Create(path, Source()))
        {
            Require(await writer.SaveSnapshotAsync(capture, jsonPath, memory: detail) == "blocks", "The objects must be stored with the blocks.");
            writer.Close("Test complete");
        }

        using (var connection = SessionFile.Open(path))
        {
            long Value(string sql) => Sql.Scalar(connection, sql);
            var totals = ledger.Objects!.Totals;
            Require(Value("SELECT COUNT(*) FROM MemoryObjectList") == 4 &&
                Value("SELECT SUM(ResidentBytes) FROM MemoryObjectList WHERE Use = 'element'") == totals.Elements.ResidentBytes &&
                Value("SELECT SUM(ResidentBytes) FROM MemoryObjectList WHERE Use = 'shared'") == totals.Shared.ResidentBytes &&
                Value("SELECT SUM(ResidentBytes) FROM MemoryObjectList WHERE Use = 'noUser'") == totals.NoUser.ResidentBytes,
                "The stored objects must sum to the totals.");
            Require(Value("SELECT COUNT(*) FROM MemoryBlockList b JOIN MemoryObjectList o ON (o.CaptureId, o.Object, o.Use) = (b.CaptureId, b.Object, b.ObjectUse)") == 4 &&
                Value("SELECT COUNT(*) FROM MemoryBlockList WHERE Object IS NULL") == 3 &&
                Value("SELECT COUNT(*) FROM MemorySummary WHERE ObjectStatus = 'complete'") == 1, "Each block must have its object.");
            Require(Value($"""
                WITH RECURSIVE Uses(Id) AS (SELECT {ids[2]} UNION SELECT l.FromId FROM Uses u JOIN MemoryObjectLinks l ON l.ToId = u.Id)
                SELECT COUNT(*) FROM MemoryObjects WHERE Kind = 'element' AND ObjectId IN (SELECT Id FROM Uses)
                """) == 2, "The links must lead from a shared object to its users.");
        }

        foreach (var file in new[] { path, jsonPath })
        {
            JsonElement Json(params string[] options)
            {
                using var json = JsonDocument.Parse(Cli(["snapshot", "memory", file, .. options, "--json"]));
                return json.RootElement.Clone();
            }

            var element = Json("--element", first.ToLowerInvariant().Replace("0x", "0X", StringComparison.Ordinal)).GetProperty("element");
            var shared = element.GetProperty("shared");
            Require(element.GetProperty("complete").GetBoolean() && element.GetProperty("own")[0].GetProperty("residentBytes").GetInt64() == 10 &&
                shared.GetArrayLength() == 1 && shared[0].GetProperty("id").GetString() == image && shared[0].GetProperty("userCount").GetInt64() == 2,
                "An element must show its own memory and, separately, what it shares.");
            var list = Json("--shared").GetProperty("shared");
            Require(list.GetArrayLength() == 1 && list[0].GetProperty("users").GetArrayLength() == 2, "The shared list must name the users.");
            var unmatched = Json("--unmatched");
            Require(unmatched.GetProperty("noUserObjects")[0].GetProperty("id").GetString() == unused && unmatched.GetProperty("mismatchCount").GetInt64() == 1 &&
                unmatched.GetProperty("noObject").GetProperty("residentBytes").GetInt64() == 50, "The rest must be listed as not matched.");

            Require(Cli(["snapshot", "memory", file]).Contains("By element (complete):", StringComparison.Ordinal) &&
                Cli(["snapshot", "memory", file, "--element", first]).Contains(image, StringComparison.Ordinal) &&
                Cli(["snapshot", "memory", file, "--shared"]).Contains(first, StringComparison.Ordinal) &&
                Cli(["snapshot", "memory", file, "--unmatched"]).Contains("(notFound)", StringComparison.Ordinal), "The text must show the objects.");
            foreach (var (options, code) in new (string[], int)[]
                { (["--element", "0x1"], 3), (["--element", "12"], 2), (["--element"], 2), (["--shared", "--unmatched"], 2) })
                Require(CliApplication.Run(["snapshot", "memory", file, .. options], TextWriter.Null, TextWriter.Null, default) == code,
                    $"{string.Join(" ", options)} must fail with {code}.");
        }

        // The reading missed something, so the list of an element can be too short even in a file with everything that was read.
        var partial = ledger with { Objects = ledger.Objects! with { Status = MemoryObjectMap.Partial, Notes = ["dcompi.dll: no answer"] } };
        var partialCapture = TreeSnapshotCodec.WithMemory(Capture(200), partial);
        await using (var output = File.Create(jsonPath)) await TreeSnapshotCodec.WriteAsync(output, partialCapture, default);
        var partialPath = path + ".partial.sqlite";
        using (var writer = SessionWriter.Create(partialPath, Source()))
        {
            await writer.SaveSnapshotAsync(partialCapture, jsonPath, memory: detail);
            var twoUses = MemoryMapTests.TwoUses();
            await writer.SaveSnapshotAsync(TreeSnapshotCodec.WithMemory(Capture(100), twoUses.Ledger), jsonPath, memory: twoUses.Detail);
            writer.Close("Test complete");
        }

        foreach (var file in new[] { partialPath, jsonPath })
        {
            using var json = JsonDocument.Parse(Cli(["snapshot", "memory", file, "--element", first, "--json"]));
            Require(!json.RootElement.GetProperty("element").GetProperty("complete").GetBoolean(), "An element of a partial reading must not be called complete.");
            var text = Cli(["snapshot", "memory", file, "--element", first]);
            Require(text.Contains("not read completely", StringComparison.Ordinal) && !text.Contains("only the largest objects", StringComparison.Ordinal),
                "The text must say why something can be missing.");
        }

        using (var connection = SessionFile.Open(partialPath))
        {
            const string Joined = "FROM MemoryBlockList b JOIN MemoryObjectList o ON (o.CaptureId, o.Object, o.Use) = (b.CaptureId, b.Object, b.ObjectUse) WHERE b.RequestedBytes";
            // Each of the two snapshots has one block of 30 bytes.
            Require(Sql.Scalar(connection, $"SELECT COUNT(*) {Joined} = 30") == 2 &&
                Sql.Scalar(connection, $"SELECT COUNT(*) {Joined} = 30 AND o.Use = 'oneUser' AND o.Bytes = 30") == 1 &&
                Sql.Scalar(connection, "SELECT COUNT(DISTINCT Use) FROM MemoryObjectList WHERE Object = (SELECT Object FROM MemoryObjectList WHERE Bytes = 30 AND Blocks = 1)") == 2,
                "An object with two uses must have each block once.");
        }

        var regions = LedgerWrite.Choose(ledger, detail, LedgerWrite.Choose(ledger, detail, long.MaxValue, long.MaxValue, 4096).IncomingBytes - 1, long.MaxValue, 4096);
        Require(regions is { StoredDetail: "regions", Detail.Objects: not null }, "The objects must be kept without the blocks.");
    }

    private static async Task MemoryLedgerRetentionAsync(string path)
    {
        var (ledger, detail) = MemoryLedgerTests.Sample(20_000);
        detail = detail! with { Objects = MemoryMapTests.Sample().Capture.Detail!.Objects };
        using (var writer = SessionWriter.Create(path, Source(), 1024 * 1024))
        {
            TreeSnapshotDocument last = null!;
            for (var i = 0; i < 12; i++)
            {
                last = TreeSnapshotCodec.WithMemory(Capture(i * 100, padding: new string((char)120, 24_000)), ledger);
                Require(await writer.SaveSnapshotAsync(last, path + ".json", memory: detail) == "regions",
                    "Blocks that would take most of a small recording must be left out.");
            }
            Require(SessionFile.ReadLatestMemoryLedger(path) is { StoredDetail: "regions", BlocksStored: 0, Ledger: { BlockCount: 20_000 } kept } latest &&
                latest.CaptureId == last.CaptureId && kept.TotalBytes == ledger.TotalBytes, "A reduced recording must keep the ledger and its block count.");
            Require(Cli(["snapshot", "memory", path]).Contains("Not stored: size limit", StringComparison.Ordinal), "The CLI must say what was not stored.");
            writer.Close("Test complete");
            Require(writer.Failure is null && new FileInfo(path).Length <= writer.LimitBytes, "Ledgers must respect the recording limit.");
        }
        using var connection = SessionFile.Open(path);
        var snapshots = Sql.Scalar(connection, "SELECT COUNT(*) FROM TreeSnapshots");
        Require(snapshots is > 0 and < 12 && Sql.Scalar(connection,
            "SELECT COUNT(*) FROM MemoryLedgers WHERE CaptureId IN (SELECT CaptureId FROM TreeSnapshots)") == snapshots,
            "Old ledgers must be removed with their snapshots.");
        foreach (var table in new[] { "MemoryLedgers", "MemoryLedgerRows", "MemoryRegions", "MemoryNames", "MemoryObjects", "MemoryObjectLinks" })
            Require(Sql.Scalar(connection, $"SELECT COUNT(DISTINCT LedgerId) FROM {table}") == snapshots, $"{table} must keep no rows of a removed snapshot.");
    }

    // Text just over what fits in a page takes a whole second page, far more than its length. The same estimated size in
    // shorter texts fits, so only the space really taken can explain the smaller form.
    private static async Task MemoryLedgerSizeAsync(string path)
    {
        const int count = 100;
        const int length = 1100;
        const int shortLength = (96 + 2 * length) / 8 - 48;
        const int shortNameLength = (80 + 2 * (length + 20)) / 8 - 40 - 20;
        var (ledger, detail) = MemoryLedgerTests.Sample();
        (MemoryLedger, MemoryLedgerDetail?) Regions(int regions, int size) => (ledger with { RegionCount = regions }, detail! with
        {
            Blocks = [],
            Regions = [.. Enumerable.Range(1, regions).Select(i => detail.Regions[0] with { Address = (ulong)i << 20, Allocation = (ulong)i << 20 })],
            Paths = Enumerable.Range(1, regions).ToDictionary(i => (ulong)i << 20, _ => new string('p', size))
        });
        (MemoryLedger, MemoryLedgerDetail?) Rows(int rows, int size) => (ledger with
        {
            Rows = [.. ledger.Rows, new("wide000000", null, "region", "other", "Wide", 0, false),
                .. Enumerable.Range(0, rows).Select(i => new MemoryLedgerRow($"r{i:000000000}", "wide000000", "layer", "other", new string('n', size), 0, false))]
        }, null);

        using (var empty = SessionWriter.Create(path, Source())) empty.Close("Test complete");
        using (var connection = SessionFile.Open(path))
            Require(Sql.Scalar(connection, "SELECT COUNT(*) FROM QueryCatalog") > 20 &&
                Sql.Scalar(connection, "SELECT COUNT(*) FROM QueryCatalog WHERE Name LIKE 'Memory%'") == 0,
                "The query list must not name views that the recording doesn't have.");
        await Smaller("regions", "rows", Regions(count * 4, shortLength), Regions(count, length));
        await Smaller("rows", "summary", Rows(count * 4, shortNameLength), Rows(count, length));

        async Task Smaller(string whole, string smaller, (MemoryLedger, MemoryLedgerDetail?) fits, (MemoryLedger, MemoryLedgerDetail?) tooLarge)
        {
            var padding = 200_000;
            while (await Save("fits", fits, padding) != whole)
                Require((padding -= 5_000) > 0, $"No recording could store the {whole} form.");
            Require(await Save("large", tooLarge, padding) == smaller, $"A {whole} form that turns out too large must be left out.");

            async Task<string?> Save(string name, (MemoryLedger Ledger, MemoryLedgerDetail? Detail) memory, int size)
            {
                var file = $"{path}-{whole}-{name}-{size}.sqlite";
                using var writer = SessionWriter.Create(file, Source(), 1024 * 1024);
                var capture = TreeSnapshotCodec.WithMemory(Capture(100, padding: new string('x', size)), memory.Ledger);
                string? stored;
                try { stored = await writer.SaveSnapshotAsync(capture, file + ".json", memory: memory.Detail); }
                catch (IOException) { return null; }
                writer.Close("Test complete");
                using var connection = SessionFile.Open(file);
                var saved = SessionFile.ReadLatestMemoryLedger(file);
                var rows = stored == "summary" ? memory.Ledger.Rows.Count(row => row.ParentId is null) : memory.Ledger.Rows.Count;
                Require(writer.Failure is null && new FileInfo(file).Length <= writer.LimitBytes && saved?.StoredDetail == stored &&
                    saved?.Ledger is { } kept && kept.Rows.Count == rows && kept.TotalBytes == memory.Ledger.TotalBytes &&
                    kept.Detail == (stored == "summary" ? "summary" : "full") &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM QueryCatalog WHERE Name LIKE 'Memory%'") == 7 &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryLedgers") == 1 &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryRegions") == (stored == "regions" ? memory.Detail!.Regions.Length : 0) &&
                    Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryRows") == rows, $"The {stored} form must replace the larger one completely.");
                return stored;
            }
        }
    }
    private static async Task MemoryLedgerRollbackAsync(string path)
    {
        var (ledger, detail) = MemoryMapTests.Sample().Capture;
        using var writer = SessionWriter.Create(path, Source());
        using var connection = new SqliteConnection($"Data Source={path};Pooling=False");
        connection.Open();
        await writer.SaveSnapshotAsync(TreeSnapshotCodec.WithMemory(Capture(50), ledger), path + ".json", memory: detail);
        string[] tables = ["TreeSnapshots", "MemoryLedgers", "MemoryLedgerRows", "MemoryRegions", "MemoryNames", "MemoryObjects", "MemoryObjectLinks", "MemoryBreakdownRows"];
        var counts = tables.Select(table => Sql.Scalar(connection, $"SELECT COUNT(*) FROM {table}")).ToArray();
        Sql.Execute(connection, """
            CREATE TRIGGER FailBlocks BEFORE INSERT ON MemoryBlocks
            BEGIN SELECT RAISE(ABORT, 'injected block failure'); END
            """);
        // Rows that a table rejects cost the detail, not the snapshot.
        Require(await writer.SaveSnapshotAsync(TreeSnapshotCodec.WithMemory(Capture(75), ledger), path + ".json", memory: detail) == "regions" &&
            Sql.Scalar(connection, "SELECT COUNT(*) FROM TreeSnapshots") == 2 && Sql.Scalar(connection, "SELECT COUNT(*) FROM MemoryNames") == 2 * counts[4],
            "Rejected blocks must leave the next smaller form, and nothing of the larger one.");
        Sql.Execute(connection, "DROP TRIGGER FailBlocks");
        counts = tables.Select(table => Sql.Scalar(connection, $"SELECT COUNT(*) FROM {table}")).ToArray();
        // Any other failure undoes the whole snapshot.
        Sql.Execute(connection, "ALTER TABLE MemoryBlocks RENAME TO MovedBlocks");
        await ThrowsAsync<SqliteException>(() => writer.SaveSnapshotAsync(TreeSnapshotCodec.WithMemory(Capture(100), ledger), path + ".json", memory: detail));
        for (var i = 0; i < tables.Length; i++)
            Require(Sql.Scalar(connection, $"SELECT COUNT(*) FROM {tables[i]}") == counts[i], $"A failed save must leave nothing in {tables[i]}.");
        Sql.Execute(connection, "ALTER TABLE MovedBlocks RENAME TO MemoryBlocks");
        Require(await writer.SaveSnapshotAsync(TreeSnapshotCodec.WithMemory(Capture(200), ledger), path + ".json", memory: detail) == "blocks",
            "A failed ledger save must not prevent the next one.");
        writer.Close("Test complete");
        Require(writer.Failure is null, "A failed ledger save must not stop the recording.");
    }

    internal static string Cli(string[] args)
    {
        using var output = new StringWriter();
        using var error = new StringWriter();
        Require(CliApplication.Run(args, output, error, default) == 0, $"CLI {string.Join(" ", args)} failed: {error}");
        return output.ToString();
    }

    private static TreeSnapshotDocument LargeCapture(long endQpc)
    {
        var capture = Capture(endQpc, padding: new string('x', 48_000));
        return capture with
        {
            XamlNodes = capture.XamlNodes.Concat(Enumerable.Range(1, 8).Select(i =>
                capture.XamlNodes[1] with { Id = (ulong)i, ChildIndex = i })).ToArray()
        };
    }

    internal static TreeSnapshotDocument Capture(long endQpc, bool changed = false, string padding = "")
    {
        var startQpc = Math.Max(0, endQpc - 10);
        ulong root = changed ? 9 : ulong.MaxValue;
        ulong parent = changed ? 21 : ulong.MaxValue - 1;
        ulong child = changed ? 22 : ulong.MaxValue - 2;
        var properties = JsonSerializer.SerializeToElement(new
        {
            opacity = changed ? 0.5 : 1,
            unknown = new { counter = ulong.MaxValue, text = "quoted \"value\"" },
            explicitNull = (string?)null,
            padding
        });
        var empty = JsonSerializer.SerializeToElement(new { padding });
        return new(4, Guid.NewGuid(), 42, Created.ToFileTimeUtc(), 1000, startQpc, endQpc,
            [new(root, 7, startQpc, endQpc, "0xFFFFFFFFFFFFFFFF")],
            [new(parent, root, null, 0, "Grid", "Root", "0xFFFFFFFFFFFFFFF1", null, empty),
                new(child, root, parent, 0, "Button", "Child", "0xFFFFFFFFFFFFFFF2", "0xFFFFFFFFFFFFFFF3", properties)],
            [new(parent, root, null, 0, "ContainerVisual", "0xFFFFFFFFFFFFFFF4", "0xFFFFFFFFFFFFFFF5", empty),
                new(child, root, parent, 0, "SpriteVisual", "0xFFFFFFFFFFFFFFF6", "0xFFFFFFFFFFFFFFF7", properties)],
            [new(parent, parent), new(child, child)], ["Captured trees are not atomic."],
            new("available", 0, startQpc, endQpc, new(-1, 0, -1, 4, 40,
                [new(24, ulong.MaxValue, 0, ulong.MaxValue)])));
    }

    private static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    private static async Task<T> ThrowsAsync<T>(Func<Task> action) where T : Exception
    {
        try { await action(); }
        catch (T error) { return error; }
        throw new InvalidOperationException($"Expected {typeof(T).Name}.");
    }
}
