# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Scaling
    OUTPUT_NAME Microsoft.UI.Xaml.Scaling
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
    SOURCES
        RootScale.cpp
        CoreWindowRootScale.cpp
        Transforms.cpp
        XamlIslandRootScale.cpp
)
