# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(FocusRect
    OUTPUT_NAME Microsoft.UI.Xaml.FocusRect
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/controls/generated"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/Inc"
    SOURCES
        ../FocusRectManager.cpp
        ../Focusable.cpp
        ../RevealFocusAnimator.cpp
        ../RevealFocusSource.cpp
        ../RevealFocusDefaultValue.cpp
        ../RevealMotion.cpp
        ../FocusRectHost.cpp
)
