# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Threading
    OUTPUT_NAME Microsoft.UI.Xaml.Threading
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/threading/inc"
    SOURCES
        ../ThreadedJobQueue.cpp
        ../ThreadPoolService.cpp
)
