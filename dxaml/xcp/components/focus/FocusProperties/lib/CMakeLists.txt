# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(FocusProperties
    OUTPUT_NAME Microsoft.UI.Xaml.Focus.FocusProperties
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/controls/KeyDownUp/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/focus/XYFocus/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/Telemetry/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
    SOURCES
        ../DefaultFocusChildrenIterable.cpp
        ../DefaultFocusChildrenIterator.cpp
        ../FocusChildrenIteratorWrapper.cpp
        ../FocusProperties.cpp
)
