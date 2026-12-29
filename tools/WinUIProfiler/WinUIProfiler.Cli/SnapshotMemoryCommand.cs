// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

// Prints the memory ledger stored with a snapshot: where the process's private working set went.
internal static class SnapshotMemoryCommand
{
    internal static async Task<int> RunAsync(string file, bool json, string? groupBy, string? objectId, string? element, bool shared,
        bool unmatched, bool gpu, string? session, TextWriter output, CancellationToken token)
    {
        if (gpu)
        {
            if (objectId is not null || element is not null || shared || unmatched) throw new ArgumentException("Use only --group-by and --session with --gpu.");
            if (groupBy is not (null or SnapshotMemoryData.GpuLayer or SnapshotMemoryData.GpuKind or SnapshotMemoryData.GpuAdapter))
                throw new ArgumentException("--group-by must be layer, kind or adapter with --gpu.");
            return await RunGpuAsync(file, json, groupBy ?? SnapshotMemoryData.GpuLayer, session, output, token).ConfigureAwait(false);
        }
        if (session is not null) throw new ArgumentException("Use --session with --gpu.");
        if (new[] { groupBy is not null, objectId is not null, element is not null, shared, unmatched }.Count(used => used) > 1)
            throw new ArgumentException("Use only one of --group-by, --object, --element, --shared and --unmatched.");
        if (groupBy is not (null or MemoryBreakdown.Layer or MemoryBreakdown.Type or MemoryBreakdown.Element or MemoryBreakdown.Dll or MemoryBreakdown.Region))
            throw new ArgumentException("--group-by must be layer, type, element, dll or region.");
        ulong id = 0;
        if (element is not null && (!element.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ||
            !ulong.TryParse(element.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out id) || id == 0))
            throw new ArgumentException("--element must be an address such as 0x1A2B3C40.");

        Guid captureId;
        MemoryLedger? ledger;
        string? stored = null;
        long? blocksStored = null;
        var isSession = await IsSessionAsync(file, token).ConfigureAwait(false);
        if (isSession)
        {
            var latest = SessionFile.ReadLatestMemoryLedger(file, token)
                ?? throw new InvalidDataException("The session file has no snapshots.");
            (captureId, ledger, stored) = (latest.CaptureId, latest.Ledger, latest.StoredDetail);
            blocksStored = latest.BlocksStored;
        }
        else
        {
            var data = await SnapshotViewerData.LoadAsync(file, token).ConfigureAwait(false);
            (captureId, ledger) = (data.Document.CaptureId, data.Document.MemoryLedger);
        }

        if (groupBy is not null || objectId is not null)
        {
            var data = new SnapshotMemoryData(ledger);
            if (data.Missing is { } missing) throw new InvalidDataException(missing);
            if (groupBy is not null) WriteGrouping(output, captureId, data, groupBy, json, token);
            else WriteObject(output, captureId, data, objectId!, json);
            return 0;
        }

        if (element is not null || shared || unmatched)
        {
            var objects = ledger?.Objects ?? throw new InvalidDataException(ledger is null ? MemoryLedger.NotCaptured
                : string.Join(" ", (string[])["The snapshot does not say which elements use the memory.", .. ledger.Notes]));
            if (element is not null)
            {
                var usage = (isSession ? SessionFile.ReadMemoryObject(file, captureId, id, token) : null) ?? Find(objects, id)
                    ?? throw new InvalidDataException($"The snapshot has no element or object 0x{id:X}{(IsWhole(objects) ? "." : " among those it lists.")}" +
                        (objects.Status == MemoryObjectMap.Complete ? "" : " " + NotAllRead));
                var isCut = !usage.Complete;
                usage = usage with { Complete = !isCut && objects.Status == MemoryObjectMap.Complete };
                if (json) SnapshotCommands.WriteJson(output, new { schemaVersion = 1, command = "snapshot memory", captureId, status = objects.Status, element = usage });
                else WriteElement(output, captureId, objects, usage, isCut);
            }
            else if (shared)
            {
                var items = objects.Items.Where(item => item.Use == MemoryObjectMap.Shared).ToArray();
                var oneUser = objects.Items.Where(item => item.Use == MemoryObjectMap.OneUser).ToArray();
                if (json)
                {
                    SnapshotCommands.WriteJson(output, new
                    {
                        schemaVersion = 1, command = "snapshot memory", captureId, status = objects.Status, total = objects.Totals.Shared, shared = items,
                        oneUserTotal = objects.Totals.OneUser, oneUser, notes = objects.Notes
                    });
                }
                else
                {
                    output.WriteLine($"Snapshot {captureId:D} ({objects.Status})");
                    WriteItems(output, SharedName(objects), objects.Totals.Shared, items);
                    if (objects.Totals.OneUser is { } part) WriteItems(output, OneUserName, part, oneUser);
                    foreach (var note in objects.Notes) output.WriteLine(note);
                }
            }
            else
            {
                var items = objects.Items.Where(item => item.Use == MemoryObjectMap.NoUser).ToArray();
                if (json)
                {
                    SnapshotCommands.WriteJson(output, new
                    {
                        schemaVersion = 1, command = "snapshot memory", captureId, status = objects.Status, noObject = objects.Totals.NoObject,
                        changed = objects.Totals.Changed, noUser = objects.Totals.NoUser, noUserObjects = items, mismatchCount = objects.MismatchCount,
                        mismatches = objects.Mismatches, notes = objects.Notes
                    });
                }
                else
                {
                    output.WriteLine($"Snapshot {captureId:D} ({objects.Status})");
                    WriteItems(output, "Objects without a user", objects.Totals.NoUser, items);
                    foreach (var note in objects.Notes) output.WriteLine(note);
                    WriteUnmatched(output, objects, int.MaxValue);
                }
            }
            return 0;
        }

        if (json)
        {
            SnapshotCommands.WriteJson(output, new
            {
                schemaVersion = 1, command = "snapshot memory", captureId, status = ledger?.Status ?? "notCaptured",
                note = ledger is null ? MemoryLedger.NotCaptured : NotStored(ledger, stored),
                visibleDifferencePercent = ledger?.VisibleDifferencePercent, storedDetail = stored, blocksStored, ledger
            });
        }
        else
        {
            WriteText(output, captureId, ledger, stored, blocksStored, token);
        }
        return 0;
    }

