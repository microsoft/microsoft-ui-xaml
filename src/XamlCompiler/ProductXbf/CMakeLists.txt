# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include(WinUIXbf)

foreach(_target IN ITEMS
    MuxSplitXaml
    ProductGenXbf
    ProductXbfLocalAssembly
    WinUIMuxcProjectionUsage
    WinUIProductMetadataUsage
    WinUIProductXamlUsage
    WinUITabularProjectionUsage
    XamlCompilerTaskHost
)
    if(NOT TARGET "${_target}")
        message(FATAL_ERROR "Product XBF requires ${_target}.")
    endif()
endforeach()

get_target_property(
    _task_assembly
    XamlCompilerTaskHost
    WINUI_XAML_COMPILER_TASK_ASSEMBLY
)
get_target_property(
    _compiler_exe
    XamlCompilerTaskHost
    WINUI_XAML_COMPILER_EXE
)
get_target_property(
    _task_inputs
    XamlCompilerTaskHost
    WINUI_XAML_COMPILER_TASK_INPUTS
)
get_target_property(
    _genxbf_root
    ProductGenXbf
    WINUI_GENXBF_ROOT
)
get_target_property(
    _genxbf_dll
    ProductGenXbf
    WINUI_GENXBF_DLL
)
get_target_property(
    _mux_local_assembly
    ProductXbfLocalAssembly
    WINUI_XBF_LOCAL_ASSEMBLY
)
get_target_property(
    _mux_xaml_outputs
    MuxSplitXaml
    WINUI_MUX_XAML_OUTPUTS
)
get_target_property(
    _muxc_core_directory
    WinUIMuxcProjectionUsage
    WINUI_MUXC_CORE_DIRECTORY
)
get_target_property(
    _muxc_core_outputs
    WinUIMuxcProjectionUsage
    WINUI_MUXC_CORE_OUTPUTS
)
get_target_property(
    _muxc_midl_output
    WinUIMuxcProjectionUsage
    WINUI_MUXC_MIDL_OUTPUT
)
get_target_property(
    _muxc_component_output
    WinUIMuxcProjectionUsage
    WINUI_MUXC_COMPONENT_OUTPUT
)
get_target_property(
    _tabular_local_assembly
    WinUITabularProjectionUsage
    WINUI_TABULAR_METADATA_OUTPUT
)
get_target_property(
    _public_metadata_directory
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PUBLIC_DIRECTORY
)
get_target_property(
    _public_metadata_outputs
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PUBLIC_OUTPUTS
)
get_target_property(
    _private_metadata_directory
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PRIVATE_DIRECTORY
)
get_target_property(
    _private_metadata_outputs
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PRIVATE_OUTPUTS
)
get_target_property(
    _controls_xaml_outputs
    WinUIProductXamlUsage
    WINUI_PRODUCT_XAML_CONTROLS_OUTPUTS
)
get_target_property(
    _tabular_xaml_outputs
    WinUIProductXamlUsage
    WINUI_PRODUCT_XAML_TABULAR_OUTPUTS
)

foreach(_value IN ITEMS
    _task_assembly
    _compiler_exe
    _task_inputs
    _genxbf_root
    _genxbf_dll
    _mux_local_assembly
    _mux_xaml_outputs
    _muxc_core_directory
    _muxc_core_outputs
    _muxc_midl_output
    _muxc_component_output
    _tabular_local_assembly
    _public_metadata_directory
    _public_metadata_outputs
    _private_metadata_directory
    _private_metadata_outputs
    _controls_xaml_outputs
    _tabular_xaml_outputs
)
    if(
        NOT DEFINED "${_value}"
        OR "${${_value}}" STREQUAL ""
        OR "${${_value}}" MATCHES "-NOTFOUND$"
    )
        message(FATAL_ERROR
            "Product XBF input was not published: ${_value}"
        )
    endif()
endforeach()

set(_mux_pages
    "${WINUI_BUILD_ROOT}/product/xaml/mux/normal/split/Styles.xaml|Styles.xaml"
    "${WINUI_BUILD_ROOT}/product/xaml/mux/normal/split/ThemeResources.xaml|ThemeResources.xaml"
    "${WINUI_BUILD_ROOT}/product/xaml/mux/perf2026/split/Styles_perf2026.xaml|Styles_perf2026.xaml"
    "${WINUI_BUILD_ROOT}/product/xaml/mux/perf2026/split/ThemeResources_perf2026.xaml|ThemeResources_perf2026.xaml"
)
foreach(_page IN LISTS _mux_pages)
    string(REGEX REPLACE "\\|.*$" "" _source "${_page}")
    if(NOT _source IN_LIST _mux_xaml_outputs)
        message(FATAL_ERROR "MUX XAML output was not published: ${_source}")
    endif()
