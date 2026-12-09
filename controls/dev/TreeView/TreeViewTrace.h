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