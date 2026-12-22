// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "StatusBar.h"
#include "StatusBarItem.h"
#include "RuntimeProfiler.h"

StatusBar::StatusBar()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_StatusBar);

    SetDefaultStyleKey(this);
}

// IItemsControlOverrides

winrt::DependencyObject StatusBar::GetContainerForItemOverride()
{
    return winrt::make<StatusBarItem>();
}

bool StatusBar::IsItemItsOwnContainerOverride(winrt::IInspectable const& item)
{
    return static_cast<bool>(item.try_as<winrt::StatusBarItem>());
}
