// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "AllocationUnitTests.h"

#if XCP_MONITOR
#include <XcpAllocationDebug.h>
#endif

#ifdef ALLOCATION_TAG_TRACKING
#include <AllocationTags.h>
#include <XcpAllocation.h>
#include <XamlProfilerTracing.h>
#include <vector>
#endif

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <wil/resource.h>

#ifdef ALLOCATION_TAG_TRACKING
extern "C" IMAGE_DOS_HEADER __ImageBase;
#endif

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Base {

    void AllocationUnitTests::ConcurrentAllocationsAndFrees()
    {
        constexpr uint32_t workerCount = 4;
        constexpr uint32_t iterationsPerWorker = 1000;
        constexpr DWORD waitTimeoutMs = 10000;

#if XCP_MONITOR
        const LONG allocationsBefore = ::InterlockedCompareExchange(&g_AllocationCount, 0, 0);
#endif

        wil::unique_event allReady(wil::EventOptions::ManualReset);
        wil::unique_event startGate(wil::EventOptions::ManualReset);
        std::atomic<uint32_t> readyCount{0};
        std::atomic<uint32_t> completedIterations{0};
        std::atomic<bool> gateTimedOut{false};
        std::atomic<bool> integrityFailed{false};

        std::array<std::thread, workerCount> workers;
        for (uint32_t workerId = 0; workerId < workerCount; ++workerId)
        {
            workers[workerId] = std::thread([workerId, &allReady, &startGate, &readyCount, &completedIterations, &gateTimedOut, &integrityFailed]()
            {
                if (readyCount.fetch_add(1, std::memory_order_acq_rel) + 1 == workerCount)
                {
                    allReady.SetEvent();
                }
                if (!startGate.wait(waitTimeoutMs))
                {
                    gateTimedOut.store(true, std::memory_order_relaxed);
                    return;
                }

                for (uint32_t i = 0; i < iterationsPerWorker; ++i)
                {
                    const uint64_t pattern = (static_cast<uint64_t>(workerId) << 32) | i;
                    auto scalarBlock = std::make_unique<std::array<uint64_t, 8>>();
                    scalarBlock->fill(pattern);

                    auto arrayBlock = std::make_unique<uint8_t[]>(64);
                    const uint8_t byteTag = static_cast<uint8_t>((workerId * 31u + i) & 0xFFu);
                    arrayBlock[0] = byteTag;
                    arrayBlock[63] = byteTag;

                    if ((*scalarBlock)[0] != pattern || (*scalarBlock)[7] != pattern ||
                        arrayBlock[0] != byteTag || arrayBlock[63] != byteTag)
                    {
                        integrityFailed.store(true, std::memory_order_relaxed);
                    }

                    completedIterations.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }

        const bool workersReady = allReady.wait(waitTimeoutMs);
        startGate.SetEvent();

        for (auto& worker : workers)
        {
            worker.join();
        }

        VERIFY_IS_TRUE(workersReady);
        VERIFY_IS_FALSE(gateTimedOut.load(std::memory_order_relaxed));
        VERIFY_IS_FALSE(integrityFailed.load(std::memory_order_relaxed));
        VERIFY_ARE_EQUAL(workerCount * iterationsPerWorker, completedIterations.load(std::memory_order_relaxed));

#if XCP_MONITOR
        const LONG allocationsAfter = ::InterlockedCompareExchange(&g_AllocationCount, 0, 0);
        const LONG expectedMinAllocations = static_cast<LONG>(workerCount * iterationsPerWorker * 2);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(allocationsAfter - allocationsBefore, expectedMinAllocations);

        // Verify g_RootCheckBlock chain consistency without calling VERIFY_* while holding the non-recursive SRWLOCK.
        bool chainLinksValid = true;
        {
            auto lock = EnterCheckedMemoryChainLock();
            DebugMemoryCheckBlock* node = &g_RootCheckBlock;
            do
            {
                if (node->pNext == nullptr || node->pPrevious == nullptr ||
                    node->pNext->pPrevious != node || node->pPrevious->pNext != node)
                {
                    chainLinksValid = false;
                    break;
                }
                node = node->pNext;
            } while (node != &g_RootCheckBlock);
        }
        VERIFY_IS_TRUE(chainLinksValid);
#endif
    }

#ifdef ALLOCATION_TAG_TRACKING
    namespace
    {
        // Reads the table the way a profiler does: from the exported symbol, using only the format header.
        const AllocationTagHeader& TagHeader()
        {
            static const auto header = reinterpret_cast<const AllocationTagHeader*>(
                GetProcAddress(reinterpret_cast<HMODULE>(&__ImageBase), ALLOCATION_TAG_EXPORT_NAME));
            VERIFY_IS_NOT_NULL(header);
            return *header;
        }

        const AllocationTagShard& TagShard(const AllocationTagHeader& header, uint32_t index)
        {
            return *reinterpret_cast<const AllocationTagShard*>(
                reinterpret_cast<const uint8_t*>(&header) + header.headerSize + size_t{ header.shardStride } * index);
        }

        struct TagTotals
        {
            uint64_t entries = 0;
            uint64_t bytes = 0;
            uint64_t liveCount = 0;
            uint64_t dropped = 0;
            uint64_t replaced = 0;
            uint64_t untrackedFrees = 0;
        };

        // Allocates nothing, so it does not change what it measures.
        TagTotals ReadTags(const void* address = nullptr, AllocationTagEntry* found = nullptr, uint32_t* matches = nullptr)
        {
            const AllocationTagHeader& header = TagHeader();
            TagTotals totals;
            for (uint32_t s = 0; s < header.shardCount; ++s)
            {
                const AllocationTagShard& shard = TagShard(header, s);
                const AllocationTagBuffer& buffer = shard.buffers[shard.active];
                const auto entries = reinterpret_cast<const AllocationTagEntry*>(buffer.entries);
                for (uint32_t i = 0; i < buffer.capacity; ++i)
                {
                    if (entries[i].address == 0) continue;
                    ++totals.entries;
                    totals.bytes += entries[i].size;
                    if (address && (entries[i].address & ALLOCATION_TAG_ADDRESS_MASK) == reinterpret_cast<uint64_t>(address))
                    {
                        *found = entries[i];
                        ++*matches;
                    }
                }
                totals.liveCount += shard.liveCount;
                totals.dropped += shard.dropped;
                totals.replaced += shard.replaced;
                totals.untrackedFrees += shard.untrackedFrees;
            }
            return totals;
        }

        // Returns an entry with address 0 if the block is not listed.
        AllocationTagEntry FindTag(const void* address)
        {
            AllocationTagEntry entry{};
            uint32_t matches = 0;
            ReadTags(address, &entry, &matches);
            VERIFY_IS_LESS_THAN_OR_EQUAL(matches, 1u);
            return entry;
        }
    }

    void AllocationUnitTests::TagsRecordAllocateResizeAndFree()
    {
        void* block = XcpAllocation::OSMemoryAllocateFailFast(100);
        const AllocationTagEntry added = FindTag(block);
        VERIFY_ARE_EQUAL(100u, added.size);
        VERIFY_ARE_EQUAL(ALLOCATION_TAG_KIND_HEAP, added.address & ALLOCATION_TAG_KIND_MASK);
        VERIFY_ARE_EQUAL(0ull, added.address & ALLOCATION_TAG_SITE_INDEXED);

        // The site is this function, not the allocator.
        DWORD64 functionBase = 0;
        const auto function = RtlLookupFunctionEntry(TagHeader().moduleBase + added.site, &functionBase, nullptr);
        const void* const here = []() __declspec(noinline) { return _ReturnAddress(); }();
        DWORD64 hereBase = 0;
        VERIFY_ARE_EQUAL(RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(here), &hereBase, nullptr), function);

        void* const resized = XcpAllocation::OSMemoryResize(block, 3000);
        VERIFY_ARE_EQUAL(3000u, FindTag(resized).size);
        if (resized != block)
        {
            VERIFY_ARE_EQUAL(0ull, FindTag(block).address);
        }

        XcpAllocation::OSMemoryFree(resized);
        VERIFY_ARE_EQUAL(0ull, FindTag(resized).address);
    }

    void AllocationUnitTests::TagsKeepEntryWhenResizeFails()
    {
        void* const block = XcpAllocation::OSMemoryAllocateFailFast(200);
        const AllocationTagEntry before = FindTag(block);

        // Larger than the address space, so the heap refuses it and the old block stays valid.
        VERIFY_IS_NULL(XcpAllocation::OSMemoryResize(block, SIZE_MAX / 4));
        const AllocationTagEntry after = FindTag(block);
        VERIFY_ARE_EQUAL(before.address, after.address);
        VERIFY_ARE_EQUAL(before.size, after.size);
        VERIFY_ARE_EQUAL(before.site, after.site);

        VERIFY_IS_NULL(XcpAllocation::OSMemoryAllocateNoFailFast(SIZE_MAX / 4));
        XcpAllocation::OSMemoryFree(block);
    }

    void AllocationUnitTests::TagsHandleFreeFromAnotherThread()
    {
        void* const block = XcpAllocation::OSMemoryAllocateFailFast(300);
        VERIFY_ARE_EQUAL(300u, FindTag(block).size);
        std::thread([block]() { XcpAllocation::OSMemoryFree(block); }).join();
        VERIFY_ARE_EQUAL(0ull, FindTag(block).address);
    }

    void AllocationUnitTests::TagsCountFreeOfUnknownBlock()
    {
        void* const block = HeapAlloc(reinterpret_cast<HANDLE>(XcpAllocation::GetHeapHandle()), 0, 64);
        VERIFY_IS_NOT_NULL(block);
        const TagTotals before = ReadTags();
        AllocationTags::Remove(block);
        const TagTotals after = ReadTags();
        HeapFree(reinterpret_cast<HANDLE>(XcpAllocation::GetHeapHandle()), 0, block);
        VERIFY_ARE_EQUAL(before.untrackedFrees + 1, after.untrackedFrees);
        VERIFY_ARE_EQUAL(before.entries, after.entries);
    }

    void AllocationUnitTests::TagsReplaceEntryForReusedAddress()
    {
        alignas(16) static uint8_t block[16];
        const TagTotals before = ReadTags();
        AllocationTags::Add(block, 10, nullptr);
        AllocationTags::Add(block, 20, nullptr, ALLOCATION_TAG_KIND_OTHER, "reused");
        const TagTotals during = ReadTags();
        const AllocationTagEntry entry = FindTag(block);
        AllocationTags::Remove(block);

        VERIFY_ARE_EQUAL(before.entries + 1, during.entries);
        VERIFY_ARE_EQUAL(before.replaced + 1, during.replaced);
        VERIFY_ARE_EQUAL(20u, entry.size);
        VERIFY_ARE_EQUAL(ALLOCATION_TAG_KIND_OTHER, entry.address & ALLOCATION_TAG_KIND_MASK);
        VERIFY_ARE_EQUAL(ALLOCATION_TAG_SITE_INDEXED, entry.address & ALLOCATION_TAG_SITE_INDEXED);
        const auto sites = reinterpret_cast<const AllocationTagSite*>(TagHeader().sites);
        VERIFY_ARE_EQUAL(0, strcmp("reused", reinterpret_cast<const char*>(sites[entry.site].name)));
    }

    void AllocationUnitTests::TagsRecordStackForLargeBlocks()
    {
        void* const block = XcpAllocation::OSMemoryAllocateFailFast(4096);
        const AllocationTagEntry entry = FindTag(block);
        XcpAllocation::OSMemoryFree(block);

        VERIFY_ARE_EQUAL(ALLOCATION_TAG_SITE_INDEXED, entry.address & ALLOCATION_TAG_SITE_INDEXED);
        const AllocationTagHeader& header = TagHeader();
        VERIFY_IS_LESS_THAN(entry.site, header.siteCount);
        VERIFY_IS_GREATER_THAN(reinterpret_cast<const AllocationTagSite*>(header.sites)[entry.site].frameCount, uint16_t{ 1 });
    }

    void AllocationUnitTests::TagsKeepLastError()
    {
        // 0 makes the next allocation read its setting from the environment again. That variable is normally not set,
        // so the read changes the last error even though the allocation succeeds.
        uint32_t& stackThreshold = const_cast<AllocationTagHeader&>(TagHeader()).stackThreshold;
        const uint32_t threshold = stackThreshold;
        const auto restoreThreshold = wil::scope_exit([&]() { stackThreshold = threshold; });
        stackThreshold = 0;

        SetLastError(ERROR_SHARING_VIOLATION);
        void* const block = XcpAllocation::OSMemoryAllocateFailFast(64);
        const DWORD afterAllocate = GetLastError();
        const uint32_t thresholdRead = stackThreshold;

        SetLastError(ERROR_SHARING_VIOLATION);
        void* const resized = XcpAllocation::OSMemoryResize(block, 8000);
        const DWORD afterResize = GetLastError();
        XcpAllocation::OSMemoryFree(resized);
        const DWORD afterFree = GetLastError();

        VERIFY_ARE_NOT_EQUAL(0u, thresholdRead);
        VERIFY_ARE_EQUAL(static_cast<DWORD>(ERROR_SHARING_VIOLATION), afterAllocate);
        VERIFY_ARE_EQUAL(static_cast<DWORD>(ERROR_SHARING_VIOLATION), afterResize);
        VERIFY_ARE_EQUAL(static_cast<DWORD>(ERROR_SHARING_VIOLATION), afterFree);
    }

    void AllocationUnitTests::TagsMatchAllocationCountersAfterConcurrentUse()
    {
        constexpr uint32_t workerCount = 8;
        constexpr uint32_t blocksPerWorker = 20000;
        std::vector<void*> blocks(size_t{ workerCount } * blocksPerWorker);
        const auto runWorkers = [&](auto work)
        {
            std::array<std::thread, workerCount> workers;
            for (uint32_t w = 0; w < workerCount; ++w) workers[w] = std::thread(work, w);
            for (auto& worker : workers) worker.join();
        };

        const TagTotals tagsBefore = ReadTags();
        const auto countersBefore = XcpAllocation::GetAllocationSnapshot();
        runWorkers([&](uint32_t w)
        {
            for (uint32_t i = 0; i < blocksPerWorker; ++i)
            {
                blocks[size_t{ w } * blocksPerWorker + i] = XcpAllocation::OSMemoryAllocateFailFast(16 + (i % 200));
                // Free some at once so that addresses are reused while the table grows.
                if (i % 3 == 0) XcpAllocation::OSMemoryFree(XcpAllocation::OSMemoryAllocateFailFast(48));
            }
        });
        const TagTotals tagsDuring = ReadTags();
        const auto countersDuring = XcpAllocation::GetAllocationSnapshot();

        uint64_t missing = 0;
        for (void* block : blocks) missing += block == nullptr;
        // Every worker frees blocks that another worker allocated.
        runWorkers([&](uint32_t w)
        {
            const size_t first = size_t{ (w + 1) % workerCount } * blocksPerWorker;
            for (uint32_t i = 0; i < blocksPerWorker; ++i) XcpAllocation::OSMemoryFree(blocks[first + i]);
        });
        const TagTotals tagsAfter = ReadTags();
        const auto countersAfter = XcpAllocation::GetAllocationSnapshot();

        VERIFY_ARE_EQUAL(0ull, missing);
        for (const TagTotals* totals : { &tagsBefore, &tagsDuring, &tagsAfter })
        {
            VERIFY_ARE_EQUAL(totals->liveCount, totals->entries);
        }
        VERIFY_ARE_EQUAL(countersDuring.outstandingAllocCount - countersBefore.outstandingAllocCount,
            static_cast<int64_t>(tagsDuring.entries - tagsBefore.entries));
        VERIFY_ARE_EQUAL(countersAfter.outstandingAllocCount - countersBefore.outstandingAllocCount,
            static_cast<int64_t>(tagsAfter.entries - tagsBefore.entries));
        VERIFY_IS_GREATER_THAN_OR_EQUAL(tagsDuring.entries - tagsBefore.entries, uint64_t{ workerCount } * blocksPerWorker);
        VERIFY_ARE_EQUAL(tagsBefore.dropped, tagsAfter.dropped);
        VERIFY_ARE_EQUAL(tagsBefore.replaced, tagsAfter.replaced);
        VERIFY_ARE_EQUAL(tagsBefore.untrackedFrees, tagsAfter.untrackedFrees);
    }
#endif

} } } } }
