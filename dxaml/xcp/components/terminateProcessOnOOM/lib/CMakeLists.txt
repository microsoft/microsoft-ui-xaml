# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(TerminateProcessOnOOM
    OUTPUT_NAME Microsoft.UI.Xaml.TerminateProcessOnOOM
    SOURCES XAMLTerminateProcessOnOOM.cpp
)

target_include_directories(TerminateProcessOnOOM PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/terminateProcessOnOOM/inc"
)
