// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// Memory map events, contract version 1. They say which object owns or uses which memory.
// Standalone: needs only <stdint.h>. Rules are in memory-map-events-v1.md.
#pragma once
#include <stdint.h>

#define MEMORY_MAP_VERSION 1u

// Bit 0 of the keyword mask on both providers. Every event below carries it, at level Informational (4).
#define MEMORY_MAP_KEYWORD 0x0000000000000001ull

// XAML events come from the existing provider Microsoft-Windows-XAML-Profiler
// {b3f4d2db-9f31-4f20-a04a-b9b16d5961a1}.
// Compositor events come from a new provider, registered by each compositor DLL that sends them.
#define MEMORY_MAP_COMPOSITOR_PROVIDER_NAME "Microsoft-Windows-Compositor-MemoryMap"
// {5c5f040c-61b0-45fd-a8e0-25ec78f9b760}
#define MEMORY_MAP_COMPOSITOR_PROVIDER_GUID \
    (0x5c5f040c, 0x61b0, 0x45fd, 0xa8, 0xe0, 0x25, 0xec, 0x78, 0xf9, 0xb7, 0x60)

// High 32 bits of RundownId and CallId. The low 32 bits are that producer's own counter, starting at 1.
#define MEMORY_MAP_PRODUCER_XAML 0x002u
#define MEMORY_MAP_PRODUCER_DCOMPI 0x004u
#define MEMORY_MAP_PRODUCER_DWMCOREI 0x104u

// UTF-16 code units, without the terminator. A longer string is cut to MAX - 1 units, or one fewer when that
// would split a surrogate pair, and gets U+2026 at the end.
#define MEMORY_MAP_MAX_STRING 128u
// Whole event, headers included. The fixed fields and two full strings need less than this.
#define MEMORY_MAP_MAX_EVENT_BYTES 1024u
// Rundowns one producer may have waiting or running at once.
#define MEMORY_MAP_MAX_PENDING 4u

// Same values as AllocationTagLayer.
enum MemoryMapLayer
{
    MemoryMapLayerXaml = 2,
    MemoryMapLayerXamlControls = 3, // nobody announces this layer in version 1
    MemoryMapLayerCompositor = 4,
};

enum MemoryMapAnnounceStatus
{
    MemoryMapAnnounceAccepted = 0, // Targets rundowns follow; may be 0
    MemoryMapAnnounceTooMany = 1,  // refused, MEMORY_MAP_MAX_PENDING already waiting; Targets is 0
};

enum MemoryMapEndStatus
{
    MemoryMapEndComplete = 0,
    MemoryMapEndTargetClosed = 1, // thread or device shut down before the rundown ran; no Start was sent
    MemoryMapEndPostFailed = 2,   // the work could not be queued; no Start was sent
    MemoryMapEndLimit = 3,        // stopped at the producer's own time or count limit
    MemoryMapEndFailed = 4,       // stopped on an error; see HResult
};

enum MemoryMapObjectKind
{
    MemoryMapObjectUnknown = 0,
    // XAML, 1-99
    MemoryMapObjectElement = 1,
    MemoryMapObjectBrush = 2,
    MemoryMapObjectImageSource = 3,
    MemoryMapObjectImageCache = 4,   // one image file: its encoded bytes and decoded copies
    MemoryMapObjectEncodedImage = 5, // the encoded bytes; two caches can share one
    MemoryMapObjectDecodedImage = 6,
    MemoryMapObjectTextLayout = 7,
    MemoryMapObjectCollection = 8,
    MemoryMapObjectResource = 9,     // other XAML object: transforms, storyboards, text elements, text formatting, styles, templates, theme resources
    MemoryMapObjectXamlSurface = 10, // XAML's wrapper of a native surface
    // Compositor, 100-199
    MemoryMapObjectVisual = 100,
    MemoryMapObjectSurface = 101,
    MemoryMapObjectAtlas = 102,
    MemoryMapObjectTexture = 103,
    MemoryMapObjectDevice = 104,
    MemoryMapObjectCompositorResource = 105, // any other entry of the resource table
};

enum MemoryMapLinkKind
{
    MemoryMapLinkUses = 1,       // From uses To: element -> brush, brush -> image source, and so on
    MemoryMapLinkDisplays = 2,   // element -> visual
    MemoryMapLinkSurface = 3,    // XAML surface or visual -> native surface
    MemoryMapLinkAtlas = 4,      // surface -> atlas that holds it
    MemoryMapLinkTexture = 5,    // surface or atlas -> texture
    MemoryMapLinkDevice = 6,     // texture -> device
    MemoryMapLinkSameMemory = 7, // two textures over one allocation; count To, not From
};

enum MemoryMapBlockRole
{
    MemoryMapBlockUnknown = 0,
    MemoryMapBlockObject = 1, // the object's own allocation, when it differs from ObjectId
    MemoryMapBlockEncodedImage = 2,
    MemoryMapBlockDecodedImage = 3,
    MemoryMapBlockTextLayout = 4,
    MemoryMapBlockCollectionStorage = 5,
    MemoryMapBlockPropertyStorage = 6,
    MemoryMapBlockString = 7,
};