    private static async Task<int> RunGpuAsync(string file, bool json, string groupBy, string? session, TextWriter output, CancellationToken token)
    {
        TreeSnapshotDocument document;
        if (await IsSessionAsync(file, token).ConfigureAwait(false))
        {
            if (session is not null) throw new ArgumentException("Use --session with a snapshot file, not with a session file.");
            session = file;
            document = SessionFile.ReadLatestSnapshot(file, token) ?? throw new InvalidDataException("The session file has no snapshots.");
        }
        else
        {
            if (session is null) throw new ArgumentException("GPU memory is in the session file: use snapshot memory <session.sqlite> --gpu, or add --session <session.sqlite>.");
            if (!File.Exists(session)) throw new FileNotFoundException($"There is no session file {session}.", session);
            document = (await SnapshotViewerData.LoadAsync(file, token).ConfigureAwait(false)).Document;
        }

        var data = new SnapshotMemoryData(SessionFile.ReadGpuMemory(session, document, token), document.MemoryLedger);
        if (json)
        {
            SnapshotCommands.WriteJson(output, new
            {
                schemaVersion = 1, command = "snapshot memory", captureId = document.CaptureId, domain = "gpu", status = data.Missing is null ? "available" : "unavailable",
                reason = data.Missing, groupBy, totalBytes = data.TotalBytes, usageBytes = data.GpuUsageBytes, resourceBytes = data.GpuResourceBytes,
                driverBytes = data.GpuDriverBytes, unknownBytes = data.GpuUnknownBytes, alsoInPrivateWorkingSetBytes = data.GpuCpuResidentBytes,
                usage = data.Gpu!.Usage, notes = data.Notes, rows = (data.Grouping(groupBy)?.Rows() ?? []).Select(row => new
                {
                    row.Id, parentId = row.Parent?.Id, row.Kind, row.Name, row.Bytes, row.Count, row.ObjectId, row.Address, row.Length, details = row.Sections
                }).ToArray()
            });
            return 0;
        }

        output.WriteLine($"Snapshot {document.CaptureId:D}");
        if (data.Missing is { } missing)
        {
            output.WriteLine(missing);
            return 0;
        }
        string Share(long bytes) => $"{Kilobytes(bytes)} ({(100.0 * bytes / Math.Max(1, data.TotalBytes)).ToString("N1", CultureInfo.InvariantCulture)}%)";
        output.WriteLine($"GPU memory that Windows charges for: {Kilobytes(data.GpuUsageBytes)}");
        foreach (var usage in data.Gpu!.Usage)
            output.WriteLine($"  {Kilobytes(usage.Bytes)} {(usage.SegmentGroup == 0 ? "local" : "non-local")}, adapter {usage.Adapter}{(usage.PhysicalAdapter == 0 ? "" : $", GPU {usage.PhysicalAdapter}")}");
        output.WriteLine($"  Direct3D resources {Share(data.GpuResourceBytes)}, driver memory {Share(data.GpuDriverBytes)}, unknown {Share(data.GpuUnknownBytes)}");
        output.WriteLine();
        WriteRows(output, data.Grouping(groupBy)!.Roots, token);
        output.WriteLine();
        foreach (var note in data.Notes) output.WriteLine(note);
        return 0;
    }

