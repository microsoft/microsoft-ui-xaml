# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUIMuxcProjectionUsage)
    message(FATAL_ERROR "Tabular requires the MUXC projection graph.")
endif()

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
    _muxc_cppwinrt_options
    WinUIMuxcProjectionUsage
    WINUI_MUXC_CPPWINRT_OPTIONS
)
get_target_property(
    _muxc_downlevel_references
    WinUIMuxcProjectionUsage
    WINUI_MUXC_DOWNLEVEL_REFERENCES
)
get_target_property(
    _muxc_generated
    WinUIMuxcProjectionUsage
    WINUI_MUXC_GENERATED_DIRECTORY
)
get_target_property(
    _muxc_midl_output
    WinUIMuxcProjectionUsage
    WINUI_MUXC_MIDL_OUTPUT
)
foreach(_value IN ITEMS
    _muxc_core_directory
    _muxc_core_outputs
    _muxc_cppwinrt_options
    _muxc_downlevel_references
    _muxc_generated
    _muxc_midl_output
)
    if(
        NOT DEFINED "${_value}"
        OR "${${_value}}" STREQUAL ""
        OR "${${_value}}" MATCHES "-NOTFOUND$"
    )
        message(FATAL_ERROR "MUXC did not publish ${_value} for Tabular.")
    endif()
endforeach()

set(_product_metadata_root "${WINUI_BUILD_ROOT}/product/metadata")
set(_product_metadata_inputs "${_product_metadata_root}/inputs")
set(
    _product_metadata_generated
    "${_product_metadata_root}/tabular/generated"
)
set(_projection_root "${WINUI_BUILD_ROOT}/product/projection/tabular")
set(_projection_inputs "${_projection_root}/inputs")
set(_projection_merged "${_projection_root}/Merged")
set(_projection_generated "${_projection_root}/generated")
set(
    _details_metadata
    "${WINUI_WinUIDetailsRoot}/lib/uap10.0"
)
set(_webview_metadata "${WINUI_WebView2Root}/lib")
set(
    _abi_metadata
    "${WINUI_WindowsSdkContractsRoot}/ref/netstandard2.0"
)
set(
    _ixp_projection_idl
    "${WINUI_BUILD_ROOT}/projections/ixp/generated/idl"
)

set(_tabular_idl_roster
    "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.Tabular.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ResizeGripper/ResizeGripper.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ResizeGripper/ResizeGripperAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TabularShaping/SortDirection.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SortIndicator/SortIndicator.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SortIndicator/SortIndicatorAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TableView/TableViewSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TableView/TableViewTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TableView/TableView.idl"
)
set(_tabular_core_references
    "${_muxc_core_directory}/Microsoft.Foundation.winmd"
    "${_muxc_core_directory}/Microsoft.Graphics.winmd"
    "${_muxc_core_directory}/Microsoft.UI.winmd"
    "${_muxc_core_directory}/Microsoft.UI.Xaml.winmd"
)
set(_tabular_references
    "${_details_metadata}/Microsoft.UI.Text.winmd"
    "${_muxc_midl_output}"
    "${_webview_metadata}/Microsoft.Web.WebView2.Core.winmd"
    "${WINUI_FoundationMetadataRoot}/Microsoft.Windows.ApplicationModel.Resources.winmd"
    ${_tabular_core_references}
)

set(
    _aggregate_idl
    "${_product_metadata_inputs}/Microsoft.UI.Xaml.Controls.Tabular.g.idl"
)
set(_midl_response "${_product_metadata_inputs}/tabular.midl.rsp")
cmake_path(NATIVE_PATH _aggregate_idl NORMALIZE _aggregate_idl_native)
cmake_path(NATIVE_PATH _midl_response NORMALIZE _midl_response_native)
set(_aggregate_lines)
foreach(_idl IN LISTS _tabular_idl_roster)
    list(APPEND _aggregate_lines "#include <${_idl}>")
