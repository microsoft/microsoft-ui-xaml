# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Lifetime
    OUTPUT_NAME Microsoft.UI.Xaml.Lifetime
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/Telemetry/inc"
    SOURCES
        ComposingTrackerExtensionWrapper.cpp
        ComposingTrackerTargetWrapper.cpp
        LifetimeUtils.cpp
        ReferenceTrackerLogging.cpp
        ReferenceTrackerManager.cpp
        TrackerTargetReference.cpp
        WeakReferenceSource.cpp
        WeakReferenceSourceNoThreadId.cpp
)
