# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Moco
    OUTPUT_NAME Microsoft.UI.Xaml.Components.Moco
    SOURCES
        LayoutStrategyBase.cpp
        StackingLayoutStrategyImpl.cpp
        WrappingLayoutStrategyImpl.cpp
        CalendarLayoutStrategyImpl.cpp
)