endforeach()
winui_write_utf8_lines("${_aggregate_idl}" ${_aggregate_lines})

set(_midl_response_lines)
foreach(_winmd IN LISTS _tabular_references _muxc_downlevel_references)
    cmake_path(NATIVE_PATH _winmd NORMALIZE _winmd_native)
    list(APPEND _midl_response_lines "/reference \"${_winmd_native}\"")
endforeach()
winui_write_utf8_lines("${_midl_response}" ${_midl_response_lines})

set(_midl_include_directories
    "${WINUI_REPOSITORY_ROOT}/controls/idl-tabular"
    "${WINUI_REPOSITORY_ROOT}/controls/dev"
    "${WINUI_IxpRoot}/include"
    "${WINUI_WinUIDetailsRoot}/build/native/include/LiftedIXP"
    "${WINUI_WinUIDetailsRoot}/build/native/include/Misc"
    "${WINUI_FrameworkUdkRoot}/include"
    "${_ixp_projection_idl}"
    "${WINUI_WINDOWS_SDK_INCLUDE}/winrt"
    "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
    "${WINUI_WINDOWS_SDK_INCLUDE}/um"
    "${WINUI_WINDOWS_SDK_INCLUDE}/cppwinrt"
    "${WINUI_VC_TOOLS_ROOT}/include"
)
set(_metadata_dependencies
    ${_tabular_references}
    ${_muxc_downlevel_references}
)
winui_get_midl_tool_files(_midl_tools)

set(_metadata_working "${_product_metadata_root}/tabular/working")
set(_metadata_state "${_product_metadata_root}/tabular/state")
set(_metadata_manifest "${_metadata_state}/manifest.txt")
set(_metadata_expected "${_metadata_state}/expected.txt")
set(
    _metadata_output
    "${_product_metadata_generated}/Unmerged/Microsoft.UI.Xaml.Controls.Tabular.g.winmd"
)
set(
    _metadata_working_winmd
    "${_metadata_working}/Unmerged/Microsoft.UI.Xaml.Controls.Tabular.g.winmd"
)
set(
    _metadata_working_winrt_header
    "${_metadata_working}/Microsoft.UI.Xaml.Controls.Tabular.g_winrt_p.h"
)
set(
    _metadata_working_header
    "${_metadata_working}/microsoft.ui.xaml.controls.tabular.g.h"
)
set(_metadata_working_dlldata "${_metadata_working}/dlldata.c")
set(
    _metadata_working_iid
    "${_metadata_working}/microsoft.ui.xaml.controls.tabular.g_i.c"
)
set(
    _metadata_working_proxy
    "${_metadata_working}/microsoft.ui.xaml.controls.tabular.g_p.c"
)
set(
    _metadata_working_tlb
    "${_metadata_working}/microsoft.ui.xaml.controls.tabular.g.tlb"
)
cmake_path(NATIVE_PATH _metadata_working NORMALIZE _metadata_working_native)
cmake_path(NATIVE_PATH _metadata_working_winmd NORMALIZE _metadata_working_winmd_native)
cmake_path(
    NATIVE_PATH _metadata_working_winrt_header
    NORMALIZE _metadata_working_winrt_header_native
)
cmake_path(
    NATIVE_PATH _metadata_working_header
    NORMALIZE _metadata_working_header_native
)
cmake_path(
    NATIVE_PATH _metadata_working_dlldata
    NORMALIZE _metadata_working_dlldata_native
)
cmake_path(NATIVE_PATH _metadata_working_iid NORMALIZE _metadata_working_iid_native)
cmake_path(
    NATIVE_PATH _metadata_working_proxy
    NORMALIZE _metadata_working_proxy_native
)
cmake_path(NATIVE_PATH _metadata_working_tlb NORMALIZE _metadata_working_tlb_native)
cmake_path(NATIVE_PATH _abi_metadata NORMALIZE _abi_metadata_native)
set(_midl_native_include_options)
foreach(_include_directory IN LISTS _midl_include_directories)
    cmake_path(
        NATIVE_PATH _include_directory
        NORMALIZE _include_directory_native
    )
    list(APPEND
        _midl_native_include_options
        "/I${_include_directory_native}"
    )
