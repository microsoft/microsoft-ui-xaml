# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(NameScope
    OUTPUT_NAME Microsoft.UI.Xaml.NameScope
    SOURCES
        NameScopeTable.cpp
        NameScopeTableEntry.cpp
        StandardNameScopeTable.cpp
        TemplateNameScopeTable.cpp
        NameScopeRoot.cpp
)

target_include_directories(NameScope PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/namescope/inc"
)
