# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(PrimitiveDependencyObjects
    OUTPUT_NAME Microsoft.UI.Xaml.PrimitiveDependencyObjects
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
    SOURCES
        ../CColor.cpp
        ../CornerRadius.cpp
        ../CString.cpp
        ../Double.cpp
        ../GridLength.cpp
        ../Point.cpp
        ../primitives.cpp
        ../PropertyPath.cpp
        ../Rect.cpp
        ../Size.cpp
        ../TextRange.cpp
        ../Thickness.cpp
        ../Type.cpp
)