endforeach()
winui_write_utf8_lines(
    "${_metadata_expected}"
    "Unmerged/Microsoft.UI.Xaml.Controls.Tabular.g.winmd"
)
add_custom_command(
    OUTPUT "${_metadata_output}" "${_metadata_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_metadata_working}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_metadata_working}/Unmerged"
    COMMAND
        "${CMAKE_COMMAND}" -E env
        "PATH=${WINUI_MIDL_ENVIRONMENT_PATH}"
        "TEMP=${_metadata_working_native}"
        "TMP=${_metadata_working_native}"
        "$<TARGET_FILE:WinUI::Midl>"
        /D _STL140_
        /D _MT=1
        /D MUX_PRERELEASE
        /D WINUI_PRERELEASE
        ${_midl_native_include_options}
        /metadata_dir "${_abi_metadata_native}"
        /cpp_cmd cl.exe
        /no_def_idir
        /winrt
        /W1
        /nologo
        /char unsigned
        /env "${WINUI_NATIVE_ARCH}"
        /lcid 1033
        /target NT100
        /out "${_metadata_working_native}"
        /winmd "${_metadata_working_winmd_native}"
        /winrt_header "${_metadata_working_winrt_header_native}"
        /h "${_metadata_working_header_native}"
        /dlldata "${_metadata_working_dlldata_native}"
        /iid "${_metadata_working_iid_native}"
        /proxy "${_metadata_working_proxy_native}"
        /tlb "${_metadata_working_tlb_native}"
        /nomidl
        /no_stamp
        /no_settings_comment
        /sal
        /Zp8
        /ms_ext
        /enable_true_async true
        /ns_prefix optional
        "@${_midl_response_native}"
        /noattributename
        "${_aggregate_idl_native}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_metadata_working}"
        "-DDESTINATION=${_product_metadata_generated}"
        "-DMANIFEST=${_metadata_manifest}"
        "-DEXPECTED=${_metadata_expected}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        MuxcMetadata-midl
        PackageProjections
        ${_midl_tools}
        ${_tabular_idl_roster}
        ${_tabular_references}
        ${_muxc_downlevel_references}
        ${_muxc_core_outputs}
        "${_aggregate_idl}"
        "${_midl_response}"
        "${_metadata_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(ProductMetadataTabular DEPENDS
    "${_metadata_output}"
    "${_metadata_manifest}"
)
add_custom_target(ProductMetadataTabular-inputs DEPENDS
    "${_aggregate_idl}"
    "${_midl_response}"
    "${_metadata_expected}"
)
add_dependencies(
    ProductMetadataTabular
    ProductMetadataTabular-inputs
    MuxcMetadata-midl
    PackageProjections
)

