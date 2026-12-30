# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Collection
    OUTPUT_NAME Microsoft.UI.Xaml.Collection
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theminginterop/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/objectWriter/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/vsm/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/native/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/native/text/Common"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/native/text/Controls"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/animation"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/sw"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/Inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/diagnosticsInterop/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/qualifiers/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
    SOURCES
        ../Collect.cpp
        ../BrushCollection.cpp
        ../DOCollection.cpp
        ../DoubleCollection.cpp
        ../ItemCollection.cpp
        ../XamlLightCollection.cpp
        ../PointCollection.cpp
        ../SetterBaseCollection.cpp
        ../StateTriggerCollection.cpp
        ../UIElementCollection.cpp
        ../VisualStateCollection.cpp
        ../VisualStateGroupCollection.cpp
        ../GridDefinitionCollections.cpp
        ../ResourceDictionaryCollection.cpp
        ../ValidationErrorsCollection.cpp
        ../UIElementWeakCollection.cpp
)
