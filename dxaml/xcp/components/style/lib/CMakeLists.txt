# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Style
    OUTPUT_NAME Microsoft.UI.Xaml.Style
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/style/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/objectWriter/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/parser/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
    SOURCES
        ../OptimizedStyle.cpp
        ../Style.cpp
)