get_filename_component(_muxc_midl_directory "${_muxc_midl_output}" DIRECTORY)
set(_merge_working "${_projection_root}/merge/working")
set(_merge_state "${_projection_root}/merge/state")
set(_merge_manifest "${_merge_state}/manifest.txt")
set(_merge_expected "${_merge_state}/expected.txt")
set(_component_metadata
    "${_projection_merged}/Microsoft.UI.Private.Controls.winmd"
    "${_projection_merged}/Microsoft.UI.Xaml.Controls.Tabular.winmd"
    "${_projection_merged}/Microsoft.UI.Xaml.XamlTypeInfo.winmd"
)
winui_write_utf8_lines(
    "${_merge_expected}"
    Microsoft.UI.Private.Controls.winmd
    Microsoft.UI.Xaml.Controls.Tabular.winmd
    Microsoft.UI.Xaml.XamlTypeInfo.winmd
)
add_custom_command(
    OUTPUT ${_component_metadata} "${_merge_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_merge_working}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_merge_working}"
    COMMAND
        WinUI::MdMerge
        -metadata_dir "${_details_metadata}/."
        -metadata_dir "${_muxc_midl_directory}/."
        -metadata_dir "${_webview_metadata}/."
        -metadata_dir "${WINUI_FoundationMetadataRoot}/."
        -metadata_dir "${_muxc_core_directory}/."
        -metadata_dir "${_abi_metadata}/."
        -i "${_metadata_output}"
        -o "${_merge_working}"
        -partial
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_merge_working}"
        "-DDESTINATION=${_projection_merged}"
        "-DMANIFEST=${_merge_manifest}"
        "-DEXPECTED=${_merge_expected}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        MuxcMetadata-midl
        WinUI::MdMerge
        "${_metadata_output}"
        "${_muxc_midl_output}"
        ${_muxc_core_outputs}
        ${_metadata_dependencies}
        "${_merge_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(TabularMetadata DEPENDS
    ${_component_metadata}
    "${_merge_manifest}"
)
add_custom_target(TabularMetadata-inputs DEPENDS "${_merge_expected}")
add_dependencies(TabularMetadata TabularMetadata-inputs ProductMetadataTabular)

set(_platform_response "${_projection_inputs}/platform.rsp")
set(_reference_response "${_projection_inputs}/reference.rsp")
set(_component_response "${_projection_inputs}/component.rsp")
set(
    _tabular_cppwinrt_options
    ${_muxc_cppwinrt_options}
    "-reference \"${_muxc_midl_output}\""
)

set(_platform_response_lines ${_tabular_cppwinrt_options})
foreach(_winmd IN LISTS _muxc_downlevel_references)
    list(APPEND _platform_response_lines "-in \"${_winmd}\"")
endforeach()
list(APPEND _platform_response_lines
    "-out \"${_projection_root}/projection/working/.\""
)
winui_write_utf8_lines("${_platform_response}" ${_platform_response_lines})

set(_reference_response_lines ${_tabular_cppwinrt_options})
foreach(_winmd IN LISTS _tabular_references)
    list(APPEND _reference_response_lines "-in \"${_winmd}\"")
endforeach()
foreach(_winmd IN LISTS _muxc_downlevel_references)
    list(APPEND _reference_response_lines "-ref \"${_winmd}\"")
endforeach()
list(APPEND _reference_response_lines
    "-out \"${_projection_root}/projection/working/.\""
)
winui_write_utf8_lines("${_reference_response}" ${_reference_response_lines})

set(_component_response_lines
    ${_tabular_cppwinrt_options}
    -overwrite
    "-name Microsoft.UI.Xaml"
    "-pch pch.h"
    "-comp \"${_projection_root}/projection/working/sources\""
    -opt
)
foreach(_winmd IN LISTS _component_metadata)
    list(APPEND _component_response_lines "-in \"${_winmd}\"")
endforeach()
foreach(_winmd IN LISTS _tabular_references _muxc_downlevel_references)
    list(APPEND _component_response_lines "-ref \"${_winmd}\"")
endforeach()
list(APPEND _component_response_lines
    "-out \"${_projection_root}/projection/working/.\""
)
winui_write_utf8_lines("${_component_response}" ${_component_response_lines})

