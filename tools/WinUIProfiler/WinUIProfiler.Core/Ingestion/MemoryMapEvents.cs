// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Buffers.Binary;
using System.Globalization;
using System.Runtime.InteropServices;

namespace WinUIProfiler.Engine.Ingestion;

// The events with which XAML and the compositor describe their objects and the memory blocks these use. The special builds with
// allocation tags write them on request. Kinds, roles and events this version doesn't know are kept as numbers or ignored.
internal abstract record MemoryMapEvent(long Time);

internal sealed record MemoryMapAnnounce(long Time, uint Version, ulong RundownId, uint Layer, string Producer, uint Targets, uint Status)
    : MemoryMapEvent(Time);
internal sealed record MemoryMapStart(long Time, ulong RundownId, ulong TargetId, uint ThreadId = 0) : MemoryMapEvent(Time);
internal sealed record MemoryMapObject(long Time, ulong RundownId, ulong TargetId, ulong ObjectId, uint Kind, string TypeName, string Name,
    bool Shared, ulong PeerId) : MemoryMapEvent(Time);
internal sealed record MemoryMapBlock(long Time, ulong RundownId, ulong TargetId, ulong ObjectId, ulong Address, ulong Size, uint Role)
    : MemoryMapEvent(Time);
internal sealed record MemoryMapLink(long Time, ulong RundownId, ulong TargetId, ulong FromId, ulong ToId, uint Kind, bool Owns)
    : MemoryMapEvent(Time);
internal sealed record MemoryMapTexture(long Time, ulong RundownId, ulong TargetId, ulong TextureId, uint Width, uint Height, uint Format,
    uint MipLevels, uint ArraySize, uint SampleCount, ulong OwnerId) : MemoryMapEvent(Time);
// How much of an atlas is in use, in pixels. Compositors from before it was added don't send it.
internal sealed record MemoryMapAtlas(long Time, ulong RundownId, ulong TargetId, ulong AtlasId, uint Width, uint Height, uint Surfaces,
    uint UsedPixels, uint PaddingPixels, uint PendingPixels) : MemoryMapEvent(Time);
internal sealed record MemoryMapEnd(long Time, ulong RundownId, ulong TargetId, uint Objects, uint Blocks, uint Links, uint Textures,
    uint Status, int HResult) : MemoryMapEvent(Time);

// Textures created or destroyed while the rundown runs. A create has two events: the second one has the texture's ID.
internal sealed record MemoryMapTextureCreateStart(long Time, ulong CallId, ulong DeviceId, uint Width, uint Height, uint Format, uint MipLevels,
    uint ArraySize, uint SampleCount, ulong OwnerId) : MemoryMapEvent(Time);
internal sealed record MemoryMapTextureCreateStop(long Time, ulong CallId, ulong TextureId, int HResult) : MemoryMapEvent(Time);
internal sealed record MemoryMapTextureDestroy(long Time, ulong TextureId) : MemoryMapEvent(Time);

internal static class MemoryMap
{
    internal static readonly Guid XamlProvider = new("b3f4d2db-9f31-4f20-a04a-b9b16d5961a1");
    internal static readonly Guid CompositorProvider = new("5c5f040c-61b0-45fd-a8e0-25ec78f9b760");
    internal const ulong Keyword = 1;
    internal const uint Version = 1;
    internal const uint ElementKind = 1;     // the users of memory: XAML elements
    internal const uint AtlasKind = 102;
    internal const uint TextureKind = 103;
    internal const uint SameMemoryLink = 7;  // both objects are the same memory; only the second one counts
    internal const uint ControlsLayer = 3;
    internal const string EventPrefix = "MemoryMap";

    // The DLLs that answer a request. Controls has allocation tags too, but XAML describes its elements.
    internal static readonly string[] Producers = ["Microsoft.ui.xaml.dll", "dcompi.dll", "dwmcorei.dll"];

