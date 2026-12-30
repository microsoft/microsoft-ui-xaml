# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(PhonePivot STATIC
    ../PivotCurveGenerator.cpp
    ../PivotStateMachine.cpp
    ../PivotStaticContentCurve.cpp
)
add_library(WinUI::PhonePivot ALIAS PhonePivot)

winui_configure_native_target(PhonePivot)
target_link_libraries(PhonePivot PRIVATE WinUI::ComponentPchContext)
target_precompile_headers(PhonePivot REUSE_FROM ProductionPch)
target_include_directories(PhonePivot PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pivot/inc"
)

set_target_properties(PhonePivot PROPERTIES
    OUTPUT_NAME Microsoft.UI.Xaml.Pivot
)
winui_set_target_output_directory(
    PhonePivot
    dxaml/xcp/components/pivot/lib
)
