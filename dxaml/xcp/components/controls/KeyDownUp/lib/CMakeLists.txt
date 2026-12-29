# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(KeyDownUp
    OUTPUT_NAME Microsoft.UI.Xaml.Controls.KeyDownUp
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/controls/KeyDownUp/inc"
    SOURCES
        ../FocusPressState.cpp
)
