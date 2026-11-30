# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(VisualStatesHelper
    OUTPUT_NAME Microsoft.UI.Xaml.VisualStatesHelper
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/visualstateshelper/inc"
    SOURCES
        VisualStatesHelper.cpp
)