    // One line for a snapshot that was just taken.
    internal static string Summary(SavedMemorySummary? memory)
    {
        if (memory is null) return MemoryLedger.NotCaptured;
        if (memory.Status == MemoryLedger.Failed) return $"Memory could not be measured: {memory.Reason}";
        var text = $"Memory: {Megabytes(SnapshotMemoryData.PrivateWorkingSet(memory.CounterBefore, memory.TotalBytes))} private working set" +
            $"{(memory.CounterBefore is null ? " (from the page walk, the Windows counter is unavailable)" : "")}; ledger total {Megabytes(memory.TotalBytes)}; {Megabytes(memory.VisibleBytes)} found by the page walk";
        text += $"; app paused {memory.SuspendedMs.ToString("N0", CultureInfo.InvariantCulture)} ms.";
        if (memory.HeapDetail != MemoryLedger.Available) text += $" Heap detail is unavailable: {memory.HeapDetailReason}";
        else if (memory.Status == MemoryLedger.Partial) text += $" Incomplete: {memory.Reason}";
        return NotStored(memory.Stored) is { } missing ? $"{text} {missing}" : text;
    }

    private static async Task<bool> IsSessionAsync(string file, CancellationToken token)
    {
        var header = new byte[16];
        await using var stream = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        var read = await stream.ReadAtLeastAsync(header, header.Length, throwOnEndOfStream: false, token).ConfigureAwait(false);
        return read == header.Length && Encoding.ASCII.GetString(header) == "SQLite format 3\0";
    }

