# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUIProductXbfUsage)
    message(FATAL_ERROR
        "Tabular product resources require WinUIProductXbfUsage."
    )
endif()
get_target_property(
    _tabular_xbf_outputs
    WinUIProductXbfUsage
    WINUI_PRODUCT_XBF_TABULAR_OUTPUTS
)
if(
    NOT DEFINED _tabular_xbf_outputs
    OR "${_tabular_xbf_outputs}" STREQUAL ""
    OR "${_tabular_xbf_outputs}" MATCHES "-NOTFOUND$"
)
    message(FATAL_ERROR
        "Tabular product XBF outputs were not published."
    )
endif()

set(_xbf_root "${WINUI_BUILD_ROOT}/product/xbf/tabular/generated")
set(_embed_files
    "${_xbf_root}/Themes/compact_themeresources.xbf|Themes/compact_themeresources.xbf"
    "${_xbf_root}/Themes/generic.xbf|Themes/generic.xbf"
    "${_xbf_root}/Themes/generic_perf2026.xbf|Themes/generic_perf2026.xbf"
    "${_xbf_root}/Themes/themeresources.xbf|Themes/themeresources.xbf"
    "${_xbf_root}/Themes/themeresources_perf2026.xbf|Themes/themeresources_perf2026.xbf"
)
foreach(_entry IN LISTS _embed_files)
    string(REGEX REPLACE "\\|.*$" "" _source "${_entry}")
    if(NOT _source IN_LIST _tabular_xbf_outputs)
        message(FATAL_ERROR
            "Tabular XBF output was not published: ${_source}"
        )
    endif()
endforeach()

winui_add_product_pri(ProductResourcesTabularPri
    CONFIG_TEMPLATE
        "${WINUI_REPOSITORY_ROOT}/build/cmake/ProductPriConfig.xml.in"
    NAMESPACE Microsoft.UI.Xaml.Controls.Tabular
    OUTPUT_DIRECTORY
        "${WINUI_BUILD_ROOT}/product/resources/pri/tabular"
    OUTPUT_NAME Microsoft.UI.Xaml.Controls.Tabular
    OUTPUT_VARIABLE _tabular_pri
    STRING_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/controls/dev/ResizeGripper/Strings"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/TableView/Strings"
    EMBED_FILES ${_embed_files}
    LAYOUT_FILES "// No layout files."
    TARGET_DEPENDS ProductXbf-tabular
)
