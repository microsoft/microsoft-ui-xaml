// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Buffers;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Globalization;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Processing;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Storage;

public enum SessionCoverage
{
    ProcessStart,
    Connection,
    Trace
}

// Where a session's events come from. For a recorded trace, pass the trace's QpcFrequency
// (OfflineEtlSource.ReadQpcFrequency): a null one is derived from the events once they span a second, and until then
// readers time events with this machine's frequency. A null StartQpc makes the target's first event time zero.
// LauncherProcessId is the process that created the target, when known, such as the profiler for a launch from the app:
// the events of another process the session receives are that process's (MarkerProviderSettings.Launcher).
public sealed record SessionStart(int ProcessId, string? ProcessName, DateTime? ProcessCreatedUtc, long? QpcFrequency,
    long? StartQpc, SessionCoverage Coverage, string? EtlPath = null, int? LauncherProcessId = null, string? LauncherName = null);

// For a recorded trace: when the target process was created, on the events' clock, and its executable name without .exe,
// from the kernel's process start event, and the process that created it, its launcher, which the event names.
// LauncherName is null when the trace doesn't have it.
public sealed record TraceProcessStart(long Qpc, string? Name, int LauncherProcessId, string? LauncherName);

// CompleteFromSeconds is set once older events were dropped to stay within the limit: the file holds every event
// from that many seconds after the recording started.
public sealed record RecordingStatus(string Path, long StoredEvents, long FileBytes, long LimitBytes, double? CompleteFromSeconds);

// Writes a session's events to its SQLite file from a writer thread, one transaction per batch, with the object index
// (ObjectIndex), the frame index (FrameIndex) and graphics lifetimes (GraphicsIndex) in the same transactions. Process waits while the writer is
// behind, so the ETW reader's queue stays the only place events are dropped. An event of another process than the
// target's is the launcher's: it is stored as one, and not indexed.
public sealed class SessionWriter : IEventProcessor, IDisposable
{
    public const long DefaultLimitBytes = 500L * 1024 * 1024;
    private const int BatchSize = 2_000;
    private static readonly TimeSpan BatchInterval = TimeSpan.FromMilliseconds(250);

    // Trimming deletes the oldest 5% of the stored events. It starts below the limit because the file keeps the freed
    // pages for new events, so the file itself stays within the limit.
    private const double TrimAt = 0.9;
    private const int TrimFraction = 20;

    // Space an event takes besides its payload: its other columns, B-tree cell overhead, and its rows in the frame and
    // object indexes.
    private const int RowOverheadBytes = 100;

    // How often the background connection asks SQLite to move WAL pages into the database. PASSIVE does not wait for
    // locks held by the writer or readers, so it runs independently of batch commits.
    private static readonly TimeSpan CheckpointInterval = TimeSpan.FromMilliseconds(250);

    private readonly BlockingCollection<QueueItem> queue = new(16_384);
    private readonly SqliteConnection connection;
    private readonly SqliteCommand insertEvent;
    private readonly SqliteCommand insertType;
    // Runs PRAGMA wal_checkpoint(PASSIVE) on its own connection and thread, off the writer's commit path.
    private Thread? checkpointThread;
    private readonly ManualResetEventSlim checkpointStop = new();
    private volatile bool checkpointsFailed;
    private bool automaticCheckpointsRestored;
    private readonly ObjectIndex objects;
    private readonly FrameIndex frames;
    private readonly GraphicsIndex graphics;
    private readonly DllIndex dlls;
    private SqliteConnection? cpuConnection;
    private CpuSampleIndex? cpu;
    // What SetCpuSampling gave, stored when the file is closed.
    private CpuSamplingResult? cpuSampling;
    private long droppedSamples;
    private ProcessInstanceKey? metricProcess;
    private long metricSampleId;
    private long lastMetricQpc = -1;
    private readonly int processId;
    private readonly SessionStart source;
    private readonly long emptyFileBytes;
    private long emptyCpuBytes;
    // Event types written so far, by provider (and marker provider), kind (TraceLogging or manifest), name, opcode,
    // launcher, ETW ID and version. Usually one layout each; a field that is sometimes null gives a second.
    private readonly Dictionary<(XamlProvider, Guid, bool, string, int, bool, int?, int?), List<EventLayout>> types = [];
    private long typeCount;
    private readonly ArrayBufferWriter<byte> payload = new();
    private readonly Utf8JsonWriter json;
    private readonly Thread writer;
    private readonly long pageSize;
    private readonly bool derivesFrequency;
    private (long Qpc, double Milliseconds)? firstEventTime;
    private long qpcFrequency;
    private long startQpc;
    private long oldestSequence;
    private long newestSequence;
    private long fileBytes;
    private long completeFromQpc;
    // A process start SetProcessStart gave that is not stored yet.
    private TraceProcessStart? pendingProcessStart;
    private volatile Exception? failure;
    private int closed;

    private SessionWriter(string path, SqliteConnection connection, SessionStart start, long limitBytes)
    {
        Path = path;
        LimitBytes = limitBytes;
        this.connection = connection;
        processId = start.ProcessId;
        source = start;
        derivesFrequency = start.QpcFrequency is null;
        qpcFrequency = start.QpcFrequency ?? 0;
        startQpc = start.StartQpc ?? 0;
        pageSize = Sql.Scalar(connection, "PRAGMA page_size");
        fileBytes = Sql.Scalar(connection, "PRAGMA page_count") * pageSize;
        insertEvent = Sql.Prepare(connection,
            "INSERT INTO Events (Seq, Qpc, ThreadId, TypeId, Payload) VALUES ($seq, $qpc, $thread, $type, $payload)",
            ("$seq", SqliteType.Integer), ("$qpc", SqliteType.Integer), ("$thread", SqliteType.Integer), ("$type", SqliteType.Integer),
            ("$payload", SqliteType.Text));
        insertType = Sql.Prepare(connection, """
            INSERT INTO EventTypes (TypeId, Provider, Name, Opcode, FieldNames, FieldTypes, TraceLogging, ProviderName, ProviderId,
                Launcher, EventId, Version)
            VALUES ($id, $provider, $name, $opcode, $names, $types, $tracelogging, $providerName, $providerId, $launcher,
                $eventId, $version)
            """, ("$id", SqliteType.Integer), ("$provider", SqliteType.Text), ("$name", SqliteType.Text), ("$opcode", SqliteType.Integer),
            ("$names", SqliteType.Text), ("$types", SqliteType.Text), ("$tracelogging", SqliteType.Integer),
            ("$providerName", SqliteType.Text), ("$providerId", SqliteType.Text), ("$launcher", SqliteType.Integer),
            ("$eventId", SqliteType.Integer), ("$version", SqliteType.Integer));

        // The payload is never embedded in HTML, so only the escaping JSON requires is applied and type names stay readable.
        json = new(payload, new JsonWriterOptions { Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping });
        objects = new(connection);
        frames = new(connection);
        graphics = new(connection);
        dlls = new(connection);
        emptyFileBytes = (Sql.Scalar(connection, "PRAGMA page_count") - Sql.Scalar(connection, "PRAGMA freelist_count")) * pageSize;
        writer = new(Run) { IsBackground = true, Name = "WinUIProfiler session writer" };
        try
        {
            StartCheckpointing();
            RestoreAutomaticCheckpointsIfNeeded();
            writer.Start();
        }
        catch
        {
            StopCheckpointing();
            checkpointStop.Dispose();
            throw;
        }
    }