set(_projection_working "${_projection_root}/projection/working")
set(_projection_state_directory "${_projection_root}/projection/state")
set(_projection_manifest "${_projection_state_directory}/manifest.txt")
set(_projection_state "${_projection_state_directory}/outputs.state")
set(_projection_expected "${_projection_state_directory}/expected.txt")
set(_projection_outputs
    "${_projection_generated}/winrt/base.h"
    "${_projection_generated}/module.g.cpp"
    "${_projection_generated}/Controls/Tabular/TableView.g.h"
)
winui_write_utf8_lines(
    "${_projection_expected}"
    winrt/base.h
    module.g.cpp
    Controls/Tabular/TableView.g.h
)
winui_add_generated_state(
    TabularProjections-state
    ROOT "${_projection_generated}"
    MANIFEST "${_projection_manifest}"
    STATE "${_projection_state}"
)
add_custom_command(
    OUTPUT ${_projection_outputs} "${_projection_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_projection_working}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_projection_working}/Unmerged"
    COMMAND WinUI::CppWinRT "@${_platform_response}"
    COMMAND WinUI::CppWinRT "@${_reference_response}"
    COMMAND WinUI::CppWinRT "@${_component_response}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_muxc_generated}/winrt/base.h"
        "-DDESTINATION=${_projection_working}/winrt/base.h"
        -P "${WINUI_COPY_FILE_SCRIPT}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_projection_working}"
        "-DDESTINATION=${_projection_generated}"
        "-DMANIFEST=${_projection_manifest}"
        "-DEXPECTED=${_projection_expected}"
        "-DSTATE=${_projection_state}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        "${_projection_state}"
        WinUI::CppWinRT
        "${_platform_response}"
        "${_reference_response}"
        "${_component_response}"
        "${_muxc_generated}/winrt/base.h"
        "${_muxc_midl_output}"
        MuxcMetadata-normal
        ${_component_metadata}
        ${_tabular_references}
        ${_muxc_downlevel_references}
        ${_metadata_dependencies}
        "${_projection_expected}"
        "${WINUI_COPY_FILE_SCRIPT}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(TabularProjections DEPENDS
    ${_projection_outputs}
    "${_projection_manifest}"
)
add_custom_target(TabularProjections-inputs DEPENDS
    "${_platform_response}"
    "${_reference_response}"
    "${_component_response}"
    "${_projection_expected}"
)
add_dependencies(
    TabularProjections
    TabularProjections-inputs
    MuxcMetadata-normal
    TabularMetadata
    TabularProjections-state
)

add_library(WinUITabularProjectionUsage INTERFACE)
add_library(WinUI::TabularProjections ALIAS WinUITabularProjectionUsage)
add_dependencies(WinUITabularProjectionUsage TabularProjections)
target_include_directories(WinUITabularProjectionUsage INTERFACE
    "${_projection_generated}"
)
target_compile_definitions(WinUITabularProjectionUsage INTERFACE
    "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:WINUI_TABULAR_PROJECTION_BASE_HEADER=\"${_projection_generated}/winrt/base.h\">"
)
set_property(TARGET WinUITabularProjectionUsage PROPERTY
    WINUI_TABULAR_METADATA_OUTPUT "${_metadata_output}"
)

