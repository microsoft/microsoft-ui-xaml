# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(UIBridgeFocus
    OUTPUT_NAME Microsoft.UI.Xaml.UIBridgeFocus
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/UIBridgeFocus/inc"
    SOURCES
        FocusController.cpp
        NavigationFocusEventArgs.cpp
        NavigateFocusResult.cpp
)
