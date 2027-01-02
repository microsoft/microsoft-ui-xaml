// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// The allocation tag table. Each module that tracks allocations includes this once, after <windows.h>,
// with ALLOCATION_TAG_LAYER and ALLOCATION_TAG_LABEL defined. See AllocationTagFormat.h for the format.
//
// Nothing here may allocate through an allocator that calls AllocationTags: table memory comes only from VirtualAlloc.

#include <intrin.h>
#include <stddef.h>
#include <string.h>
#include <atomic>
#include <iterator>
#include "AllocationTags.h"

#ifndef ALLOCATION_TAG_LOAD_PERCENT
#define ALLOCATION_TAG_LOAD_PERCENT 80
#endif

extern "C" IMAGE_DOS_HEADER __ImageBase;

#pragma comment(lib, "ntdll.lib")
extern "C" __declspec(dllimport) BOOLEAN NTAPI RtlDllShutdownInProgress();

namespace AllocationTags
{
    constexpr uint32_t c_shardBits = 6;
    constexpr uint32_t c_shardCount = 1u << c_shardBits;

    struct Table
    {
        AllocationTagHeader header;
        AllocationTagShard shards[c_shardCount];
    };
}

namespace
{
    using AllocationTags::c_shardBits;
    using AllocationTags::c_shardCount;
    constexpr uint32_t c_slotsPerPage = 4096 / sizeof(AllocationTagEntry);
    constexpr uint32_t c_defaultStackThreshold = 4096;

    static_assert(offsetof(AllocationTags::Table, shards) == sizeof(AllocationTagHeader));
    static_assert(sizeof(SRWLOCK) == sizeof(uint64_t));

    void Publish(uint32_t& target, uint32_t value) { WriteULongRelease(reinterpret_cast<ULONG volatile*>(&target), value); }
    void Publish(uint64_t& target, uint64_t value) { WriteULong64Release(&target, value); }
    uint32_t Read(uint32_t& target) { return ReadULongAcquire(reinterpret_cast<ULONG volatile*>(&target)); }
}

// Constant-initialized, so it is valid as soon as the module is mapped and needs no startup call.
extern "C" __declspec(dllexport) __declspec(align(64)) AllocationTags::Table AllocationTagTableV1 = {
    { ALLOCATION_TAG_MAGIC, ALLOCATION_TAG_MAJOR, ALLOCATION_TAG_MINOR, sizeof(AllocationTagHeader),
      ALLOCATION_TAG_LAYER, 0, c_shardCount, sizeof(AllocationTagShard), sizeof(AllocationTagEntry),
      sizeof(AllocationTagSite), 0, 0, 0, 0, 0, 0, 0, 0, 0, ALLOCATION_TAG_LABEL } };

namespace
{
    AllocationTags::Table& g_table = AllocationTagTableV1;
    SRWLOCK g_siteLock = SRWLOCK_INIT;
    uint32_t g_imageSize = 0;

    uint64_t Hash(uint64_t address) { return (address >> 4) * 0x9E3779B97F4A7C15ull; }
    AllocationTagShard& ShardFor(uint64_t hash) { return g_table.shards[hash >> (64 - c_shardBits)]; }
    uint32_t Home(uint64_t hash, uint32_t capacity)
    {
        return static_cast<uint32_t>(__umulh(hash << c_shardBits, capacity));
    }

    // Process exit kills the other threads first, so a lock still held then is never released.
    // Any DLL's detach code can get here before this module's own detach has called Stop.
    bool Lock(SRWLOCK& lock)
    {
        if (!TryAcquireSRWLockExclusive(&lock))
        {
            if (RtlDllShutdownInProgress())
            {
                return false;
            }
            AcquireSRWLockExclusive(&lock);
        }
        return true;
    }

    // A successful allocation or free must not change the last error, but the table's own system calls can.
    class KeepLastError
    {
    public:
        KeepLastError() : m_error(GetLastError()) {}
        ~KeepLastError() { SetLastError(m_error); }
        KeepLastError(const KeepLastError&) = delete;
        KeepLastError& operator=(const KeepLastError&) = delete;

    private:
        const DWORD m_error;
    };

