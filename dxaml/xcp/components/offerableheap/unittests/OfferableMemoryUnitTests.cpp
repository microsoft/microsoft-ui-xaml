// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "OfferableMemory.h"
#include "OfferableMemoryUnitTests.h"

#ifdef ALLOCATION_TAG_TRACKING
#include <AllocationTags.h>
#include <cstring>
#include <memory>
extern "C" IMAGE_DOS_HEADER __ImageBase;
#endif

extern void SetOfferableHeapFailurePercentage(uint32_t failPercent);

namespace Windows { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace OfferableHeap {

void OfferableMemoryUnitTests::MultipleAllocationsWrite()
{
    uint32_t allocationSizes[] =
    {
        1,
        10,
        100,
        1000,
        10000,
        100000,
        1000000
    };

    for (auto &size : allocationSizes)
    {
        OfferableMemory memory(size);
        memset(memory.GetBuffer(), 1, memory.GetSize());
    }
}

void OfferableMemoryUnitTests::OfferReclaim()
{
    uint32_t allocationSizes[] =
    {
        1,
        10,
        100,
        1000,
        10000,
        100000,
        1000000
    };
    
    SYSTEM_INFO sysinfo;
    GetSystemInfo (&sysinfo);
    uint32_t page_size = sysinfo.dwPageSize;

    for (auto &size : allocationSizes)
    {
        OfferableMemory memory(size);
        uint32_t num_pages = memory.GetRoundedSize() / page_size;
        auto statusWrite = WriteOnEachPage(memory.GetBuffer(), num_pages, page_size, 0xf00d);
        if (statusWrite != STATUS_SUCCESS)
        {      
            WEX::Logging::Log::Error(L"Write on each page not successful");
            VERIFY_ARE_EQUAL(statusWrite, STATUS_SUCCESS);
            
        }
        memory.Offer();
        VERIFY_IS_FALSE(memory.Reclaim());
        VERIFY_IS_TRUE(CheckValueOnEachPage(memory.GetBuffer(), num_pages, page_size, 0xf00d));
        memset(memory.GetBuffer(), 1, memory.GetSize());
    }
}

#ifdef ALLOCATION_TAG_TRACKING
void OfferableMemoryUnitTests::TagsRecordReservationUntilRelease()
{
    const auto header = reinterpret_cast<const AllocationTagHeader*>(
        GetProcAddress(reinterpret_cast<HMODULE>(&__ImageBase), ALLOCATION_TAG_EXPORT_NAME));
    VERIFY_IS_NOT_NULL(header);

    const auto find = [header](const void* address, AllocationTagEntry& found)
    {
        uint32_t matches = 0;
        for (uint32_t s = 0; s < header->shardCount; ++s)
        {
            const auto& shard = *reinterpret_cast<const AllocationTagShard*>(
                reinterpret_cast<const char*>(header) + header->headerSize + size_t{ header->shardStride } * s);
            const AllocationTagBuffer& buffer = shard.buffers[shard.active];
            const auto entries = reinterpret_cast<const AllocationTagEntry*>(buffer.entries);
            for (uint32_t i = 0; entries && i < buffer.capacity; ++i)
            {
                if ((entries[i].address & ALLOCATION_TAG_ADDRESS_MASK) == reinterpret_cast<uint64_t>(address))
                {
                    found = entries[i];
                    ++matches;
                }
            }
        }
        return matches;
    };

    for (const uint32_t size : { 1u, 4096u, 4097u, 1000000u })
    {
        auto memory = std::make_unique<OfferableMemory>(size);
        const void* const buffer = memory->GetBuffer();

        const auto verifyRecorded = [&]
        {
            AllocationTagEntry entry = {};
            VERIFY_ARE_EQUAL(1u, find(buffer, entry));
            VERIFY_ARE_EQUAL(ALLOCATION_TAG_KIND_VIRTUAL, entry.address & ALLOCATION_TAG_KIND_MASK);
            VERIFY_ARE_EQUAL(memory->GetRoundedSize(), entry.size);
            VERIFY_IS_TRUE((entry.address & ALLOCATION_TAG_SITE_INDEXED) != 0);
            const AllocationTagSite& site = reinterpret_cast<const AllocationTagSite*>(header->sites)[entry.site];
            VERIFY_ARE_EQUAL(0, strcmp("OfferableMemory", reinterpret_cast<const char*>(site.name)));
        };

        verifyRecorded();
        memory->Offer();
        verifyRecorded();
        memory->Reclaim();
        verifyRecorded();

        memory.reset();
        AllocationTagEntry entry = {};
        VERIFY_ARE_EQUAL(0u, find(buffer, entry));
    }
}
#endif

// This function writes Value on each page of the given virtual memory region.
NTSTATUS OfferableMemoryUnitTests::WriteOnEachPage(_In_ LPVOID BaseAddress, _In_ ULONG NumberOfPages, _In_ ULONG PageSize, _In_ ULONG Value)
{
    volatile ULONG_PTR* Ptr;
    SIZE_T Offset = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    for (ULONG i = 0; i < NumberOfPages; i++)
    {
        Ptr = (volatile ULONG_PTR*)((ULONG_PTR)BaseAddress + Offset);
        __try {
            *Ptr = Value;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            Status = GetExceptionCode();
            if (STATUS_ACCESS_VIOLATION != Status)
            {
                WEX::Logging::Log::Error(L"Exception which is not status access violation in writing value. Maybe it is a read/write issue");
            }
            else
            {
                WEX::Logging::Log::Error(L"Exception due to status access violation in writing value");
            }
            return Status;
        }
        Offset += PageSize;
    }

    return Status;
}



// This function compares first ULONG value of each page to ExpectedValue.
// returns true if value of each page is same as ExpectedValue, false otherwise
bool OfferableMemoryUnitTests::CheckValueOnEachPage(_In_ LPVOID BaseAddress, _In_ ULONG NumberOfPages, _In_ ULONG PageSize, _In_ ULONG ExpectedValue)
{
    SIZE_T Offset = 0;
    volatile ULONG_PTR* Ptr;
    NTSTATUS Status = STATUS_SUCCESS;

    for (ULONG i = 0; i < NumberOfPages; i++) {
        Ptr = (volatile ULONG_PTR*)((ULONG_PTR)BaseAddress + Offset);

        __try {
            // because of non stack unwinding constraint imposed by __try, LOG_OUTPUT cannot be called here to print values
            if ((*Ptr) != ExpectedValue)
            {
                WEX::Logging::Log::Error(L"Checked value mismatch : checked value is different from expected value");
                return false;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            Status = GetExceptionCode();
            if (STATUS_ACCESS_VIOLATION != Status) {
                WEX::Logging::Log::Error(L"Exception which is not status access violation. Maybe it is a read/write issue");
            }
            else
            {
                WEX::Logging::Log::Error(L"Unable to write due to status access violation");
            }
            return false;
        }
        Offset += PageSize;
    }

    return true;
}

} } } } } }