    // The number of each of them in the high half of its rundown and call numbers.
    internal static uint NumberOf(string producer) => producer.ToUpperInvariant() switch
    {
        "MICROSOFT.UI.XAML.DLL" => 2,
        "DCOMPI.DLL" => 4,
        "DWMCOREI.DLL" => 0x104,
        _ => 0
    };

    // The fields of each event in order. L is a UInt64, I a UInt32, R an Int32 and S a UTF-16 string that ends with a zero.
    private static readonly Dictionary<string, (char Type, string Name)[]> Fields = new[]
    {
        "MemoryMapAnnounce I:Version L:RundownId I:Layer S:Producer I:Targets I:Status",
        "MemoryMapStart I:Version L:RundownId I:Layer L:TargetId I:ThreadId",
        "MemoryMapObject L:RundownId L:TargetId L:ObjectId I:Kind S:TypeName S:Name I:Shared L:PeerId",
        "MemoryMapBlock L:RundownId L:TargetId L:ObjectId L:Address L:Size I:Role",
        "MemoryMapLink L:RundownId L:TargetId L:FromId L:ToId I:Kind I:Owns",
        "MemoryMapTexture L:RundownId L:TargetId L:TextureId I:Width I:Height I:Format I:MipLevels I:ArraySize I:SampleCount L:OwnerId",
        "MemoryMapAtlas L:RundownId L:TargetId L:AtlasId I:Width I:Height I:Surfaces I:UsedPixels I:PaddingPixels I:PendingPixels",
        "MemoryMapEnd L:RundownId L:TargetId I:Objects I:Blocks I:Links I:Textures I:Status R:HResult",
        "MemoryMapTextureCreateStart L:CallId L:DeviceId I:Width I:Height I:Format I:MipLevels I:ArraySize I:SampleCount L:OwnerId",
        "MemoryMapTextureCreateStop L:CallId L:TextureId R:HResult",
        "MemoryMapTextureDestroy L:TextureId"
    }.Select(line => line.Split(' ')).ToDictionary(line => line[0], line => line.Skip(1).Select(field => (field[0], field[2..])).ToArray());

    internal static bool IsKnown(string name) => Fields.ContainsKey(name);

    // Reads an event from its bytes. The process that wrote them is not trusted, so nothing is read past their end. More fields can follow.
    internal static MemoryMapEvent? Decode(string name, long time, ReadOnlySpan<byte> data)
    {
        if (!Fields.TryGetValue(name, out var fields)) return null;
        var values = new Dictionary<string, object>();
        foreach (var (type, field) in fields)
        {
            var size = type == 'L' ? 8 : 4;
            if (type == 'S')
            {
                var text = MemoryMarshal.Cast<byte, char>(data);
                var length = text.IndexOf('\0');
                if (length < 0) break;
                values.Add(field, new string(text[..length]));
                size = 2 * (length + 1);
            }
            else if (data.Length < size) break;
            else if (type == 'L') values.Add(field, BinaryPrimitives.ReadUInt64LittleEndian(data));
            else if (type == 'I') values.Add(field, BinaryPrimitives.ReadUInt32LittleEndian(data));
            else values.Add(field, BinaryPrimitives.ReadInt32LittleEndian(data));
            data = data[size..];
        }

        // Only an announcement can differ, because a newer version of it must still be recognized.
        return values.Count == fields.Length || name == "MemoryMapAnnounce" ? Parse(name, time, values.GetValueOrDefault) : null;
    }