    private static void WriteText(TextWriter output, Guid captureId, MemoryLedger? ledger, string? stored, long? blocksStored,
        CancellationToken token)
    {
        output.WriteLine($"Snapshot {captureId:D}");
        if (ledger is null)
        {
            output.WriteLine(MemoryLedger.NotCaptured);
            return;
        }
        if (ledger.Status == MemoryLedger.Failed)
        {
            output.WriteLine($"Memory could not be measured: {ledger.Reason}");
            return;
        }

        output.WriteLine($"Private working set: {Kilobytes(SnapshotMemoryData.PrivateWorkingSet(ledger.CounterBefore, ledger.TotalBytes))} ({ledger.Status})");
        if (ledger.CounterBefore is not null)
            output.WriteLine(string.Create(CultureInfo.InvariantCulture,
                $"  Reported by Windows before the walk; ledger total {Kilobytes(ledger.TotalBytes)}; pages found {Kilobytes(ledger.VisibleBytes)} ({ledger.VisibleDifferencePercent:+0.00;-0.00;0.00}%)"));
        else
            output.WriteLine($"  Ledger total, because the Windows counter is unavailable; pages found {Kilobytes(ledger.VisibleBytes)}");
        output.WriteLine(string.Create(CultureInfo.InvariantCulture,
            $"  Measured {(ledger.Phase == MemoryLedger.BeforeInjection ? "before" : "after")} the profiler loaded into the app; app paused {ledger.SuspendedMs:N0} ms"));
        if (ledger.Reason is { } reason) output.WriteLine($"  {reason}");
        if (ledger.HeapDetail != MemoryLedger.Available) output.WriteLine($"  Heap detail is unavailable: {ledger.HeapDetailReason}");

        output.WriteLine();
        WriteRows(output, ledger.Rows, token);

        output.WriteLine();
        output.WriteLine($"Not counted above: {Kilobytes(ledger.NonResidentLiveBytes)} of live heap blocks on pages outside the working set.");
        if (ledger.UnknownRanges.Count > 0)
        {
            output.WriteLine("Unknown ranges:");
            foreach (var range in ledger.UnknownRanges)
                output.WriteLine($"{Kilobytes(range.Bytes),16}  {range.Address} length {range.Length.ToString("N0", CultureInfo.InvariantCulture)}, allocation {range.Allocation}");
        }
        if (ledger.OmittedUnknownRanges > 0)
            output.WriteLine($"{ledger.OmittedUnknownRanges.ToString("N0", CultureInfo.InvariantCulture)} unknown ranges ({Kilobytes(ledger.OmittedUnknownBytes)}) are not listed.");
        if (blocksStored is { } blocks)
            output.WriteLine($"Heap blocks stored in the session: {blocks.ToString("N0", CultureInfo.InvariantCulture)} of {ledger.BlockCount.ToString("N0", CultureInfo.InvariantCulture)}");
        // A ledger cut to its top rows already says so in its notes.
        if (NotStored(ledger, stored) is { } missing && !ledger.Notes.Contains(missing)) output.WriteLine(missing);
        foreach (var note in ledger.Notes) output.WriteLine(note);
        if (ledger.Attribution is { } attribution) WriteAttribution(output, attribution, token);
        if (ledger.Objects is { } objects) WriteObjects(output, objects);
        foreach (var binary in ledger.Binaries)
            output.WriteLine($"{binary.Path} version {binary.Version ?? "unknown"} SHA-256 {binary.Sha256 ?? "unavailable"}");
    }

    private static void WriteRows(TextWriter output, IReadOnlyList<MemoryLedgerRow> rows, CancellationToken token, int maximum = int.MaxValue)
    {
        var children = rows.ToLookup(row => row.ParentId ?? "");
        void Write(string parent, int depth)
        {
            var ordered = children[parent].OrderByDescending(row => row.Bytes).ToArray();
            foreach (var row in ordered.Take(maximum))
            {
                token.ThrowIfCancellationRequested();
                output.WriteLine($"{Kilobytes(row.Bytes),16}  {new string(' ', 2 * depth)}{row.Name}{(row.Heuristic && row.Kind != MemoryAttribution.Inferred ? " (estimated)" : "")}");
                Write(row.Id, depth + 1);
            }
            if (ordered.Length > maximum)
                output.WriteLine($"{Kilobytes(ordered.Skip(maximum).Sum(row => row.Bytes)),16}  {new string(' ', 2 * depth)}{(ordered.Length - maximum).ToString("N0", CultureInfo.InvariantCulture)} more rows (use --json to list them)");
        }
        Write("", 0);
    }

