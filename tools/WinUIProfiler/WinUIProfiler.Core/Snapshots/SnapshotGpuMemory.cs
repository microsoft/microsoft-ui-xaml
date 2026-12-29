// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Snapshots;

public sealed partial class SnapshotMemoryData
{
    public const string GpuLayer = "layer", GpuKind = "kind", GpuAdapter = "adapter"; // the groupings of GPU memory

    public GpuMemory? Gpu { get; }                // null for the private working set
    public long GpuUsageBytes { get; }            // what Windows charges for
    public long GpuResourceBytes { get; }         // of resources that Direct3D reported
    public long GpuDriverBytes { get; }           // allocated by the graphics driver
    public long GpuCpuResidentBytes { get; }      // the part that is also in the private working set
    public long GpuUnknownBytes { get; }          // charged for, but not found among the allocations
    private long GpuRowBytes { get; }

    private const string Driver = "Graphics driver";
    private const string NoOwner = "Direct3D resources without a known owner";

    // The rows of all groupings add up to what Windows charges for. What no allocation explains is the row Unknown.
    // ledger is that of the same snapshot. It tells which objects use a texture.
    public SnapshotMemoryData(GpuMemory gpu, MemoryLedger? ledger)
    {
        ArgumentNullException.ThrowIfNull(gpu);
        Gpu = gpu;
        Missing = gpu.Missing;
        objects = (ledger?.Breakdown?.Objects ?? []).ToDictionary(item => item.Id, StringComparer.Ordinal);
        elements = [];
        Groupings = [];
        Notes = [];
        if (Missing is not null) return;

        GpuUsageBytes = gpu.Usage.Sum(usage => usage.Bytes);
        var owners = FindOwners(gpu, ledger);
        var rows = gpu.Allocations.Where(allocation => allocation.Bytes > 0)
            .Select(allocation => new GpuRow(allocation, KindOf(allocation), owners.GetValueOrDefault(allocation.Id))).ToArray();
        GpuResourceBytes = rows.Where(row => !IsDriver(row)).Sum(row => row.Bytes);
        GpuDriverBytes = rows.Where(IsDriver).Sum(row => row.Bytes);
        GpuCpuResidentBytes = rows.Where(row => !row.Allocation.OtherDevice).Sum(row => row.Allocation.CpuResidentBytes);

        // An adapter can have more in rows than Windows charges for, while memory is being freed. That is a difference, not a negative row.
        var adapters = gpu.Usage.Select(usage => usage.Adapter).Concat(rows.Select(row => row.Allocation.Adapter)).Distinct(StringComparer.Ordinal)
            .Select(adapter => (Name: adapter, Usage: gpu.Usage.Where(usage => usage.Adapter == adapter).ToArray(),
                Rows: rows.Where(row => row.Allocation.Adapter == adapter).ToArray()))
            .Select(adapter => (adapter.Name, adapter.Usage, adapter.Rows,
                Unknown: Math.Max(0, adapter.Usage.Sum(usage => usage.Bytes) - adapter.Rows.Sum(row => row.Bytes)))).ToArray();
        var unknown = GpuUnknownBytes = adapters.Sum(adapter => adapter.Unknown);
        GpuRowBytes = rows.Sum(row => row.Bytes) + unknown;
        var atlases = (ledger?.Objects?.Atlases ?? []).ToDictionary(atlas => atlas.Id, StringComparer.Ordinal);

        IEnumerable<(SnapshotMemoryItem, string?)> Tree(string prefix, IEnumerable<GpuRow> from, string? parent, params Func<GpuRow, string>[] levels)
        {
            if (levels.Length == 0)
            {
                foreach (var row in from) yield return (Item(row, $"{prefix}/{row.Allocation.Id}", atlases), parent);
                yield break;
            }

            foreach (var group in from.GroupBy(levels[0], StringComparer.Ordinal))
            {
                var id = $"{prefix}/{group.Key}";
                yield return (new() { Id = id, Kind = prefix == GpuLayer ? MemoryBreakdownRow.LayerKind : MemoryBreakdownRow.GroupKind, Name = group.Key,
                    Bytes = group.Sum(row => row.Bytes), Count = group.Count() }, parent);
                foreach (var row in Tree(id, group, id, levels[1..])) yield return row;
            }
        }

        Groupings =
        [
            new(GpuLayer, [.. Tree(GpuLayer, rows.Where(row => !IsDriver(row)), null, LayerOf),
                .. Tree(GpuLayer, rows.Where(IsDriver), null, _ => Driver, row => row.Kind), .. Unknown(GpuLayer, unknown, null)]),
            new(GpuKind, [.. Tree(GpuKind, rows, null, row => row.Kind), .. Unknown(GpuKind, unknown, null)]),
            new(GpuAdapter, [.. adapters.Where(adapter => adapter.Rows.Length > 0 || adapter.Unknown > 0).SelectMany(adapter =>
            {
                var id = $"{GpuAdapter}/{adapter.Name}";
                (SnapshotMemoryItem, string?) top = (new()
                {
                    Id = id, Kind = MemoryBreakdownRow.GroupKind, Name = $"Adapter {adapter.Name}", Bytes = adapter.Rows.Sum(row => row.Bytes) + adapter.Unknown,
                    Count = adapter.Rows.Length, Sections = [new("Charged by Windows", [.. adapter.Usage.Select(usage =>
                        new SnapshotMemoryLine(usage.SegmentGroup == 0 ? "Local memory" : "Non-local memory", usage.Bytes))])]
                }, null);
                return Tree(id, adapter.Rows, id, row => row.Kind).Concat(Unknown(id, adapter.Unknown, id)).Prepend(top);
            })])
        ];
        Notes = FindGpuNotes(gpu);

        static bool IsDriver(GpuRow row) => row.Allocation.ResourceId is null;
        static string LayerOf(GpuRow row) => row.Owner is { } owner ? LayerName(owner.Layer) : NoOwner;
        static IEnumerable<(SnapshotMemoryItem, string?)> Unknown(string prefix, long bytes, string? parent)
        {
            if (bytes > 0)
                yield return (new() { Id = $"{prefix}/unknown", Kind = MemoryBreakdownRow.LayerKind, Name = "Unknown", Bytes = bytes,
                    Sections = [new("How we know", [new("Windows charges the app for this memory, but the recording doesn't say which allocations it is")])] }, parent);
        }
    }

