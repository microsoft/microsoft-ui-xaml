# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(XamlResources
    OUTPUT_NAME Microsoft.UI.Xaml.XamlResources
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/objectWriter/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
    SOURCES
        ../ResourceDictionary2.cpp
        ../ResourceLookupLogger.cpp
        ../ResourceResolver.cpp
        ../ResourceDictionary.cpp
        ../ScopedResources.cpp
        ../ScopedResources_Cloning.cpp
        ../ScopedResources_Util.cpp
        ../OverrideInfo.cpp
)
