// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Globalization;
using ModelContextProtocol.Server;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Mcp.Sessions;

namespace WinUIProfiler.Mcp.Tools;

/// <summary>
/// The links from UI elements to the GPU resources they showed: the rows of the session file's ElementSurfaces,
/// ElementTextures and TextureElements views, as any SQLite reader gets them.
/// </summary>
[McpServerToolType]
internal static class GpuTools
{
    internal const string NoBindings = "No event in the session mentions a Composition visual, so no element can be linked " +
        "to a surface or a texture. The XAML-Profiler provider's VisualSurfaceChanged, DCompSurfaceInit and " +
        "DCompSurfaceTextureObserved events give the links; the texture updates only at its verbose level.";

    // The default first.
    internal static readonly string[] Views =
        [nameof(GpuView.ElementTextures), nameof(GpuView.ElementSurfaces), nameof(GpuView.TextureElements)];

    private const int MaxLimit = 500;

    [McpServerTool(Name = "gpu", ReadOnly = true, Idempotent = true, OpenWorld = false), Description(
        "Links UI elements to the GPU resources they showed, from the session file's SQL views of the same names: the " +
        "result lists the SQL it ran, which gives the same rows in any SQLite reader. Views: \"ElementTextures\" (the " +
        "default): element -> peer -> composition node -> visual -> DCompSurface -> texture -> allocation, one row per " +
        "binding of a visual's brush or mask to a surface, update of the surface's texture (DuringBinding, or the last " +
        "BeforeBinding) and allocation of the texture at the update. \"ElementSurfaces\": the bindings alone: when each " +
        "started and ended and why, the element (never inferred: ElementState says whether the event reported one), its " +
        "peer and composition node, the visual, its role, and the surface's DCompSurfaceInit. \"TextureElements\": one row " +
        "per texture, with the distinct elements that showed it (a shared texture, such as an atlas, has several) and " +
        "its allocations' bytes, each allocation counted once, at its largest size. A texture's AllocationBytes is shared " +
        "by all its elements: never add it up per element. Addresses (ElementId, PeerHandle, CompNodeId, VisualId, " +
        "SurfaceId, TextureHandle) are 0x and 16 lowercase hex digits; times are in ms (see the session's timeBase).")]
    public static Task<object> Gpu(
        [Description("\"ElementTextures\" (the default), \"ElementSurfaces\" or \"TextureElements\".")] string? view = null,
        [Description(SessionCatalog.SessionPathDescription)] string? sessionPath = null,
        [Description("Only the rows of this element, by its address (ElementId), in hex with 0x as the tools show it, or " +
            "as a decimal number. TextureElements keeps the textures it is one of the elements of.")]
        string? element = null,
        [Description("Only the rows of this element, by the objectId the objects tool gives (ElementObjectId). " +
            "TextureElements keeps the textures it is one of the elements of. With element, the same element must " +
            "match both.")]
        long? objectId = null,
        [Description("ElementSurfaces and ElementTextures: only the rows of this DCompSurface, by its address (SurfaceId).")]
        string? surface = null,
        [Description("ElementTextures and TextureElements: only the rows of this texture, by its address (TextureHandle).")]
        string? texture = null,
        [Description("ElementTextures and TextureElements: only the rows of this texture, by its recorded lifetime " +
            "(TextureGraphicsObjectId).")]
        long? textureObjectId = null,
        [Description("How many rows to skip, for the next page.")] int offset = 0,
        [Description("The most rows to return, from 1 to 500. Omit it for 50.")] int? limit = null,
        CancellationToken cancellationToken = default)
    {
        var chosen = ToolArguments.View(view, Views, "gpu");
        var surfaceText = ToolArguments.Text(surface);
        var textureText = ToolArguments.Text(texture);
        ToolArguments.OnlyFor(surfaceText is not null, nameof(surface), "gpu", chosen,
            nameof(GpuView.ElementSurfaces), nameof(GpuView.ElementTextures));
        ToolArguments.OnlyFor(textureText is not null, nameof(texture), "gpu", chosen,
            nameof(GpuView.ElementTextures), nameof(GpuView.TextureElements));
        ToolArguments.OnlyFor(textureObjectId is not null, nameof(textureObjectId), "gpu", chosen,
            nameof(GpuView.ElementTextures), nameof(GpuView.TextureElements));
        ToolArguments.NotNegative(offset, nameof(offset));
        var count = ToolArguments.Range(limit ?? 50, 1, MaxLimit, nameof(limit));
        var filter = new GpuFilter(
            ToolArguments.Text(element) is { } elementText ? ToolArguments.Address(elementText) : null, objectId,
            surfaceText is null ? null : ToolArguments.Address(surfaceText),
            textureText is null ? null : ToolArguments.Address(textureText), textureObjectId);
        var gpuView = Enum.Parse<GpuView>(chosen);
        return SessionCatalog.RunAsync(sessionPath, path => Read(path, gpuView, filter, offset, count, cancellationToken),
            cancellationToken);
    }

