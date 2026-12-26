# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUIProductXbfUsage)
    message(FATAL_ERROR
        "The 19H1 resource satellite requires WinUIProductXbfUsage."
    )
endif()
get_target_property(
    _mux_xbf_outputs
    WinUIProductXbfUsage
    WINUI_PRODUCT_XBF_MUX_OUTPUTS
)
if(
    NOT DEFINED _mux_xbf_outputs
    OR "${_mux_xbf_outputs}" STREQUAL ""
    OR "${_mux_xbf_outputs}" MATCHES "-NOTFOUND$"
)
    message(FATAL_ERROR "MUX XBF outputs were not published.")
endif()

set(_mux_xbf_directory "${WINUI_BUILD_ROOT}/product/xbf/mux/generated")
set(_required_xbfs
    "${_mux_xbf_directory}/Styles.xbf"
    "${_mux_xbf_directory}/Styles_perf2026.xbf"
    "${_mux_xbf_directory}/ThemeResources.xbf"
    "${_mux_xbf_directory}/ThemeResources_perf2026.xbf"
)
foreach(_xbf IN LISTS _required_xbfs)
    if(NOT _xbf IN_LIST _mux_xbf_outputs)
        message(FATAL_ERROR "MUX XBF output was not published: ${_xbf}")
    endif()
endforeach()

set(_resource "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.19H1.rc")
set_property(SOURCE "${_resource}" APPEND PROPERTY OBJECT_DEPENDS
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WinUIrc.ver"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/dllsrv/winrt/native/themeresources.rc"
    "${WINUI_PRODUCT_INFO_HEADER}"
    "${WINUI_SOURCE_REVISION_HEADER}"
    ${_required_xbfs}
)

add_library(ProductResources19H1 MODULE "${_resource}")
target_include_directories(ProductResources19H1 PRIVATE
    "${_mux_xbf_directory}"
)
winui_configure_resource_only_dll(ProductResources19H1
    OUTPUT_DIRECTORY product/resources/19h1
    OUTPUT_NAME Microsoft.ui.xaml.resources.19h1
    SXS_TARGET Microsoft.ui.xaml.resources.19h1.dll
    TARGET_NAME Microsoft.ui.xaml.resources.19h1
)
add_dependencies(
    ProductResources19H1
    ProductXbf-mux
    WinUISourceRevisionHeader
)
set_property(TARGET ProductResources19H1 PROPERTY
    WINUI_PRODUCT_RESOURCE_DLL "$<TARGET_FILE:ProductResources19H1>"
)
