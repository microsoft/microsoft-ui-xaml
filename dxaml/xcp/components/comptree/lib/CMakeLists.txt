# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(CompTree
    OUTPUT_NAME Microsoft.UI.Xaml.CompTree
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/simple/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theminginterop/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/OneCoreTransforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/pal/win/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
    SOURCES
        ../HWCompNode.cpp
        ../HWCompNodeWinRT.cpp
        ../HWRedirectedCompTreeNodeWinRT.cpp
        ../HWWindowedPopupCompTreeNodeWinRT.cpp
        ../DCompTreeHost.cpp
        ../OfferTracker.cpp
        ../DCompPropertyChangedListener.cpp
        ../SharedTransitionAnimations.cpp
        ../PropertyTransitions.cpp
)