endforeach()

set(_controls_page_names
    generic.xaml
    themeresources.xaml
    compact_themeresources.xaml
    generic_perf2026.xaml
    themeresources_perf2026.xaml
)
set(_controls_pages)
foreach(_name IN LISTS _controls_page_names)
    set(_source "${WINUI_BUILD_ROOT}/product/xaml/controls/${_name}")
    if(NOT _source IN_LIST _controls_xaml_outputs)
        message(FATAL_ERROR
            "Controls XAML output was not published: ${_source}"
        )
    endif()
    list(APPEND _controls_pages "${_source}|Themes/${_name}")
endforeach()

set(_density_pages
    "${WINUI_REPOSITORY_ROOT}/controls/dev/dll/DensityStyles/Compact.xaml|DensityStyles/Compact.xaml"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/dll/DensityStyles/CompactDatePickerTimePickerFlyout.xaml|DensityStyles/CompactDatePickerTimePickerFlyout.xaml"
)

set(_tabular_page_names
    generic.xaml
    themeresources.xaml
    compact_themeresources.xaml
    generic_perf2026.xaml
    themeresources_perf2026.xaml
)
set(_tabular_pages)
foreach(_name IN LISTS _tabular_page_names)
    set(_source "${WINUI_BUILD_ROOT}/product/xaml/tabular/${_name}")
    if(NOT _source IN_LIST _tabular_xaml_outputs)
        message(FATAL_ERROR
            "Tabular XAML output was not published: ${_source}"
        )
    endif()
    list(APPEND _tabular_pages "${_source}|Themes/${_name}")
endforeach()

set(_muxc_core_references
    "${_muxc_core_directory}/Microsoft.Foundation.winmd"
    "${_muxc_core_directory}/Microsoft.Graphics.winmd"
    "${_muxc_core_directory}/Microsoft.UI.winmd"
    "${_muxc_core_directory}/Microsoft.UI.Xaml.winmd"
)
foreach(_reference IN LISTS _muxc_core_references)
    if(NOT _reference IN_LIST _muxc_core_outputs)
        message(FATAL_ERROR
            "MUXC core metadata output was not published: ${_reference}"
        )
    endif()
endforeach()

set(_private_references
    "${_private_metadata_directory}/Microsoft.Foundation.winmd"
    "${_private_metadata_directory}/Microsoft.Graphics.winmd"
    "${_private_metadata_directory}/Microsoft.UI.Private.winmd"
    "${_private_metadata_directory}/Microsoft.UI.winmd"
    "${_private_metadata_directory}/Microsoft.UI.Xaml.winmd"
)
foreach(_reference IN LISTS _private_references)
    if(NOT _reference IN_LIST _private_metadata_outputs)
        message(FATAL_ERROR
            "Private product metadata output was not published: ${_reference}"
        )
    endif()
endforeach()

set(
    _public_xaml_metadata
    "${_public_metadata_directory}/Microsoft.UI.Xaml.winmd"
)
if(NOT _public_xaml_metadata IN_LIST _public_metadata_outputs)
    message(FATAL_ERROR
        "Public product metadata output was not published: "
        "${_public_xaml_metadata}"
    )
endif()

