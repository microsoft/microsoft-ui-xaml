# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(SimpleProperties
    OUTPUT_NAME Microsoft.UI.Xaml.Framework.SimpleProperties
    SOURCES
        SimplePropertiesAdapter.cpp
        SimplePropertiesHelpers.g.cpp
)

target_include_directories(SimpleProperties PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
)
