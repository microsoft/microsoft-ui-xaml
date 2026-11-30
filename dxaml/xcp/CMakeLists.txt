# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_winui_xcp_standalone OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(_winui_xcp_standalone ON)
    cmake_minimum_required(VERSION 3.31.6)

    list(PREPEND CMAKE_MODULE_PATH
        "${CMAKE_CURRENT_SOURCE_DIR}/../../build/cmake"
    )

    include(WinUIBuild)
    winui_initialize_configurations()

    project(WinUIGenXbf LANGUAGES C CXX RC)

    include(WinUIGeneration)
    include(WinUIImports)
    include(WinUINative)

    winui_initialize_build()
    winui_initialize_native_policy()
    winui_initialize_generation()
    winui_initialize_imported_dependencies()
    winui_initialize_imported_generation_tools()
    winui_add_product_version()
    winui_add_source_revision()
endif()

add_subdirectory(dxaml/idl)

add_custom_target(NativeHeaders)
add_dependencies(
    NativeHeaders
    PackageProjections
    NativeAbi
)

add_library(WinUINativeHeadersUsage INTERFACE)
add_library(WinUI::NativeHeaders ALIAS WinUINativeHeadersUsage)
target_link_libraries(WinUINativeHeadersUsage INTERFACE
    WinUI::PackageProjections
    WinUI::NativeAbi
)

if(NOT _winui_xcp_standalone)
    add_subdirectory(components/offerableheap/lib)
endif()
add_subdirectory(components)

add_subdirectory(plat/win/desktop)
if(NOT _winui_xcp_standalone)
    add_subdirectory(plat/win/browserdesktop)
endif()
add_dependencies(NativeHeaders XamlEtwHeader)
target_link_libraries(
    WinUINativeHeadersUsage
    INTERFACE WinUI::XamlEtw
)

add_subdirectory(core/Parser)
if(NOT _winui_xcp_standalone)
    add_subdirectory(common)
    add_subdirectory(core)
    add_subdirectory(control/common/shared/sl)
    add_subdirectory(win/shared/sl)
    add_subdirectory(win/UIUtils/winrt)
    add_subdirectory(control/download)
    add_subdirectory(dxaml/themes)
    add_subdirectory(dxaml/lib)
    add_subdirectory(
        "${WINUI_REPOSITORY_ROOT}/dxaml/phone/lib"
        "${CMAKE_CURRENT_BINARY_DIR}/phone/lib"
    )
    add_subdirectory(dxaml/dllsrv/winrt/native)
    add_subdirectory(dxaml/dllsrv/exts/phone)
endif()
add_subdirectory(host)
add_subdirectory(pal/debug)
add_subdirectory(tools/GenXbfDLL)