    private sealed record GpuOwner(string Layer, string? ObjectId);

    private sealed record GpuRow(GpuAllocation Allocation, string Kind, GpuOwner? Owner)
    {
        public long Bytes => Allocation.Bytes!.Value;
    }

    private static string KindOf(GpuAllocation allocation) => allocation switch
    {
        { ResourceId: not null, OtherDevice: true } => "Shared textures and buffers, opened by another Direct3D device",
        { ResourceKind: "Buffer" } => "Buffers",
        { ResourceId: not null } => "Textures",
        { HasResource: true } => "Driver pools (can hold small textures and buffers)",
        { Flags: { } flags } when (flags & 1) != 0 => "Driver memory that the CPU can access",
        _ => "Other driver memory"
    };

    // The owner of a texture as the compositor reported it. Two devices that opened the same memory have two textures, and only one of them
    // can have an owner.
    private static Dictionary<long, GpuOwner> FindOwners(GpuMemory gpu, MemoryLedger? ledger)
    {
        var textures = new Dictionary<string, string?>(StringComparer.Ordinal);
        foreach (var texture in ledger?.Objects?.Textures ?? []) textures.TryAdd(texture.Id, texture.OwnerId);
        var links = new Dictionary<string, string>(StringComparer.Ordinal);
        var layers = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (var item in ledger?.Breakdown?.Objects ?? [])
        {
            layers.TryAdd(item.Id, item.Layer);
            foreach (var link in item.Links)
            {
                if (link is { ToKind: "texture", From: { } from }) links.TryAdd(link.To, from);
            }
        }

        GpuOwner? Find(GpuAllocation allocation)
        {
            if (allocation.ResourceHandle is not { } handle ||
                !ulong.TryParse(handle.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out var address)) return null;
            var id = MemoryObjectMapper.Hex(address);
            if (!textures.TryGetValue(id, out var owner) && !links.ContainsKey(id)) return null;
            owner ??= links.GetValueOrDefault(id);
            // Only the compositor reports textures, so one without an owner is still the compositor's.
            return new(owner is null ? MemoryLayers.Compositor : layers.GetValueOrDefault(owner, MemoryLayers.Compositor), owner);
        }

        var found = new Dictionary<long, GpuOwner>();
        foreach (var same in gpu.Allocations.Where(allocation => allocation.ResourceId is not null)
            .GroupBy(allocation => (allocation.Adapter, allocation.GlobalAllocation ?? allocation.Handle)))
        {
            var owners = same.Select(Find).Where(owner => owner is not null).ToArray();
            if ((owners.FirstOrDefault(owner => owner!.ObjectId is not null) ?? owners.FirstOrDefault()) is not { } owner) continue;
            foreach (var allocation in same) found[allocation.Id] = owner;
        }

        return found;
    }

