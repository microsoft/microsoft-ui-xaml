// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// Built only with AllocationTagTracking=true. Replaces operator new and delete so that every block this module
// allocates is recorded in its own tag table. Over-aligned new and direct malloc calls are not recorded.

#include "pch.h"
#include <windows.h>
#include <malloc.h>
#include <new.h>
#include <new>

#define ALLOCATION_TAG_LAYER AllocationTagLayerXamlControls
#define ALLOCATION_TAG_LABEL "Microsoft.UI.Xaml.Controls"
#include "AllocationTagTable.inl"

namespace
{
    // The same retry rule as the CRT's operator new. The new-handler may throw.
    void* AllocateTagged(size_t size, const void* caller)
    {
        for (;;)
        {
            if (void* const block = malloc(size))
            {
                AllocationTags::Add(block, size, caller);
                return block;
            }
            // Same as _callnewh. That is extern "C", so /EHsc assumes it cannot throw and would drop the catch below.
            const _PNH handler = _query_new_handler();
            if (!handler || handler(size) == 0)
            {
                return nullptr;
            }
        }
    }

    void* AllocateTaggedNoThrow(size_t size, const void* caller) noexcept
    {
        try
        {
            return AllocateTagged(size, caller);
        }
        catch (...)
        {
            return nullptr;
        }
    }

    // The CRT reports a size of SIZE_MAX, which is how the compiler marks an overflowed array size, differently.
    [[noreturn]] void ThrowAllocationFailure(size_t size)
    {
        if (size == SIZE_MAX)
        {
            throw std::bad_array_new_length();
        }
        throw std::bad_alloc();
    }

    void FreeTagged(void* block) noexcept
    {
        AllocationTags::Remove(block);
        free(block);
    }
}

#pragma warning(push)
#pragma warning(disable : 28251) // SAL differs from the CRT's declarations

__declspec(allocator) __declspec(noinline) void* __cdecl operator new(size_t size)
{
    void* const block = AllocateTagged(size, _ReturnAddress());
    if (!block)
    {
        ThrowAllocationFailure(size);
    }
    return block;
}

__declspec(allocator) __declspec(noinline) void* __cdecl operator new[](size_t size)
{
    void* const block = AllocateTagged(size, _ReturnAddress());
    if (!block)
    {
        ThrowAllocationFailure(size);
    }
    return block;
}

__declspec(allocator) __declspec(noinline) void* __cdecl operator new(size_t size, const std::nothrow_t&) noexcept
{
    return AllocateTaggedNoThrow(size, _ReturnAddress());
}

__declspec(allocator) __declspec(noinline) void* __cdecl operator new[](size_t size, const std::nothrow_t&) noexcept
{
    return AllocateTaggedNoThrow(size, _ReturnAddress());
}

void __cdecl operator delete(void* block) noexcept { FreeTagged(block); }
void __cdecl operator delete[](void* block) noexcept { FreeTagged(block); }
void __cdecl operator delete(void* block, size_t) noexcept { FreeTagged(block); }
void __cdecl operator delete[](void* block, size_t) noexcept { FreeTagged(block); }
void __cdecl operator delete(void* block, const std::nothrow_t&) noexcept { FreeTagged(block); }
void __cdecl operator delete[](void* block, const std::nothrow_t&) noexcept { FreeTagged(block); }

#pragma warning(pop)
