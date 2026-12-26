# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Text
    OUTPUT_NAME Microsoft.UI.Xaml.Text
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/Inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
    SOURCES
        ../TextHighlighter.cpp
        ../TextHighlightMerge.cpp
        ../TextHighlightRenderer.cpp
        ../TextHighlighterCollection.cpp
        ../TextRangeCollection.cpp
        ../TextBlockViewHelpers.cpp
        ../FocusableHelper.cpp
)
