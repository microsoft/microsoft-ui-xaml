# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(FocusExport
    OUTPUT_NAME Microsoft.UI.Xaml.Focus.Export
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/focus/XYFocus/inc"
    SOURCES
        ../Export.cpp
)