set(_controls_root "${WINUI_REPOSITORY_ROOT}/controls")
set(_tabular_sources
    dev/DllHost/XamlType.cpp
    dev/DllHost/XamlMember.cpp
    dev/DllHost/SharedHelpers.cpp
    dev/Telemetry/TypeLogging.cpp
    dev/Telemetry/MuxcTraceLogging.cpp
    dev/Telemetry/RuntimeProfiler.cpp
    dev/Telemetry/InkTelemetry.cpp
    dev/ResourceHelper/ResourceAccessor.cpp
    dev/ResourceHelper/Utils.cpp
    dev/Generated/ResizeGripper.properties.cpp
    dev/ResizeGripper/ResizeGripper.cpp
    dev/ResizeGripper/ResizeGripperAutomationPeer.cpp
    dev/ResizeGripper/ResizeGripperDragCompletedEventArgs.cpp
    dev/ResizeGripper/ResizeGripperDragDeltaEventArgs.cpp
    dev/TabularShaping/ShapingHelpers.cpp
    dev/TabularShaping/ShapingDescriptions.cpp
    dev/TabularShaping/ShapingPipeline.cpp
    dev/TabularShaping/ParentKeyIndex.cpp
    dev/TabularShaping/RowExpansionModel.cpp
    dev/ShapedItemsSource/LiveShapingTracker.cpp
    dev/ShapedItemsSource/RowIdentity.cpp
    dev/ShapedItemsSource/ShapedGroup.cpp
    dev/ShapedItemsSource/ShapedItemsSource.cpp
    dev/GroupedSourceAdapter/GroupedEntry.cpp
    dev/GroupedSourceAdapter/GroupedSourceAdapter.cpp
    dev/HierarchicalSourceAdapter/HierarchicalSourceAdapter.cpp
    dev/Generated/SortIndicator.properties.cpp
    dev/SortIndicator/SortIndicator.cpp
    dev/SortIndicator/SortIndicatorAutomationPeer.cpp
    dev/Generated/TableView.properties.cpp
    dev/Generated/TableViewColumn.properties.cpp
    dev/Generated/TableViewTextColumn.properties.cpp
    dev/Generated/TableViewTemplateColumn.properties.cpp
    dev/Generated/TableViewRow.properties.cpp
    dev/Generated/TableViewCellsPanel.properties.cpp
    dev/Generated/TableViewGroupHeader.properties.cpp
    dev/Generated/TableViewSource.properties.cpp
    dev/Generated/TableViewRowTemplateSelector.properties.cpp
    dev/Generated/TableViewTestHooks.properties.cpp
    dev/TableView/TableView.cpp
    dev/TableView/TableViewTelemetry.cpp
    dev/TableView/TableViewTip.cpp
    dev/TableView/TableView_Tip.cpp
    dev/TableView/TableView_Telemetry.cpp
    dev/TableView/TableView_ContextMenu.cpp
    dev/TableView/TableView_Columns.cpp
    dev/TableView/TableView_ColumnReorder.cpp
    dev/TableView/TableViewTestHooks.cpp
    dev/TableView/TableView_Keyboard.cpp
    dev/TableView/TableView_Layout.cpp
    dev/TableView/TableViewColumn.cpp
    dev/TableView/TableViewTextColumn.cpp
    dev/TableView/TableViewTemplateColumn.cpp
    dev/TableView/TableViewRow.cpp
    dev/TableView/TableViewCellsPanel.cpp
    dev/TableView/TableViewAutomationPeer.cpp
    dev/TableView/TableViewRowAutomationPeer.cpp
    dev/TableView/TableViewColumnHeaderAutomationPeer.cpp
    dev/TableView/TableViewCellAutomationPeer.cpp
    dev/TableView/TableViewGroupHeader.cpp
    dev/TableView/TableViewColumnHeader.cpp
    dev/TableView/TableViewGroupHeaderAutomationPeer.cpp
    dev/TableView/TableViewGroupInfo.cpp
    dev/TableView/TableViewRowInfo.cpp
    dev/TableView/RowMetadataProvider.cpp
    dev/TableView/TableViewSource.cpp
    dev/TableView/TableView_Editing.cpp
    dev/TableView/TableView_EditingInput.cpp
    dev/TableView/TableView_Grouping.cpp
    dev/TableView/TableView_Sort.cpp
    dev/TableView/TableViewRowTemplateSelector.cpp
    dev/TableView/TableView_Selection.cpp
    dev/Common/GridCoordinateHelper.cpp
    dev/dll-tabular/MUXControlsFactory.cpp
    dev/dll-tabular/dllmain.cpp
    dev/Generated/TabularControlsResources.properties.cpp
    dev/dll-tabular/TabularControlsResources.cpp
    dev/dll-tabular/XamlMetadataProvider.cpp
)
list(TRANSFORM _tabular_sources PREPEND "${_controls_root}/")
set_property(
    SOURCE "${_controls_root}/dev/dll-tabular/XamlMetadataProvider.cpp"
    APPEND PROPERTY COMPILE_OPTIONS
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:/clang:-Wno-missing-field-initializers>"
)

if("$ENV{NETFXSDKDir}" STREQUAL "")
    message(FATAL_ERROR "The initialized environment does not define NETFXSDKDir.")
endif()
file(TO_CMAKE_PATH "$ENV{NETFXSDKDir}" _netfx_sdk_root)