    private static void WriteAttribution(TextWriter output, MemoryAttribution attribution, CancellationToken token)
    {
        static string Percent(double value) => value.ToString("N1", CultureInfo.InvariantCulture) + "%";
        var coverage = attribution.Coverage;
        output.WriteLine();
        output.WriteLine("By layer, type and call site:");
        WriteRows(output, attribution.Rows, token, 15);
        output.WriteLine();
        var inferred = coverage.InferredBytes > 0;
        output.WriteLine($"Belongs to one layer: {Percent(coverage.LayerPercent)}{(inferred ? $" ({Percent(coverage.LayerPercentWithInferred)} with inferred memory)" : "")}; " +
            $"with memory shared by all layers: {Percent(coverage.LayerOrSharedPercent)}{(inferred ? $" ({Percent(coverage.LayerOrSharedPercentWithInferred)})" : "")}");
        output.WriteLine($"Has a type, call site or category: {Percent(coverage.DetailPercent)} (types {Kilobytes(coverage.TypeBytes)}, functions {Kilobytes(coverage.FunctionBytes)}, " +
            $"addresses only {Kilobytes(coverage.CallSiteBytes)}, categories {Kilobytes(coverage.CategoryBytes)}, unnamed {Kilobytes(coverage.UnnamedBytes)})");
        if (inferred)
            output.WriteLine($"Inferred memory: {Kilobytes(coverage.InferredBytes)}. It is only in the figures in brackets; with it, {Percent(coverage.DetailPercentWithInferred)} has a type, call site or category");
        if (attribution.Unnamed.Count > 0) output.WriteLine("Largest parts without a layer or a name:");
        foreach (var part in attribution.Unnamed)
            output.WriteLine($"{Kilobytes(part.Bytes),16}  {part.What}{(part.Where is null ? "" : $" ({part.Where})")}");
        foreach (var table in attribution.TagTables)
        {
            output.WriteLine($"Tags of {table.Module}: {Count(table.Matched)} of {Count(table.HeapEntries)} heap entries matched, {Count(table.SizeMismatches)} with another size, " +
                $"{Count(table.WithoutBlock)} without a block; {Count(table.RegionEntries)} other entries hold {Kilobytes(table.RegionBytes)}; " +
                $"tables use {Kilobytes(table.TrackingBytes)}");
            if (table.Problem is { } problem) output.WriteLine($"  {problem}");
            if (table.Dropped + table.Replaced + table.UntrackedFrees + table.SiteOverflows > 0)
                output.WriteLine($"  Incomplete: {Count(table.Dropped)} dropped, {Count(table.Replaced)} replaced, {Count(table.UntrackedFrees)} untracked frees, {Count(table.SiteOverflows)} without a site");
        }
        var stacks = attribution.HeapStacks;
        output.WriteLine(stacks.Available
            ? $"Call stacks: {Count(stacks.BlocksMatched)} blocks named from one, {Count(stacks.BlocksWithoutStack)} had none, {Count(stacks.SizeMismatches)} had another size"
            : $"Call stacks: {stacks.Reason}");
        if (attribution.MissingSymbols.Count > 0) output.WriteLine($"No symbols for: {string.Join(", ", attribution.MissingSymbols.Select(Path.GetFileName))}");
        foreach (var note in attribution.Notes) output.WriteLine(note);
    }

    private const string NotAllRead = "The objects were not read completely, so more can be missing.";

    // A snapshot file lists only the largest objects, and for a shared one only its first users.
    private static MemoryObjectUsage? Find(MemoryObjectMap objects, ulong id)
    {
        var name = $"0x{id:X}";
        var own = objects.Items.Where(item => item.Id == name).ToArray();
        var shared = objects.Items.Where(item => item.Id != name && item.Users.Any(user => user.Id == name)).ToArray();
        if (own.Length + shared.Length == 0) return null;
        var user = shared.SelectMany(item => item.Users).FirstOrDefault(user => user.Id == name);
        return new(name, own.Length > 0 ? own[0].TypeName : user!.TypeName, own.Length > 0 ? own[0].Name : user!.Name,
            [.. own.Select(WithoutUsers)], [.. shared.Select(WithoutUsers)], IsWhole(objects));

        static MemoryObjectItem WithoutUsers(MemoryObjectItem item) => item with { Users = [] };
    }