    // Automatic checkpointing is off on the writer's own connection (Create). A separate connection and thread ask for
    // a PASSIVE checkpoint every CheckpointInterval, which does not wait for locks held by the writer or a reader. If
    // this fails, the writer restores automatic checkpointing so the WAL file still stays bounded.
    private void StartCheckpointing()
    {
        try
        {
            var thread = new Thread(RunCheckpoints)
            {
                IsBackground = true,
                Name = "WinUIProfiler WAL checkpoint"
            };
            thread.Start();
            checkpointThread = thread;
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            Trace.TraceWarning($"Starting the background WAL checkpoint failed; restoring automatic checkpointing: {error.Message}");
            checkpointsFailed = true;
            checkpointThread = null;
        }
    }

    private void RunCheckpoints()
    {
        try
        {
            using var background = new SqliteConnection(new SqliteConnectionStringBuilder
            {
                DataSource = Path,
                Mode = SqliteOpenMode.ReadWrite,
                Pooling = false
            }.ToString());
            background.Open();
            while (!checkpointStop.Wait(CheckpointInterval))
            {
                Sql.Execute(background, "PRAGMA wal_checkpoint(PASSIVE)");
            }
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            Trace.TraceWarning($"The background WAL checkpoint stopped; the writer will restore automatic checkpointing: {error.Message}");
            checkpointsFailed = true;
        }
    }

    // SQLite's own default (SQLITE_DEFAULT_WAL_AUTOCHECKPOINT), used so a writer connection behaves as it would
    // without this feature once the background checkpoint can no longer run.
    // Called during construction while the writer has no queued work, or on the writer thread. The checkpoint thread
    // reports failure through checkpointsFailed; it never uses the writer connection concurrently.
    private void RestoreAutomaticCheckpointsIfNeeded()
    {
        if (!checkpointsFailed || automaticCheckpointsRestored)
        {
            return;
        }

        try
        {
            Sql.Execute(connection, "PRAGMA wal_autocheckpoint = 1000;");
            automaticCheckpointsRestored = true;
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            throw new IOException("The background WAL checkpoint failed, and automatic checkpointing could not be restored.", error);
        }
    }

    // Stops and joins the background checkpoint thread, if it is running, before a final checkpoint. Call before
    // the writer connection's own wal_checkpoint(TRUNCATE) so the two connections never checkpoint at once.
    private void StopCheckpointing()
    {
        checkpointStop.Set();
        checkpointThread?.Join();
        checkpointThread = null;
    }

    public string Path { get; }

    public long LimitBytes { get; }

    // Set when writing failed; events up to the last committed batch stay in the file.
    public Exception? Failure => failure;

    public RecordingStatus Status
    {
        get
        {
            var newest = Interlocked.Read(ref newestSequence);
            var stored = newest == 0 ? 0 : newest - Interlocked.Read(ref oldestSequence) + 1;
            var completeFrom = Interlocked.Read(ref completeFromQpc);
            var frequency = Interlocked.Read(ref qpcFrequency);
            double? completeFromSeconds = completeFrom != 0 && frequency != 0
                ? (completeFrom - Interlocked.Read(ref startQpc)) / (double)frequency : null;
            return new(Path, stored, Interlocked.Read(ref fileBytes), LimitBytes, completeFromSeconds);
        }
    }

    // Creates a new session file; an existing file is never overwritten.
    public static SessionWriter Create(string path, SessionStart start, long limitBytes = DefaultLimitBytes)
    {
        ArgumentException.ThrowIfNullOrEmpty(path);
        ArgumentNullException.ThrowIfNull(start);
        ArgumentOutOfRangeException.ThrowIfLessThan(limitBytes, 1024 * 1024);
        path = System.IO.Path.GetFullPath(path);
        if (File.Exists(path))
        {
            throw new IOException($"The session file already exists: {path}");
        }

        if (File.Exists(CpuSchema.PathFor(path)))
        {
            throw new IOException($"The CPU database already exists: {CpuSchema.PathFor(path)}");
        }

        Directory.CreateDirectory(System.IO.Path.GetDirectoryName(path)!);
        var connection = new SqliteConnection(new SqliteConnectionStringBuilder
        {
            DataSource = path,
            Mode = SqliteOpenMode.ReadWriteCreate,
            Pooling = false,
            // The writer keeps every reference valid; the bundled SQLite would otherwise check each one on insert and delete.
            ForeignKeys = false
        }.ToString());
        try
        {
            connection.Open();
            // WAL lets readers open the file while it is written, and a crash leaves it consistent up to the last
            // batch. NORMAL skips the flush on every commit; the file is still never corrupted. Automatic checkpointing
            // is off on this connection (wal_autocheckpoint = 0); StartCheckpointing runs that work from a separate
            // connection and thread instead.
            Sql.Execute(connection, "PRAGMA auto_vacuum = INCREMENTAL; PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL; PRAGMA wal_autocheckpoint = 0;");
            using (var transaction = connection.BeginTransaction())
            {
                Sql.Execute(connection, SessionSchema.Create, transaction);
                Sql.Execute(connection, $"PRAGMA user_version = {SessionSchema.Version}", transaction);
                // Read together, so a UTC time maps onto this machine's QPC clock. A trace was recorded earlier, maybe on
                // another machine, so its events are on a different clock and StartedQpc stays empty for it.
                var startedQpc = Stopwatch.GetTimestamp();
                var startedUtc = DateTime.UtcNow;
                Sql.Execute(connection, """
                    INSERT INTO SessionInfo (SessionId, ProcessId, ProcessName, ProcessCreatedUtc, QpcFrequency, StartQpc,
                        StartedUtc, StartedQpc, Source, EtlPath, Coverage, LimitBytes, LauncherProcessId, LauncherName)
                    VALUES ($id, $pid, $name, $created, $frequency, $start, $started, $startedQpc, $source, $etl, $coverage, $limit,
                        $launcher, $launcherName)
                    """, transaction,
                    ("$id", Guid.NewGuid().ToString()), ("$pid", start.ProcessId), ("$name", start.ProcessName),
                    ("$created", start.ProcessCreatedUtc?.ToString("O", CultureInfo.InvariantCulture)),
                    ("$frequency", start.QpcFrequency), ("$start", start.StartQpc),
                    ("$started", startedUtc.ToString("O", CultureInfo.InvariantCulture)),
                    ("$startedQpc", start.EtlPath is null ? startedQpc : null),
                    ("$source", start.EtlPath is null ? "Live" : "Trace"), ("$etl", start.EtlPath),
                    ("$coverage", start.Coverage.ToString()), ("$limit", limitBytes),
                    ("$launcher", start.LauncherProcessId), ("$launcherName", start.LauncherName));
                transaction.Commit();
            }

            return new(path, connection, start, limitBytes);
        }
        catch
        {
            connection.Dispose();
            // Best effort: the original error matters more than a leftover partial file.
            foreach (var file in new[] { path, path + "-wal", path + "-shm" })
            {
                try
                {
                    File.Delete(file);
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    Trace.TraceWarning($"Could not delete the partial session file {file}: {error.Message}");
                }
            }

            throw;
        }
    }

