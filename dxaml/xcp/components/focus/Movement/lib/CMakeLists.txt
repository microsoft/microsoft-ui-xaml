# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(FocusMovement
    OUTPUT_NAME Microsoft.UI.Xaml.Focus.FocusMovement
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/focus/XYFocus/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
    SOURCES
        ../FocusMovement.cpp
)
