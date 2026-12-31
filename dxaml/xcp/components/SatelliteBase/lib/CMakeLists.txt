# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(PhoneSatelliteBase STATIC
    BindableToObservableVectorWrapper.cpp
    DllInitializedHelpers.cpp
    LocalizationHelpers.cpp
    lock.cpp
    XamlWrlHelpers.cpp
)
add_library(WinUI::PhoneSatelliteBase ALIAS PhoneSatelliteBase)

winui_configure_native_target(PhoneSatelliteBase)
target_link_libraries(
    PhoneSatelliteBase
    PRIVATE WinUI::ComponentPchContext
)
target_precompile_headers(PhoneSatelliteBase REUSE_FROM ProductionPch)
target_include_directories(PhoneSatelliteBase PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/SatelliteBase/inc"
    "${WINUI_FrameworkUdkRoot}/include/FrameworkUdk"
)

set_target_properties(PhoneSatelliteBase PROPERTIES
    OUTPUT_NAME Microsoft.UI.Xaml.SatelliteBase
)
winui_set_target_output_directory(
    PhoneSatelliteBase
    dxaml/xcp/components/SatelliteBase/lib
)