    private const string OneUserName = "Resources that one element uses";
    // Older snapshots don't separate the resources with one user.
    private static string SharedName(MemoryObjectMap objects) =>
        objects.Totals.OneUser is null ? "Shared resources" : "Resources that several elements use";

    private static bool IsWhole(MemoryObjectMap objects) => objects.Totals.Elements.OmittedObjects + (objects.Totals.OneUser?.OmittedObjects ?? 0) +
        objects.Totals.Shared.OmittedObjects + objects.Totals.NoUser.OmittedObjects == 0 && objects.Items.All(item => item.Use != MemoryObjectMap.Shared || item.Users.Count == item.UserCount);

    private static void WriteObjects(TextWriter output, MemoryObjectMap objects)
    {
        var totals = objects.Totals;
        output.WriteLine();
        output.WriteLine($"By element ({objects.Status}):");
        void Part(string name, MemoryObjectPart part) => output.WriteLine($"{Kilobytes(part.ResidentBytes),16}  {name}: {Count(part.Objects)} objects, {Kilobytes(part.Bytes)} allocated");
        if (totals.OneUser is { } oneUser)
        {
            output.WriteLine($"{Kilobytes(totals.OneElementResidentBytes),16}  Used by one element:");
            Part("  Elements", totals.Elements);
            Part($"  {OneUserName}", oneUser);
        }
        else
        {
            Part("Elements", totals.Elements);
        }
        Part(SharedName(objects), totals.Shared);
        Part("Objects without a user", totals.NoUser);
        output.WriteLine($"{Kilobytes(totals.NoObject.ResidentBytes),16}  Tagged memory that no object claims: {Count(totals.NoObject.Blocks)} blocks, {Kilobytes(totals.NoObject.Bytes)} allocated");
        if (totals.Changed.Blocks > 0)
            output.WriteLine($"{Kilobytes(totals.Changed.ResidentBytes),16}  Freed or changed before the objects were read: {Count(totals.Changed.Blocks)} blocks");
        output.WriteLine($"{Kilobytes(totals.OtherResidentBytes),16}  Memory without a tag");
        foreach (var (use, title) in new[] { (MemoryObjectMap.Element, "Largest elements:"), (MemoryObjectMap.OneUser, "Largest resources that one element uses:"),
            (MemoryObjectMap.Shared, totals.OneUser is null ? "Largest shared resources:" : "Largest resources that several elements use:") })
        {
            var items = objects.Items.Where(item => item.Use == use).Take(5).ToArray();
            if (items.Length == 0) continue;
            output.WriteLine(title);
            foreach (var item in items) WriteItem(output, item);
        }
        WriteUnmatched(output, objects, 0);
        var held = objects.Producers.SelectMany(producer => (producer.Targets ?? []).Select(target => (producer.Module, target.HeldMs))).Where(item => item.HeldMs != null)
            .GroupBy(item => item.Module, (module, all) => $"{module} {all.Max(item => item.HeldMs)!.Value.ToString("N1", CultureInfo.InvariantCulture)} ms").ToArray();
        if (held.Length != 0) output.WriteLine($"Longest time that reading the objects held a thread of the app: {string.Join(", ", held)}");
        foreach (var note in objects.Notes) output.WriteLine(note);
    }

    private static void WriteItems(TextWriter output, string title, MemoryObjectPart part, MemoryObjectItem[] items)
    {
        output.WriteLine($"{title}: {Count(part.Objects)}, {Kilobytes(part.ResidentBytes)} in the private working set, {Kilobytes(part.Bytes)} allocated");
        foreach (var item in items)
        {
            WriteItem(output, item);
            foreach (var user in item.Users) output.WriteLine($"{"",16}    {user.Id} {Named(user.TypeName, user.Name)}");
            if (item.UserCount > item.Users.Count) output.WriteLine($"{"",16}    {Count(item.UserCount - item.Users.Count)} more users");
        }
        if (part.Objects > items.Length) output.WriteLine($"{Count(part.Objects - items.Length)} smaller ones are not listed.");
    }