set(
    _output_directory
    "${CMAKE_BINARY_DIR}/$<CONFIG>/controls/dev/dll-tabular"
)
set(
    _resource
    "${_output_directory}/Microsoft.UI.Xaml.Controls.Tabular.res"
)
set(_module "${_projection_generated}/module.g.cpp")

function(_winui_configure_tabular_compile_target target)
    winui_configure_controls_target("${target}")
    target_link_libraries("${target}" PRIVATE
        WinUI::ProductVersion
        WinUI::NativeHeaders
        WinUI::TabularProjections
    )
    target_include_directories("${target}" BEFORE PRIVATE
        "${_projection_generated}"
        "${_projection_generated}/Automation/Peers"
        "${_projection_generated}/Controls"
        "${_projection_generated}/Controls/Primitives"
        "${_projection_generated}/Controls/Tabular"
        "${_projection_generated}/Controls/Tabular/Primitives"
        "${_projection_generated}/Data"
        "${_projection_generated}/Media"
        "${_projection_generated}/XamlTypeInfo"
        "${_projection_generated}/Microsoft/UI/Private/Composition/Effects"
        "${_projection_generated}/Microsoft/UI/Private/Controls"
        "${_projection_generated}/Microsoft/UI/Private/Media"
    )
    target_include_directories("${target}" PRIVATE
        "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/com/inc"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/Generated"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/GeneratedExperimental"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${_output_directory}"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/Common"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/inc"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/DllHost"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/Telemetry"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/ResourceHelper"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/ResizeGripper"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/TabularShaping"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/ShapedItemsSource"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/GroupedSourceAdapter"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/HierarchicalSourceAdapter"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/SortIndicator"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/TableView"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
        "${WINUI_BUILD_ROOT}/Temp"
    )
    target_include_directories("${target}" SYSTEM BEFORE PRIVATE
        "${WINUI_TestInProductionRoot}/inc"
        "${WINUI_TestInProductionRoot}/inc/tip"
        "${WINUI_TabularWilRoot}/include"
        "${WINUI_WebView2Root}/build/native/include-winrt"
        "${WINUI_WebView2Root}/build/native/include"
        "${WINUI_WilRoot}/include"
        "${WINUI_WINDOWS_SDK_INCLUDE}/ucrt"
        "${WINUI_WINDOWS_SDK_INCLUDE}/um"
        "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
        "${WINUI_WINDOWS_SDK_INCLUDE}/winrt"
        "${WINUI_WINDOWS_SDK_INCLUDE}/cppwinrt"
        "${_netfx_sdk_root}/Include/um/winrt"
        "${WINUI_IxpRoot}/include"
        "${WINUI_WinUIDetailsRoot}/build/native/include/LiftedIXP"
        "${WINUI_WinUIDetailsRoot}/build/native/include/Misc"
        "${WINUI_FrameworkUdkRoot}/include"
    )
    target_compile_definitions("${target}" PRIVATE
        TABULAR_BINARY_EMITS_THEME_RESOURCES
        MUXCONTROLS_TABULAR
        RESIZEGRIPPER_INCLUDED
        GROUPEDSOURCEADAPTER_INCLUDED
        HIERARCHICALSOURCEADAPTER_INCLUDED
        SORTINDICATOR_INCLUDED
        TABLEVIEW_INCLUDED
    )
    target_compile_options("${target}" PRIVATE
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/FU${WINUI_VC_TOOLS_ROOT}/lib/x86/store/references/platform.winmd>"
    )
endfunction()