    // Waits while the writer's queue is full. After a failure, events are no longer stored.
    public void Process(long sequence, ProfilerEvent profilerEvent)
    {
        if (failure is null)
        {
            queue.Add(new(sequence, profilerEvent, null));
        }
    }

    // Stores a CPU sample of the target, in its own transactions. A recorded trace's reader waits while the writer is
    // behind; live sampling doesn't (wait false), so the kernel session's buffers don't fill: the sample is dropped and
    // counted instead. After a failure or once the file is closing, samples are no longer stored.
    internal void PostSample(CompletedSample sample, bool wait)
    {
        if (failure is not null || Volatile.Read(ref closed) != 0)
        {
            return;
        }

        try
        {
            if (wait)
            {
                queue.Add(new(0, null, sample));
            }
            else if (!queue.TryAdd(new(0, null, sample)))
            {
                Interlocked.Increment(ref droppedSamples);
            }
        }
        catch (Exception error) when (error is InvalidOperationException or ObjectDisposedException)
        {
            // Closed meanwhile.
        }
    }

    // What the CPU sampling recorded, or why there is none (summary null), stored in the CpuSampling row when the file is
    // closed. Without a call, the file has no CpuSampling row: the session didn't sample.
    internal void SetCpuSampling(CpuSamplingSummary? summary, string? note) =>
        Interlocked.Exchange(ref cpuSampling, new(summary, note));

    internal void MarkHardFaultCaptureEnabled() => queue.Add(new(0, null, null, HardFaultCaptureEnabled: true));

    // The four-per-second process readings share the bounded writer queue. Unlike kernel stack sampling,
    // they wait for space rather than silently losing readings when the event writer is behind.
    internal void PostMetric(MetricReading reading)
    {
        var values = MetricHistory.ValidateReading(reading);
        if (reading.Process.ProcessId != processId ||
            reading.Process.CreationTimeFileTime != source.ProcessCreatedUtc?.ToFileTimeUtc())
            throw new InvalidDataException("The metric reading belongs to a different process instance.");
        if (source.EtlPath is not null || source.QpcFrequency is null or <= 0 or > long.MaxValue / MetricHistory.WindowSeconds ||
            source.StartQpc is not { } start || reading.TimestampQpc < start)
            throw new InvalidDataException("The metric reading does not belong to the recording's live QPC clock.");
        if (failure is not null || Volatile.Read(ref closed) != 0) return;
        try
        {
            queue.Add(new(0, null, null, Metric: reading with { Values = Array.AsReadOnly(values) }));
        }
        catch (Exception error) when (error is InvalidOperationException or ObjectDisposedException)
        {
            // Closed meanwhile.
        }
    }

    private sealed record CpuSamplingResult(CpuSamplingSummary? Summary, string? Note);

    // Returns how much of the snapshot's memory ledger was stored (see MemoryLedgers.StoredDetail), or null without one.
    internal async Task<string?> SaveSnapshotAsync(TreeSnapshotDocument snapshot, string jsonPath, CancellationToken token = default,
        MemoryLedgerDetail? memory = null)
    {
        ArgumentNullException.ThrowIfNull(snapshot);
        ArgumentException.ThrowIfNullOrWhiteSpace(jsonPath);
        if (!System.IO.Path.IsPathFullyQualified(jsonPath))
            throw new ArgumentException("Snapshot export path must be absolute.", nameof(jsonPath));
        token.ThrowIfCancellationRequested();
        ObjectDisposedException.ThrowIf(Volatile.Read(ref closed) != 0, this);
        if (failure is { } error) throw new IOException("The session writer has stopped.", error);
        var legacy = snapshot.SchemaVersion == 2;
        var bytes = TreeSnapshotCodec.Encode(snapshot);
        snapshot = TreeSnapshotCodec.DecodeSaved(bytes, token: token);
        if (snapshot.ProcessId != processId || source.ProcessCreatedUtc?.ToFileTimeUtc() != snapshot.CreationTimeFileTime)
            throw new InvalidDataException("The snapshot belongs to a different process instance than the recording.");
        if (source.EtlPath is not null || source.QpcFrequency != snapshot.QpcFrequency ||
            source.StartQpc is not { } start || snapshot.StartQpc < start)
            throw new InvalidDataException("The snapshot does not belong to the recording's live QPC clock.");
        // Normalize legacy documents just as the JSON reader does, before exposing them through the shared views.
        if (legacy) bytes = TreeSnapshotCodec.Encode(snapshot);
        var incomingBytes = bytes.LongLength + 4 * pageSize + RowOverheadBytes;
        var available = (long)(LimitBytes * TrimAt) - emptyFileBytes - Interlocked.Read(ref emptyCpuBytes);
        LedgerWrite? ledgerWrite = null;
        if (snapshot.MemoryLedger is { } ledger)
        {
            ledgerWrite = LedgerWrite.Choose(ledger, memory, available - incomingBytes, LimitBytes, pageSize);
            if (ledgerWrite.Ledger != ledger)
            {
                bytes = TreeSnapshotCodec.Encode(snapshot with { MemoryLedger = ledgerWrite.Ledger });
                incomingBytes = bytes.LongLength + 4 * pageSize + RowOverheadBytes;
            }
            incomingBytes += ledgerWrite.IncomingBytes;
        }
        if (incomingBytes > available)
            throw new IOException("The snapshot exceeds the session file's size limit.");
        var request = new SnapshotWrite(snapshot.CaptureId, snapshot.StartQpc, snapshot.EndQpc,
            DateTime.UtcNow, jsonPath, Encoding.UTF8.GetString(bytes), incomingBytes, ledgerWrite, snapshot, token);
        try
        {
            await Task.Run(() => queue.Add(new(0, null, null, request), token), token).ConfigureAwait(false);
        }
        catch (Exception ex) when (ex is InvalidOperationException or ObjectDisposedException)
        {
            throw new ObjectDisposedException(nameof(SessionWriter), ex.Message);
        }
        return await request.Completion.Task.ConfigureAwait(false);
    }

