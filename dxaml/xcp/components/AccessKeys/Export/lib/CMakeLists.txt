# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(AKExport
    OUTPUT_NAME AccessKeys.AKExport
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/Telemetry/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/input/inc"
    SOURCES
        ../AKExport.cpp
)
