// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// Allocation tag table, format version 1. 64-bit processes only.
//
// Standalone: this header needs only <stdint.h>, so any producer or reader can use it.
// Each module that tracks allocations exports one AllocationTagHeader as a data symbol named
// "AllocationTagTableV1". A reader finds it through the module's PE export table at any time.
#pragma once
#include <stdint.h>

#define ALLOCATION_TAG_EXPORT_NAME "AllocationTagTableV1"
#define ALLOCATION_TAG_MAGIC 0x3142415447415441ull // "ATAGTAB1"
#define ALLOCATION_TAG_MAJOR 1
#define ALLOCATION_TAG_MINOR 0

enum AllocationTagLayer
{
    AllocationTagLayerUnknown = 0,
    AllocationTagLayerApp = 1,
    AllocationTagLayerXaml = 2,
    AllocationTagLayerXamlControls = 3,
    AllocationTagLayerCompositor = 4,
    AllocationTagLayerInput = 5,
    AllocationTagLayerDirectX = 6,
};

// Low four bits of AllocationTagEntry::address. Tracked addresses are 16-byte aligned.
#define ALLOCATION_TAG_SITE_INDEXED 0x1ull  // site is an index into the site records, not an RVA
#define ALLOCATION_TAG_SIZE_IN_MIB 0x2ull   // size is in MiB, rounded up (blocks of 4 GiB or more)
#define ALLOCATION_TAG_KIND_MASK 0xCull
#define ALLOCATION_TAG_KIND_HEAP 0x0ull     // HeapAlloc block, including CRT malloc in release
#define ALLOCATION_TAG_KIND_VIRTUAL 0x4ull  // VirtualAlloc region
#define ALLOCATION_TAG_KIND_MAPPED 0x8ull   // mapped view
#define ALLOCATION_TAG_KIND_OTHER 0xCull    // block inside a pool or another allocator's block
#define ALLOCATION_TAG_ADDRESS_MASK (~0xFull)

typedef struct AllocationTagEntry
{
    uint64_t address; // 0 = empty slot. Written last, so a nonzero address means a complete entry.
    uint32_t size;    // requested bytes
    uint32_t site;    // return address as an RVA in the owning module, or a site record index.
                      // Without ALLOCATION_TAG_SITE_INDEXED, 0 means the site is unknown.
} AllocationTagEntry;

typedef struct AllocationTagBuffer
{
    uint64_t entries;  // address of AllocationTagEntry[capacity]
    uint32_t capacity; // slots, not bytes
    uint32_t reserved;
} AllocationTagBuffer;

typedef struct AllocationTagShard
{
    uint32_t sequence; // odd while an update is in progress
    uint32_t active;   // which buffer is current, 0 or 1
    AllocationTagBuffer buffers[2];
    uint64_t lock;     // private to the producer
    uint32_t liveCount;
    uint32_t dropped;        // allocations not recorded: no memory for the table, or bad alignment
    uint32_t replaced;       // address was already present: it was freed without the hook
    uint32_t untrackedFrees; // frees of an address that was not present
} AllocationTagShard;

#define ALLOCATION_TAG_MAX_FRAMES 14

typedef struct AllocationTagSite
{
    uint64_t name;       // address of a null-terminated ASCII string in the module, or 0
    uint32_t poolTag;    // optional four-character pool tag, or 0
    uint16_t frameCount;
    uint16_t reserved;
    uint64_t frames[ALLOCATION_TAG_MAX_FRAMES]; // absolute return addresses, innermost first
} AllocationTagSite;

#define ALLOCATION_TAG_FLAG_STOPPED 0x1u      // module is shutting down; the table is no longer updated
#define ALLOCATION_TAG_FLAG_PRIVATE_HEAP 0x2u // heapHandle holds only this module's blocks

typedef struct AllocationTagHeader
{
    uint64_t magic;
    uint16_t major;
    uint16_t minor;
    uint32_t headerSize; // offset of the shard array from this header
    uint32_t layer;
    uint32_t flags;
    uint32_t shardCount;
    uint32_t shardStride;
    uint32_t entrySize;
    uint32_t siteSize;
    uint64_t moduleBase; // base for RVA sites
    uint64_t heapHandle; // 0 = process heap
    uint64_t sites;      // address of AllocationTagSite[siteCapacity], or 0 until first use
    uint32_t siteCount;  // published after the record is complete
    uint32_t siteCapacity;
    uint32_t siteOverflows; // allocations whose site record could not be stored. One from this module keeps its
                            // RVA but loses its name, pool tag and stack; one from elsewhere has site 0, unknown.
    uint32_t stackThreshold; // blocks of at least this many bytes carry a stack
    uint64_t siteIndex;  // private lookup index; listed so its memory can be attributed
    uint64_t siteIndexBytes;
    char moduleLabel[32];
} AllocationTagHeader;

#ifdef __cplusplus
static_assert(sizeof(AllocationTagEntry) == 16, "format");
static_assert(sizeof(AllocationTagShard) == 64, "format");
static_assert(sizeof(AllocationTagSite) == 128, "format");
static_assert(sizeof(AllocationTagHeader) == 128, "format");
#endif