    private static void WriteUnmatched(TextWriter output, MemoryObjectMap objects, int maximum)
    {
        if (maximum > 0)
        {
            output.WriteLine($"Tagged memory that no object claims: {Kilobytes(objects.Totals.NoObject.ResidentBytes)} in the private working set, {Kilobytes(objects.Totals.NoObject.Bytes)} allocated, {Count(objects.Totals.NoObject.Blocks)} blocks");
            output.WriteLine($"Freed or changed before the objects were read: {Kilobytes(objects.Totals.Changed.ResidentBytes)}, {Count(objects.Totals.Changed.Blocks)} blocks");
        }
        if (maximum > 0 || objects.MismatchCount > 0)
            output.WriteLine($"Memory that objects claim but that was not found as described: {Count(objects.MismatchCount)} (not counted)");
        foreach (var item in objects.Mismatches.Take(maximum))
            output.WriteLine($"  {item.ObjectId} at {item.Address}: {(item.ExpectedBytes == 0 ? "" : $"expected {Count(item.ExpectedBytes)} bytes, ")}found {Count(item.FoundBytes)} bytes ({item.Reason})");
        if (maximum > 0 && objects.MismatchCount > objects.Mismatches.Count)
            output.WriteLine($"  {Count(objects.MismatchCount - objects.Mismatches.Count)} more");
    }

    private static void WriteElement(TextWriter output, Guid captureId, MemoryObjectMap objects, MemoryObjectUsage usage, bool isCut)
    {
        output.WriteLine($"Snapshot {captureId:D} ({objects.Status})");
        output.WriteLine($"{usage.Id} {Named(usage.TypeName, usage.Name)}");
        output.WriteLine($"Counts for this object: {Kilobytes(usage.Own.Sum(item => item.ResidentBytes))} in the private working set, {Kilobytes(usage.Own.Sum(item => item.Bytes))} allocated, {Count(usage.Own.Sum(item => item.Blocks))} blocks");
        var alone = usage.Shared.Where(item => item.Use == MemoryObjectMap.OneUser).ToArray();
        output.WriteLine($"Resources that only it uses: {Count(alone.Length)}, {Kilobytes(alone.Sum(item => item.ResidentBytes))} in the private working set");
        foreach (var item in alone) WriteItem(output, item);
        output.WriteLine($"Uses {Count(usage.Shared.Count - alone.Length)} shared resources. Each counts once for all its users, so don't add these to the lines above:");
        foreach (var item in usage.Shared.Except(alone)) WriteItem(output, item);
        if (isCut) output.WriteLine("The snapshot lists only the largest objects and the first users of each, so more can be missing.");
        if (objects.Status != MemoryObjectMap.Complete) output.WriteLine(NotAllRead);
        foreach (var note in objects.Notes) output.WriteLine(note);
    }

    private static void WriteItem(TextWriter output, MemoryObjectItem item) =>
        output.WriteLine($"{Kilobytes(item.ResidentBytes),16}  {item.Id} {Named(item.TypeName ?? MemoryObjectKinds.Label(item.Kind), item.Name)}" +
            (item.Kind == "resource" && item.TypeName is not null ? $" ({MemoryObjectKinds.Label(item.Kind)})" : "") +
            (item.Use is MemoryObjectMap.OneUser or MemoryObjectMap.Shared ? $", {Count(item.UserCount)} {(item.UserCount == 1 ? "user" : "users")}" : "") +
            $", {Kilobytes(item.Bytes)} allocated");

    private static string Named(string? type, string? name) => name is null ? type ?? "unknown type" : $"{type ?? "unknown type"} '{name}'";
    private static string Count(long value) => value.ToString("N0", CultureInfo.InvariantCulture);

    private static string? NotStored(MemoryLedger ledger, string? stored) =>
        NotStored(ledger.Detail == MemoryLedger.SummaryDetail ? "summary" : ledger.Status == MemoryLedger.Failed ? null : stored);

    private static string? NotStored(string? stored) => stored switch
    {
        "regions" => "Heap blocks: Not stored: size limit.",
        "rows" => "Regions, heap blocks and the full object list: Not stored: size limit.",
        "summary" => "Rows below the top level, regions, blocks and objects: Not stored: size limit.",
        _ => null
    };

