// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Mcp.Tools;
using static WinUIProfiler.Tests.Mcp.SessionFixtures;
using static WinUIProfiler.Tests.Mcp.ToolResults;

namespace WinUIProfiler.Tests.Mcp;

/// <summary>The gpu tool: the views linking elements to the surfaces, textures and allocations they showed.</summary>
internal static class GpuToolTests
{
    private const string MaxHandle = "0xffffffffffffffff";

    /// <summary>
    /// One texture with an adapter and a device allocation (Seq 1-3), shown through surfaces 0x5000 (Seq 4-5) and 0x5010
    /// (Seq 7-8). Element 0x7000's brush is on 0x5000 (Seq 6); element 0x7010's brush is on 0x5010 (Seq 9) and its mask
    /// on 0x5000 (Seq 10).
    /// </summary>
    internal static IReadOnlyList<FixtureEvent> Events { get; } =
    [
        Texture(1.0, 12, ulong.MaxValue),
        Allocation(2.0, 33, 0x3000),
        Allocation(3.0, 36, 0x4000),
        Surface(4.0, 0x5000),
        Update(5.0, 0x5000, ulong.MaxValue),
        Binding(6.0, 0x6000, 0x7000, 0x5000),
        Surface(7.0, 0x5010),
        Update(8.0, 0x5010, ulong.MaxValue),
        Binding(9.0, 0x6010, 0x7010, 0x5010),
        Binding(10.0, 0x6010, 0x7010, 0x5000, role: 1),
    ];

    public static IEnumerable<McpTestCase> Tests =>
    [
        new("gpu.views", Views),
        new("gpu.filters", Filters),
        new("gpu.arguments", Arguments),
        new("gpu.empty", Empty),
        new("gpu.uncertain", Uncertain),
    ];

    private static void Views(McpTestContext context)
    {
        var path = Write(Path.Combine(context.TempDirectory, "gpu.sqlite"), Events);
        var textures = Run(() => GpuTools.Gpu(sessionPath: path));
        Expect.Equal("ElementTextures", textures.Text("view"), "The default view");
        Expect.Equal(3L, textures.Long("total"), "Element textures");
        var rows = textures.Items("rows");
        Expect.Equal("6,10,9", Join(rows, "BindingSeq"), "The element textures' bindings, by update");
        Expect.True(rows.All(row => row.Text("ObservationTiming") == "BeforeBinding"), "Each surface was updated before its bindings.");
        Expect.True(rows.All(row => row.Text("TextureHandle") == MaxHandle), "Texture handles keep all 64 bits.");
        Expect.True(rows.All(row => row.Long("AllocationBytes") == 4096), "Each element texture shows the texture's allocation.");
        HasNote(textures, "AllocationBytes is");

        var surfaces = Run(() => GpuTools.Gpu(view: "element surfaces", sessionPath: path));
        Expect.Equal("ElementSurfaces", surfaces.Text("view"), "A view named in lower case, with a space");
        Expect.Equal(3, surfaces.Items("rows").Count, "Element surfaces");
        Expect.True(surfaces.Items("rows").All(row => row.IsNull("EndSeq")), "Bindings of other roles don't end each other.");

        var shared = Run(() => GpuTools.Gpu(view: "TextureElements", sessionPath: path)).Items("rows");
        Expect.Equal(1, shared.Count, "Textures");
        Expect.Equal(2L, shared[0].Long("ElementCount"), "Elements sharing the texture");
        Expect.Equal(3L, shared[0].Long("BindingCount"), "Bindings showing the texture");
        Expect.Equal(4096L, shared[0].Long("AllocationBytes"), "The texture's allocation size, counted once");
        Expect.Equal(2, shared[0].Items("Elements").Count, "Elements listed with the texture");
    }