    private SnapshotMemoryItem Item(GpuRow row, string id, Dictionary<string, MemoryObjectAtlas> atlases)
    {
        var allocation = row.Allocation;
        var owner = Object(row.Owner?.ObjectId);
        var how = new List<SnapshotMemoryLine>
        {
            new(allocation switch
            {
                { ResourceId: not null, OtherDevice: true } => "Windows charges for shared memory once for each Direct3D device that uses it, so this counts again",
                { ResourceId: not null } => "Direct3D reported this resource for the allocation",
                { HasResource: true } => "The driver allocated it for a resource that Direct3D doesn't name. Drivers put many small textures and buffers into one allocation",
                _ => "The driver allocated it for its own use, such as commands, shaders and copies of textures for the CPU"
            })
        };
        if (allocation.CpuResidentBytes > 0) how.Add(new("Also in the private working set, at the address below", allocation.CpuResidentBytes));
        how.Add(new("Allocation", null, $"{allocation.Handle}, adapter {allocation.Adapter}"));
        if (allocation.ResourceHandle is { } handle) how.Add(new(allocation.ResourceKind ?? "Resource", null, handle));
        var sections = new List<SnapshotMemorySection> { new("How we know", how) };
        var name = Name(allocation);
        if (row.Owner?.ObjectId is { } ownerId)
        {
            // The owners that the compositor names itself are its atlases.
            name += $" of {MemoryObjectKinds.Label(owner?.Kind ?? "atlas")} {ownerId}";
            if (atlases.TryGetValue(ownerId, out var atlas)) sections.Add(Describe(atlas));
            else if (owner is { Kind: "atlas" }) sections.Add(new("Atlas", [new("How much of it is in use was not reported")]));
        }

        if (allocation is { ResourceId: not null, OtherDevice: true }) name += " (opened by another device)";
        return new()
        {
            Id = id, Kind = MemoryBreakdownRow.RangeKind, Name = name, Bytes = row.Bytes, Count = 1, ObjectId = owner?.Id, Sections = sections,
            Address = allocation.Address is { } address ? MemoryObjectMapper.Hex(address) : null, Length = allocation.Address is null ? null : row.Bytes
        };
    }

