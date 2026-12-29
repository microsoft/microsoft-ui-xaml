// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json.Serialization;

namespace WinUIProfiler.Contracts;

// Which elements and resources use the tagged memory of a ledger. The parts of Totals sum to the ledger's total, and each block
// is in one part and in one item. Sizes of textures and sizes that several elements use are never added per element.
public sealed record MemoryObjectMap(
    [property: JsonRequired] int Version,
    [property: JsonRequired] string Status,                              // complete, or partial when an answer is missing or has gaps
    [property: JsonRequired] IReadOnlyList<MemoryObjectProducer> Producers,
    [property: JsonRequired] MemoryObjectTotals Totals,
    [property: JsonRequired] IReadOnlyList<MemoryObjectItem> Items,      // the largest of each part, largest first
    [property: JsonRequired] IReadOnlyList<MemoryObjectMismatch> Mismatches,
    [property: JsonRequired] long MismatchCount,                         // including those not listed
    [property: JsonRequired] IReadOnlyList<MemoryObjectTexture> Textures, // for information; their memory is not in the totals
    [property: JsonRequired] long TextureCount,
    long DroppedLinks, // not used: an object they name was gone or replaced, or two DLLs describe it differently. 0 in the oldest snapshots, which don't have it
    [property: JsonRequired] IReadOnlyList<string> Notes,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] IReadOnlyList<MemoryObjectAtlas>? Atlases = null) // null when the compositor didn't report them
{
    public const int CurrentVersion = 1;
    public const string Complete = "complete";
    public const string Partial = "partial";

    // Uses of memory: the parts of the totals that have items.
    public const string Element = "element"; // one element uses it, and it goes away with that element
    public const string OneUser = "oneUser"; // a resource that several elements could use, but only one does
    public const string Shared = "shared";   // a resource that several elements use
    public const string NoUser = "noUser";   // an object that no element was found to use
}

// ResidentBytes of all parts and OtherResidentBytes sum to TotalBytes.
public sealed record MemoryObjectTotals(
    [property: JsonRequired] long TotalBytes,
    [property: JsonRequired] MemoryObjectPart Elements,
    [property: JsonRequired] MemoryObjectPart Shared,
    [property: JsonRequired] MemoryObjectPart NoUser,
    [property: JsonRequired] MemoryObjectPart NoObject,  // tagged, but no object says it uses it
    [property: JsonRequired] MemoryObjectPart Changed,   // freed or replaced before the objects were read, or not certain
    [property: JsonRequired] long OtherResidentBytes,    // everything without a usable tag
    [property: JsonRequired] long SameMemoryBytes,       // the size of second mappings of memory that is already counted
    MemoryObjectPart? OneUser = null)                    // null in older snapshots, where Shared has these too
{
    // What one element uses alone: its own memory and resources that nothing else uses now.
    [JsonIgnore]
    public long OneElementResidentBytes => Elements.ResidentBytes + (OneUser?.ResidentBytes ?? 0);
}

// Bytes is the size asked for. ResidentBytes is the private working set, which is what sums with other memory.
public sealed record MemoryObjectPart(
    [property: JsonRequired] long ResidentBytes,
    [property: JsonRequired] long Bytes,
    [property: JsonRequired] long Blocks,
    [property: JsonRequired] long Objects,
    [property: JsonRequired] long OmittedObjects = 0,    // too small to be listed
    [property: JsonRequired] long OmittedResidentBytes = 0);

// Ids are hexadecimal addresses in the process.
public sealed record MemoryObjectItem(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string Use,
    [property: JsonRequired] string Layer,
    [property: JsonRequired] string Kind,
    [property: JsonRequired] string? TypeName,
    [property: JsonRequired] string? Name,
    [property: JsonRequired] long ResidentBytes,
    [property: JsonRequired] long Bytes,
    [property: JsonRequired] long Blocks,
    [property: JsonRequired] long UserCount,
    [property: JsonRequired] IReadOnlyList<MemoryObjectUser> Users); // the first of the elements that use a shared object

public sealed record MemoryObjectUser(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string? TypeName,
    [property: JsonRequired] string? Name,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] ulong? TreeNode = null); // the element's ID in the tree snapshot

// The names of kinds of objects that people see. MemoryObjectItem.Kind has the short ones.
public static class MemoryObjectKinds
{
    public static string Label(string kind) => kind switch
    {
        "element" => "Element",
        "brush" => "Brush",
        "imageSource" => "Image source",
        "imageCache" => "Image cache",
        "encodedImage" => "Image file",
        "decodedImage" => "Decoded image",
        "textLayout" => "Text layout",
        "collection" => "Collection",
        "resource" => "Other XAML object",
        "xamlSurface" => "XAML surface",
        "visual" => "Visual",
        "surface" => "Surface",
        "atlas" => "Atlas",
        "texture" => "Texture",
        "device" => "Device",
        "compositorResource" => "Compositor resource",
        _ => "Unknown kind"
    };
}

// One DLL's answer. Expected and Received are threads or devices. DurationMs has the wait for them, and Targets how long each was busy.
public sealed record MemoryObjectProducer(
    [property: JsonRequired] string Module,
    [property: JsonRequired] string Layer,
    [property: JsonRequired] bool Complete,
    [property: JsonRequired] long Expected,
    [property: JsonRequired] long Received,
    [property: JsonRequired] long Objects,
    [property: JsonRequired] double DurationMs,
    IReadOnlyList<MemoryObjectTarget>? Targets); // those that were busy longest. Null in the oldest snapshots

// HeldMs is how long answering kept the thread busy: XAML's UI thread, or the thread of a compositor device. Null without a start or an end.
public sealed record MemoryObjectTarget(
    [property: JsonRequired] string Id,
    [property: JsonRequired] long ThreadId,
    [property: JsonRequired] long Objects,
    [property: JsonRequired] double? HeldMs,
    [property: JsonRequired] long? Status); // 0 when the answer is whole

// An object named a block that is not there (notFound), is smaller, or changed after the walk. It is not counted for the object.
// ExpectedBytes is 0 for the block that the object itself is in, whose size objects don't give.
public sealed record MemoryObjectMismatch(
    [property: JsonRequired] string ObjectId,
    [property: JsonRequired] string Address,
    [property: JsonRequired] long ExpectedBytes,
    [property: JsonRequired] long FoundBytes,
    [property: JsonRequired] string Reason);

public sealed record MemoryObjectTexture(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string? OwnerId,
    [property: JsonRequired] long Width,
    [property: JsonRequired] long Height,
    [property: JsonRequired] long Format, // DXGI_FORMAT
    [property: JsonRequired] long MipLevels,
    [property: JsonRequired] long ArraySize,
    [property: JsonRequired] long SampleCount);

// How much of a compositor atlas is in use, in pixels. Padding includes what is reserved for a surface but not used by it. Pending
// was released, but the compositor can still read it.
public sealed record MemoryObjectAtlas(
    [property: JsonRequired] string Id,
    [property: JsonRequired] long Width,
    [property: JsonRequired] long Height,
    [property: JsonRequired] long Surfaces,
    [property: JsonRequired] long UsedPixels,
    [property: JsonRequired] long PaddingPixels,
    [property: JsonRequired] long PendingPixels)
{
    [JsonIgnore]
    public long FreePixels => Width * Height - UsedPixels - PaddingPixels - PendingPixels;
}
