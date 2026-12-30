# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(DiagnosticsInterop
    OUTPUT_NAME Microsoft.UI.Xaml.DiagnosticsInterop
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamlDiagnostics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/style/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
    SOURCES
        ../PropertyChainEvaluator.cpp
        ../PropertyChainIterator.cpp
        ../MetadataIterator.cpp
        ../ResourceGraph.cpp
        ../DiagnosticsInterop.cpp
        ../ResourceDependency.cpp
        ../StyleContext.cpp
        ../Unsealer.cpp
)
