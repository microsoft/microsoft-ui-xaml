# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(RelativePanel
    OUTPUT_NAME Microsoft.UI.Xaml.RelativePanel
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/relativepanel/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/objectWriter/inc"
    SOURCES
        RPGraph.cpp
        RPNode.cpp
)