    private sealed record SnapshotWrite(Guid CaptureId, long StartQpc, long EndQpc, DateTime SavedUtc,
        string JsonPath, string Document, long IncomingBytes, LedgerWrite? Memory, TreeSnapshotDocument Source, CancellationToken Token)
    {
        // How much of the memory ledger was stored, or null without one.
        internal TaskCompletionSource<string?> Completion { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
    }

    private readonly record struct QueueItem(long Sequence, ProfilerEvent? Event, CompletedSample? Sample,
        SnapshotWrite? Snapshot = null, bool HardFaultCaptureEnabled = false, MetricReading? Metric = null);

    // For a recorded trace: when the process was created and by which process, from the kernel's process start event.
    // Stored with the next batch of events, or when the file is closed; a later call replaces it. The process's name is
    // stored only when the session has none.
    public void SetProcessStart(TraceProcessStart processStart)
    {
        ArgumentNullException.ThrowIfNull(processStart);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(processStart.Qpc);
        Interlocked.Exchange(ref pendingProcessStart, processStart);
    }

    private void Run()
    {
        var batch = new List<(long Sequence, ProfilerEvent Event)>(BatchSize);
        var samples = new List<CompletedSample>();
        var snapshots = new List<SnapshotWrite>();
        var metrics = new List<MetricReading>();
        try
        {
            while (queue.TryTake(out var first, Timeout.Infinite))
            {
                Add(first);
                RestoreAutomaticCheckpointsIfNeeded();
                var started = Stopwatch.GetTimestamp();
                while (batch.Count + samples.Count + snapshots.Count + metrics.Count < BatchSize)
                {
                    var remaining = BatchInterval - Stopwatch.GetElapsedTime(started);
                    if (remaining <= TimeSpan.Zero || !queue.TryTake(out var next, remaining))
                    {
                        break;
                    }

                    Add(next);
                }

                if (batch.Count > 0)
                {
                    Write(batch);
                    batch.Clear();
                }

                if (samples.Count > 0)
                {
                    WriteSamples(samples);
                    samples.Clear();
                }
                if (metrics.Count > 0)
                {
                    WriteMetrics(metrics);
                    metrics.Clear();
                }
                foreach (var snapshot in snapshots) WriteSnapshot(snapshot);
                snapshots.Clear();
            }
        }
        catch (Exception error)
        {
            Trace.TraceError($"Session recording stopped: {error}");
            failure = error;
            foreach (var snapshot in snapshots) snapshot.Completion.TrySetException(error);
            // Keep taking so a producer waiting in Process is released; nothing more is stored.
            foreach (var item in queue.GetConsumingEnumerable())
            {
                item.Snapshot?.Completion.TrySetException(error);
            }
        }

        void Add(QueueItem item)
        {
            if (item.HardFaultCaptureEnabled)
            {
                Sql.Execute(connection, "UPDATE SessionInfo SET HardFaultCaptureEnabled = 1");
            }
            else if (item.Snapshot is { } snapshot)
            {
                snapshots.Add(snapshot);
            }
            else if (item.Sample is { } sample)
            {
                samples.Add(sample);
            }
            else if (item.Metric is { } metric)
            {
                metrics.Add(metric);
            }
            else
            {
                batch.Add((item.Sequence, item.Event!));
            }
        }
    }

    private void WriteSnapshot(SnapshotWrite snapshot)
    {
        if (snapshot.Token.IsCancellationRequested)
        {
            snapshot.Completion.TrySetCanceled(snapshot.Token);
            return;
        }
        // A duplicate capture must not evict existing history while making room.
        if (Sql.Scalar(connection, "SELECT COUNT(*) FROM TreeSnapshots WHERE CaptureId = $id",
            null, ("$id", snapshot.CaptureId.ToString("D"))) != 0)
        {
            snapshot.Completion.TrySetException(new IOException($"Snapshot {snapshot.CaptureId:D} is already stored."));
            return;
        }
        // Retention mutates cached indexes as well as SQL rows. A rollback must stop Run, not resume with stale caches.
        // Once retention starts, finish the write rather than cancelling after deleting older history.
        var originalOldest = Interlocked.Read(ref oldestSequence);
        var originalCompleteFrom = Interlocked.Read(ref completeFromQpc);
        var committed = false;
        try
        {
            using var transaction = connection.BeginTransaction();
            using var cpuTransaction = cpuConnection?.BeginTransaction();
            var trimmed = TrimIfNeeded(snapshot.IncomingBytes, transaction, cpuTransaction);
            try
            {
                if (DatabaseBytes(excludeFreePages: true, transaction, cpuTransaction) +
                    snapshot.IncomingBytes > LimitBytes * TrimAt)
                    throw new IOException("The snapshot cannot fit within the session file's size limit.");
                Sql.Execute(connection, """
                    INSERT INTO TreeSnapshots (CaptureId, SavedUtc, JsonPath, StartQpc, EndQpc, Document)
                    VALUES ($id, $saved, $path, $start, $end, $document)
                    """, transaction, ("$id", snapshot.CaptureId.ToString("D")),
                    ("$saved", snapshot.SavedUtc.ToString("O", CultureInfo.InvariantCulture)), ("$path", snapshot.JsonPath),
                    ("$start", snapshot.StartQpc), ("$end", snapshot.EndQpc), ("$document", snapshot.Document));
                var stored = InsertLedger(snapshot, transaction, cpuTransaction);
                var committedBytes = DatabaseBytes(excludeFreePages: false, transaction, cpuTransaction);
                // Keep main's capture and event retention atomic. CPU cleanup commits only after its cutoff is visible.
                transaction.Commit();
                committed = true;
                cpuTransaction?.Commit();
                Interlocked.Exchange(ref fileBytes, committedBytes);
                snapshot.Completion.TrySetResult(stored);
            }
            catch (Exception error) when (!committed && !trimmed && (error is SqliteException or IOException))
            {
                Trace.TraceError($"Saving tree snapshot {snapshot.CaptureId:D} failed: {error}");
                snapshot.Completion.TrySetException(error);
            }
        }
        catch (Exception error) when (committed && (error is SqliteException or IOException))
        {
            // Both transaction scopes have ended: count main's saved snapshot and CPU's rolled-back cleanup.
            RefreshFileBytesAfterFailure();
            throw;
        }
        finally
        {
            if (!committed)
            {
                Interlocked.Exchange(ref oldestSequence, originalOldest);
                Interlocked.Exchange(ref completeFromQpc, originalCompleteFrom);
            }
        }
    }

    // The space a ledger takes is only known once it is written: a long path, for example, takes a page of its own. A form
    // that doesn't fit is undone and replaced by the next smaller one. The snapshot document has the same rows as the tables.
    private string? InsertLedger(SnapshotWrite snapshot, SqliteTransaction transaction, SqliteTransaction? cpuTransaction)
    {
        if (snapshot.Memory is not { } memory) return null;
        if (!HasLedgers(transaction)) Sql.Execute(connection, SessionSchema.CreateMemoryLedger, transaction);
        while (true)
        {
            Sql.Execute(connection, "SAVEPOINT MemoryLedger", transaction);
            try
            {
                memory.Insert(connection, snapshot.CaptureId, transaction);
            }
            catch (Exception error) when (error is SqliteException { SqliteErrorCode: 19 } or FormatException or OverflowException)
            {
                // Rows the tables don't accept. The snapshot document still has the ledger, so only the tables lose it.
                Trace.TraceError($"Storing the memory of snapshot {snapshot.CaptureId:D} failed: {error}");
                Sql.Execute(connection, "ROLLBACK TO MemoryLedger; RELEASE MemoryLedger", transaction);
                if (memory.Smaller() is not { } fallback) return null;
                memory = fallback;
                continue;
            }
            if (memory.Smaller() is not { } smaller ||
                DatabaseBytes(excludeFreePages: true, transaction, cpuTransaction) <= LimitBytes * TrimAt)
            {
                Sql.Execute(connection, "RELEASE MemoryLedger", transaction);
                return memory.StoredDetail;
            }
            Sql.Execute(connection, "ROLLBACK TO MemoryLedger; RELEASE MemoryLedger", transaction);
            memory = smaller;
            if (memory.StoredDetail == LedgerWrite.Summary)
                Sql.Execute(connection, "UPDATE TreeSnapshots SET Document = $document WHERE CaptureId = $id", transaction,
                    ("$id", snapshot.CaptureId.ToString("D")), ("$document", Encoding.UTF8.GetString(
                        TreeSnapshotCodec.Encode(snapshot.Source with { MemoryLedger = memory.Ledger }))));
        }
    }

    private bool HasLedgers(SqliteTransaction? transaction) =>
        Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'MemoryLedgers'", transaction) != 0;

    private void WriteSamples(List<CompletedSample> samples)
    {
        var index = EnsureCpuDatabase();
        try
        {
            TrimIfNeeded(index.IncomingBytes(samples));
            using var transaction = cpuConnection!.BeginTransaction();
            foreach (var sample in samples)
            {
                index.Add(sample, transaction);
            }

            transaction.Commit();
        }
        catch (Exception error) when (error is SqliteException or IOException)
        {
            RefreshFileBytesAfterFailure();
            throw;
        }

        Interlocked.Exchange(ref fileBytes, DatabaseBytes());
    }

    private void WriteMetrics(List<MetricReading> readings)
    {
        var encoded = new List<(MetricReading Reading, string Payload, long Bytes)>();
        var overhead = 2 * pageSize;
        long incomingBytes = overhead;
        var available = LimitBytes * TrimAt - emptyFileBytes - Interlocked.Read(ref emptyCpuBytes);
        foreach (var reading in readings)
        {
            if (metricProcess is { } process && process != reading.Process || reading.TimestampQpc < lastMetricQpc)
                throw new InvalidDataException("Metric readings changed process identity or QPC order.");
            metricProcess = reading.Process;
            lastMetricQpc = reading.TimestampQpc;
            var text = MetricPayload.Encode(reading.Values);
            var bytes = Encoding.UTF8.GetByteCount(text) + RowOverheadBytes;
            if (bytes + overhead > available)
                throw new IOException("A metric reading exceeds the session file's size limit.");
            if (incomingBytes + bytes > available)
            {
                WriteMetricBatch(encoded);
                encoded.Clear();
                incomingBytes = overhead;
            }
            encoded.Add((reading, text, bytes));
            incomingBytes += bytes;
        }
        if (encoded.Count > 0) WriteMetricBatch(encoded);
    }

    private void WriteMetricBatch(List<(MetricReading Reading, string Payload, long Bytes)> readings)
    {
        // Retention and insertion share main's transaction. Like snapshots, CPU cleanup commits only after main;
        // a rolled-back retention leaves cached indexes stale, so the failure must stop Run.
        var originalOldest = Interlocked.Read(ref oldestSequence);
        var originalCompleteFrom = Interlocked.Read(ref completeFromQpc);
        var committed = false;
        try
        {
            using var transaction = connection.BeginTransaction();
            using var cpuTransaction = cpuConnection?.BeginTransaction();
            // Do not evict newer data to make room for queued readings already outside committed retention.
            var boundary = Interlocked.Read(ref completeFromQpc);
            var incomingBytes = readings.Sum(item => item.Reading.TimestampQpc >= boundary ? item.Bytes : 0);
            if (incomingBytes > 0) TrimIfNeeded(incomingBytes + 2 * pageSize, transaction, cpuTransaction);
            var first = readings[0].Reading;
            Sql.Execute(connection, """
                INSERT OR IGNORE INTO ProcessMetricInfo
                    (Id, ProcessId, CreationTimeFileTime, InstanceId, QpcFrequency, FirstQpc, TotalSamples, PercentUnit, MemoryUnit)
                VALUES (1, $pid, $created, $instance, $frequency, $first, 0, 'Percent', 'MiB')
                """, transaction, ("$pid", first.Process.ProcessId), ("$created", first.Process.CreationTimeFileTime),
                ("$instance", first.Process.InstanceId.ToString("D")), ("$frequency", source.QpcFrequency), ("$first", first.TimestampQpc));
            using var insert = Sql.Prepare(connection,
                "INSERT INTO ProcessMetricReadings (SampleId, Qpc, Payload) VALUES ($id, $qpc, $payload)",
                ("$id", SqliteType.Integer), ("$qpc", SqliteType.Integer), ("$payload", SqliteType.Text));
            insert.Transaction = transaction;
            var trimmed = false;
            foreach (var (reading, text, _) in readings)
            {
                metricSampleId++;
                // Events may have advanced retention while these readings were queued.
                if (reading.TimestampQpc < Interlocked.Read(ref completeFromQpc))
                {
                    trimmed = true;
                    continue;
                }
                insert.Parameters["$id"].Value = metricSampleId;
                insert.Parameters["$qpc"].Value = reading.TimestampQpc;
                insert.Parameters["$payload"].Value = text;
                insert.ExecuteNonQuery();
            }
            Sql.Execute(connection, """
                UPDATE ProcessMetricInfo SET TotalSamples = TotalSamples + $count, Trimmed = MAX(Trimmed, $trimmed)
                """, transaction, ("$count", readings.Count), ("$trimmed", trimmed));
            var committedBytes = DatabaseBytes(excludeFreePages: false, transaction, cpuTransaction);
            transaction.Commit();
            committed = true;
            cpuTransaction?.Commit();
            Interlocked.Exchange(ref fileBytes, committedBytes);
        }
        catch (Exception error) when (committed && (error is SqliteException or IOException))
        {
            RefreshFileBytesAfterFailure();
            throw;
        }
        finally
        {
            if (!committed)
            {
                Interlocked.Exchange(ref oldestSequence, originalOldest);
                Interlocked.Exchange(ref completeFromQpc, originalCompleteFrom);
            }
        }
    }

    private CpuSampleIndex EnsureCpuDatabase()
    {
        if (cpu is not null)
        {
            return cpu;
        }

        var path = CpuSchema.PathFor(Path);
        // Reserve only a new file: never overwrite a companion left by another recording.
        using (new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None))
        {
        }

        cpuConnection = new SqliteConnection(new SqliteConnectionStringBuilder
        {
            DataSource = path,
            Mode = SqliteOpenMode.ReadWrite,
            Pooling = false,
            ForeignKeys = false
        }.ToString());
        cpuConnection.Open();
        Sql.Execute(cpuConnection, $"""
            PRAGMA page_size = {pageSize}; PRAGMA auto_vacuum = INCREMENTAL;
            PRAGMA journal_mode = WAL; PRAGMA synchronous = FULL;
            """);
        // WAL cannot atomically commit both databases. Flush initialization before main can advertise the companion.
        using (var transaction = cpuConnection.BeginTransaction())
        {
            using var session = connection.CreateCommand();
            session.CommandText = "SELECT SessionId FROM SessionInfo";
            Sql.Execute(cpuConnection, CpuSchema.Create, transaction);
            Sql.Execute(cpuConnection, $"PRAGMA user_version = {CpuSchema.Version}", transaction);
            Sql.Execute(cpuConnection, "INSERT INTO CpuSessionInfo (SessionId) VALUES ($id)", transaction,
                ("$id", (string)session.ExecuteScalar()!));
            transaction.Commit();
        }

        using (var transaction = connection.BeginTransaction())
        {
            Sql.Execute(connection, "UPDATE main.SessionInfo SET CpuDatabaseVersion = $version", transaction,
                ("$version", CpuSchema.Version));
            transaction.Commit();
        }

        Sql.Execute(cpuConnection, "PRAGMA synchronous = NORMAL;");
        Interlocked.Exchange(ref emptyCpuBytes, Sql.Scalar(cpuConnection, "PRAGMA page_count") * pageSize);
        cpu = new(cpuConnection);
        if (Interlocked.Read(ref completeFromQpc) is var cutoff and not 0)
        {
            using var transaction = cpuConnection.BeginTransaction();
            cpu.Trim(cutoff, transaction);
            transaction.Commit();
        }

        return cpu;
    }