    // Pixels, not bytes: a driver can add memory of its own to a texture.
    private static SnapshotMemorySection Describe(MemoryObjectAtlas atlas)
    {
        var area = atlas.Width * atlas.Height;
        SnapshotMemoryLine Line(string text, long pixels) => new(text, null, string.Create(CultureInfo.InvariantCulture,
            $"{pixels:N0} pixels, {100.0 * pixels / Math.Max(1, area):N1}% of the atlas"));
        return new($"Atlas {atlas.Id}: {atlas.Width} x {atlas.Height}, {Number(atlas.Surfaces)} surfaces", [Line("In use", atlas.UsedPixels),
            Line("Padding and reserved space", atlas.PaddingPixels), Line("Released, but the compositor can still read it", atlas.PendingPixels),
            Line("Free", atlas.FreePixels)]);
    }

    private static string Name(GpuAllocation allocation)
    {
        if (allocation.ResourceId is null)
            return allocation.HasResource ? "Driver pool" : (allocation.Flags & 1) == 1 ? "Driver memory for the CPU" : "Driver memory";
        if (allocation.ResourceKind == "Buffer") return "Buffer";
        if (allocation.Descriptor is null) return "Texture";
        using var descriptor = JsonDocument.Parse(allocation.Descriptor);
        long? Value(string name) => descriptor.RootElement.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.Number &&
            value.TryGetInt64(out var number) ? number : null;
        var text = "Texture";
        if (Value("Width") is { } width) text += string.Create(CultureInfo.InvariantCulture, $" {width}");
        if (Value("Height") is { } height) text += string.Create(CultureInfo.InvariantCulture, $" x {height}");
        return Value("Format") is { } format ? $"{text}, {FormatName(format)}" : text;
    }

    // The formats that XAML, the compositor and most apps use.
    private static string FormatName(long format) => format switch
    {
        2 => "R32G32B32A32_FLOAT", 10 => "R16G16B16A16_FLOAT", 11 => "R16G16B16A16_UNORM", 24 => "R10G10B10A2_UNORM", 27 => "R8G8B8A8_TYPELESS",
        28 => "R8G8B8A8_UNORM", 29 => "R8G8B8A8_UNORM_SRGB", 40 => "D32_FLOAT", 45 => "D24_UNORM_S8_UINT", 49 => "R8G8_UNORM",
        53 => "R16_TYPELESS", 54 => "R16_FLOAT", 55 => "D16_UNORM", 56 => "R16_UNORM", 57 => "R16_UINT", 61 => "R8_UNORM",
        65 => "A8_UNORM", 87 => "B8G8R8A8_UNORM", 88 => "B8G8R8X8_UNORM", 90 => "B8G8R8A8_TYPELESS", 91 => "B8G8R8A8_UNORM_SRGB", 103 => "NV12", 104 => "P010",
        _ => string.Create(CultureInfo.InvariantCulture, $"DXGI format {format}")
    };

    private string[] FindGpuNotes(GpuMemory gpu)
    {
        var notes = new List<string>();
        if (gpu.StillArriving) notes.Add("Events up to the time of this snapshot are still arriving, so the figures can change. Open the snapshot again in a moment.");
        if (GpuRowBytes > GpuUsageBytes)
            notes.Add($"The allocations add up to {Size(GpuRowBytes - GpuUsageBytes)} more than Windows charged for: memory was being allocated or freed during the snapshot.");
        if (gpu.Allocations.Count(allocation => allocation.Bytes is null) is > 0 and var sizeless)
            notes.Add($"The size of {Number(sizeless)} allocations was not recorded. They are in Unknown.");
        if (gpu.LostEvents > 0) notes.Add($"{Number(gpu.LostEvents)} events of the recording were lost, so allocations can be missing or wrong.");
        if (gpu.Trimmed) notes.Add("The oldest events of the session were removed to stay below the size limit. Textures created back then can have no size or format here.");
        if (GpuCpuResidentBytes > 0)
            notes.Add($"{Size(GpuCpuResidentBytes)} of this is also in the private working set: the driver's memory has addresses in the app. Don't add the two totals.");
        notes.Add("This is what Windows charges the app for: the memory that its Direct3D devices keep resident. Task Manager shows committed memory, which is higher.");
        return [.. notes];
    }
}
