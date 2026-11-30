# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(GesturesExport
    OUTPUT_NAME Microsoft.UI.Xaml.Gestures.Export
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/gestures/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/OneCoreTransforms/inc"
    SOURCES
        ElementGestureTracker.cpp
        GestureRecognizerAdapter.cpp
)