    private long DatabaseBytes(bool excludeFreePages = false, SqliteTransaction? transaction = null,
        SqliteTransaction? cpuTransaction = null)
    {
        var pages = Sql.Scalar(connection, "PRAGMA page_count", transaction) -
            (excludeFreePages ? Sql.Scalar(connection, "PRAGMA freelist_count", transaction) : 0);
        if (cpuConnection is not null)
        {
            pages += Sql.Scalar(cpuConnection, "PRAGMA page_count", cpuTransaction) -
                (excludeFreePages ? Sql.Scalar(cpuConnection, "PRAGMA freelist_count", cpuTransaction) : 0);
        }

        return pages * pageSize;
    }

    private void RefreshFileBytesAfterFailure()
    {
        try
        {
            Interlocked.Exchange(ref fileBytes, DatabaseBytes());
        }
        catch (Exception sizeError) when (sizeError is SqliteException or IOException)
        {
            Trace.TraceWarning($"Could not refresh recording size after a failed write: {sizeError}");
        }
    }

    private void Write(List<(long Sequence, ProfilerEvent Event)> batch)
    {
        // Encode first, so room for the whole batch is made before it is written and the file stays within the limit.
        var payloads = new string[batch.Count];
        long incomingBytes = 0;
        for (var i = 0; i < batch.Count; i++)
        {
            json.Reset();
            payload.ResetWrittenCount();
            EventPayload.Write(json, batch[i].Event.Fields);
            json.Flush();
            payloads[i] = Encoding.UTF8.GetString(payload.WrittenSpan);
            incomingBytes += payload.WrittenCount + RowOverheadBytes + GraphicsIndex.EstimatedBytes(batch[i].Event);
        }

        TrimIfNeeded(incomingBytes);
        using (var transaction = connection.BeginTransaction())
        {
            insertEvent.Transaction = transaction;
            insertType.Transaction = transaction;
            for (var i = 0; i < batch.Count; i++)
            {
                var (sequence, profilerEvent) = batch[i];
                var launcher = profilerEvent.ProcessId != processId;
                var typeId = TypeId(profilerEvent, launcher);
                insertEvent.Parameters["$seq"].Value = sequence;
                insertEvent.Parameters["$qpc"].Value = profilerEvent.TimestampQpc;
                insertEvent.Parameters["$thread"].Value = profilerEvent.ThreadId;
                insertEvent.Parameters["$type"].Value = typeId;
                insertEvent.Parameters["$payload"].Value = payloads[i];
                insertEvent.ExecuteNonQuery();
                // The indexes describe the target's objects, UI threads and DLLs.
                if (!launcher && XamlProviders.IsDllProvider(profilerEvent.Provider))
                {
                    dlls.Add(sequence, profilerEvent, transaction);
                }
                else if (!launcher)
                {
                    objects.Add(sequence, typeId, profilerEvent, transaction);
                    frames.Add(sequence, typeId, profilerEvent, transaction);
                    graphics.Add(sequence, typeId, profilerEvent, transaction);
                }
            }

            UpdateTimeBase(batch, transaction);
            transaction.Commit();
        }

        if (Interlocked.Read(ref oldestSequence) == 0)
        {
            Interlocked.Exchange(ref oldestSequence, batch[0].Sequence);
        }

        Interlocked.Exchange(ref newestSequence, batch[^1].Sequence);
        Interlocked.Exchange(ref fileBytes, DatabaseBytes());
    }

