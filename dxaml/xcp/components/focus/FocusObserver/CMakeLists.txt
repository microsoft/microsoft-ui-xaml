# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(FocusObserver
    OUTPUT_NAME Microsoft.UI.Xaml.Focus.FocusObserver
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/Telemetry/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/focus/XYFocus/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/UIBridgeFocus/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
    SOURCES
        ConversionFunctions.cpp
        CoreWindowFocusObserver.cpp
        FocusObserver.cpp
)