add_custom_command(
    OUTPUT "${_resource}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_output_directory}"
    COMMAND
        WinUI::Rc
        /nologo
        /l0x0409
        "$<$<CONFIG:chk>:/DDEBUG;/DDBG>"
        /D_UNICODE
        /DUNICODE
        "/DWINUI_MAJOR_VERSION=${WINUI_ProductMajorVersion}"
        "/DWINUI_MINOR_VERSION=${WINUI_ProductMinorVersion}"
        "/DWINUI_BUILD_VERSION=${WINUI_ProductBuildVersion}"
        "/DWINUI_PATCH_VERSION=${WINUI_ProductPatchVersion}"
        "/I${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
        "/I${WINUI_BUILD_ROOT}/Temp"
        /fo "${_resource}"
        "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.Tabular.rc"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.Tabular.rc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WinUIrc.ver"
        "${WINUI_PRODUCT_INFO_HEADER}"
        "${WINUI_SOURCE_REVISION_HEADER}"
        WinUI::Rc
        "${WINUI_RC_DLL}"
        WinUISourceRevisionHeader
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
set_source_files_properties(
    "${_module}"
    PROPERTIES GENERATED TRUE
)
winui_set_generated_external_objects(
    "${_resource}"
)

add_library(MicrosoftUIXamlControlsTabular SHARED
    ${_tabular_sources}
    "${_module}"
    "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.Tabular.def"
    "${_resource}"
)
add_library(
    WinUI::MicrosoftUIXamlControlsTabular
    ALIAS MicrosoftUIXamlControlsTabular
)
add_custom_target(MicrosoftUIXamlControlsTabularResources DEPENDS "${_resource}")
add_dependencies(MicrosoftUIXamlControlsTabularResources WinUISourceRevisionHeader)
add_dependencies(
    MicrosoftUIXamlControlsTabular
    MicrosoftUIXamlControlsTabularResources
)

_winui_configure_tabular_compile_target(MicrosoftUIXamlControlsTabular)
target_precompile_headers(MicrosoftUIXamlControlsTabular PRIVATE pch.h)
target_link_libraries(MicrosoftUIXamlControlsTabular PRIVATE
    WinUI::WebView2Loader
    user32
    mincore
    dxguid
    dcomp
    WindowsApp
    WindowsApp
    ucrt
    "$<TARGET_FILE:WinUI::SpectreLibCmt>"
    "$<TARGET_FILE:WinUI::SpectreLibCpmt>"
    "$<TARGET_FILE:WinUI::SpectreLibVcruntime>"
)
target_link_options(MicrosoftUIXamlControlsTabular PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/APPCONTAINER>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEBUG:FULL>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEFAULTLIB:ucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/GUARD:CF>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/INCREMENTAL:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MAP:${_output_directory}/Microsoft.UI.Xaml.Controls.Tabular.map>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libucrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcmt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcmtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcpmt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcpmtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:ucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:ucrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcprt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcprtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:vccorlib.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:vccorlibd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SUBSYSTEM:CONSOLE>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/TLBID:1>"
    "$<$<LINK_LANG_AND_ID:CXX,MSVC>:/WINMD>"
    "$<$<LINK_LANG_AND_ID:CXX,MSVC>:/WINMDFILE:${_output_directory}/Microsoft.UI.Xaml.Controls.Tabular.winmd>"
    "$<$<AND:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:chk>>:/OPT:NOREF;/OPT:NOICF>"
    "$<$<AND:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>>:/OPT:REF;/OPT:ICF>"
    "$<$<AND:$<LINK_LANG_AND_ID:CXX,MSVC>,$<CONFIG:fre>>:/LTCGOUT:${_output_directory}/Microsoft.UI.Xaml.Controls.Tabular.iobj;/DEBUGTYPE:CV,FIXUP>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/Brepro>"
)
set_target_properties(MicrosoftUIXamlControlsTabular PROPERTIES
    COMPILE_PDB_NAME vc143
    LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY
    OUTPUT_NAME Microsoft.UI.Xaml.Controls.Tabular
    PDB_NAME Microsoft.UI.Xaml.Controls.Tabular
    PREFIX ""
)
winui_set_target_output_directory(
    MicrosoftUIXamlControlsTabular
    controls/dev/dll-tabular
)

add_custom_target(Tabular DEPENDS MicrosoftUIXamlControlsTabular)