    private long TypeId(ProfilerEvent profilerEvent, bool launcher)
    {
        var fields = profilerEvent.Fields;
        var key = (profilerEvent.Provider, profilerEvent.Marker?.Id ?? Guid.Empty, profilerEvent.TraceLogging, profilerEvent.Name,
            profilerEvent.Opcode, launcher, profilerEvent.EventId, profilerEvent.Version);
        if (!types.TryGetValue(key, out var layouts))
        {
            types[key] = layouts = [];
        }

        foreach (var known in layouts)
        {
            if (known.Matches(fields))
            {
                return known.Id;
            }
        }

        var layout = new EventLayout(typeCount + 1, fields.Select(field => field.Name).ToArray(),
            fields.Select(field => EventPayload.TypeOf(field.Value)).ToArray());
        insertType.Parameters["$id"].Value = layout.Id;
        insertType.Parameters["$provider"].Value = profilerEvent.Provider.ToString();
        insertType.Parameters["$name"].Value = profilerEvent.Name;
        insertType.Parameters["$opcode"].Value = profilerEvent.Opcode;
        insertType.Parameters["$names"].Value = string.Join(',', layout.Names);
        insertType.Parameters["$types"].Value = string.Join(',', layout.Types);
        insertType.Parameters["$tracelogging"].Value = profilerEvent.TraceLogging;
        insertType.Parameters["$providerName"].Value = profilerEvent.ProviderName;
        insertType.Parameters["$providerId"].Value = profilerEvent.ProviderId.ToString();
        insertType.Parameters["$launcher"].Value = launcher;
        insertType.Parameters["$eventId"].Value = profilerEvent.EventId ?? (object)DBNull.Value;
        insertType.Parameters["$version"].Value = profilerEvent.Version ?? (object)DBNull.Value;
        insertType.ExecuteNonQuery();
        layouts.Add(layout);
        typeCount = layout.Id;
        return layout.Id;
    }

