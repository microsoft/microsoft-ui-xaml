# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Mrt
    OUTPUT_NAME Microsoft.UI.Xaml.Mrt
    SOURCES
        ../FileMappedMemory.cpp
        ../ModernResourceProvider.cpp
        ../MRTResource.cpp
        ../FilePathResource.cpp
)
