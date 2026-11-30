# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Theming
    OUTPUT_NAME Microsoft.UI.Xaml.Theming
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theminginterop/inc"
    SOURCES
        ../FrameworkTheming.cpp
        ../ThemeResource.cpp
        ../ThemeWalkResourceCache.cpp
)
