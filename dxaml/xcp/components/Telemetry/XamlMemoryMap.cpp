// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlProfilerTracing.h"
#include "XamlMemoryMap.h"

#ifdef ALLOCATION_TAG_TRACKING

namespace
{
    // The UI thread is held for at most 2 seconds. The walk stops 200 ms before that, which leaves time to free its containers
    // and send End.
    constexpr uint64_t s_timeLimitMs = 1800;
    constexpr wchar_t s_ellipsis = 0x2026;

    // One entry per UI thread. A bit in pending means the walk for that slot has been posted but has not run.
    struct Target
    {
        void* core;
        XamlMemoryMap::PostFunction post;
        uint32_t threadId;
        uint32_t pending;
        bool paused;
        Target* next;
    };

    struct Slot
    {
        uint64_t rundownId;
        uint32_t remaining; // targets that have not finished
    };

    // Plain data, so there is nothing to destroy at process exit.
    wil::srwlock g_lock;
    Target* g_targets = nullptr;
    Slot g_slots[MEMORY_MAP_MAX_PENDING]{};
    uint32_t g_lastRundown = 0;

    // UI threads that could not be registered. They are announced but never answer, so the snapshot is partial.
    uint32_t g_unregistered = 0;
    thread_local bool t_isUnregistered = false;

    bool IsListening() noexcept
    {
        return TraceLoggingProviderEnabled(XamlProfilerLogging::Provider(), WINEVENT_LEVEL_INFO, MEMORY_MAP_KEYWORD);
    }

    void WriteEnd(
        uint64_t rundownId,
        uint64_t targetId,
        uint32_t objects,
        uint32_t blocks,
        uint32_t links,
        MemoryMapEndStatus status,
        HRESULT hr) noexcept
    {
        TraceLoggingWrite(
            XamlProfilerLogging::Provider(),
            "MemoryMapEnd",
            TraceLoggingLevel(WINEVENT_LEVEL_INFO),
            TraceLoggingKeyword(MEMORY_MAP_KEYWORD),
            TraceLoggingUInt64(rundownId, "RundownId"),
            TraceLoggingUInt64(targetId, "TargetId"),
            TraceLoggingUInt32(objects, "Objects"),
            TraceLoggingUInt32(blocks, "Blocks"),
            TraceLoggingUInt32(links, "Links"),
            TraceLoggingUInt32(0, "Textures"),
            TraceLoggingUInt32(status, "Status"),
            TraceLoggingInt32(hr, "HResult"));
    }

    void WriteAnnounce(uint64_t rundownId, uint32_t targets, MemoryMapAnnounceStatus status) noexcept
    {
        TraceLoggingWrite(
            XamlProfilerLogging::Provider(),
            "MemoryMapAnnounce",
            TraceLoggingLevel(WINEVENT_LEVEL_INFO),
            TraceLoggingKeyword(MEMORY_MAP_KEYWORD),
            TraceLoggingUInt32(MEMORY_MAP_VERSION, "Version"),
            TraceLoggingUInt64(rundownId, "RundownId"),
            TraceLoggingUInt32(MemoryMapLayerXaml, "Layer"),
            TraceLoggingWideString(L"Microsoft.ui.xaml.dll", "Producer"),
            TraceLoggingUInt32(targets, "Targets"),
            TraceLoggingUInt32(status, "Status"));
    }

    // Requires g_lock.
    Slot* FindSlot(uint64_t rundownId) noexcept
    {
        for (Slot& slot : g_slots)
        {
            if (slot.remaining != 0 && slot.rundownId == rundownId)
            {
                return &slot;
            }
        }
        return nullptr;
    }

    uint32_t BitOf(const Slot& slot) noexcept
    {
        return 1u << static_cast<uint32_t>(&slot - g_slots);
    }

    // Requires g_lock. The walks this thread still owes will not run, or will find nothing to claim.
    void AnswerPending(_Inout_ Target* target) noexcept
    {
        for (Slot& slot : g_slots)
        {
            if (target->pending & BitOf(slot))
            {
                slot.remaining--;
                WriteEnd(slot.rundownId, target->threadId, 0, 0, 0, MemoryMapEndTargetClosed, S_OK);
            }
        }
        target->pending = 0;
    }

    // Requires g_lock.
    void SetUnregistered(bool value) noexcept
    {
        if (t_isUnregistered != value)
        {
            t_isUnregistered = value;
            g_unregistered += value ? 1 : -1;
        }
    }

    bool IsScheme(_In_reads_(length) const wchar_t* text, size_t length) noexcept
    {
        for (size_t i = 0; i < length; i++)
        {
            const wchar_t c = text[i];
            const bool isLetter = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
            const bool isOther = (c >= L'0' && c <= L'9') || c == L'+' || c == L'-' || c == L'.';
            if (!isLetter && (i == 0 || !isOther))
            {
                return false;
            }
        }
        return length != 0;
    }
}

