# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

foreach(_target IN ITEMS
    WinUINativeAbiUsage
    WinUIMuxcProjectionUsage
    WinUITabularProjectionUsage
)
    if(NOT TARGET "${_target}")
        message(FATAL_ERROR
            "Product metadata requires the ${_target} producer."
        )
    endif()
endforeach()

get_target_property(
    _abi_metadata_root
    WinUINativeAbiUsage
    WINUI_ABI_METADATA_ROOT
)
get_target_property(
    _muxc_midl_output
    WinUIMuxcProjectionUsage
    WINUI_MUXC_MIDL_OUTPUT
)
get_target_property(
    _tabular_metadata_output
    WinUITabularProjectionUsage
    WINUI_TABULAR_METADATA_OUTPUT
)
foreach(_value IN ITEMS
    _abi_metadata_root
    _muxc_midl_output
    _tabular_metadata_output
)
    if(
        NOT DEFINED "${_value}"
        OR "${${_value}}" STREQUAL ""
        OR "${${_value}}" MATCHES "-NOTFOUND$"
    )
        message(FATAL_ERROR
            "Product metadata producer did not publish ${_value}."
        )
    endif()
endforeach()

set(_metadata_root "${WINUI_BUILD_ROOT}/product/metadata")
set(_public_generated "${_metadata_root}/public/generated")
set(_private_generated "${_metadata_root}/private/generated")
set(_public_references "${_metadata_root}/public/references")
set(_registration_root "${_metadata_root}/registrations")

file(TO_CMAKE_PATH "${WINUI_WinUIDetailsRoot}" _details_root)
file(TO_CMAKE_PATH "${WINUI_WebView2Root}" _webview_root)
file(TO_CMAKE_PATH "${WINUI_FoundationMetadataRoot}" _mrt_metadata)
file(TO_CMAKE_PATH "${WINUI_WindowsSdkContractsRoot}" _contracts_root)
file(TO_CMAKE_PATH "${WINUI_IxpMetadataRoot}" _ixp_metadata_root)
file(TO_CMAKE_PATH "${WINUI_IxpRoot}" _ixp_root)
file(TO_CMAKE_PATH "${WINUI_MuxCustomBuildTasksRoot}" _task_root)

set(_details_metadata "${_details_root}/lib/uap10.0")
set(_webview_metadata "${_webview_root}/lib")
set(_downlevel_metadata "${_contracts_root}/ref/netstandard2.0")
set(_text_metadata "${_details_metadata}/Microsoft.UI.Text.winmd")
set(_charts_metadata "${_details_metadata}/Microsoft.UI.Xaml.Controls.Charts.winmd")
set(
    _webview_winmd
    "${_webview_metadata}/Microsoft.Web.WebView2.Core.winmd"
)
set(
    _mrt_winmd
    "${_mrt_metadata}/Microsoft.Windows.ApplicationModel.Resources.winmd"
)
set(
    _storage_winmd
    "${_mrt_metadata}/Microsoft.Windows.Storage.winmd"
)
set(_ixp_manifest "${_ixp_root}/runtimes-framework/package.appxfragment")
set(_registration_runner
    "${WINUI_REPOSITORY_ROOT}/build/cmake/scripts/Invoke-ProductMetadataRegistrations.ps1"
)
set(_registration_task_directory
    "${_task_root}/build"
)

set(_abi_main "${_abi_metadata_root}/main")
set(_abi_controls "${_abi_metadata_root}/controls")
set(_abi_core "${_abi_metadata_root}/core")
set(_abi_phone "${_abi_metadata_root}/phone")
set(
    _main_metadata
    "${_abi_main}/microsoft.ui.xaml/generated/microsoft.ui.xaml.winmd"
)
set(
    _private_metadata
    "${_abi_main}/microsoft.ui.xaml.private/generated/microsoft.ui.xaml.private.winmd"
)
set(
    _declarations_metadata
    "${_abi_main}/windows.foundation.declarations/generated/windows.foundation.declarations.winmd"
)
set(
    _controls_metadata
    "${_abi_controls}/microsoft.ui.xaml.controls.controls/generated/microsoft.ui.xaml.controls.controls.winmd"
)
set(
    _controls2_metadata
    "${_abi_controls}/microsoft.ui.xaml.controls.controls2/generated/microsoft.ui.xaml.controls.controls2.winmd"
)
set(
    _core_metadata
    "${_abi_core}/microsoft.ui.xaml.coretypes/generated/microsoft.ui.xaml.coretypes.winmd"
)
set(
    _core2_metadata
    "${_abi_core}/microsoft.ui.xaml.coretypes2/generated/microsoft.ui.xaml.coretypes2.winmd"
)
set(
    _phone_metadata
    "${_abi_phone}/microsoft.ui.xaml.phone/generated/microsoft.ui.xaml.phone.winmd"
)

