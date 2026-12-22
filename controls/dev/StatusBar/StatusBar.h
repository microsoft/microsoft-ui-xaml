// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "StatusBar.g.h"

class StatusBar :
    public ReferenceTracker<StatusBar, winrt::implementation::StatusBarT>
{
public:
    StatusBar();
    ~StatusBar() {}

    // IItemsControlOverrides
    winrt::DependencyObject GetContainerForItemOverride();
    bool IsItemItsOwnContainerOverride(winrt::IInspectable const& item);
};