    class Update
    {
    public:
        explicit Update(AllocationTagShard& shard) :
            m_shard(shard), m_locked(Lock(*reinterpret_cast<SRWLOCK*>(&shard.lock)))
        {
            if (m_locked)
            {
                Publish(m_shard.sequence, m_shard.sequence + 1);
            }
        }
        ~Update()
        {
            if (m_locked)
            {
                Publish(m_shard.sequence, m_shard.sequence + 1);
                ReleaseSRWLockExclusive(reinterpret_cast<SRWLOCK*>(&m_shard.lock));
            }
        }
        explicit operator bool() const { return m_locked; }
        Update(const Update&) = delete;
        Update& operator=(const Update&) = delete;

    private:
        AllocationTagShard& m_shard;
        const bool m_locked;
    };

    bool IsStopped() { return (Read(g_table.header.flags) & ALLOCATION_TAG_FLAG_STOPPED) != 0; }
    void CountDropped(AllocationTagShard& shard) { InterlockedIncrement(reinterpret_cast<LONG*>(&shard.dropped)); }

    AllocationTagEntry* Entries(const AllocationTagBuffer& buffer)
    {
        return reinterpret_cast<AllocationTagEntry*>(buffer.entries);
    }

    void Write(AllocationTagEntry& slot, const AllocationTagEntry& entry)
    {
        std::atomic_thread_fence(std::memory_order_release); // keeps an earlier clear of an address before these writes
        slot.size = entry.size;
        slot.site = entry.site;
        Publish(slot.address, entry.address);
    }

    // Returns the slot holding this address, or the empty slot where it belongs.
    AllocationTagEntry& Find(const AllocationTagBuffer& buffer, uint64_t address, uint64_t hash)
    {
        AllocationTagEntry* const entries = Entries(buffer);
        uint32_t i = Home(hash, buffer.capacity);
        while (entries[i].address != 0 && (entries[i].address & ALLOCATION_TAG_ADDRESS_MASK) != address)
        {
            if (++i == buffer.capacity) i = 0;
        }
        return entries[i];
    }