set(_text_metadata
    "${WINUI_WinUIDetailsRoot}/lib/uap10.0/Microsoft.UI.Text.winmd"
)
set(_webview_metadata
    "${WINUI_WebView2Root}/lib/Microsoft.Web.WebView2.Core.winmd"
)
set(_mrt_metadata
    "${WINUI_FoundationMetadataRoot}/Microsoft.Windows.ApplicationModel.Resources.winmd"
)
file(TO_CMAKE_PATH
    "${WINUI_WindowsSdkContractsRoot}/ref/netstandard2.0"
    _contract_directory
)
file(GLOB _contracts
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${_contract_directory}/*.winmd"
)
if(NOT _contracts)
    message(FATAL_ERROR
        "Windows SDK contract metadata is missing: ${_contract_directory}"
    )
endif()
set(_system_contracts)
unset(_windows_contract)
foreach(_contract IN LISTS _contracts)
    get_filename_component(_name "${_contract}" NAME)
    string(TOLOWER "${_name}" _name)
    if(_name STREQUAL "windows.winmd")
        set(_windows_contract "${_contract}")
    else()
        list(APPEND _system_contracts "${_contract}")
    endif()
endforeach()
if(NOT _windows_contract)
    message(FATAL_ERROR
        "Windows SDK contract set contains no windows.winmd."
    )
endif()

file(TO_CMAKE_PATH "${WINUI_UwpReferenceRoot}" _uwp_reference_root)
file(GLOB _uwp_references
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${_uwp_reference_root}/*.dll"
)
if(NOT _uwp_references)
    message(FATAL_ERROR
        "UWP reference assemblies are missing: ${_uwp_reference_root}"
    )
endif()

set(_mux_references
    ${_uwp_references}
    ${_private_references}
    "${_text_metadata}"
    "${_mrt_metadata}"
)
set(_controls_references
    ${_muxc_core_references}
    "${_text_metadata}"
    "${_webview_metadata}"
    "${_mrt_metadata}"
    "${_windows_contract}"
    "${_muxc_component_output}"
)
set(_density_references
    ${_muxc_core_references}
    "${_text_metadata}"
    "${_webview_metadata}"
    "${_mrt_metadata}"
    "${_windows_contract}"
)
set(_tabular_references
    "${_muxc_core_directory}/Microsoft.Foundation.winmd"
    "${_muxc_core_directory}/Microsoft.Graphics.winmd"
    "${_muxc_core_directory}/Microsoft.UI.winmd"
    "${_public_xaml_metadata}"
    "${_webview_metadata}"
    "${_mrt_metadata}"
    "${_windows_contract}"
)

set(_xbf_root "${WINUI_BUILD_ROOT}/product/xbf")
winui_add_xbf_context(ProductXbf-mux
    OUTPUT_DIRECTORY "${_xbf_root}/mux/generated"
    OUTPUT_VARIABLE _mux_outputs
    LANGUAGE "C#"
    LANGUAGE_SOURCE_EXTENSION ".cs"
    ROOT_NAMESPACE GenAllXbf
    PROJECT_NAME GenAllXbf
    TARGET_PLATFORM_MIN_VERSION
        "${WINUI_WindowsAppSdkTargetPlatformVersion}"
    LOCAL_ASSEMBLY "${_mux_local_assembly}"
    SUPPRESS_WARNINGS 1004
    TASK_ASSEMBLY "${_task_assembly}"
    XAML_COMPILER_EXE "${_compiler_exe}"
    GENXBF_ROOT "${_genxbf_root}"
    GENXBF_DLL "${_genxbf_dll}"
    PAGES ${_mux_pages}
    REFERENCES ${_mux_references}
    SYSTEM_REFERENCES ${_contracts}
    REFERENCE_PATHS "${_uwp_reference_root}"
    EXPECTED_OUTPUTS
        Styles.xbf
        ThemeResources.xbf
        Styles_perf2026.xbf
        ThemeResources_perf2026.xbf
    DEPENDS ${_task_inputs}
    TARGET_DEPENDS
        MuxSplitXaml
        ProductGenXbf
        ProductMetadata-private
        ProductXbfLocalAssembly
        XamlCompilerTaskHost
)

winui_add_xbf_context(ProductXbf-controls
    OUTPUT_DIRECTORY "${_xbf_root}/controls/generated"
    OUTPUT_VARIABLE _controls_outputs
    LANGUAGE CppWinRT
    LANGUAGE_SOURCE_EXTENSION ".cpp"
    ROOT_NAMESPACE Microsoft.UI.Xaml
    PROJECT_NAME Microsoft.UI.Xaml.Controls
    TARGET_PLATFORM_MIN_VERSION "${WINUI_SDKVersion19H1}"
    LOCAL_ASSEMBLY "${_muxc_midl_output}"
    PRECOMPILED_HEADER pch.h
    TASK_ASSEMBLY "${_task_assembly}"
    XAML_COMPILER_EXE "${_compiler_exe}"
    GENXBF_ROOT "${_genxbf_root}"
    GENXBF_DLL "${_genxbf_dll}"
    PAGES ${_controls_pages}
    REFERENCES ${_controls_references}
    SYSTEM_REFERENCES ${_system_contracts}
    REFERENCE_PATHS "${_uwp_reference_root}"
    EXPECTED_OUTPUTS
        Themes/generic.xbf
        Themes/themeresources.xbf
        Themes/compact_themeresources.xbf
        Themes/generic_perf2026.xbf
        Themes/themeresources_perf2026.xbf
    DEPENDS ${_task_inputs}
    TARGET_DEPENDS
        MuxcMetadata-component
        ProductGenXbf
        ProductMergeXaml-controls
        XamlCompilerTaskHost
)

winui_add_xbf_context(ProductXbf-controls-density
    OUTPUT_DIRECTORY "${_xbf_root}/controls-density/generated"
    OUTPUT_VARIABLE _density_outputs
    LANGUAGE CppWinRT
    LANGUAGE_SOURCE_EXTENSION ".cpp"
    ROOT_NAMESPACE Microsoft.UI.Xaml
    PROJECT_NAME Microsoft.UI.Xaml.Controls
    TARGET_PLATFORM_MIN_VERSION
        "${WINUI_WindowsAppSdkTargetPlatformVersion}"
    LOCAL_ASSEMBLY "${_muxc_midl_output}"
    PRECOMPILED_HEADER pch.h
    TASK_ASSEMBLY "${_task_assembly}"
    XAML_COMPILER_EXE "${_compiler_exe}"
    GENXBF_ROOT "${_genxbf_root}"
    GENXBF_DLL "${_genxbf_dll}"
    PAGES ${_density_pages}
    REFERENCES ${_density_references}
    SYSTEM_REFERENCES ${_system_contracts}
    REFERENCE_PATHS "${_uwp_reference_root}"
    EXPECTED_OUTPUTS
        DensityStyles/Compact.xbf
        DensityStyles/CompactDatePickerTimePickerFlyout.xbf
    DEPENDS ${_task_inputs}
    TARGET_DEPENDS
        MuxcMetadata-midl
        ProductGenXbf
        XamlCompilerTaskHost
)

winui_add_xbf_context(ProductXbf-tabular
    OUTPUT_DIRECTORY "${_xbf_root}/tabular/generated"
    OUTPUT_VARIABLE _tabular_outputs
    LANGUAGE CppWinRT
    LANGUAGE_SOURCE_EXTENSION ".cpp"
    ROOT_NAMESPACE Microsoft.UI.Xaml
    PROJECT_NAME Microsoft.UI.Xaml.Controls.Tabular
    TARGET_PLATFORM_MIN_VERSION "${WINUI_SDKVersion19H1}"
    LOCAL_ASSEMBLY "${_tabular_local_assembly}"
    PRECOMPILED_HEADER pch.h
    TASK_ASSEMBLY "${_task_assembly}"
    XAML_COMPILER_EXE "${_compiler_exe}"
    GENXBF_ROOT "${_genxbf_root}"
    GENXBF_DLL "${_genxbf_dll}"
    PAGES ${_tabular_pages}
    REFERENCES ${_tabular_references}
    SYSTEM_REFERENCES ${_system_contracts}
    REFERENCE_PATHS "${_uwp_reference_root}"
    EXPECTED_OUTPUTS
        Themes/generic.xbf
        Themes/themeresources.xbf
        Themes/compact_themeresources.xbf
        Themes/generic_perf2026.xbf
        Themes/themeresources_perf2026.xbf
    DEPENDS ${_task_inputs}
    TARGET_DEPENDS
        ProductGenXbf
        ProductMergeXaml-tabular
        ProductMetadata-public
        ProductMetadataTabular
        XamlCompilerTaskHost
)

add_custom_target(ProductXbf)
add_dependencies(ProductXbf
    ProductXbf-mux
    ProductXbf-controls
    ProductXbf-controls-density
    ProductXbf-tabular
)

add_library(WinUIProductXbfUsage INTERFACE)
add_library(WinUI::ProductXbf ALIAS WinUIProductXbfUsage)
add_dependencies(WinUIProductXbfUsage ProductXbf)
set_property(TARGET WinUIProductXbfUsage PROPERTY
    WINUI_PRODUCT_XBF_ROOT "${_xbf_root}"
)
set_property(TARGET WinUIProductXbfUsage PROPERTY
    WINUI_PRODUCT_XBF_MUX_OUTPUTS "${_mux_outputs}"
)
set_property(TARGET WinUIProductXbfUsage PROPERTY
    WINUI_PRODUCT_XBF_CONTROLS_OUTPUTS "${_controls_outputs}"
)
set_property(TARGET WinUIProductXbfUsage PROPERTY
    WINUI_PRODUCT_XBF_DENSITY_OUTPUTS "${_density_outputs}"
)
set_property(TARGET WinUIProductXbfUsage PROPERTY
    WINUI_PRODUCT_XBF_TABULAR_OUTPUTS "${_tabular_outputs}"
)