    private static void Filters(McpTestContext context)
    {
        var path = Write(Path.Combine(context.TempDirectory, "gpu.sqlite"), Events);
        var element = Run(() => GpuTools.Gpu(sessionPath: path, element: "0x7010"));
        Expect.Equal("0x0000000000007010", element.Text("element"), "The element, as the views write addresses");
        Expect.Equal("10,9", Join(element.Items("rows"), "BindingSeq"), "Element 0x7010's textures");
        var surfaces = Run(() => GpuTools.Gpu(view: "ElementSurfaces", sessionPath: path, element: "0x7010")).Items("rows");
        Expect.Equal("9,10", Join(surfaces, "BindingSeq"), "Element 0x7010's surfaces");
        var objectId = surfaces[0].Long("ElementObjectId");
        Expect.Equal(2L, Run(() => GpuTools.Gpu(sessionPath: path, objectId: objectId)).Long("total"),
            "Element 0x7010's textures, by object");
        var paired = Run(() => GpuTools.Gpu(view: "TextureElements", sessionPath: path, element: "0x7010", objectId: objectId));
        Contains(paired.Text("computed"), "What the paired element filters read", string.Create(CultureInfo.InvariantCulture,
            $"of the TextureElements view of the element 0x0000000000007010 with objectId {objectId},"));
        Expect.Equal("6,10", Join(Run(() => GpuTools.Gpu(sessionPath: path, surface: "0x5000")).Items("rows"), "BindingSeq"),
            "Surface 0x5000's element textures");
        Expect.Equal(3L, Run(() => GpuTools.Gpu(sessionPath: path, texture: MaxHandle)).Long("total"),
            "The texture's element textures, by handle");
        var textureObjectId = element.Items("rows")[0].Long("TextureGraphicsObjectId");
        Expect.Equal(1L, Run(() => GpuTools.Gpu(view: "TextureElements", sessionPath: path, textureObjectId: textureObjectId))
            .Long("total"), "The texture, by lifetime");
        Expect.Equal(1L, Run(() => GpuTools.Gpu(view: "TextureElements", sessionPath: path, element: "0x7010")).Long("total"),
            "Textures element 0x7010 shares");
        var unknown = Run(() => GpuTools.Gpu(view: "TextureElements", sessionPath: path, element: "0x1"));
        Expect.Equal(0L, unknown.Long("total"), "Textures an unknown element shares");
        LacksNote(unknown, "No DCompSurfaceTextureObserved");

        var first = Run(() => GpuTools.Gpu(sessionPath: path, limit: 2));
        Expect.Equal(2L, first.Long("returned"), "The first page's rows");
        Expect.Equal(2L, first.Long("nextOffset"), "The next page's offset");
        var last = Run(() => GpuTools.Gpu(sessionPath: path, offset: 2, limit: 2));
        Expect.Equal(1L, last.Long("returned"), "The last page's rows");
        Expect.True(last.IsNull("nextOffset"), "The last page has no next page.");
    }

    private static void Arguments(McpTestContext context)
    {
        var path = Write(Path.Combine(context.TempDirectory, "gpu.sqlite"), Events);
        Contains(Error(() => GpuTools.Gpu(view: "bogus", sessionPath: path)), "An unknown view",
            "'bogus' isn't a view of gpu", "ElementTextures, ElementSurfaces, TextureElements");
        Contains(Error(() => GpuTools.Gpu(view: "TextureElements", sessionPath: path, surface: "0x5000")),
            "A surface filter on TextureElements", "doesn't read surface");
        Contains(Error(() => GpuTools.Gpu(view: "ElementSurfaces", sessionPath: path, texture: "0x1")),
            "A texture filter on ElementSurfaces", "doesn't read texture;");
        Contains(Error(() => GpuTools.Gpu(view: "ElementSurfaces", sessionPath: path, textureObjectId: 1)),
            "A texture lifetime filter on ElementSurfaces", "doesn't read textureObjectId");
        Contains(Error(() => GpuTools.Gpu(sessionPath: path, offset: -1)), "A negative offset", "offset can't be negative; it was -1.");
        Contains(Error(() => GpuTools.Gpu(sessionPath: path, limit: 0)), "No rows", "limit must be from 1 to 500; it was 0.");
        Contains(Error(() => GpuTools.Gpu(sessionPath: path, limit: 501)), "Too many rows", "limit must be from 1 to 500; it was 501.");
        Contains(Error(() => GpuTools.Gpu(sessionPath: path, element: "zz")), "An element that isn't an address", "'zz' isn't an address");
    }

    private static void Empty(McpTestContext context)
    {
        var main = WriteMain(context);
        var analysis = SessionToolTests.Analysis(Run(() => SessionTools.Sessions(sessionPath: main)), "gpu");
        Expect.True(analysis.Bool("available"), "A session with visuals offers the gpu tool.");
        Expect.Equal("gpu", analysis.Text("tool"), "The gpu analysis's tool");
        Expect.Equal("ElementTextures,ElementSurfaces,TextureElements", string.Join(",", analysis.Strings("views")),
            "The gpu analysis's views");
        var textures = Run(() => GpuTools.Gpu(sessionPath: main));
        Expect.Equal(0L, textures.Long("total"), "Element textures of a session without bindings");
        HasNote(textures, "No DCompSurfaceTextureObserved update linked a texture");
        var surfaces = Run(() => GpuTools.Gpu(view: "ElementSurfaces", sessionPath: main));
        Expect.Equal(0L, surfaces.Long("total"), "Element surfaces of a session without bindings");
        HasNote(surfaces, "No VisualSurfaceChanged event bound");

        var frames = Write(Path.Combine(context.TempDirectory, "frames.sqlite"), [FrameStart(1.0, 1), FrameEnd(4.0, 1)]);
        var none = SessionToolTests.Analysis(Run(() => SessionTools.Sessions(sessionPath: frames)), "gpu");
        Expect.True(!none.Bool("available"), "A session without visuals doesn't offer the gpu tool.");
        Expect.Equal(GpuTools.NoBindings, none.Text("why"), "Why a session without visuals doesn't offer the gpu tool");
    }

