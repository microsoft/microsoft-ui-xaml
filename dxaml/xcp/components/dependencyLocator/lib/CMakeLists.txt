# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(DependencyLocator
    OUTPUT_NAME Microsoft.UI.Xaml.DependencyLocator
    SOURCES
        ../DependencyLocator.cpp
        ../ExternalDependency.cpp
        ../PhoneImports.cpp
)