namespace XamlMemoryMap
{
    void Register(_In_ void* core, _In_ PostFunction post) noexcept
    {
        auto lock = g_lock.lock_exclusive();
        for (Target* target = g_targets; target; target = target->next)
        {
            if (target->core == core)
            {
                target->paused = false;
                return;
            }
        }

        void* memory = TryAllocate(sizeof(Target));
        SetUnregistered(memory == nullptr);
        if (memory)
        {
            g_targets = ::new (memory) Target{ core, post, ::GetCurrentThreadId(), 0, false, g_targets };
        }
    }

    void Pause(_In_ void* core) noexcept
    {
        auto lock = g_lock.lock_exclusive();
        for (Target* target = g_targets; target; target = target->next)
        {
            if (target->core == core)
            {
                AnswerPending(target);
                target->paused = true;
            }
        }
    }

    void Unregister(_In_ void* core) noexcept
    {
        auto lock = g_lock.lock_exclusive();
        SetUnregistered(false);
        for (Target** link = &g_targets; *link; link = &(*link)->next)
        {
            Target* target = *link;
            if (target->core == core)
            {
                *link = target->next;
                AnswerPending(target);
                Free(target);
                return;
            }
        }
    }

    void RequestRundown(uint64_t keywords) noexcept
    {
        if ((keywords & MEMORY_MAP_KEYWORD) == 0)
        {
            return;
        }

        auto lock = g_lock.lock_exclusive();
        const uint64_t rundownId = (static_cast<uint64_t>(MEMORY_MAP_PRODUCER_XAML) << 32) | ++g_lastRundown;

        Slot* freeSlot = nullptr;
        for (Slot& slot : g_slots)
        {
            if (slot.remaining == 0)
            {
                freeSlot = &slot;
                break;
            }
        }
        if (!freeSlot)
        {
            WriteAnnounce(rundownId, 0, MemoryMapAnnounceTooMany);
            return;
        }

        uint32_t targets = 0;
        for (const Target* target = g_targets; target; target = target->next)
        {
            targets++;
        }

        WriteAnnounce(rundownId, targets + g_unregistered, MemoryMapAnnounceAccepted);
        *freeSlot = { rundownId, targets };

        for (Target* target = g_targets; target; target = target->next)
        {
            if (target->paused)
            {
                freeSlot->remaining--;
                WriteEnd(rundownId, target->threadId, 0, 0, 0, MemoryMapEndTargetClosed, S_OK);
                continue;
            }

            target->pending |= BitOf(*freeSlot);
            const HRESULT hr = target->post(target->core, rundownId);
            if (FAILED(hr))
            {
                target->pending &= ~BitOf(*freeSlot);
                freeSlot->remaining--;
                WriteEnd(rundownId, target->threadId, 0, 0, 0, MemoryMapEndPostFailed, hr);
            }
        }
    }

    void GetImageName(
        _In_reads_(length) const wchar_t* uri,
        size_t length,
        _Out_ const wchar_t** name,
        _Out_ size_t* nameLength) noexcept
    {
        *name = L"stream:";
        *nameLength = 7;
        if (length == 0)
        {
            return;
        }

        size_t colon = 0;
        while (colon < length && uri[colon] != L':')
        {
            colon++;
        }
        if (colon == length || !IsScheme(uri, colon))
        {
            *name = L"";
            *nameLength = 0;
            return;
        }
        if (colon == 1)
        {
            // A drive letter.
            *name = L"file:";
            *nameLength = 5;
            return;
        }

        constexpr wchar_t packageScheme[] = L"ms-appx";
        if (colon != ARRAYSIZE(packageScheme) - 1 || _wcsnicmp(uri, packageScheme, colon) != 0)
        {
            *name = uri;
            *nameLength = colon + 1;
            return;
        }

        size_t start = colon + 1;
        size_t end = start;
        for (; end < length && uri[end] != L'?' && uri[end] != L'#'; end++)
        {
            if (uri[end] == L'/' || uri[end] == L'\\')
            {
                start = end + 1;
            }
        }
        *name = uri + start;
        *nameLength = end - start;
    }

    void CopyText(
        _In_reads_opt_(length) const wchar_t* text,
        size_t length,
        _Out_writes_z_(MEMORY_MAP_MAX_STRING + 1) wchar_t* result) noexcept
    {
        size_t count = text ? length : 0;
        const bool cut = count > MEMORY_MAP_MAX_STRING;
        if (cut)
        {
            count = MEMORY_MAP_MAX_STRING - 1;
            if (IS_HIGH_SURROGATE(text[count - 1]))
            {
                count--;
            }
        }
        if (count != 0)
        {
            memcpy(result, text, count * sizeof(wchar_t));
        }
        if (cut)
        {
            result[count++] = s_ellipsis;
        }
        result[count] = L'\0';
    }

