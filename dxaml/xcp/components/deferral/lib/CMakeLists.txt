# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Deferral
    OUTPUT_NAME Microsoft.UI.Xaml.Deferral
    SOURCES
        ../CustomWriterManager.cpp
        ../ResourceDictionaryCustomRuntimeData.cpp
        ../ResourceDictionaryCustomWriter.cpp
        ../VisualStateGroupCollectionCustomRuntimeData.cpp
        ../VisualStateGroupCollectionCustomWriter.cpp
        ../StyleCustomRuntimeData.cpp
        ../StyleCustomWriter.cpp
        ../DeferredElementCustomRuntimeData.cpp
        ../DeferredElementCustomWriter.cpp
        ../CustomWriterRuntimeObjectCreator.cpp
        ../VisualTransitionTableOptimizedLookup.cpp
        ../CustomRuntimeDataSerializer.cpp
        ../CustomWriterRuntimeData.cpp
        ../ResourceDictionaryCustomRuntimeDataSerializer.cpp
        ../VisualStateGroupCollectionCustomRuntimeDataSerializer.cpp
        ../StyleCustomRuntimeDataSerializer.cpp
        ../DeferredElementCustomRuntimeDataSerializer.cpp
        ../NameDirectiveCapturingWriter.cpp
)

target_include_directories(Deferral PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/objectWriter/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/qualifiers/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/parser/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
)
