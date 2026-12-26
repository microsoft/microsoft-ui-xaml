# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_subdirectory(autogen)

set(
    _split_generic_xaml
    "${WINUI_BUILD_ROOT}/$<CONFIG>/SplitGenericXaml.exe"
)
set(_mux_xaml_root "${WINUI_BUILD_ROOT}/product/xaml/mux")

winui_add_xaml_split(
    MuxSplitXaml-normal
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/generic.xaml"
    TOOL "${_split_generic_xaml}"
    TOOL_TARGET SplitGenericXaml
    OUTPUT_DIRECTORY "${_mux_xaml_root}/normal"
    STYLE_OUTPUT Styles.xaml
    THEME_OUTPUT ThemeResources.xaml
)
winui_add_xaml_split(
    MuxSplitXaml-perf2026
    SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/generic_perf2026.xaml"
    TOOL "${_split_generic_xaml}"
    TOOL_TARGET SplitGenericXaml
    OUTPUT_DIRECTORY "${_mux_xaml_root}/perf2026"
    STYLE_OUTPUT Styles_perf2026.xaml
    THEME_OUTPUT ThemeResources_perf2026.xaml
)

add_custom_target(MuxSplitXaml)
add_dependencies(
    MuxSplitXaml
    MuxSplitXaml-normal
    MuxSplitXaml-perf2026
)
set_property(TARGET MuxSplitXaml PROPERTY
    WINUI_MUX_XAML_OUTPUTS
        "${_mux_xaml_root}/normal/split/Styles.xaml"
        "${_mux_xaml_root}/normal/split/ThemeResources.xaml"
        "${_mux_xaml_root}/perf2026/split/Styles_perf2026.xaml"
        "${_mux_xaml_root}/perf2026/split/ThemeResources_perf2026.xaml"
)
