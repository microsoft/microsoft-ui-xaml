# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(ExtMetadataProvider
    OUTPUT_NAME Microsoft.UI.Xaml.ExtMetadataProvider
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/SatelliteBase/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/ExtMetadataProvider/inc"
    SOURCES
        ../XamlLibMetadataProvider.cpp
        ../XamlMember.cpp
        ../XamlType.cpp
        ../XamlTypeInfoProvider.cpp
)
