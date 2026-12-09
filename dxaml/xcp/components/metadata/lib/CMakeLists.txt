# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Metadata
    OUTPUT_NAME Microsoft.UI.Xaml.Metadata
    SOURCES
        ../MetadataAPI.cpp
        ../StaticMetadata.g.cpp
        ../TypeNameHelper.cpp
)