    // The old buffer stays current until the new one is complete, so a reader always sees one whole buffer.
    bool Grow(AllocationTagShard& shard)
    {
        const AllocationTagBuffer& old = shard.buffers[shard.active];
        AllocationTagBuffer& next = shard.buffers[shard.active ^ 1];
        const uint64_t wanted = old.capacity == 0 ? c_slotsPerPage : uint64_t{ old.capacity } + old.capacity / 4 + 1;
        const uint64_t capacity = (wanted + c_slotsPerPage - 1) / c_slotsPerPage * c_slotsPerPage;
        void* const memory = capacity > UINT32_MAX ? nullptr :
            VirtualAlloc(nullptr, capacity * sizeof(AllocationTagEntry), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (memory == nullptr)
        {
            return false;
        }
        next.entries = reinterpret_cast<uint64_t>(memory);
        next.capacity = static_cast<uint32_t>(capacity);
        AllocationTagEntry* const entries = Entries(old);
        for (uint32_t i = 0; i < old.capacity; ++i)
        {
            if (entries[i].address != 0)
            {
                const uint64_t address = entries[i].address & ALLOCATION_TAG_ADDRESS_MASK;
                Find(next, address, Hash(address)) = entries[i];
            }
        }
        Publish(shard.active, shard.active ^ 1);
        // Forget the old buffer before freeing it, so the header never lists memory that is gone.
        AllocationTagBuffer& retired = shard.buffers[shard.active ^ 1];
        std::atomic_thread_fence(std::memory_order_release); // the new buffer is current before this is cleared
        retired.capacity = 0;
        Publish(retired.entries, uint64_t{ 0 });
        if (entries != nullptr)
        {
            VirtualFree(entries, 0, MEM_RELEASE);
        }
        return true;
    }

    void Insert(const AllocationTagEntry& entry)
    {
        const uint64_t address = entry.address & ALLOCATION_TAG_ADDRESS_MASK;
        const uint64_t hash = Hash(address);
        AllocationTagShard& shard = ShardFor(hash);
        Update update(shard);
        if (!update)
        {
            return;
        }
        uint32_t capacity = shard.buffers[shard.active].capacity;
        if ((uint64_t{ shard.liveCount } + 1) * 100 > uint64_t{ capacity } * ALLOCATION_TAG_LOAD_PERCENT &&
            !Grow(shard) && shard.liveCount + 1 >= capacity)
        {
            CountDropped(shard); // one slot must stay empty to end a probe
            return;
        }
        AllocationTagEntry& slot = Find(shard.buffers[shard.active], address, hash);
        if (slot.address != 0)
        {
            ++shard.replaced;
            Publish(slot.address, uint64_t{ 0 });
        }
        else
        {
            ++shard.liveCount;
        }
        Write(slot, entry);
    }

    uint32_t StackThreshold()
    {
        uint32_t threshold = Read(g_table.header.stackThreshold);
        if (threshold == 0)
        {
            wchar_t text[16];
            const DWORD length = GetEnvironmentVariableW(L"ALLOCATION_TAG_STACK_MIN", text, static_cast<DWORD>(std::size(text)));
            uint64_t value = 0;
            for (DWORD i = 0; length < std::size(text) && i < length && text[i] >= L'0' && text[i] <= L'9'; ++i)
            {
                value = value * 10 + (text[i] - L'0');
            }
            threshold = value == 0 || value > UINT32_MAX ? c_defaultStackThreshold : static_cast<uint32_t>(value);
            Publish(g_table.header.stackThreshold, threshold);
        }
        return threshold;
    }

    // Returns the index of an equal record, adding it if needed, or UINT32_MAX if there is no room.
    uint32_t InternSite(const AllocationTagSite& site)
    {
        AllocationTagHeader& header = g_table.header;
        const uint64_t* const words = reinterpret_cast<const uint64_t*>(&site);
        uint64_t hash = 0;
        for (size_t i = 0; i < sizeof(site) / sizeof(uint64_t); ++i)
        {
            hash = _rotl64(hash, 23) ^ words[i];
            hash *= 0x9E3779B97F4A7C15ull;
        }

        uint32_t result = UINT32_MAX;
        if (!Lock(g_siteLock))
        {
            return result;
        }
        if (header.sites == 0)
        {
            // With stacks for small blocks there are far more distinct sites.
            const uint32_t capacity = header.stackThreshold < 1024 ? 1u << 18 : 1u << 14;
            const uint64_t indexBytes = uint64_t{ capacity } * 2 * sizeof(uint32_t);
            void* const records = VirtualAlloc(nullptr, uint64_t{ capacity } * sizeof(AllocationTagSite), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            void* const index = records ? VirtualAlloc(nullptr, indexBytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) : nullptr;
            if (index != nullptr)
            {
                header.siteIndex = reinterpret_cast<uint64_t>(index);
                header.siteIndexBytes = indexBytes;
                header.siteCapacity = capacity;
                Publish(header.sites, reinterpret_cast<uint64_t>(records));
            }
            else if (records != nullptr)
            {
                VirtualFree(records, 0, MEM_RELEASE);
            }
        }
        if (header.sites != 0)
        {
            AllocationTagSite* const records = reinterpret_cast<AllocationTagSite*>(header.sites);
            uint32_t* const index = reinterpret_cast<uint32_t*>(header.siteIndex);
            const uint32_t mask = header.siteCapacity * 2 - 1;
            uint32_t i = static_cast<uint32_t>(hash >> 32) & mask;
            while (index[i] != 0 && memcmp(&records[index[i] - 1], &site, sizeof(site)) != 0)
            {
                i = (i + 1) & mask;
            }
            if (index[i] != 0)
            {
                result = index[i] - 1;
            }
            else if (header.siteCount < header.siteCapacity)
            {
                result = header.siteCount;
                records[result] = site;
                index[i] = result + 1;
                Publish(header.siteCount, result + 1);
            }
        }
        if (result == UINT32_MAX)
        {
            ++header.siteOverflows;
        }
        ReleaseSRWLockExclusive(&g_siteLock);
        return result;
    }

    uint32_t ImageSize()
    {
        uint32_t size = Read(g_imageSize);
        if (size == 0)
        {
            const auto base = reinterpret_cast<const uint8_t*>(&__ImageBase);
            size = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + __ImageBase.e_lfanew)->OptionalHeader.SizeOfImage;
            Publish(g_table.header.moduleBase, reinterpret_cast<uint64_t>(base));
            Publish(g_imageSize, size);
        }
        return size;
    }
}

__declspec(noinline) void AllocationTags::Add(const void* address, size_t size, const void* caller, uint64_t kind,
    const char* name, uint32_t poolTag) noexcept
{
    if (address == nullptr || IsStopped())
    {
        return;
    }
    const KeepLastError keepLastError;
    if (caller == nullptr)
    {
        caller = _ReturnAddress();
    }
    const uint64_t value = reinterpret_cast<uint64_t>(address);
    if ((value & ~ALLOCATION_TAG_ADDRESS_MASK) != 0)
    {
        CountDropped(ShardFor(Hash(value)));
        return;
    }

    AllocationTagEntry entry{ value | kind, static_cast<uint32_t>(size), 0 };
    if (size > UINT32_MAX)
    {
        entry.size = static_cast<uint32_t>((size + 0xFFFFF) >> 20);
        entry.address |= ALLOCATION_TAG_SIZE_IN_MIB;
    }

    const uint64_t rva = reinterpret_cast<uint64_t>(caller) - reinterpret_cast<uint64_t>(&__ImageBase);
    const bool inModule = rva < ImageSize();
    entry.site = inModule ? static_cast<uint32_t>(rva) : 0;
    const bool wantStack = size >= StackThreshold();
    if (wantStack || name != nullptr || poolTag != 0 || !inModule)
    {
        AllocationTagSite site{};
        site.name = reinterpret_cast<uint64_t>(name);
        site.poolTag = poolTag;
        site.frames[0] = reinterpret_cast<uint64_t>(caller);
        site.frameCount = 1;
        if (wantStack)
        {
            // Drop the frames between here and the hooked function so the first frame is the caller.
            void* frames[ALLOCATION_TAG_MAX_FRAMES + 4];
            const USHORT count = RtlCaptureStackBackTrace(1, static_cast<DWORD>(std::size(frames)), frames, nullptr);
            USHORT first = 0;
            while (first < count && frames[first] != caller) ++first;
            for (USHORT i = first + 1; i < count && site.frameCount < ALLOCATION_TAG_MAX_FRAMES; ++i)
            {
                site.frames[site.frameCount++] = reinterpret_cast<uint64_t>(frames[i]);
            }
        }
        const uint32_t index = InternSite(site);
        if (index != UINT32_MAX)
        {
            entry.site = index;
            entry.address |= ALLOCATION_TAG_SITE_INDEXED;
        }
    }
    Insert(entry);
}

AllocationTagEntry AllocationTags::Remove(const void* address) noexcept
{
    AllocationTagEntry removed{};
    const uint64_t value = reinterpret_cast<uint64_t>(address);
    if (value == 0 || (value & ~ALLOCATION_TAG_ADDRESS_MASK) != 0 || IsStopped())
    {
        return removed;
    }
    const KeepLastError keepLastError;
    const uint64_t hash = Hash(value);
    AllocationTagShard& shard = ShardFor(hash);
    Update update(shard);
    if (!update)
    {
        return removed;
    }
    const AllocationTagBuffer& buffer = shard.buffers[shard.active];
    AllocationTagEntry* slot = buffer.capacity == 0 ? nullptr : &Find(buffer, value, hash);
    if (slot == nullptr || slot->address == 0)
    {
        ++shard.untrackedFrees;
        return removed;
    }
    removed = *slot;
    Publish(slot->address, uint64_t{ 0 });
    --shard.liveCount;

    // Close the gap by moving entries back. Each one is copied before its old slot is cleared,
    // so an interrupted move leaves a duplicate, never a missing or half-written entry.
    AllocationTagEntry* const entries = Entries(buffer);
    uint32_t hole = static_cast<uint32_t>(slot - entries);
    for (uint32_t i = hole;;)
    {
        if (++i == buffer.capacity) i = 0;
        if (entries[i].address == 0)
        {
            break;
        }
        const uint32_t home = Home(Hash(entries[i].address & ALLOCATION_TAG_ADDRESS_MASK), buffer.capacity);
        const uint32_t fromHome = i >= home ? i - home : i + buffer.capacity - home;
        const uint32_t fromHole = i >= hole ? i - hole : i + buffer.capacity - hole;
        if (fromHome >= fromHole)
        {
            Write(entries[hole], entries[i]);
            Publish(entries[i].address, uint64_t{ 0 });
            hole = i;
        }
    }
    return removed;
}

void AllocationTags::Restore(const AllocationTagEntry& entry) noexcept
{
    if (entry.address != 0 && !IsStopped())
    {
        const KeepLastError keepLastError;
        Insert(entry);
    }
}

void AllocationTags::Stop() noexcept
{
    InterlockedOr(reinterpret_cast<LONG*>(&g_table.header.flags), ALLOCATION_TAG_FLAG_STOPPED);
}

void AllocationTags::SetHeap(const void* heap, bool isPrivate) noexcept
{
    Publish(g_table.header.heapHandle, reinterpret_cast<uint64_t>(heap));
    if (isPrivate)
    {
        InterlockedOr(reinterpret_cast<LONG*>(&g_table.header.flags), ALLOCATION_TAG_FLAG_PRIVATE_HEAP);
    }
}
