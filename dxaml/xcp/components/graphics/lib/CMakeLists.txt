# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(GraphicsUtility
    OUTPUT_NAME Microsoft.UI.Xaml.GraphicsUtility
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
    SOURCES
        ../AlphaMask.cpp
        ../ExpressionHelper.cpp
        ../WindowsGraphicsDeviceManager.cpp
        ../HWTexture.cpp
        ../RectangleGeometry.cpp
        ../ThemeShadow.cpp
        ../XamlLight.cpp
        ../XamlLightTargetIdMap.cpp
        ../XamlLightTargetMap.cpp
        ../ProjectedShadowManager.cpp
        ../EffectPolicyHelper.cpp
        ../SystemBackdrop.cpp
        ../Scheduler.cpp
)
