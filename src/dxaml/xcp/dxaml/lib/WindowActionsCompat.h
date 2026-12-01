// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <windows.h>
#include <cstddef>

// WinUser.h declares these types with WM_INTERCEPTED_WINDOW_ACTION in the GE SDK.
// Keep the runtime light-up available when compiling with the release branch's older SDK.
#ifndef WM_INTERCEPTED_WINDOW_ACTION

enum WINDOW_PLACEMENT_STATE
{
    WPS_NORMAL = 0,
    WPS_MAXIMIZED = 1,
    WPS_MINIMIZED = 2,
    WPS_ARRANGED = 3,
};

enum WINDOW_ACTION_KINDS
{
    WAK_NONE = 0,
    WAK_VISIBILITY = 0x0001,
    WAK_POSITION = 0x0002,
    WAK_SIZE = 0x0004,
    WAK_INSERT_AFTER = 0x0008,
    WAK_ACTIVATE = 0x0010,
    WAK_PLACEMENT_STATE = 0x0020,
    WAK_NORMAL_RECT = 0x0040,
    WAK_MOVE_TO_MONITOR = 0x0080,
    WAK_FIT_TO_MONITOR = 0x0100,
};
DEFINE_ENUM_FLAG_OPERATORS(WINDOW_ACTION_KINDS)

enum WINDOW_ACTION_MODIFIERS
{
    WAM_NONE = 0,
    WAM_FRAME_BOUNDS = 0x0001,
    WAM_RESTORE_TO_MAXIMIZED = 0x0040,
    WAM_RESTORE_TO_ARRANGED = 0x0080,
    WAM_WORK_AREA = 0x0100,
    WAM_DPI = 0x0200,
};
DEFINE_ENUM_FLAG_OPERATORS(WINDOW_ACTION_MODIFIERS)

struct WINDOW_ACTION
{
    WINDOW_ACTION_KINDS kinds;
    WINDOW_ACTION_MODIFIERS modifiers;
    BOOL visible;
    POINT position;
    SIZE size;
    HWND insertAfter;
    WINDOW_PLACEMENT_STATE placementState;
    RECT normalRect;
    RECT workArea;
    UINT dpi;
    POINT pointOnMonitor;
    UINT monitorTopologyId;
};

static_assert(sizeof(WINDOW_ACTION) == (sizeof(HWND) == 8 ? 96 : 84));
static_assert(alignof(WINDOW_ACTION) == alignof(HWND));
static_assert(sizeof(WINDOW_PLACEMENT_STATE) == 4);
static_assert(sizeof(WINDOW_ACTION_KINDS) == 4);
static_assert(sizeof(WINDOW_ACTION_MODIFIERS) == 4);
static_assert(offsetof(WINDOW_ACTION, insertAfter) == (sizeof(HWND) == 8 ? 32 : 28));
static_assert(offsetof(WINDOW_ACTION, monitorTopologyId) == (sizeof(HWND) == 8 ? 88 : 80));

#endif
