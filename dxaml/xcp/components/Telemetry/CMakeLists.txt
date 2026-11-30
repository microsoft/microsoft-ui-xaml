# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Instrumentation
    OUTPUT_NAME Microsoft.UI.Xaml.Instrumentation
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/Telemetry/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theminginterop/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
    SOURCES
        GCInstrumentationAggregator.cpp
        MediaTransportControlAggregationTelemetry.cpp
        XamlTraceSession.cpp
        HighContrastTracingHelper.cpp
        RuntimeProfiler.cpp
        XamlProfilerTracing.cpp
)
