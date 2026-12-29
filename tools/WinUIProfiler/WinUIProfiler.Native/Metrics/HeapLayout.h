#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>

namespace wup::detail
{
struct BitField
{
    uint32_t offset;
    uint32_t bit;
    uint32_t width;
};

// name, type, field. Offsets come from the PDB of the running ntdll; this file holds none.
#define WUP_HEAP_FIELDS(X) \
    X(peb_heap_count, L"_PEB", L"NumberOfHeaps") \
    X(peb_heaps, L"_PEB", L"ProcessHeaps") \
    X(nt_segments, L"_HEAP", L"SegmentList") \
    X(nt_large, L"_HEAP", L"VirtualAllocdBlocks") \
    X(nt_encoding, L"_HEAP", L"Encoding") \
    X(nt_encode_mask, L"_HEAP", L"EncodeFlagMask") \
    X(nt_front_end, L"_HEAP", L"FrontEndHeap") \
    X(nt_blocks_index, L"_HEAP", L"BlocksIndex") \
    X(nt_usage_data, L"_HEAP", L"FrontEndHeapUsageData") \
    X(nt_segment_signature, L"_HEAP", L"SegmentSignature") \
    X(nt_heap_pointer, L"_HEAP", L"Heap") \
    X(nt_signature, L"_HEAP", L"Signature") \
    X(segment_link, L"_HEAP_SEGMENT", L"SegmentListEntry") \
    X(segment_base, L"_HEAP_SEGMENT", L"BaseAddress") \
    X(segment_first, L"_HEAP_SEGMENT", L"FirstEntry") \
    X(segment_last, L"_HEAP_SEGMENT", L"LastValidEntry") \
    X(segment_ucrs, L"_HEAP_SEGMENT", L"UCRSegmentList") \
    X(ucr_link, L"_HEAP_UCR_DESCRIPTOR", L"SegmentEntry") \
    X(ucr_address, L"_HEAP_UCR_DESCRIPTOR", L"Address") \
    X(ucr_size, L"_HEAP_UCR_DESCRIPTOR", L"Size") \
    X(entry_size, L"_HEAP_ENTRY", L"Size") \
    X(entry_flags, L"_HEAP_ENTRY", L"Flags") \
    X(entry_unused, L"_HEAP_ENTRY", L"UnusedBytes") \
    X(user_subsegment, L"_HEAP_USERDATA_HEADER", L"SubSegment") \
    X(user_signature, L"_HEAP_USERDATA_HEADER", L"Signature") \
    X(user_offsets, L"_HEAP_USERDATA_HEADER", L"EncodedOffsets") \
    X(user_bitmap, L"_HEAP_USERDATA_HEADER", L"BusyBitmap") \
    X(user_bitmap_data, L"_HEAP_USERDATA_HEADER", L"BitmapData") \
    X(subsegment_user, L"_HEAP_SUBSEGMENT", L"UserBlocks") \
    X(subsegment_block_size, L"_HEAP_SUBSEGMENT", L"BlockSize") \
    X(subsegment_block_count, L"_HEAP_SUBSEGMENT", L"BlockCount") \
    X(virtual_link, L"_HEAP_VIRTUAL_ALLOC_ENTRY", L"Entry") \
    X(virtual_commit, L"_HEAP_VIRTUAL_ALLOC_ENTRY", L"CommitSize") \
    X(virtual_busy, L"_HEAP_VIRTUAL_ALLOC_ENTRY", L"BusyBlock") \
    X(sh_signature, L"_SEGMENT_HEAP", L"Signature") \
    X(sh_contexts, L"_SEGMENT_HEAP", L"SegContexts") \
    X(sh_large, L"_SEGMENT_HEAP", L"LargeAllocMetadata") \
    X(sh_allocated, L"_SEGMENT_HEAP", L"AllocatedBase") \
    X(sh_uncommitted, L"_SEGMENT_HEAP", L"UncommittedBase") \
    X(context_unit_shift, L"_HEAP_SEG_CONTEXT", L"UnitShift") \
    X(context_first, L"_HEAP_SEG_CONTEXT", L"FirstDescriptorIndex") \
    X(context_segments, L"_HEAP_SEG_CONTEXT", L"SegmentListHead") \
    X(page_segment_link, L"_HEAP_PAGE_SEGMENT", L"ListEntry") \
    X(page_segment_descriptors, L"_HEAP_PAGE_SEGMENT", L"DescArray") \
    X(range_unused, L"_HEAP_PAGE_RANGE_DESCRIPTOR", L"UnusedBytes") \
    X(range_flags, L"_HEAP_PAGE_RANGE_DESCRIPTOR", L"RangeFlags") \
    X(range_units, L"_HEAP_PAGE_RANGE_DESCRIPTOR", L"UnitSize") \
    X(lfh_state, L"_HEAP_LFH_SUBSEGMENT", L"State") \
    X(lfh_count, L"_HEAP_LFH_SUBSEGMENT", L"BlockCount") \
    X(lfh_offsets, L"_HEAP_LFH_SUBSEGMENT", L"BlockOffsets") \
    X(lfh_bitmap, L"_HEAP_LFH_SUBSEGMENT", L"BlockBitmap") \
    X(lfh_encoded_size, L"_HEAP_LFH_SUBSEGMENT_ENCODED_OFFSETS", L"BlockSize") \
    X(lfh_encoded_first, L"_HEAP_LFH_SUBSEGMENT_ENCODED_OFFSETS", L"FirstBlockOffset") \
    X(vs_size, L"_HEAP_VS_SUBSEGMENT", L"Size") \
    X(chunk_sizes, L"_HEAP_VS_CHUNK_HEADER", L"Sizes") \
    X(large_node, L"_HEAP_LARGE_ALLOC_DATA", L"TreeNode") \
    X(large_address, L"_HEAP_LARGE_ALLOC_DATA", L"VirtualAddress") \
    X(tree_root, L"_RTL_RB_TREE", L"Root") \
    X(tree_min, L"_RTL_RB_TREE", L"Min") \
    X(node_left, L"_RTL_BALANCED_NODE", L"Left") \
    X(node_right, L"_RTL_BALANCED_NODE", L"Right") \
    X(globals_heap_key, L"_RTLP_HP_HEAP_GLOBALS", L"HeapKey") \
    X(globals_lfh_key, L"_RTLP_HP_HEAP_GLOBALS", L"LfhKey")

#define WUP_HEAP_BITS(X) \
    X(chunk_size, L"_HEAP_VS_CHUNK_HEADER_SIZE", L"UnsafeSize") \
    X(chunk_allocated, L"_HEAP_VS_CHUNK_HEADER_SIZE", L"Allocated") \
    X(chunk_unused, L"_HEAP_VS_CHUNK_HEADER", L"UnusedBytes") \
    X(chunk_skip, L"_HEAP_VS_CHUNK_HEADER", L"SkipDuringWalk") \
    X(large_unused, L"_HEAP_LARGE_ALLOC_DATA", L"UnusedBytes") \
    X(large_pages, L"_HEAP_LARGE_ALLOC_DATA", L"AllocatedPages")

#define WUP_HEAP_SIZES(X) \
    X(entry_bytes, L"_HEAP_ENTRY") \
    X(user_header_bytes, L"_HEAP_USERDATA_HEADER") \
    X(sh_bytes, L"_SEGMENT_HEAP") \
    X(context_bytes, L"_HEAP_SEG_CONTEXT") \
    X(range_bytes, L"_HEAP_PAGE_RANGE_DESCRIPTOR") \
    X(vs_header_bytes, L"_HEAP_VS_SUBSEGMENT") \
    X(chunk_header_bytes, L"_HEAP_VS_CHUNK_HEADER")

struct HeapLayout
{
#define X(name, type, field) uint32_t name;
    WUP_HEAP_FIELDS(X)
#undef X
#define X(name, type, field) BitField name;
    WUP_HEAP_BITS(X)
#undef X
#define X(name, type) uint32_t name;
    WUP_HEAP_SIZES(X)
#undef X
    uint32_t context_count;
    uint32_t range_count;
    uint32_t lfh_key_rva;
    uint32_t heap_globals_rva;
};

// Reads the layout from a local PDB that must match the ntdll loaded in this process.
bool LoadHeapLayout(const wchar_t* pdb, HeapLayout& layout, std::wstring& error);
}