    Rundown::Rundown(_In_ void* core, uint64_t rundownId) noexcept
        : m_id(rundownId)
        , m_target(::GetCurrentThreadId())
    {
        {
            auto lock = g_lock.lock_exclusive();
            Slot* slot = FindSlot(rundownId);
            for (Target* target = g_targets; slot && target; target = target->next)
            {
                if (target->core == core && (target->pending & BitOf(*slot)))
                {
                    target->pending &= ~BitOf(*slot);
                    m_claimed = true;
                }
            }
        }

        m_run = m_claimed && IsListening();
        if (m_run)
        {
            m_deadline = ::GetTickCount64() + s_timeLimitMs;
            TraceLoggingWrite(
                XamlProfilerLogging::Provider(),
                "MemoryMapStart",
                TraceLoggingLevel(WINEVENT_LEVEL_INFO),
                TraceLoggingKeyword(MEMORY_MAP_KEYWORD),
                TraceLoggingUInt32(MEMORY_MAP_VERSION, "Version"),
                TraceLoggingUInt64(m_id, "RundownId"),
                TraceLoggingUInt32(MemoryMapLayerXaml, "Layer"),
                TraceLoggingUInt64(m_target, "TargetId"),
                TraceLoggingUInt32(static_cast<uint32_t>(m_target), "ThreadId"));
        }
    }

    Rundown::~Rundown()
    {
        if (m_run)
        {
            IsOverLimit();
            WriteEnd(m_id, m_target, m_objects, m_blocks, m_links, m_status, m_hr);
        }
        if (m_claimed)
        {
            auto lock = g_lock.lock_exclusive();
            if (Slot* slot = FindSlot(m_id))
            {
                slot->remaining--;
            }
        }
    }

    bool Rundown::IsOverLimit() noexcept
    {
        if (m_status == MemoryMapEndComplete && ::GetTickCount64() > m_deadline)
        {
            m_status = MemoryMapEndLimit;
        }
        return m_status == MemoryMapEndLimit;
    }

    void Rundown::Fail(HRESULT hr) noexcept
    {
        m_status = MemoryMapEndFailed;
        m_hr = hr;
    }

    void Rundown::Object(
        _In_ const void* object,
        MemoryMapObjectKind kind,
        _In_reads_opt_(typeNameLength) const wchar_t* typeName,
        size_t typeNameLength,
        _In_reads_opt_(nameLength) const wchar_t* name,
        size_t nameLength,
        bool shared,
        uint64_t peerId) noexcept
    {
        wchar_t typeText[MEMORY_MAP_MAX_STRING + 1];
        wchar_t nameText[MEMORY_MAP_MAX_STRING + 1];
        CopyText(typeName, typeNameLength, typeText);
        CopyText(name, nameLength, nameText);

        m_objects++;
        TraceLoggingWrite(
            XamlProfilerLogging::Provider(),
            "MemoryMapObject",
            TraceLoggingLevel(WINEVENT_LEVEL_INFO),
            TraceLoggingKeyword(MEMORY_MAP_KEYWORD),
            TraceLoggingUInt64(m_id, "RundownId"),
            TraceLoggingUInt64(m_target, "TargetId"),
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(object), "ObjectId"),
            TraceLoggingUInt32(kind, "Kind"),
            TraceLoggingWideString(typeText, "TypeName"),
            TraceLoggingWideString(nameText, "Name"),
            TraceLoggingUInt32(shared ? 1u : 0u, "Shared"),
            TraceLoggingUInt64(peerId, "PeerId"));
    }

    void Rundown::Block(
        _In_ const void* object,
        _In_ const void* address,
        uint64_t size,
        MemoryMapBlockRole role) noexcept
    {
        m_blocks++;
        TraceLoggingWrite(
            XamlProfilerLogging::Provider(),
            "MemoryMapBlock",
            TraceLoggingLevel(WINEVENT_LEVEL_INFO),
            TraceLoggingKeyword(MEMORY_MAP_KEYWORD),
            TraceLoggingUInt64(m_id, "RundownId"),
            TraceLoggingUInt64(m_target, "TargetId"),
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(object), "ObjectId"),
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(address), "Address"),
            TraceLoggingUInt64(size, "Size"),
            TraceLoggingUInt32(role, "Role"));
    }

    void Rundown::Link(_In_ const void* from, _In_ const void* to, MemoryMapLinkKind kind, bool owns) noexcept
    {
        m_links++;
        TraceLoggingWrite(
            XamlProfilerLogging::Provider(),
            "MemoryMapLink",
            TraceLoggingLevel(WINEVENT_LEVEL_INFO),
            TraceLoggingKeyword(MEMORY_MAP_KEYWORD),
            TraceLoggingUInt64(m_id, "RundownId"),
            TraceLoggingUInt64(m_target, "TargetId"),
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(from), "FromId"),
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(to), "ToId"),
            TraceLoggingUInt32(kind, "Kind"),
            TraceLoggingUInt32(owns ? 1u : 0u, "Owns"));
    }
}

#endif