    private static string Kilobytes(long bytes) => $"{(bytes / 1024.0).ToString("N1", CultureInfo.InvariantCulture)} KB";
    private static string Megabytes(long bytes) => $"{(bytes / 1048576.0).ToString("N2", CultureInfo.InvariantCulture)} MB";

    // The same rows, in the same order, as in the viewer's Memory tab.
    private static void WriteGrouping(TextWriter output, Guid captureId, SnapshotMemoryData data, string id, bool json, CancellationToken token)
    {
        var grouping = data.Grouping(id) ?? throw new InvalidDataException(
            $"This snapshot can't be grouped by {id}, only by {string.Join(", ", data.Groupings.Select(item => item.Id))}.");
        if (json)
        {
            SnapshotCommands.WriteJson(output, new
            {
                schemaVersion = 1, command = "snapshot memory", captureId, status = data.Ledger!.Status, groupBy = id,
                totalBytes = data.TotalBytes, counterBytes = data.Ledger.CounterBefore, unknownBytes = data.UnknownBytes,
                coverage = data.Coverage, notes = data.Notes,
                rows = Rows(grouping)
            });
            return;
        }

        output.WriteLine($"Snapshot {captureId:D}");
        output.WriteLine($"Private working set: {Kilobytes(data.PrivateWorkingSetBytes)} ({data.Ledger!.Status}); ledger total {Kilobytes(data.TotalBytes)}");
        output.WriteLine();
        WriteRows(output, grouping.Roots, token);
        output.WriteLine();
        foreach (var note in data.Notes) output.WriteLine(note);
    }

    private static object[] Rows(SnapshotMemoryGrouping grouping) => [.. grouping.Rows().Select(row => new
    {
        row.Id, parentId = row.Parent?.Id, row.Kind, row.Name, row.Bytes, row.Count, row.Inferred, row.Estimated,
        row.ObjectId, row.Address, row.Length, row.Nearby, row.TreeNode, row.Source
    })];

    private static void WriteRows(TextWriter output, IReadOnlyList<SnapshotMemoryItem> roots, CancellationToken token)
    {
        const int Maximum = 15;
        Write(roots, 0);

        void Write(IReadOnlyList<SnapshotMemoryItem> rows, int depth)
        {
            var indent = new string(' ', 2 * depth);
            foreach (var row in rows.Take(Maximum))
            {
                token.ThrowIfCancellationRequested();
                output.WriteLine($"{Kilobytes(row.Bytes),16}  {indent}{row.Name}{(row.ObjectId is null ? "" : $" [{row.ObjectId}]")}");
                Write(row.Children, depth + 1);
            }
            if (rows.Count > Maximum)
                output.WriteLine($"{Kilobytes(rows.Skip(Maximum).Sum(row => row.Bytes)),16}  {indent}{rows.Count - Maximum} more rows; --json lists them");
        }
    }

    private static void WriteObject(TextWriter output, Guid captureId, SnapshotMemoryData data, string id, bool json)
    {
        var item = data.Ledger!.Breakdown?.Objects.FirstOrDefault(found => string.Equals(found.Id, id, StringComparison.OrdinalIgnoreCase))
            ?? throw new InvalidDataException($"There is no object {id} in the rows that --group-by lists.");
        if (json)
        {
            SnapshotCommands.WriteJson(output, new
            {
                schemaVersion = 1, command = "snapshot memory", captureId, item, chain = SnapshotMemoryData.Chain(item)
            });
            return;
        }

        output.WriteLine($"Snapshot {captureId:D}");
        foreach (var section in SnapshotMemoryData.Describe(item))
        {
            output.WriteLine();
            output.WriteLine($"{section.Title}:");
            foreach (var line in section.Lines)
                output.WriteLine($"{(line.Bytes is { } bytes ? Kilobytes(bytes) : ""),16}  {line.Text}{(line.Detail is null ? "" : $" ({line.Detail})")}");
        }
    }
}
