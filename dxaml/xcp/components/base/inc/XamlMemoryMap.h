// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Capture-time list of live XAML objects and the memory they own or use, sent as ETW events on request.
// The events are described in MemoryMapEvents.h. Built only with AllocationTagTracking.

#ifdef ALLOCATION_TAG_TRACKING

#include "MemoryMapEvents.h"

namespace XamlMemoryMap
{
    // Memory for the map's own data. XAML's operator new ends the process when memory runs out, even in its nothrow
    // form, but a snapshot must not. These blocks also stay out of the tag table. Returns null on failure.
    inline void* TryAllocate(size_t size) noexcept { return ::HeapAlloc(::GetProcessHeap(), 0, size); }
    inline void Free(_In_opt_ void* memory) noexcept { ::HeapFree(::GetProcessHeap(), 0, memory); }

    // Queues a walk of this core's objects to its UI thread. Called on any thread, with the registry lock held.
    using PostFunction = HRESULT (*)(_In_ void* core, uint64_t rundownId);

    // Called on the core's UI thread. Pause and Unregister answer for requests that have not run yet. A paused core
    // answers new requests at once, until it is registered again.
    void Register(_In_ void* core, _In_ PostFunction post) noexcept;
    void Pause(_In_ void* core) noexcept;
    void Unregister(_In_ void* core) noexcept;

    // Called from the ETW provider callback, on any thread. Never touches a XAML object.
    void RequestRundown(uint64_t keywords) noexcept;

    // Finds the part of an image URI that events may carry: the file name for ms-appx, otherwise only the scheme.
    // The result points into the text, or at a literal.
    void GetImageName(
        _In_reads_(length) const wchar_t* uri,
        size_t length,
        _Out_ const wchar_t** name,
        _Out_ size_t* nameLength) noexcept;

    // Copies text into an event string, cut to the contract's limit.
    void CopyText(
        _In_reads_opt_(length) const wchar_t* text,
        size_t length,
        _Out_writes_z_(MEMORY_MAP_MAX_STRING + 1) wchar_t* result) noexcept;

    // One UI thread's answer to one request. Sends Start when created and End when destroyed.
    class Rundown
    {
    public:
        Rundown(_In_ void* core, uint64_t rundownId) noexcept;
        ~Rundown();
        Rundown(const Rundown&) = delete;
        Rundown& operator=(const Rundown&) = delete;

        // False if the request was already answered or nobody listens any more.
        bool ShouldRun() const noexcept { return m_run; }

        // True once the walk has used up its time. It must then stop.
        bool IsOverLimit() noexcept;
        void Fail(HRESULT hr) noexcept;

        void Object(
            _In_ const void* object,
            MemoryMapObjectKind kind,
            _In_reads_opt_(typeNameLength) const wchar_t* typeName,
            size_t typeNameLength,
            _In_reads_opt_(nameLength) const wchar_t* name,
            size_t nameLength,
            bool shared,
            uint64_t peerId) noexcept;
        void Block(_In_ const void* object, _In_ const void* address, uint64_t size, MemoryMapBlockRole role) noexcept;
        void Link(_In_ const void* from, _In_ const void* to, MemoryMapLinkKind kind, bool owns) noexcept;

    private:
        const uint64_t m_id;
        const uint64_t m_target;
        uint64_t m_deadline = 0;
        uint32_t m_objects = 0;
        uint32_t m_blocks = 0;
        uint32_t m_links = 0;
        MemoryMapEndStatus m_status = MemoryMapEndComplete;
        HRESULT m_hr = S_OK;
        bool m_claimed = false;
        bool m_run = false;
    };
}

// Adds the core to the registry above. Implemented next to the tree walk.
class CCoreServices;
void XamlMemoryMapRegisterCore(_In_ CCoreServices* core) noexcept;

// The dispatcher message that asks for a walk; wParam is the rundown ID. It's one of CXcpDispatcher's private messages,
// but only these builds have it, so it isn't in the list in winpal.h.
constexpr unsigned int XamlMemoryMapMessage = 0x0400 /* WM_USER */ + 17;

// Handles that message on the UI thread. A request that was already answered is ignored.
void XamlMemoryMapRunWalk(_In_ CCoreServices* core, uint64_t rundownId) noexcept;

#endif