    private static ToolAnswer Read(string path, GpuView view, GpuFilter filter, int offset, int count,
        CancellationToken cancellationToken)
    {
        var result = SessionFile.ReadGpu(path, view, filter, offset, count, cancellationToken);
        var rows = result.Rows.Select(values =>
        {
            var row = new Dictionary<string, object?>(result.Columns.Count, StringComparer.Ordinal);
            for (var column = 0; column < result.Columns.Count; column++)
            {
                var name = result.Columns[column];
                row[name] = values[column] is double value && name.EndsWith("Ms", StringComparison.Ordinal)
                    ? EventJson.Ms(value) : values[column];
            }

            return row;
        }).ToList();
        var filters = Filters(filter);
        var computed = $"Read the {EventJson.Count(result.Total, "row", "rows")} of the {view} view" +
            (filters.Count == 0 ? "" : $" {string.Join(" and ", filters)}") + $", in the view's order; " +
            $"{EventJson.Page(offset, rows.Count)}.";
        return new(new
        {
            session = SessionCatalog.Header(path, result.Session),
            view = view.ToString(),
            element = filter.ElementAddress is { } element ? Hex(element) : null,
            objectId = filter.ElementObjectId,
            surface = filter.SurfaceAddress is { } surface ? Hex(surface) : null,
            texture = filter.TextureAddress is { } texture ? Hex(texture) : null,
            textureObjectId = filter.TextureGraphicsObjectId,
            total = result.Total,
            offset,
            returned = rows.Count,
            nextOffset = ToolArguments.NextOffset(offset, rows.Count, result.Total),
            columns = result.Columns,
            rows,
            notes = Notes(result, rows, filters.Count > 0),
        }, computed);
    }

    // The form the views write addresses in, so a filter reads as the column it matched.
    private static string Hex(long address) => string.Create(CultureInfo.InvariantCulture, $"0x{address:x16}");

    private static List<string> Filters(GpuFilter filter)
    {
        var filters = new List<string>();
        if (filter.ElementAddress is not null || filter.ElementObjectId is not null)
        {
            // The element filters name one element.
            var address = filter.ElementAddress is { } element ? $" {Hex(element)}" : "";
            var objectId = filter.ElementObjectId is { } id
                ? string.Create(CultureInfo.InvariantCulture, $" with objectId {id}") : "";
            filters.Add($"of the element{address}{objectId}");
        }

        if (filter.SurfaceAddress is { } surface)
        {
            filters.Add($"of the surface {Hex(surface)}");
        }

        if (filter.TextureAddress is { } texture)
        {
            filters.Add($"of the texture {Hex(texture)}");
        }

        if (filter.TextureGraphicsObjectId is { } resource)
        {
            filters.Add(string.Create(CultureInfo.InvariantCulture, $"of the texture lifetime {resource}"));
        }

        return filters;
    }

    private static List<string> Notes(GpuRows result, List<Dictionary<string, object?>> rows, bool filtered)
    {
        var notes = new List<string>(SessionCatalog.Notes(result.Session));
        if (result.TemporaryViews)
        {
            notes.Add("The file was written before the GPU views were added, so this read created them as TEMP views: " +
                "the SQL listed runs only on a connection that creates them first (the README's GPU links section " +
                "gives their SQL), not on the file alone.");
        }

        if (result.View != GpuView.ElementSurfaces)
        {
            notes.Add("AllocationBytes is the size of the texture's adapter allocation at the update, which every element " +
                "linked to the texture shares (such as an atlas): never add it up per element. TextureElements adds each " +
                "allocation once, at its largest size, and caps the total at 2^63-1.");
        }

        if (result.Total == 0 && !filtered)
        {
            notes.Add(result.View == GpuView.ElementSurfaces
                ? "No VisualSurfaceChanged event bound a visual's brush or mask to a surface. The XAML-Profiler provider " +
                    "writes it."
                : "No DCompSurfaceTextureObserved update linked a texture to a bound surface. WinUI writes these updates " +
                    "only when the XAML-Profiler provider is enabled at its verbose level.");
        }

        if (rows.Any(row => row.GetValueOrDefault("ElementState") is "NotRecorded"))
        {
            notes.Add("ElementState NotRecorded: the WinUI build that wrote the session doesn't give UIElementId in " +
                "VisualSurfaceChanged, so the element isn't known. It's never inferred; Unattributed means the event " +
                "gave none.");
        }

        if (rows.Any(row => row.GetValueOrDefault("ObservationTiming") is "BeforeBinding"))
        {
            notes.Add("ObservationTiming BeforeBinding is the surface's last texture update before the binding: the " +
                "content the surface already held when it was bound.");
        }

        if (rows.Any(row => row.GetValueOrDefault("SurfaceInitAfterBinding") is 1L))
        {
            notes.Add("SurfaceInitAfterBinding 1: the visual was bound to the surface before the surface's first " +
                "DCompSurfaceInit, so the init's size and format came after the binding started.");
        }

        if (rows.Any(row => row.TryGetValue("SurfaceInitAfterBinding", out var lateInit) && lateInit is null))
        {
            notes.Add("SurfaceInitAfterBinding null: the recording doesn't have the process's whole history (it connected " +
                "to a running process, is a trace without the process's start, was trimmed or lost events), so the " +
                "surface's first DCompSurfaceInit, after the binding started, may be the surface's late initialization or " +
                "a new surface reusing its pointer. The binding isn't linked to that init or the textures drawn after it, " +
                "and the init ends the binding (SurfaceReused) unless it had already ended.");
        }

        if (rows.Any(row => row.GetValueOrDefault("TextureResolution") is string resolution && resolution != "ObservedLifetime"))
        {
            notes.Add("TextureResolution AddressOnly or AmbiguousLifetime: no single recorded Direct3D11 lifetime held " +
                "the texture's address at the update, so the texture has no TextureGraphicsObjectId or allocations.");
        }

        return notes;
    }
}
