// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include "UniformGrid.g.h"
#include "UniformGrid.properties.h"

class UniformGrid :
    public ReferenceTracker<UniformGrid, winrt::implementation::UniformGridT>,
    public UniformGridProperties
{
public:
    void OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args);

    winrt::Size MeasureOverride(winrt::Size const& availableSize);
    winrt::Size ArrangeOverride(winrt::Size const& finalSize);

private:
    void UpdateComputedValues();

    int m_rows{ 0 };
    int m_columns{ 0 };
    int m_firstColumn{ 0 };
};
