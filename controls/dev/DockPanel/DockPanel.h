// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "DockPanel.g.h"
#include "DockPanel.properties.h"

class DockPanel :
    public ReferenceTracker<DockPanel, winrt::implementation::DockPanelT>,
    public DockPanelProperties
{
public:
    void OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args);

    static void OnDockPropertyChanged(
        winrt::DependencyObject const& sender,
        winrt::DependencyPropertyChangedEventArgs const& args);

    winrt::Size MeasureOverride(winrt::Size const& availableSize);
    winrt::Size ArrangeOverride(winrt::Size const& finalSize);
};
