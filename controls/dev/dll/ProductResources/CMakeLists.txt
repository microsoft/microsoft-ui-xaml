# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUIProductXbfUsage)
    message(FATAL_ERROR
        "Controls product resources require WinUIProductXbfUsage."
    )
endif()
get_target_property(
    _controls_xbf_outputs
    WinUIProductXbfUsage
    WINUI_PRODUCT_XBF_CONTROLS_OUTPUTS
)
get_target_property(
    _density_xbf_outputs
    WinUIProductXbfUsage
    WINUI_PRODUCT_XBF_DENSITY_OUTPUTS
)
foreach(_value IN ITEMS _controls_xbf_outputs _density_xbf_outputs)
    if(
        NOT DEFINED "${_value}"
        OR "${${_value}}" STREQUAL ""
        OR "${${_value}}" MATCHES "-NOTFOUND$"
    )
        message(FATAL_ERROR
            "Controls product resource input was not published: ${_value}"
        )
    endif()
endforeach()

set(_xbf_root "${WINUI_BUILD_ROOT}/product/xbf")
set(_embed_files
    "${_xbf_root}/controls-density/generated/DensityStyles/Compact.xbf|DensityStyles/Compact.xbf"
    "${_xbf_root}/controls-density/generated/DensityStyles/CompactDatePickerTimePickerFlyout.xbf|DensityStyles/CompactDatePickerTimePickerFlyout.xbf"
    "${_xbf_root}/controls/generated/Themes/compact_themeresources.xbf|Themes/compact_themeresources.xbf"
    "${_xbf_root}/controls/generated/Themes/generic.xbf|Themes/generic.xbf"
    "${_xbf_root}/controls/generated/Themes/generic_perf2026.xbf|Themes/generic_perf2026.xbf"
    "${_xbf_root}/controls/generated/Themes/themeresources.xbf|Themes/themeresources.xbf"
    "${_xbf_root}/controls/generated/Themes/themeresources_perf2026.xbf|Themes/themeresources_perf2026.xbf"
)
foreach(_entry IN LISTS _embed_files)
    string(REGEX REPLACE "\\|.*$" "" _source "${_entry}")
    if(
        NOT _source IN_LIST _controls_xbf_outputs
        AND NOT _source IN_LIST _density_xbf_outputs
    )
        message(FATAL_ERROR
            "Controls XBF output was not published: ${_source}"
        )
    endif()
endforeach()

set(_strings
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RatingControl/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/NavigationView/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/CommandBarFlyout/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PersonPicture/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TreeView/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SplitButton/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TeachingTip/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TabView/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ProgressBar/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ProgressRing/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/NumberBox/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PagerControl/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InfoBar/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Breadcrumb/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PipsPager/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/WebView2/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ItemContainer/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/MapControl/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SelectorBar/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TitleBar/Strings"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkToolbar/Strings"
)

winui_add_product_pri(ProductResourcesControlsPri
    CONFIG_TEMPLATE
        "${WINUI_REPOSITORY_ROOT}/build/cmake/ProductPriConfig.xml.in"
    NAMESPACE Microsoft.UI.Xaml
    OUTPUT_DIRECTORY
        "${WINUI_BUILD_ROOT}/product/resources/pri/controls"
    OUTPUT_NAME Microsoft.UI.Xaml.Controls
    OUTPUT_VARIABLE _controls_pri
    STRING_DIRECTORIES ${_strings}
    EMBED_FILES ${_embed_files}
    COPY_FILES
        "${WINUI_REPOSITORY_ROOT}/controls/dev/MapControl/map.html|Microsoft.UI.Xaml/Assets/map.html"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Acrylic/Assets/NoiseAsset_256X256_PNG.png|Microsoft.UI.Xaml/Assets/NoiseAsset_256X256_PNG.png"
    LAYOUT_FILES
        "Microsoft.UI.Xaml\\Assets\\map.html"
        "Microsoft.UI.Xaml\\Assets\\map.html"
        "Microsoft.UI.Xaml\\Assets\\NoiseAsset_256X256_PNG.png"
        "Microsoft.UI.Xaml\\Assets\\NoiseAsset_256X256_PNG.png"
    TARGET_DEPENDS
        ProductXbf-controls
        ProductXbf-controls-density
)
