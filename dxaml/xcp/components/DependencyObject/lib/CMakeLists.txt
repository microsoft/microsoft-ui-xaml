# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(DependencyObject
    OUTPUT_NAME Microsoft.UI.Xaml.DependencyObject
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/XboxUtility/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
    SOURCES
        ../CNoParentShareableDependencyObject.cpp
        ../CMultiParentShareableDependencyObject.cpp
        ../DependencyObject.cpp
        ../DependencyObjectCollection.cpp
        ../DependencyObjectDCompRegistry.cpp
        ../DependencyProperty.cpp
        ../ModifiedValue.cpp
        ../PropertySystem.cpp
        ../Theming.cpp
        ../ValueBuffer.cpp
        ../Collection.cpp
)