    // Null for an event that is unknown or lacks a field.
    internal static MemoryMapEvent? Parse(string name, long time, Func<string, object?> field)
    {
        try
        {
            ulong Long(string key) => Convert.ToUInt64(field(key) ?? throw new KeyNotFoundException(key), CultureInfo.InvariantCulture);
            uint Int(string key) => checked((uint)Long(key));
            int Result(string key) => Convert.ToInt32(field(key) ?? throw new KeyNotFoundException(key), CultureInfo.InvariantCulture);
            string Text(string key) => Convert.ToString(field(key) ?? throw new KeyNotFoundException(key), CultureInfo.InvariantCulture)!;
            switch (name)
            {
                case "MemoryMapAnnounce":
                    var version = Int("Version");
                    if (Text("Producer").Length == 0) return null; // nobody could tell who answered
                    return version > Version ? new MemoryMapAnnounce(time, version, 0, 0, Text("Producer"), 0, 0) : new MemoryMapAnnounce(time, version,
                        Long("RundownId"), Int("Layer"), Text("Producer"), Int("Targets"), Int("Status"));
                case "MemoryMapStart":
                    return new MemoryMapStart(time, Long("RundownId"), Long("TargetId"), Int("ThreadId"));
                case "MemoryMapObject":
                    return new MemoryMapObject(time, Long("RundownId"), Long("TargetId"), Long("ObjectId"), Int("Kind"), Text("TypeName"), Text("Name"),
                        Int("Shared") != 0, Long("PeerId"));
                case "MemoryMapBlock":
                    return new MemoryMapBlock(time, Long("RundownId"), Long("TargetId"), Long("ObjectId"), Long("Address"), Long("Size"), Int("Role"));
                case "MemoryMapLink":
                    return new MemoryMapLink(time, Long("RundownId"), Long("TargetId"), Long("FromId"), Long("ToId"), Int("Kind"), Int("Owns") != 0);
                case "MemoryMapTexture":
                    return new MemoryMapTexture(time, Long("RundownId"), Long("TargetId"), Long("TextureId"), Int("Width"), Int("Height"), Int("Format"),
                        Int("MipLevels"), Int("ArraySize"), Int("SampleCount"), Long("OwnerId"));
                case "MemoryMapAtlas":
                    return new MemoryMapAtlas(time, Long("RundownId"), Long("TargetId"), Long("AtlasId"), Int("Width"), Int("Height"), Int("Surfaces"),
                        Int("UsedPixels"), Int("PaddingPixels"), Int("PendingPixels"));
                case "MemoryMapEnd":
                    return new MemoryMapEnd(time, Long("RundownId"), Long("TargetId"), Int("Objects"), Int("Blocks"), Int("Links"), Int("Textures"),
                        Int("Status"), Result("HResult"));
                case "MemoryMapTextureCreateStart":
                    return new MemoryMapTextureCreateStart(time, Long("CallId"), Long("DeviceId"), Int("Width"), Int("Height"), Int("Format"), Int("MipLevels"),
                        Int("ArraySize"), Int("SampleCount"), Long("OwnerId"));
                case "MemoryMapTextureCreateStop":
                    return new MemoryMapTextureCreateStop(time, Long("CallId"), Long("TextureId"), Result("HResult"));
                case "MemoryMapTextureDestroy":
                    return new MemoryMapTextureDestroy(time, Long("TextureId"));
                default:
                    return null;
            }
        }
        catch (Exception error) when (error is KeyNotFoundException or InvalidCastException or FormatException or OverflowException)
        {
            return null;
        }
    }

    internal static string KindName(uint kind) => kind switch
    {
        1 => "element",
        2 => "brush",
        3 => "imageSource",
        4 => "imageCache",
        5 => "encodedImage",
        6 => "decodedImage",
        7 => "textLayout",
        8 => "collection",
        9 => "resource",
        10 => "xamlSurface",
        100 => "visual",
        101 => "surface",
        102 => "atlas",
        103 => "texture",
        104 => "device",
        105 => "compositorResource",
        0 => "unknown",
        _ => "kind" + kind.ToString(CultureInfo.InvariantCulture)
    };

    internal static string LinkName(uint kind) => kind switch
    {
        1 => "uses",
        2 => "displays",
        3 => "surface",
        4 => "atlas",
        5 => "texture",
        6 => "device",
        SameMemoryLink => "sameMemory",
        _ => "link" + kind.ToString(CultureInfo.InvariantCulture)
    };
}