# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(ThemingInterop
    OUTPUT_NAME Microsoft.UI.Xaml.ThemingInterop
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/DesktopUtility/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theminginterop/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
    SOURCES
        ../SystemThemingInterop.cpp
)
