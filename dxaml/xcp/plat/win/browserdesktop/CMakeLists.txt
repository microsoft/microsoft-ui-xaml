# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_output_directory
    "${WINUI_BUILD_ROOT}/dxaml/xcp/plat/win/browserdesktop"
)
set(_output "${_output_directory}/xcpwin.tmh")
set(_source "${CMAKE_CURRENT_SOURCE_DIR}/xcpwin.cpp")
# The resolver-selected SDK bin directory is external tool input, not tracked source.
file(GLOB _wpp_configuration
    LIST_DIRECTORIES FALSE
    CONFIGURE_DEPENDS
    "${WINUI_WINDOWS_SDK_WPP_CONFIG}/*.tpl"
    "${WINUI_WINDOWS_SDK_WPP_CONFIG}/*.ini"
)
set(_inputs
    "${_source}"
    "${WINUI_REPOSITORY_ROOT}/dxaml/msbuild/BuildSettings/TraceWPP.targets"
    "${CMAKE_CURRENT_SOURCE_DIR}/sources.props"
    ${_wpp_configuration}
)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/localwpp.ini")
    list(APPEND _inputs "${CMAKE_CURRENT_SOURCE_DIR}/localwpp.ini")
endif()
set(_wpp_flags "$ENV{WPP_FLAGS}")
set(_major_component "$ENV{MAJORCOMP}")
set(_minor_component "$ENV{MINORCOMP}")

add_custom_command(
    OUTPUT "${_output}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_output_directory}"
    COMMAND
        "${CMAKE_COMMAND}" -E env
        "WPP_FLAGS=${_wpp_flags}"
        "MAJORCOMP=${_major_component}"
        "MINORCOMP=${_minor_component}"
        "$<TARGET_FILE:WinUI::TraceWpp>"
        "-cfgdir:${WINUI_WINDOWS_SDK_WPP_CONFIG}"
        "-func:DoTraceLevelMessage(LEVEL,FLAGS,MSG,...)"
        "-odir:${_output_directory}"
        -p:Windows_UI_XAML
        xcpwin.cpp
    DEPENDS
        WinUI::TraceWpp
        ${_inputs}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM
)

add_custom_target(XcpWinTraceWpp DEPENDS "${_output}")

add_library(WinUIXcpWinTraceWppUsage INTERFACE)
add_library(WinUI::XcpWinTraceWpp ALIAS WinUIXcpWinTraceWppUsage)
add_dependencies(WinUIXcpWinTraceWppUsage XcpWinTraceWpp)
target_include_directories(
    WinUIXcpWinTraceWppUsage
    INTERFACE "${_output_directory}"
)

if(NOT _winui_xcp_standalone)
    add_library(PlatWinBrowserDesktop STATIC
        PlatformServices.cpp
        stacktrace.cpp
        WinApplicationSingleton.cpp
        WinThreadPool.cpp
        xcpwin.cpp
        WinTheme.cpp
        early_init.cpp
        DirectManipulationViewportEventHandler.cpp
        DirectManipulationService.cpp
        InputPaneInteractionHelper.cpp
        FrameworkInputPaneHandler.cpp
        DirectManipulationFrameInfoProvider.cpp
    )
    add_library(WinUI::PlatWinBrowserDesktop ALIAS PlatWinBrowserDesktop)

    winui_configure_core_product_target(PlatWinBrowserDesktop)
    target_link_libraries(
        PlatWinBrowserDesktop
        PRIVATE WinUI::XcpWinTraceWpp
    )
    target_include_directories(PlatWinBrowserDesktop PRIVATE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/common"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/winbase"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/browser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/host/win/browser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/host/win/browserdesktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/updater"
    )
    target_compile_definitions(PlatWinBrowserDesktop PRIVATE
        _ATL_NO_AUTOMATIC_NAMESPACE
        _ATL_STATIC_REGISTRY
    )
    target_precompile_headers(PlatWinBrowserDesktop PRIVATE precomp.h)

    set_target_properties(PlatWinBrowserDesktop PROPERTIES
        COMPILE_PDB_NAME platwinbrowserdesktop
        OUTPUT_NAME platwinbrowserdesktop
    )
    winui_set_target_output_directory(
        PlatWinBrowserDesktop
        dxaml/xcp/plat/win/browserdesktop
    )
endif()