set(_public_inputs
    "${_ixp_metadata_root}/Microsoft.Foundation.winmd"
    "${_ixp_metadata_root}/Microsoft.Graphics.winmd"
    "${_ixp_metadata_root}/Microsoft.UI.winmd"
    "${_muxc_midl_output}"
    "${_tabular_metadata_output}"
    "${_main_metadata}"
    "${_declarations_metadata}"
    "${_controls_metadata}"
    "${_controls2_metadata}"
    "${_core_metadata}"
    "${_core2_metadata}"
    "${_phone_metadata}"
)
if(EXISTS "${_charts_metadata}")
    list(APPEND _public_inputs "${_charts_metadata}")
endif()
set(_private_inputs ${_public_inputs} "${_private_metadata}")

set(_merge_directories
    "${_webview_metadata}"
    "${_mrt_metadata}"
    "${_downlevel_metadata}"
    "${_public_references}"
)
set(_required_inputs
    "${_text_metadata}"
    "${_webview_winmd}"
    "${_mrt_winmd}"
    "${_storage_winmd}"
    "${_ixp_manifest}"
    "${_registration_runner}"
)
foreach(_input IN LISTS _required_inputs)
    if(NOT EXISTS "${_input}")
        message(FATAL_ERROR "Required product metadata input is missing: ${_input}")
    endif()
endforeach()
set(_required_directories
    "${_webview_metadata}"
    "${_mrt_metadata}"
    "${_downlevel_metadata}"
    "${_ixp_metadata_root}"
    "${_registration_task_directory}"
)
foreach(_directory IN LISTS _required_directories)
    if(NOT IS_DIRECTORY "${_directory}")
        message(FATAL_ERROR
            "Required product metadata directory is missing: ${_directory}"
        )
    endif()
endforeach()