    // A surface first initialized after a binding names it: its late initialization in a recording from the process's
    // start, and unknown in one connected to a running process, where the init can be a new surface reusing the pointer.
    private static void Uncertain(McpTestContext context)
    {
        FixtureEvent[] events =
        [
            Binding(1.0, 0x6000, 0x7000, 0x5000),
            Surface(2.0, 0x5000),
            Update(3.0, 0x5000, 0x1000),
            Binding(4.0, 0x6000, 0x7000, 0x5000),
        ];
        var connected = Write(Path.Combine(context.TempDirectory, "connected.sqlite"), events,
            coverage: SessionCoverage.Connection);
        var uncertain = Run(() => GpuTools.Gpu(view: "ElementSurfaces", sessionPath: connected));
        var rows = uncertain.Items("rows");
        Expect.Equal(2, rows.Count, "Bindings of a recording connected to a running process");
        Expect.True(rows[0].IsNull("SurfaceInitAfterBinding"), "Whether a surface initialized after its binding was late is unknown.");
        HasNote(uncertain, "SurfaceInitAfterBinding null");
        LacksNote(uncertain, "SurfaceInitAfterBinding 1");

        var started = Write(Path.Combine(context.TempDirectory, "started.sqlite"), events);
        var late = Run(() => GpuTools.Gpu(view: "ElementSurfaces", sessionPath: started));
        Expect.Equal(1L, late.Items("rows")[0].Long("SurfaceInitAfterBinding"), "A surface initialized after its binding");
        HasNote(late, "SurfaceInitAfterBinding 1");
        LacksNote(late, "SurfaceInitAfterBinding null");
    }

    private static string Join(IReadOnlyList<JsonElement> rows, string name) =>
        string.Join(",", rows.Select(row => row.Long(name).ToString(CultureInfo.InvariantCulture)));

    private static FixtureEvent Xaml(double ms, string name, params EventField[] fields) =>
        Tl(ms, UiThread, XamlProvider.XamlProfiler, name, fields);

    private static FixtureEvent Surface(double ms, ulong surface) =>
        Xaml(ms, "DCompSurfaceInit", F("SurfaceId", surface), F("NativeSurfaceId", surface + 0x100));

    private static FixtureEvent Update(double ms, ulong surface, ulong texture) =>
        Xaml(ms, "DCompSurfaceTextureObserved", F("SurfaceId", surface), F("ResourceId", texture), F("Width", 64u),
            F("Height", 64u), F("MipLevels", 1u), F("ArraySize", 1u), F("Format", 65u), F("SampleCount", 1u),
            F("OffsetX", 0), F("OffsetY", 0));

    private static FixtureEvent Binding(double ms, ulong visual, ulong element, ulong surface, uint role = 0) =>
        Xaml(ms, "VisualSurfaceChanged", F("VisualId", visual), F("SurfaceId", surface), F("Role", role),
            F("UIElementId", element));

    // Direct3D 11 event 12 starts a texture's lifetime.
    private static FixtureEvent Texture(double ms, int id, ulong resource) =>
        new(ms, KernelThread, XamlProvider.Direct3D11, false, "Texture2D", 0,
            [F("pID3D11Resource", resource), F("pID3D11Device", 0x2000UL), F("hKMResource", 0x2500UL)], EventId: id);

    // DxgKrnl event 33 starts an adapter allocation and 36 a device allocation.
    private static FixtureEvent Allocation(double ms, int id, ulong allocation) =>
        new(ms, KernelThread, XamlProvider.DxgKrnl, false, "Allocation", 0,
            [F("hVidMmGlobalAlloc", 0x3000UL), F("hVidMmAlloc", allocation), F("pDxgAdapter", 0x3500UL),
                F("hDevice", 0x4500UL), F("hThunkResource", 0x2500UL), F("allocSize", 4096UL)], EventId: id);
}
