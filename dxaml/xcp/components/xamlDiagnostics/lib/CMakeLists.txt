# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(XamlDiagnostics
    OUTPUT_NAME Microsoft.UI.Xaml.XamlDiagnostics
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamlDiagnostics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/diagnosticsInterop/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/UIBridgeFocus/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
    SOURCES
        ../BitmapData.cpp
        ../HandleMap.cpp
        ../HandleStore.cpp
        ../helpers.cpp
        ../XamlDiagnostics.cpp
        ../XamlDiagnosticsTestHooks.cpp
        ../Resources.cpp
        ../LiveVisualTree.cpp
        ../ElementStateChangedBuilder.cpp
        ../RuntimeObject.cpp
        ../RuntimeDictionary.cpp
        ../RuntimeCollection.cpp
        ../RuntimeProperty.cpp
        ../RuntimeElement.cpp
        ../RuntimeObjectCache.cpp
        ../RuntimeShareableObject.cpp
        ../RuntimeApplication.cpp
        ../ResourceOperations.cpp
        ../ResourceDiagnostics.cpp
        ../RuntimeDictionaryKey.cpp
        ../RuntimeDictionaryValue.cpp
)
