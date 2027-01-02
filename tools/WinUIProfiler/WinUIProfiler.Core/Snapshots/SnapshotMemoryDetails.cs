// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Snapshots;

public sealed record SnapshotMemorySection(string Title, IReadOnlyList<SnapshotMemoryLine> Lines);

// Bytes is null for a line without a size of its own.
public sealed record SnapshotMemoryLine(string Text, long? Bytes = null, string? Detail = null);

// What the snapshot knows about one row or one object, in the order in which it is read.
public sealed partial class SnapshotMemoryData
{
    public const string LinkNotRecorded = "Link not recorded";

    public static string LayerName(string layer) => MemoryLayers.Name(layer);

    // The tree snapshot's element for a row: the element itself, or the first listed user of a resource.
    public ulong? FindTreeNode(SnapshotMemoryItem item)
    {
        if (item.TreeNode is { } node) return node;
        if (Object(item.ObjectId) is not { } found) return null;
        return found.TreeNode ?? found.Users.Select(user => user.TreeNode ?? Object(user.Id)?.TreeNode).FirstOrDefault(user => user is not null);
    }

    public IReadOnlyList<SnapshotMemorySection> Describe(SnapshotMemoryItem item)
    {
        var lines = new List<SnapshotMemoryLine> { new(Gpu is null ? "In the private working set" : "GPU memory", item.Bytes, Percent(item.Bytes)) };
        if (Gpu is not null)
        {
            if (item.Count is > 1 and var allocations) lines.Add(new("Allocations", null, Number(allocations)));
        }
        else if (item.Count is { } count)
        {
            lines.Add(new("Blocks or ranges", null, Number(count)));
            lines.Add(new("How we know", null, SourceName(item.Source)));
        }
        if (item.Inferred) lines.Add(new("Inferred", null, "Deduced from its size and from other objects, not recorded. It isn't part of the headline percentage."));
        if (item.Estimated) lines.Add(new("Estimated", null, "Based on what this memory looks like, not recorded."));
        if (item.Kind == MemoryBreakdownRow.SiteKind) lines.Add(new("Allocated at", null, item.Name));
        if (item.Address is { } address) lines.Add(new("Address", null, item.Length is { } length ? $"{address}, {Number(length)} bytes long" : address));
        if (item.Nearby.Count > 0) lines.Add(new("Closest DLLs in memory (a hint, not an owner)", null, string.Join(", ", item.Nearby)));
        var sections = new List<SnapshotMemorySection> { new(item.Name, lines) };
        sections.AddRange(item.Sections);
        // What an object owns is CPU memory, so GPU memory has only who uses it.
        if (Object(item.ObjectId) is { } found) sections.AddRange(Gpu is null ? Describe(found) : [DescribeUsers(found), DescribeChain(found)]);
        return sections;
    }

    public static IReadOnlyList<SnapshotMemorySection> Describe(MemoryBreakdownObject item)
    {
        var owned = item.Parts.Select(part => new SnapshotMemoryLine($"{part.Name} ({LayerName(part.Layer)})", part.ResidentBytes,
            part.Site is { } site ? $"Allocated at {site}" : SourceName(part.Source))).ToList();
        if (item.OmittedParts > 0) owned.Add(new($"{Number(item.OmittedParts)} smaller parts are not listed"));
        if (owned.Count == 0) owned.Add(new("No memory of its own"));
        if (item.Bytes > item.ResidentBytes) owned.Add(new("Allocated but not in the working set (not counted)", item.Bytes - item.ResidentBytes));
        var sections = new List<SnapshotMemorySection>
        {
            new("Object", [new(Label(item), null, $"{item.Id}, {LayerName(item.Layer)}")]),
            new($"Owned: {Size(item.ResidentBytes)}", owned)
        };

        if (item.References.Count + item.OmittedReferences > 0)
        {
            var references = item.References.Select(DescribeReference).ToList();
            if (item.OmittedReferences > 0) references.Add(new($"{Number(item.OmittedReferences)} more are not listed"));
            sections.Add(new("References (each counts once in the total, not in this object)", references));
        }
        if (item.Kind != "element") sections.Add(DescribeUsers(item));
        sections.Add(DescribeChain(item));
        return sections;
    }

