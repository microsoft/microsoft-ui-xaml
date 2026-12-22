// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "GroupBox.g.h"
#include "GroupBox.properties.h"

class GroupBox :
    public ReferenceTracker<GroupBox, winrt::implementation::GroupBoxT>,
    public GroupBoxProperties
{
public:
    GroupBox();
    ~GroupBox() {}

    // IFrameworkElement
    void OnApplyTemplate();

    void OnHeaderPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnHeaderTemplatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnHeaderTemplateSelectorPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

private:
    void UpdateHeaderVisibility();
};
