# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(StaticPal
    OUTPUT_NAME Microsoft.UI.Xaml.StaticPal
    SOURCES
        ../Threading.cpp
        ../XamlBehaviorMode.cpp
)

target_include_directories(StaticPal PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/DesktopUtility/inc"
)
