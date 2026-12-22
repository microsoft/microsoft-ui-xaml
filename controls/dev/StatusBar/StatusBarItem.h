// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "StatusBarItem.g.h"

class StatusBarItem :
    public ReferenceTracker<StatusBarItem, winrt::implementation::StatusBarItemT>
{
public:
    StatusBarItem();
    ~StatusBarItem() {}
};
