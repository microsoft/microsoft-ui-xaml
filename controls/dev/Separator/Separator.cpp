// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "Separator.h"
#include "RuntimeProfiler.h"

Separator::Separator()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_Separator);

    SetDefaultStyleKey(this);
}

void Separator::OnApplyTemplate()
{
    __super::OnApplyTemplate();

    UpdateVisualState(false /* useTransitions */);
}

void Separator::OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (args.Property() == s_OrientationProperty)
    {
        UpdateVisualState(true /* useTransitions */);
    }
}

void Separator::UpdateVisualState(bool useTransitions)
{
    winrt::VisualStateManager::GoToState(
        *this,
        Orientation() == winrt::Orientation::Vertical ? L"Vertical" : L"Horizontal",
        useTransitions);
}
