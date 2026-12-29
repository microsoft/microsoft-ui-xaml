# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(OneCoreTransforms
    OUTPUT_NAME Microsoft.UI.Xaml.OneCoreTransforms
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/OneCoreTransforms/inc"
    SOURCES
        ../XamlOneCoreTransforms.cpp
)
