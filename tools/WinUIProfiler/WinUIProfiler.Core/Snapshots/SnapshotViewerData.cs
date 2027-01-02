using System.Collections.ObjectModel;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Snapshots;

public enum SnapshotTreeKind { Xaml, Composition }
public sealed record SnapshotSelection(IReadOnlyList<ulong> XamlIds, IReadOnlyList<ulong> VisualIds);

public sealed class SnapshotTreeNode
{
    public ulong Id { get; }
    public ulong RootId { get; }
    public ulong? ParentId { get; }
    public int ChildIndex { get; }
    public string Type { get; }
    public string? Name { get; }
    public string ObjectAddress { get; }
    public string? VisualAddress { get; }
    public string? DiagnosticsHandle { get; }
    public JsonElement Properties { get; }
    public IReadOnlyList<SnapshotTreeNode> Children { get; internal set; } = [];
    internal SnapshotTreeNode(ulong id, ulong rootId, ulong? parentId, int childIndex, string type,
        string? name, string address, string? visualAddress, string? diagnosticsHandle, JsonElement properties)
    {
        Id = id;
        RootId = rootId;
        ParentId = parentId;
        ChildIndex = childIndex;
        Type = type;
        Name = name;
        ObjectAddress = address;
        VisualAddress = visualAddress;
        DiagnosticsHandle = diagnosticsHandle;
        Properties = properties;
    }
}

public sealed class SnapshotTreeData
{
    public IReadOnlyDictionary<ulong, SnapshotTreeNode> Nodes { get; }
    public IReadOnlyList<SnapshotTreeNode> Roots { get; }

    internal SnapshotTreeData(IEnumerable<SnapshotTreeNode> source)
    {
        var nodes = source.ToDictionary(n => n.Id);
        foreach (var group in nodes.Values.Where(n => n.ParentId.HasValue).GroupBy(n => n.ParentId!.Value))
            nodes[group.Key].Children = Array.AsReadOnly(group.OrderBy(n => n.ChildIndex).ThenBy(n => n.Id).ToArray());
        Roots = Array.AsReadOnly(nodes.Values.Where(n => n.ParentId is null)
            .OrderBy(n => n.RootId).ThenBy(n => n.ChildIndex).ThenBy(n => n.Id).ToArray());
        Nodes = new ReadOnlyDictionary<ulong, SnapshotTreeNode>(nodes);
    }
}

public sealed class SnapshotViewerData
{
    public TreeSnapshotDocument Document { get; }
    public SnapshotTreeData Xaml { get; }
    public SnapshotTreeData Composition { get; }
    public SnapshotMemoryData Memory { get; }
    private readonly IReadOnlyDictionary<ulong, ulong[]> xamlToVisual;
    private readonly IReadOnlyDictionary<ulong, ulong[]> visualToXaml;

    private SnapshotViewerData(TreeSnapshotDocument document, CancellationToken token)
    {
        Document = document;
        Xaml = new(document.XamlNodes.Select(n => new SnapshotTreeNode(n.Id, n.RootId, n.ParentId, n.ChildIndex,
            n.Type, n.Name, n.ObjectAddress, null, n.DiagnosticsHandle, n.Properties)));
        Composition = new(document.CompositionNodes.Select(n => new SnapshotTreeNode(n.Id, n.RootId, n.ParentId,
            n.ChildIndex, n.Type, null, n.ObjectAddress, n.VisualAddress, null, n.Properties)));
        xamlToVisual = document.Correlations.GroupBy(c => c.XamlNodeId)
            .ToDictionary(g => g.Key, g => g.Select(c => c.VisualNodeId).Order().ToArray());
        visualToXaml = document.Correlations.GroupBy(c => c.VisualNodeId)
            .ToDictionary(g => g.Key, g => g.Select(c => c.XamlNodeId).Order().ToArray());
        Memory = new(document.MemoryLedger);
        token.ThrowIfCancellationRequested();
    }

    // Read when it is shown and not with the snapshot, because its events arrive after the snapshot is saved.
    public SnapshotMemoryData ReadGpuMemory(string? sessionPath, CancellationToken token = default)
    {
        GpuMemory gpu;
        try { gpu = SessionFile.ReadGpuMemory(sessionPath, Document, token); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or SqliteException or InvalidDataException or FormatException)
        {
            gpu = new($"The session of the snapshot could not be read: {error.Message}", [], []);
        }
        return new(gpu, Document.MemoryLedger);
    }

    public static async Task<SnapshotViewerData> LoadAsync(string path, CancellationToken token = default,
        ProcessInstanceKey? expectedProcess = null, Guid? expectedCaptureId = null)
    {
        token.ThrowIfCancellationRequested();
        await using var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read,
            64 * 1024, FileOptions.Asynchronous | FileOptions.SequentialScan);
        if (file.Length is <= 0 or > TreeSnapshotCodec.MaximumSavedSnapshotBytes)
            throw new InvalidDataException("Saved snapshot exceeds its bounded JSON size.");
        var bytes = new byte[checked((int)file.Length)];
        await file.ReadExactlyAsync(bytes, token).ConfigureAwait(false);
        token.ThrowIfCancellationRequested();
        var document = TreeSnapshotCodec.DecodeSaved(bytes, expectedProcess, expectedCaptureId, token);
        return new SnapshotViewerData(document, token);
    }

    public static SnapshotViewerData FromDocument(TreeSnapshotDocument document, CancellationToken token = default)
    {
        ArgumentNullException.ThrowIfNull(document);
        token.ThrowIfCancellationRequested();
        return new(TreeSnapshotCodec.DecodeSaved(JsonSerializer.SerializeToUtf8Bytes(document,
            new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase }), null, null, token), token);
    }

    public SnapshotSelection SelectNodes(SnapshotTreeKind source, IEnumerable<ulong> nodeIds)
    {
        if (!Enum.IsDefined(source)) throw new ArgumentOutOfRangeException(nameof(source));
        ArgumentNullException.ThrowIfNull(nodeIds);
        var ids = nodeIds.Distinct().Order().ToArray();
        var nodes = source == SnapshotTreeKind.Xaml ? Xaml.Nodes : Composition.Nodes;
        var links = source == SnapshotTreeKind.Xaml ? xamlToVisual : visualToXaml;
        if (ids.Any(id => !nodes.ContainsKey(id)))
            throw new ArgumentException("The selected node does not belong to this snapshot tree.", nameof(nodeIds));
        var matches = ids.SelectMany(id => links.TryGetValue(id, out var mapped) ? mapped : [])
            .Distinct().Order().ToArray();
        return source == SnapshotTreeKind.Xaml
            ? new(Array.AsReadOnly(ids), Array.AsReadOnly(matches))
            : new(Array.AsReadOnly(matches), Array.AsReadOnly(ids));
    }
}
