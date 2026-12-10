// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "AllocationUnitTests.h"
#include <array>
#include <atomic>
#include <memory>
#include <thread>

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Base {

void AllocationUnitTests::ConcurrentAllocationsWithoutExplicitLockInit()
{
    constexpr uint32_t kWorkerCount = 4;
    constexpr uint32_t kIterationsPerWorker = 250;

    std::atomic<uint32_t> completed{0};
    std::array<std::thread, kWorkerCount> workers;

    for (uint32_t workerIndex = 0; workerIndex < kWorkerCount; ++workerIndex)
    {
        workers[workerIndex] = std::thread([workerIndex, &completed]()
        {
            for (uint32_t i = 0; i < kIterationsPerWorker; ++i)
            {
                auto scalar = std::make_unique<uint64_t>((static_cast<uint64_t>(workerIndex) << 32) | i);
                auto array = std::make_unique<uint32_t[]>(16);
                array[0] = static_cast<uint32_t>(*scalar);
                array[15] = i;
                if (array[0] == i && array[15] == i)
                {
                    completed.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }

    for (auto& worker : workers)
    {
        worker.join();
    }

    VERIFY_ARE_EQUAL(kWorkerCount * kIterationsPerWorker, completed.load(std::memory_order_relaxed));
}

} } } } }
