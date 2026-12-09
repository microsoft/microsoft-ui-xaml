# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(DesktopUtility
    OUTPUT_NAME Microsoft.UI.Xaml.DesktopUtility
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/DesktopUtility/inc"
    SOURCES
        ../DesktopUtility.cpp
)
