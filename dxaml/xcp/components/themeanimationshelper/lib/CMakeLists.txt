# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(ThemeAnimationsHelper
    OUTPUT_NAME Microsoft.UI.Xaml.ThemeAnimationsHelper
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/themeanimationshelper/inc"
    SOURCES
        ThemeAnimationsHelper.cpp
)
