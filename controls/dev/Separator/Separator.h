// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "Separator.g.h"
#include "Separator.properties.h"

class Separator :
    public ReferenceTracker<Separator, winrt::implementation::SeparatorT>,
    public SeparatorProperties
{
public:
    Separator();
    ~Separator() {}

    // IFrameworkElement
    void OnApplyTemplate();

    void OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

private:
    void UpdateVisualState(bool useTransitions);
};
