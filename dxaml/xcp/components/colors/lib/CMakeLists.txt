# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Colors
    OUTPUT_NAME Microsoft.UI.Xaml.Colors
    SOURCES
        pixelformatutils.cpp
        GammaLUTs.cpp
        ColorConversions.cpp
)

target_include_directories(Colors PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
)
