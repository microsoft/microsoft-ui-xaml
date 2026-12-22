// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "GroupBox.h"
#include "RuntimeProfiler.h"

GroupBox::GroupBox()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_GroupBox);

    SetDefaultStyleKey(this);
}

void GroupBox::OnApplyTemplate()
{
    UpdateHeaderVisibility();
}

void GroupBox::OnHeaderPropertyChanged(const winrt::DependencyPropertyChangedEventArgs&)
{
    UpdateHeaderVisibility();
}

void GroupBox::OnHeaderTemplatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs&)
{
    UpdateHeaderVisibility();
}

void GroupBox::OnHeaderTemplateSelectorPropertyChanged(const winrt::DependencyPropertyChangedEventArgs&)
{
    UpdateHeaderVisibility();
}

void GroupBox::UpdateHeaderVisibility()
{
    bool hasHeader = false;

    if (auto const header = Header())
    {
        if (auto const headerString = header.try_as<winrt::IReference<winrt::hstring>>())
        {
            hasHeader = !headerString.Value().empty();
        }
        else
        {
            hasHeader = true;
        }
    }

    if (!hasHeader)
    {
        hasHeader = HeaderTemplate() != nullptr || HeaderTemplateSelector() != nullptr;
    }

    winrt::VisualStateManager::GoToState(*this, hasHeader ? L"HasHeader" : L"NoHeader", false);
}