    private sealed record EventLayout(long Id, string[] Names, FieldType[] Types)
    {
        public bool Matches(IReadOnlyList<EventField> fields)
        {
            if (fields.Count != Names.Length)
            {
                return false;
            }

            for (var i = 0; i < Names.Length; i++)
            {
                if (EventPayload.TypeOf(fields[i].Value) != Types[i] || fields[i].Name != Names[i])
                {
                    return false;
                }
            }

            return true;
        }
    }

    // A recorded trace gives no start: time zero is the target's first event, so the launcher's events before it have
    // negative times. Its frequency is normally given; if not, it comes from the events' QPC timestamps and their
    // milliseconds since the trace started, measured over at least a second.
    private void UpdateTimeBase(List<(long Sequence, ProfilerEvent Event)> batch, SqliteTransaction transaction)
    {
        var changed = false;
        if (Interlocked.Read(ref startQpc) == 0 &&
            batch.Find(item => item.Event.ProcessId == processId).Event is { } targetFirst)
        {
            Interlocked.Exchange(ref startQpc, targetFirst.TimestampQpc);
            changed = true;
        }

        if (derivesFrequency && Interlocked.Read(ref qpcFrequency) == 0)
        {
            var (first, last) = (batch[0].Event, batch[^1].Event);
            firstEventTime ??= (first.TimestampQpc, first.RelativeMilliseconds);
            var milliseconds = last.RelativeMilliseconds - firstEventTime.Value.Milliseconds;
            if (milliseconds >= 1000)
            {
                Interlocked.Exchange(ref qpcFrequency,
                    (long)Math.Round((last.TimestampQpc - firstEventTime.Value.Qpc) * 1000.0 / milliseconds));
                changed = true;
            }
        }

        if (changed)
        {
            Sql.Execute(connection, "UPDATE SessionInfo SET StartQpc = $start, QpcFrequency = $frequency", transaction,
                ("$start", Interlocked.Read(ref startQpc) is var start and not 0 ? start : (long?)null),
                ("$frequency", qpcFrequency == 0 ? null : qpcFrequency));
        }

        StoreProcessStart(transaction);
    }

    private void StoreProcessStart(SqliteTransaction? transaction)
    {
        if (Interlocked.Exchange(ref pendingProcessStart, null) is { } processStart)
        {
            Sql.Execute(connection, """
                UPDATE SessionInfo SET ProcessStartQpc = $processStart, ProcessName = COALESCE(ProcessName, $name),
                    LauncherProcessId = $launcher, LauncherName = $launcherName
                """, transaction,
                ("$processStart", processStart.Qpc), ("$name", processStart.Name),
                ("$launcher", processStart.LauncherProcessId), ("$launcherName", processStart.LauncherName));
        }
    }

    // Deletes the oldest data until what's stored plus the incoming batch fits under the trim point: the oldest events, with
    // the CPU samples from before the first event left, or else the oldest CPU samples, when they're older than every event
    // or no event can be deleted. Process readings participate by acquisition QPC and whole tree captures by end QPC. The call stacks and code
    // addresses no sample has any more go with them.
    private bool TrimIfNeeded(long incomingBytes, SqliteTransaction? transaction = null, SqliteTransaction? cpuTransaction = null)
    {
        var trimmed = false;
        while (DatabaseBytes(excludeFreePages: true, transaction, cpuTransaction) + incomingBytes > LimitBytes * TrimAt)
        {
            var oldest = Interlocked.Read(ref oldestSequence);
            var newest = Interlocked.Read(ref newestSequence);
            long? firstEvent = oldest != 0 && newest > oldest
                ? Sql.Scalar(connection, "SELECT Qpc FROM Events ORDER BY Seq LIMIT 1", transaction) : null;
            var firstSample = cpu?.FirstQpc(cpuTransaction);
            var metricTimes = Sql.Longs(connection,
                "SELECT Qpc FROM ProcessMetricReadings ORDER BY Qpc LIMIT 1", transaction);
            long? firstMetric = metricTimes.Count == 0 ? null : metricTimes[0];
            var snapshotTimes = Sql.Longs(connection, "SELECT EndQpc FROM TreeSnapshots ORDER BY EndQpc, CaptureId LIMIT 1", transaction);
            long? firstSnapshot = snapshotTimes.Count == 0 ? null : snapshotTimes[0];
            if (firstSnapshot is not null && (firstEvent is null || firstSnapshot <= firstEvent) &&
                (firstSample is null || firstSnapshot <= firstSample) && (firstMetric is null || firstSnapshot <= firstMetric))
            {
                TrimSnapshot(transaction);
            }
            else if (firstMetric is not null && (firstEvent is null || firstMetric < firstEvent) &&
                (firstSample is null || firstMetric <= firstSample))
            {
                TrimMetrics(firstEvent, transaction);
            }
            else if (firstEvent is { } eventQpc && (firstSample is null || eventQpc <= firstSample))
            {
                TrimEvents(oldest, newest, transaction, cpuTransaction);
            }
            else if (firstSample is null || !TrimSamples(firstEvent, cpuTransaction))
            {
                if (firstSnapshot is null) break;
                TrimSnapshot(transaction);
            }
            trimmed = true;
        }

        // Freed pages in one database cannot hold the other's next batch. Return them to the filesystem when needed
        // so the shared limit still bounds the two database files, not just their used pages.
        if (cpuConnection is not null && DatabaseBytes(excludeFreePages: false, transaction, cpuTransaction) + incomingBytes > LimitBytes * TrimAt)
        {
            Sql.Execute(connection, "PRAGMA incremental_vacuum;", transaction);
            Sql.Execute(cpuConnection, "PRAGMA incremental_vacuum;", cpuTransaction);
        }

        return trimmed;
    }

