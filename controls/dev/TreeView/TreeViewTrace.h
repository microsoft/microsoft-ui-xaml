// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "MuxcTraceLogging.h"

// TreeView performance events on the Microsoft.UI.Xaml.Controls.Perf provider, keyword KEYWORD_TREEVIEW.
inline bool IsTreeViewPerfTracingEnabled()
{
    return g_IsPerfProviderEnabled &&
        g_PerfProviderLevel >= WINEVENT_LEVEL_INFO &&
        (g_PerfProviderMatchAnyKeyword & KEYWORD_TREEVIEW || g_PerfProviderMatchAnyKeyword == 0);
}

#define TREEVIEW_TRACE_PERF(eventName, opcode, ...) \
if (IsTreeViewPerfTracingEnabled()) \
{ \
    TraceLoggingWrite( \
        g_hPerfProvider, \
        eventName, \
        TraceLoggingLevel(WINEVENT_LEVEL_INFO), \
        TraceLoggingKeyword(KEYWORD_TREEVIEW), \
        TraceLoggingOpcode(opcode), \
        __VA_ARGS__); \
}

namespace TreeViewTrace
{
    // Time and calls spent in ViewModel's children-changed handler on this thread, which updates the rows when a
    // node's children change. Counted only while the events are enabled. An operation's Stop event reports the
    // difference from its Start.
    inline thread_local uint64_t s_rowUpdateTicks{};
    inline thread_local uint32_t s_rowUpdateCount{};
    inline thread_local uint32_t s_rowUpdateDepth{};

    inline uint64_t Now() noexcept
    {
        LARGE_INTEGER value;
        QueryPerformanceCounter(&value);
        return static_cast<uint64_t>(value.QuadPart);
    }

    inline double TicksToMs(uint64_t ticks) noexcept
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        return static_cast<double>(ticks) * 1000.0 / static_cast<double>(frequency.QuadPart);
    }

    struct RowUpdates
    {
        uint64_t Ticks{};
        uint32_t Count{};

        static RowUpdates Current() noexcept
        {
            return { s_rowUpdateTicks, s_rowUpdateCount };
        }
    };

    // Times one call of ViewModel's children-changed handler. Nested calls are part of the outer one.
    class RowUpdateScope
    {
    public:
        RowUpdateScope() noexcept
        {
            if (IsTreeViewPerfTracingEnabled())
            {
                m_entered = true;
                if (s_rowUpdateDepth++ == 0)
                {
                    m_start = Now();
                }
            }
        }

        ~RowUpdateScope() noexcept
        {
            if (m_entered)
            {
                s_rowUpdateDepth--;
                if (m_start != 0)
                {
                    s_rowUpdateTicks += Now() - m_start;
                    s_rowUpdateCount++;
                }
            }
        }

        RowUpdateScope(const RowUpdateScope&) = delete;
        RowUpdateScope& operator=(const RowUpdateScope&) = delete;

    private:
        bool m_entered{};
        uint64_t m_start{};
    };
}
