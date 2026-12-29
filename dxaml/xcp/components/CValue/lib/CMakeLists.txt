# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(CValue
    OUTPUT_NAME Microsoft.UI.Xaml.CValue
    SOURCES
        ../CValue.cpp
        ../CValueStores.cpp
        ../CValueTypeInfo.cpp
        ../CValueUtil.cpp
        ../CValueConvert.cpp
        ../AutomationCValue.cpp
        ../FactoryMethods.cpp
)

target_include_directories(CValue PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theminginterop/inc"
)
