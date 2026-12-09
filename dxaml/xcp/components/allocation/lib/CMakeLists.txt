# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Allocation
    OUTPUT_NAME Microsoft.UI.Xaml.Allocation
    SOURCES
        XcpNewDelete.cpp
        XcpAllocation.cpp
        XcpAllocationDebug.cpp
)

target_include_directories(Allocation PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/terminateProcessOnOOM/inc"
)
