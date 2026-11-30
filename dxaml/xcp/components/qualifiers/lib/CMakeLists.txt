# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Qualifiers
    OUTPUT_NAME Microsoft.UI.Xaml.Qualifiers
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/qualifiers/inc"
    SOURCES
        ../QualifierContext.cpp
        ../VariantMap.cpp
        ../MinWidthQualifier.cpp
        ../MinHeightQualifier.cpp
        ../MultiQualifier.cpp
        ../ExtensibleQualifier.cpp
        ../QualifierFactory.cpp
)
