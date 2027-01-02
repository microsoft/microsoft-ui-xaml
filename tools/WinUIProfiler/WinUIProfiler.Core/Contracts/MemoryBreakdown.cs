// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json.Serialization;

namespace WinUIProfiler.Contracts;

// The ledger's resident private bytes, grouped so that a person can go from the total to one object. The screen, the CLI and the
// session recording all read these rows, so they can't disagree. In every grouping the rows without a parent add up to the ledger's
// total, and the rows below a row add up to that row. The grouping by kind of region isn't repeated here: it is MemoryLedger.Rows.
public sealed record MemoryBreakdown(
    [property: JsonRequired] int Version,
    [property: JsonRequired] IReadOnlyList<MemoryBreakdownGrouping> Groupings,
    [property: JsonRequired] IReadOnlyList<MemoryBreakdownObject> Objects, // the objects that rows refer to, and what those use
    [property: JsonRequired] long TreeElements,      // elements in the tree snapshot
    [property: JsonRequired] long LinkedElements,    // of those, the ones XAML also reported in its memory map
    [property: JsonRequired] IReadOnlyList<string> Notes)
{
    public const int CurrentVersion = 1;

    public const string Layer = "layer";
    public const string Type = "type";
    public const string Element = "element";
    public const string Dll = "dll";
    public const string Region = "region"; // MemoryLedger.Rows
}

public sealed record MemoryBreakdownGrouping(
    [property: JsonRequired] string Id,
    [property: JsonRequired] IReadOnlyList<MemoryBreakdownRow> Rows); // each parent is before its children

public sealed record MemoryBreakdownRow(
    [property: JsonRequired] string Id,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? ParentId,
    [property: JsonRequired] string Kind,
    [property: JsonRequired] string Name,
    [property: JsonRequired] long Bytes,  // resident private bytes
    [property: JsonRequired] long Count,  // heap blocks with resident bytes, or ranges for memory outside the heaps
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)] bool Inferred = false,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? ObjectId = null, // an item of MemoryBreakdown.Objects
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Address = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] long? Length = null,     // of the range at Address
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] IReadOnlyList<string>? Nearby = null, // closest DLLs in memory
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] ulong? TreeNode = null,  // the element's ID in the tree snapshot
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Source = null)   // how it is known, if all of it is known in one way
{
    // Sources. Memory in the layer "unknown" has no known owner, whatever its source.
    public const string TagSource = "tag";             // the DLL recorded what it allocated
    public const string StackSource = "heapStack";     // the call stack of the allocation
    public const string RegionSource = "region";       // the kind of memory it is in, such as a stack or a DLL's data
    public const string NoSource = "none"; // nothing tells who asked for it

    public const string LayerKind = "layer";
    public const string NameKind = "name";       // a type, function or purpose
    public const string ObjectKind = "object";
    public const string ElementKind = "element"; // an element and everything below it in the tree
    public const string SiteKind = "site";       // a call site
    public const string RangeKind = "range";     // an address range or one heap block
    public const string ModuleKind = "module";
    public const string GroupKind = "group";     // rows that belong together, such as resources with several users
    public const string SmallerKind = "smaller"; // rows that were too small to list
}

// One object with everything known about it. Its bytes are its own; what it uses is in References, with the bytes of the whole
// shared object. Those count once in the ledger, so they are never added to the object or divided by its users.
public sealed record MemoryBreakdownObject(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string Use, // a use in MemoryObjectMap: that of most of its bytes
    [property: JsonRequired] string Layer,
    [property: JsonRequired] string Kind,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? TypeName,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Name,
    [property: JsonRequired] long ResidentBytes,
    [property: JsonRequired] long Bytes,     // also those that aren't in the working set
    [property: JsonRequired] long Blocks,
    [property: JsonRequired] long UserCount, // elements that use it
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] ulong? TreeNode, // the element's ID in the tree snapshot
    [property: JsonRequired] IReadOnlyList<MemoryObjectUser> Users, // the first of them
    [property: JsonRequired] IReadOnlyList<MemoryBreakdownPart> Parts,
    [property: JsonRequired] long OmittedParts,
    [property: JsonRequired] IReadOnlyList<MemoryBreakdownReference> References,
    [property: JsonRequired] long OmittedReferences,
    [property: JsonRequired] IReadOnlyList<MemoryBreakdownLink> Links,
    [property: JsonRequired] long OmittedLinks);

// Memory of one kind that an object owns. Source is one of those of MemoryBreakdownRow. One object can have parts with different uses.
public sealed record MemoryBreakdownPart(
    [property: JsonRequired] string Use,
    [property: JsonRequired] string Layer,
    [property: JsonRequired] string Name,
    [property: JsonRequired] string Source,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Site,
    [property: JsonRequired] long ResidentBytes,
    [property: JsonRequired] long Blocks);

public sealed record MemoryBreakdownReference(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string Label,
    [property: JsonRequired] string Layer,
    [property: JsonRequired] long ResidentBytes, // of the whole object
    [property: JsonRequired] long UserCount);

// One step in the chain from an element to its textures. From and To are object IDs. Link is the kind of link. An object on the
// screen, such as a texture, also has the links that lead to it.
public sealed record MemoryBreakdownLink(
    [property: JsonRequired] string From,
    [property: JsonRequired] string FromLabel,
    [property: JsonRequired] string Link,
    [property: JsonRequired] string To,
    [property: JsonRequired] string ToKind,
    [property: JsonRequired] string ToLabel,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Detail = null, // such as a texture's size
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? FromKind = null);
