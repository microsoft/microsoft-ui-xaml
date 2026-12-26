# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Brushes
    OUTPUT_NAME Microsoft.UI.Xaml.Brushes
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
    SOURCES
        ../Brush.cpp
        ../BrushTypeUtils.cpp
        ../LinearGradientBrush.cpp
        ../LinearGradientBrushMap.cpp
        ../SolidColorBrush.cpp
        ../WUCBrushManager.cpp
        ../XamlCompositionBrush.cpp
)
