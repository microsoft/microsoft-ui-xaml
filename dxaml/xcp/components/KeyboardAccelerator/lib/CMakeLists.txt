# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(KeyboardAcceleratorUtility
    OUTPUT_NAME Microsoft.UI.Xaml.KeyboardAcceleratorUtility
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/KeyboardAccelerator/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/input/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/XboxUtility/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
    SOURCES
        ../KeyboardAcceleratorUtility.cpp
)
