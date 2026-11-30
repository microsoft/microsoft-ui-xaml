# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(XYFocus
    OUTPUT_NAME Microsoft.UI.Xaml.Focus.XYFocus
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/focus/XYFocus/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/pal/win/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
    SOURCES
        ../XYFocus.cpp
        ../XYFocusAlgorithms.cpp
        ../Bubbling.cpp
        ../TreeWalker.cpp
        ../AlgorithmHelper.cpp
        ../ProximityStrategy.cpp
)
