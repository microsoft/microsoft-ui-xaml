// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "AllocationUnitTests.h"

#if XCP_MONITOR
#include <XcpAllocationDebug.h>
#endif

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <wil/resource.h>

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

} } } } }