file(GLOB_RECURSE _merge_metadata_inputs
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${_webview_metadata}/*.winmd"
    "${_mrt_metadata}/*.winmd"
    "${_downlevel_metadata}/*.winmd"
)
file(GLOB _registration_metadata_inputs
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${_downlevel_metadata}/*.winmd"
    "${_ixp_metadata_root}/*.winmd"
)
file(GLOB _registration_task_inputs
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${_registration_task_directory}/*.dll"
)
if(NOT _registration_task_inputs)
    message(FATAL_ERROR
        "Product metadata registration task directory contains no assemblies: "
        "${_registration_task_directory}"
    )
endif()

set(_reference_output "${_public_references}/Microsoft.UI.Text.winmd")
add_custom_command(
    OUTPUT "${_reference_output}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_text_metadata}"
        "-DDESTINATION=${_reference_output}"
        -P "${WINUI_COPY_FILE_SCRIPT}"
    DEPENDS
        "${_text_metadata}"
        "${WINUI_COPY_FILE_SCRIPT}"
    VERBATIM
)
add_custom_target(ProductMetadataReference DEPENDS "${_reference_output}")

set(_merge_metadata_arguments)
foreach(_directory IN LISTS _merge_directories)
    list(APPEND _merge_metadata_arguments -metadata_dir "${_directory}")
endforeach()

set(_public_names
    Microsoft.Foundation.winmd
    Microsoft.Graphics.winmd
    Microsoft.UI.winmd
    Microsoft.UI.Xaml.winmd
)
set(_private_names ${_public_names} Microsoft.UI.Private.winmd)

foreach(_stage IN ITEMS public private)
    set(_inputs "${_${_stage}_inputs}")
    set(_names "${_${_stage}_names}")
    set(_generated "${_metadata_root}/${_stage}/generated")
    set(_working "${_metadata_root}/${_stage}/working")
    set(_state "${_metadata_root}/${_stage}/state")
    set(_manifest "${_state}/manifest.txt")
    set(_expected "${_state}/expected.txt")
    winui_write_utf8_lines("${_expected}" ${_names})

    set(_input_arguments)
    foreach(_input IN LISTS _inputs)
        list(APPEND _input_arguments -i "${_input}")
    endforeach()
    set(_stage_arguments)
    if(_stage STREQUAL "public")
        list(APPEND _stage_arguments
            -createPublicMetadata
            -transformExperimental:transform
        )
    endif()

    set(_outputs)
    foreach(_name IN LISTS _names)
        list(APPEND _outputs "${_generated}/${_name}")
    endforeach()

    add_custom_command(
        OUTPUT ${_outputs} "${_manifest}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_working}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_working}"
        COMMAND
            WinUI::MdMerge
            ${_merge_metadata_arguments}
            ${_input_arguments}
            -o "${_working}"
            -partial
            -n:2
            -n:Microsoft.UI.Xaml:3
            -n:Microsoft.UI.Private:3
            ${_stage_arguments}
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_working}"
            "-DDESTINATION=${_generated}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected}"
            "-DFILES=${_expected}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            "NativeAbi-${WINUI_METADATA_CONFIGURATION}"
            MuxcMetadata-midl
            ProductMetadataTabular
            WinUI::MdMerge
            ${_inputs}
            ${_merge_metadata_inputs}
            "${_reference_output}"
            "${_expected}"
            "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        VERBATIM
    )
    add_custom_target("ProductMetadata-${_stage}" DEPENDS
        ${_outputs}
        "${_manifest}"
    )
    add_custom_target("ProductMetadata-${_stage}-inputs" DEPENDS "${_expected}")
    add_dependencies(
        "ProductMetadata-${_stage}"
        "ProductMetadata-${_stage}-inputs"
        "NativeAbi-${WINUI_METADATA_CONFIGURATION}"
        MuxcMetadata-midl
        ProductMetadataReference
        ProductMetadataTabular
    )
    set("_${_stage}_outputs" "${_outputs}")
endforeach()

set(_registration_base
    "${_controls_metadata}|Microsoft.UI.Xaml.dll"
    "${_controls2_metadata}|Microsoft.UI.Xaml.dll"
    "${_muxc_midl_output}|Microsoft.UI.Xaml.Controls.dll"
    "${_tabular_metadata_output}|Microsoft.UI.Xaml.Controls.Tabular.dll"
    "${_core_metadata}|Microsoft.UI.Xaml.dll"
    "${_core2_metadata}|Microsoft.UI.Xaml.dll"
    "${_phone_metadata}|Microsoft.UI.Xaml.Phone.dll"
    "${_private_metadata}|Microsoft.UI.Xaml.dll"
    "${_main_metadata}|Microsoft.UI.Xaml.dll"
    "${_declarations_metadata}|Microsoft.UI.Xaml.dll"
)
set(_registration_base_inputs
    "${_controls_metadata}"
    "${_controls2_metadata}"
    "${_muxc_midl_output}"
    "${_tabular_metadata_output}"
    "${_core_metadata}"
    "${_core2_metadata}"
    "${_phone_metadata}"
    "${_private_metadata}"
    "${_main_metadata}"
    "${_declarations_metadata}"
)
if(EXISTS "${_charts_metadata}")
    list(APPEND _registration_base "${_charts_metadata}|Microsoft.UI.Xaml.Controls.Charts.dll")
    list(APPEND _registration_base_inputs "${_charts_metadata}")
endif()
string(
    JOIN
    ";"
    _registration_metadata_directories
    "${_downlevel_metadata}"
    "${_ixp_metadata_root}"
)

set(_registration_targets)
foreach(_stage IN ITEMS public private)
    set(_items ${_registration_base})
    set(_registration_inputs ${_registration_base_inputs})
    if(_stage STREQUAL "private")
        list(APPEND _items
            "${_mrt_winmd}|Microsoft.Windows.ApplicationModel.Resources.dll"
            "${_storage_winmd}|Microsoft.WindowsAppRuntime.dll"
        )
        list(APPEND _registration_inputs
            "${_mrt_winmd}"
            "${_storage_winmd}"
        )
    endif()
    list(APPEND _items
        "${_text_metadata}|WinUIEdit.dll"
        "${_webview_winmd}|Microsoft.Web.WebView2.Core.dll"
    )
    list(APPEND _registration_inputs
        "${_text_metadata}"
        "${_webview_winmd}"
    )
    string(JOIN ";" _winmds ${_items})

    set(_working "${_registration_root}/${_stage}/working")
    set(_generated "${_registration_root}/${_stage}")
    set(_state "${_registration_root}/${_stage}/state")
    set(_manifest "${_state}/manifest.txt")
    set(_expected "${_state}/expected.txt")
    set(_names LiftedWinRTClassRegistrations.xml)
    set(_ixp_arguments)
    set(_stage_dependencies)
    if(_stage STREQUAL "private")
        list(APPEND _names TestExtensions.xml)
        list(APPEND _ixp_arguments -IxpManifest "${_ixp_manifest}")
        list(APPEND _stage_dependencies "${_ixp_manifest}")
    endif()
    winui_write_utf8_lines("${_expected}" ${_names})

    set(_outputs)
    foreach(_name IN LISTS _names)
        list(APPEND _outputs "${_generated}/${_name}")
    endforeach()
    set(
        _working_registration
        "${_working}/LiftedWinRTClassRegistrations.xml"
    )

    add_custom_command(
        OUTPUT ${_outputs} "${_manifest}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_working}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_working}"
        COMMAND
            WinUI::PowerShell
            -NoLogo
            -NoProfile
            -NonInteractive
            -ExecutionPolicy Bypass
            -File "${_registration_runner}"
            -TaskDirectory "${_registration_task_directory}"
            -OutputFilename "${_working_registration}"
            -WinMDs "${_winmds}"
            -MetadataDirectories "${_registration_metadata_directories}"
            ${_ixp_arguments}
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_working}"
            "-DDESTINATION=${_generated}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected}"
            "-DFILES=${_expected}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            "NativeAbi-${WINUI_METADATA_CONFIGURATION}"
            MuxcMetadata-midl
            ProductMetadataTabular
            ${_registration_inputs}
            ${_registration_metadata_inputs}
            ${_registration_task_inputs}
            ${_stage_dependencies}
            WinUI::PowerShell
            "${_registration_runner}"
            "${_expected}"
            "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        VERBATIM
    )
    set(_target "ProductMetadataRegistrations-${_stage}")
    add_custom_target("${_target}" DEPENDS ${_outputs} "${_manifest}")
    add_custom_target("${_target}-inputs" DEPENDS "${_expected}")
    add_dependencies(
        "${_target}"
        "${_target}-inputs"
        "NativeAbi-${WINUI_METADATA_CONFIGURATION}"
        MuxcMetadata-midl
        ProductMetadataReference
        ProductMetadataTabular
    )
    list(APPEND _registration_targets "${_target}")
    set(
        "_${_stage}_registration"
        "${_generated}/LiftedWinRTClassRegistrations.xml"
    )
    if(_stage STREQUAL "private")
        set(_private_test_extensions "${_generated}/TestExtensions.xml")
    endif()
endforeach()

add_custom_target(ProductMetadata-registrations)
add_dependencies(
    ProductMetadata-registrations
    ${_registration_targets}
)

add_custom_target(ProductMetadata)
add_dependencies(
    ProductMetadata
    ProductMetadata-public
    ProductMetadata-private
    ProductMetadata-registrations
    ProductMetadataTabular
)

add_library(WinUIProductMetadataUsage INTERFACE)
add_library(WinUI::ProductMetadata ALIAS WinUIProductMetadataUsage)
add_dependencies(WinUIProductMetadataUsage ProductMetadata)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PUBLIC_DIRECTORY "${_public_generated}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PRIVATE_DIRECTORY "${_private_generated}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PUBLIC_OUTPUTS "${_public_outputs}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_MRT "${_mrt_winmd}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_TEXT "${_text_metadata}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PRIVATE_OUTPUTS "${_private_outputs}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PUBLIC_REGISTRATION
    "${_public_registration}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PRIVATE_REGISTRATION
    "${_private_registration}"
)
set_property(TARGET WinUIProductMetadataUsage PROPERTY
    WINUI_PRODUCT_METADATA_PRIVATE_TEST_EXTENSIONS
    "${_private_test_extensions}"
)
