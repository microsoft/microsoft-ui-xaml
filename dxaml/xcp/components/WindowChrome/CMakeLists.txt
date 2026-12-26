# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(WindowChrome
    OUTPUT_NAME Microsoft.UI.Xaml.WindowChrome
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/WindowChrome/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/DesktopUtility/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
    SOURCES
        WindowHelpers.cpp
        CWindowChrome.cpp
)
