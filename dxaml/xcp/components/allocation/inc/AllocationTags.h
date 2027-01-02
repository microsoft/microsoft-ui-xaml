// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Records every live allocation in a table that a profiler can read from outside the process.
// Built only with the MSBuild property AllocationTagTracking=true; otherwise the macros below expand to nothing.

#ifdef ALLOCATION_TAG_TRACKING

#ifndef _WIN64
#error AllocationTagTracking supports 64-bit builds only.
#endif

#include "AllocationTagFormat.h"
#include <intrin.h>
#include <stddef.h>

namespace AllocationTags
{
    // Call after a successful allocation. caller is normally _ReturnAddress() of the hooked function;
    // null means the place that calls Add. name must be a string literal.
    void Add(const void* address, size_t size, const void* caller, uint64_t kind = ALLOCATION_TAG_KIND_HEAP,
        const char* name = nullptr, uint32_t poolTag = 0) noexcept;

    // Call before the block is released; afterwards another thread may already own the address.
    // Returns the removed entry (address 0 if none) so a failed realloc can put it back.
    AllocationTagEntry Remove(const void* address) noexcept;
    void Restore(const AllocationTagEntry& entry) noexcept;

    void Stop() noexcept;
    void SetHeap(const void* heap, bool isPrivate) noexcept;
}

// For code that allocates directly from the CRT or the OS.
#define ALLOCATION_TAG_ADD(address, size, kind, name) ::AllocationTags::Add(address, size, nullptr, kind, name)
#define ALLOCATION_TAG_REMOVE(address) ::AllocationTags::Remove(address)

// For allocator functions, so that the recorded site is their caller.
#define ALLOCATION_TAG_NOINLINE __declspec(noinline)
#define ALLOCATION_TAG_NOINLINE_OR(specifier) __declspec(noinline)
#define ALLOCATION_TAG_CALLER_PARAMETER , const void* caller
#define ALLOCATION_TAG_CALLER_ARGUMENT , caller
#define ALLOCATION_TAG_RETURN_ADDRESS , _ReturnAddress()

#else

#define ALLOCATION_TAG_ADD(address, size, kind, name) ((void)0)
#define ALLOCATION_TAG_REMOVE(address) ((void)0)
#define ALLOCATION_TAG_NOINLINE
#define ALLOCATION_TAG_NOINLINE_OR(specifier) specifier
#define ALLOCATION_TAG_CALLER_PARAMETER
#define ALLOCATION_TAG_CALLER_ARGUMENT
#define ALLOCATION_TAG_RETURN_ADDRESS

#endif