    private void TrimSnapshot(SqliteTransaction? transaction)
    {
        const string oldest = "(SELECT CaptureId FROM TreeSnapshots ORDER BY EndQpc, CaptureId LIMIT 1)";
        const string ledger = $"(SELECT LedgerId FROM MemoryLedgers WHERE CaptureId = {oldest})";
        var current = transaction ?? connection.BeginTransaction();
        using var owned = transaction is null ? current : null;
        if (HasLedgers(current))
        {
            Sql.Execute(connection, $"""
                DELETE FROM MemoryBlocks WHERE LedgerId = {ledger};
                DELETE FROM MemoryRegions WHERE LedgerId = {ledger};
                DELETE FROM MemoryNames WHERE LedgerId = {ledger};
                DELETE FROM MemoryObjects WHERE LedgerId = {ledger};
                DELETE FROM MemoryObjectLinks WHERE LedgerId = {ledger};
                DELETE FROM MemoryLedgerRows WHERE LedgerId = {ledger};
                DELETE FROM MemoryBreakdownRows WHERE LedgerId = {ledger};
                DELETE FROM MemoryLedgers WHERE CaptureId = {oldest};
                """, current);
        }
        Sql.Execute(connection, $"DELETE FROM TreeSnapshots WHERE CaptureId = {oldest}", current);
        owned?.Commit();
    }

    private void TrimMetrics(long? firstEvent, SqliteTransaction? transaction)
    {
        var current = transaction ?? connection.BeginTransaction();
        using var owned = transaction is null ? current : null;
        var deleted = Sql.Execute(connection, """
            DELETE FROM ProcessMetricReadings WHERE SampleId IN (
                SELECT SampleId FROM ProcessMetricReadings WHERE $event IS NULL OR Qpc < $event
                ORDER BY SampleId LIMIT MAX(1, (SELECT COUNT(*) FROM ProcessMetricReadings) / $fraction))
            """, current, ("$event", firstEvent), ("$fraction", TrimFraction));
        if (deleted > 0)
        {
            Sql.Execute(connection, "UPDATE ProcessMetricInfo SET Trimmed = 1", current);
        }
        owned?.Commit();
    }

    // Deletes the oldest events, with the CPU samples from before the first event left.
    private void TrimEvents(long oldest, long newest, SqliteTransaction? transaction, SqliteTransaction? cpuTransaction)
    {
        var cutoff = oldest + Math.Max(1, (newest - oldest + 1) / TrimFraction);
        var current = transaction ?? connection.BeginTransaction();
        using var owned = transaction is null ? current : null;
        objects.Trim(cutoff, current);
        frames.Trim(cutoff, current);
        graphics.Trim(cutoff, current);
        dlls.Trim(cutoff, current);
        Sql.Execute(connection, "DELETE FROM Events WHERE Seq < $cutoff", current, ("$cutoff", cutoff));
        // The launcher's events can be stored after later events of the process (LaunchWatcher), so the time is the
        // process's first event from the cutoff, or else the cutoff's.
        var qpc = Sql.Scalar(connection, """
            SELECT COALESCE(
                (SELECT Qpc FROM Events WHERE Seq >= $cutoff
                    AND TypeId IN (SELECT TypeId FROM EventTypes WHERE Launcher = 0) ORDER BY Seq LIMIT 1),
                (SELECT Qpc FROM Events WHERE Seq = $cutoff))
            """, current, ("$cutoff", cutoff));
        if (Sql.Execute(connection, "DELETE FROM ProcessMetricReadings WHERE Qpc < $qpc", current, ("$qpc", qpc)) > 0)
            Sql.Execute(connection, "UPDATE ProcessMetricInfo SET Trimmed = 1", current);
        Sql.Execute(connection, "UPDATE SessionInfo SET CompleteFromSeq = $cutoff, CompleteFromQpc = $qpc", current,
            ("$cutoff", cutoff), ("$qpc", qpc));
        owned?.Commit();

        Interlocked.Exchange(ref oldestSequence, cutoff);
        Interlocked.Exchange(ref completeFromQpc, qpc);
        // Main's committed boundary is authoritative even if this subsequent cleanup fails.
        if (cpu is not null)
        {
            using var ownedCpu = cpuTransaction is null ? cpuConnection!.BeginTransaction() : null;
            var currentCpu = cpuTransaction ?? ownedCpu!;
            if (cpu.Trim(qpc, currentCpu) > 0)
            {
                cpu.Prune(currentCpu);
            }

            ownedCpu?.Commit();
        }
    }

    // Deletes the oldest CPU samples, but none from firstEvent's time on, so the file keeps every sample from the first
    // event it keeps. Returns false when none was deleted.
    private bool TrimSamples(long? firstEvent, SqliteTransaction? transaction)
    {
        if (cpu is null)
        {
            return false;
        }

        var current = transaction ?? cpuConnection!.BeginTransaction();
        using var owned = transaction is null ? current : null;
        if (cpu.TrimOldest(Math.Max(1, cpu.Samples / TrimFraction), firstEvent, current) == 0)
        {
            return false;
        }

        cpu.Prune(current);
        owned?.Commit();
        return true;
    }

    // Stores the remaining events, records how the session ended and closes the file. Call after the last Process call.
    public void Close(string endReason, int? lostByEtw = null, long? droppedByProfiler = null)
    {
        if (Interlocked.Exchange(ref closed, 1) != 0)
        {
            return;
        }

        queue.CompleteAdding();
        writer.Join();
        try
        {
            if (failure is null)
            {
                StoreProcessStart(null);
                if (Interlocked.Exchange(ref cpuSampling, null) is { } sampling)
                {
                    var index = EnsureCpuDatabase();
                    using var transaction = cpuConnection!.BeginTransaction();
                    index.Finish(sampling.Summary, Interlocked.Read(ref droppedSamples), sampling.Note, transaction);
                    transaction.Commit();
                }

                Sql.Execute(connection,
                    "UPDATE SessionInfo SET EndedUtc = $ended, EndReason = $reason, LostByEtw = $lost, DroppedByProfiler = $dropped",
                    null, ("$ended", DateTime.UtcNow.ToString("O", CultureInfo.InvariantCulture)), ("$reason", endReason),
                    ("$lost", lostByEtw), ("$dropped", droppedByProfiler));
                // Stop the background checkpoint before checkpointing both files, so they can be copied without their
                // -wal and -shm files.
                StopCheckpointing();
                if (cpu is not null)
                {
                    Sql.Execute(cpuConnection!, "PRAGMA wal_checkpoint(TRUNCATE); PRAGMA journal_mode = DELETE;");
                }

                Sql.Execute(connection, "PRAGMA wal_checkpoint(TRUNCATE); PRAGMA journal_mode = DELETE;");
                Interlocked.Exchange(ref fileBytes, DatabaseBytes());
            }
        }
        catch (Exception error) when (error is SqliteException or IOException)
        {
            Trace.TraceError($"Closing the session file failed: {error}");
            failure = error;
        }
        finally
        {
            StopCheckpointing();
            checkpointStop.Dispose();
            json.Dispose();
            objects.Dispose();
            frames.Dispose();
            graphics.Dispose();
            dlls.Dispose();
            cpu?.Dispose();
            cpuConnection?.Dispose();
            insertEvent.Dispose();
            insertType.Dispose();
            connection.Dispose();
            queue.Dispose();
        }
    }

    public void Dispose() => Close("Closed");
}
