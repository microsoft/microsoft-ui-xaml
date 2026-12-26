# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(RuntimeEnabledFeatures
    OUTPUT_NAME Microsoft.UI.Xaml.RuntimeEnabledFeatures
    SOURCES
        ../RuntimeEnabledFeatures.cpp
        ../RuntimeFeatureData.cpp
        ../PerfOptIn.cpp
        ../OptionalChangeState.cpp
)
