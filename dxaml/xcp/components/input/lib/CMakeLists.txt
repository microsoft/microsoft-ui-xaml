# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Input
    OUTPUT_NAME Microsoft.UI.Xaml.Input
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/input/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/XboxUtility/inc"
    SOURCES
        RemapVirtualKey.cpp
        KeyboardUtility.cpp
)
