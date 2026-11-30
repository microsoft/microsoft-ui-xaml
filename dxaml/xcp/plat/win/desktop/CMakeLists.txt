# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_generated_directory "${WINUI_BUILD_ROOT}/dxaml/xcp/dxaml/manifest")
set(
    _manifest
    "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft-Windows-XAML-ETW.man"
)
set(_winmeta "${WINUI_WINDOWS_SDK_INCLUDE}/um/winmeta.xml")
set(_event_schema "${WINUI_WINDOWS_SDK_INCLUDE}/um/eventman.xsd")
set(_outputs
    "${_generated_directory}/Microsoft-Windows-XAML-ETWEvents.h"
    "${_generated_directory}/Microsoft-Windows-XAML-ETWEvents.rc"
    "${_generated_directory}/Microsoft-Windows-XAML-ETW.mof"
    "${_generated_directory}/Microsoft-Windows-XAML-ETWEvents_MSG00001.bin"
    "${_generated_directory}/Microsoft-Windows-XAML-ETWEventsTEMP.BIN"
)

add_custom_command(
    OUTPUT ${_outputs}
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_generated_directory}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_generated_directory}"
    COMMAND
        WinUI::Mc
        -p Trace
        -um
        -mof
        -r "${_generated_directory}"
        -W "${_winmeta}"
        -w "${_event_schema}"
        -h "${_generated_directory}"
        -z Microsoft-Windows-XAML-ETWEvents
        "${_manifest}"
    DEPENDS
        "${_manifest}"
        WinUI::Mc
        "${_winmeta}"
        "${_event_schema}"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/manifest/manifest.vcxproj"
    VERBATIM
)

add_custom_target(XamlEtwHeader DEPENDS ${_outputs})

add_library(WinUIXamlEtwUsage INTERFACE)
add_library(WinUI::XamlEtw ALIAS WinUIXamlEtwUsage)
add_dependencies(WinUIXamlEtwUsage XamlEtwHeader)
target_include_directories(
    WinUIXamlEtwUsage
    INTERFACE "${_generated_directory}"
)

if(NOT _winui_xcp_standalone)
    add_library(PlatWinDesktop STATIC
        PlatformServices.cpp
        WindowLessSiteHost.cpp
        CommonResourceProvider.cpp
        ApplicationDataProvider.cpp
        d2dprinttarget.cpp
        d2dprintingdata.cpp
        ImageSharingEngineHost.cpp
        SystemMemoryBits.cpp
        DCompSurface.cpp
        DCompSurfaceMonitor.cpp
        windowsgraphicsdevicemanager.cpp
        windowspresenttarget.cpp
        d3d11device.cpp
        d3d11deviceInstance.cpp
        D2DAccelerated.cpp
        D2DAcceleratedBrushes.cpp
        D2DAcceleratedPrimitives.cpp
        D2DAcceleratedRT.cpp
        DCompSurfaceFactoryManager.cpp
        ProcessCharacteristics.cpp
        ImageUtils.cpp
    )
    add_library(WinUI::PlatWinDesktop ALIAS PlatWinDesktop)

    winui_configure_core_product_target(PlatWinDesktop)
    target_link_libraries(PlatWinDesktop PRIVATE WinUI::XamlEtw)
    target_include_directories(PlatWinDesktop PRIVATE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/common"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/browserdesktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/host/win/browserdesktop"
    )
    target_compile_definitions(PlatWinDesktop PRIVATE ENABLE_UIAUTOMATION)
    target_compile_options(PlatWinDesktop PRIVATE
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/bigobj>"
    )
    target_precompile_headers(PlatWinDesktop PRIVATE precomp.h)

    set_target_properties(PlatWinDesktop PROPERTIES
        COMPILE_PDB_NAME platwindesktop
        OUTPUT_NAME platwindesktop
    )
    winui_set_target_output_directory(
        PlatWinDesktop
        dxaml/xcp/plat/win/desktop
    )
endif()