    private static SnapshotMemorySection DescribeUsers(MemoryBreakdownObject item)
    {
        var users = item.Users.Select(user => new SnapshotMemoryLine(Label(user.TypeName ?? "Element", user.Name), null, user.Id)).ToList();
        if (item.UserCount > item.Users.Count) users.Add(new($"{Number(item.UserCount - item.Users.Count)} more are not listed"));
        if (users.Count == 0) users.Add(new("No element is known to use it"));
        return new($"Used by {Users(item.UserCount)}", users);
    }

    private static SnapshotMemorySection DescribeChain(MemoryBreakdownObject item)
    {
        var chain = Chain(item).SelectMany(stage => stage.Items.Count == 0
            ? (IEnumerable<SnapshotMemoryLine>)[new(StageName(stage.Stage), null, LinkNotRecorded)]
            : stage.Items.Select(link => new SnapshotMemoryLine($"{StageName(stage.Stage)}: {link.Label}", null,
                link.Detail is null ? link.Id : $"{link.Id}, {link.Detail}"))).ToList();
        if (item.OmittedLinks > 0) chain.Add(new($"{Number(item.OmittedLinks)} more links are not listed"));
        return new("From the element to the screen", chain);
    }

    // What the tree view says about the memory of the selected element.
    public string DescribeElement(ulong treeNode)
    {
        if (Missing is { } missing) return missing;
        if (Element(treeNode) is not { } item) return "Memory: none recorded for this element, or too little to be listed.";
        var lines = new List<string> { $"Memory: owns {Size(item.ResidentBytes)}" };
        const int Listed = 5;
        lines.AddRange(item.References.Take(Listed).Select(DescribeReference).Select(line => $"  references {line.Text}: {Size(line.Bytes!.Value)} ({line.Detail})"));
        var more = Math.Max(0, item.References.Count - Listed) + (long)item.OmittedReferences;
        if (more > 0) lines.Add($"  and {Number(more)} more");
        return string.Join(Environment.NewLine, lines);
    }

    public static string Size(long bytes) => $"{(bytes / 1024.0).ToString("N1", CultureInfo.InvariantCulture)} KB";

    private static SnapshotMemoryLine DescribeReference(MemoryBreakdownReference reference) =>
        new($"{reference.Label} ({LayerName(reference.Layer)})", reference.ResidentBytes, $"{reference.Id}, used by {Users(reference.UserCount)}");

    private string? Percent(long bytes) =>
        TotalBytes > 0 ? (100.0 * bytes / TotalBytes).ToString("N1", CultureInfo.InvariantCulture) + "% of the total" : null;

    private static string Users(long count) => count == 1 ? "1 element" : $"{Number(count)} elements";
    private static string Number(long value) => value.ToString("N0", CultureInfo.InvariantCulture);

    private static string SourceName(string? source) => source switch
    {
        MemoryBreakdownRow.TagSource => "The DLL recorded what it allocated",
        MemoryBreakdownRow.StackSource => "The call stack of the allocation",
        MemoryBreakdownRow.RegionSource => "The kind of memory it is in",
        MemoryBreakdownRow.NoSource => "No known owner",
        _ => "In more than one way; see the rows below it"
    };

    private static string StageName(string stage) => stage switch
    {
        SnapshotMemoryChainStage.Element => "Element",
        SnapshotMemoryChainStage.Visual => "Visual",
        SnapshotMemoryChainStage.Surface => "Surface",
        SnapshotMemoryChainStage.Atlas => "Atlas",
        _ => "Direct3D texture"
    };
}
