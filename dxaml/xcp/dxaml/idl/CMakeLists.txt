# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_projection_root "${WINUI_BUILD_ROOT}/projections")
set(_ixp_root "${_projection_root}/ixp")
set(_mrt_root "${_projection_root}/mrt")
set(_public_headers "${WINUI_BUILD_ROOT}/dxaml/publicHeaders")
set(_sdk_metadata "${WINUI_WINDOWS_SDK_METADATA}")
set(_sdk_projection_inputs
    "${_sdk_metadata}/windows.winmd"
    "${_sdk_metadata}/Facade/windows.winmd"
)
set(_ixp_metadata
    "${WINUI_IxpMetadataRoot}/Microsoft.Foundation.winmd"
    "${WINUI_IxpMetadataRoot}/Microsoft.Graphics.winmd"
    "${WINUI_IxpMetadataRoot}/Microsoft.UI.winmd"
)
set(
    _mrt_metadata
    "${WINUI_FoundationMetadataRoot}/Microsoft.Windows.ApplicationModel.Resources.winmd"
)
set(_storage_metadata "${WINUI_FoundationMetadataRoot}/Microsoft.Windows.Storage.winmd")
set(_package_projection_outputs)
set(_ixp_projection_targets)

function(winui_add_ixp_projection)
    cmake_parse_arguments(
        PARSE_ARGV 0
        arg
        ""
        "NAME;METADATA"
        "NAMESPACES;PUBLIC_NAMESPACES"
    )
    if(arg_UNPARSED_ARGUMENTS
        OR NOT arg_NAME
        OR NOT arg_METADATA
        OR NOT arg_NAMESPACES
    )
        message(FATAL_ERROR
            "winui_add_ixp_projection requires NAME, METADATA, and NAMESPACES."
        )
    endif()

    set(_unit "${_ixp_root}/${arg_NAME}")
    set(_work "${_unit}/working")
    set(_state "${_unit}/state")
    set(_generated "${_ixp_root}/generated")
    set(_manifest "${_state}/manifest.txt")
    set(_public_manifest "${_state}/public-manifest.txt")
    set(_expected_file "${_state}/expected.txt")
    set(_public_file "${_state}/public.txt")

    set(_relative_outputs)
    set(_outputs)
    foreach(_namespace IN LISTS arg_NAMESPACES)
        list(APPEND _relative_outputs
            "idl/${_namespace}.idl"
            "inc/${_namespace}.h"
        )
        list(APPEND _outputs
            "${_generated}/idl/${_namespace}.idl"
            "${_generated}/inc/${_namespace}.h"
        )
    endforeach()

    set(_public_relative)
    set(_public_outputs)
    foreach(_namespace IN LISTS arg_PUBLIC_NAMESPACES)
        list(APPEND _public_relative "${_namespace}.h")
        list(APPEND _public_outputs "${_public_headers}/${_namespace}.h")
    endforeach()

    winui_write_utf8_lines("${_expected_file}" ${_relative_outputs})
    winui_write_utf8_lines("${_public_file}" ${_public_relative})

    add_custom_command(
        OUTPUT
            ${_outputs}
            ${_public_outputs}
            "${_manifest}"
            "${_public_manifest}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_work}"
        COMMAND
            "${CMAKE_COMMAND}" -E make_directory
            "${_work}/idl"
            "${_work}/inc"
        COMMAND
            WinUI::WinMdIdl
            "/metadata_dir:${_sdk_metadata}"
            "/metadata_dir:${WINUI_IxpMetadataRoot}"
            "/outdir:${_work}/idl"
            "${arg_METADATA}"
        COMMAND
            WinUI::Abi
            -ref "${_sdk_metadata}/windows.winmd"
            -ref "${WINUI_IxpMetadataRoot}/Microsoft.UI.winmd"
            -ref "${WINUI_IxpMetadataRoot}/Microsoft.Graphics.winmd"
            -ref "${WINUI_IxpMetadataRoot}/Microsoft.Foundation.winmd"
            -out "${_work}/inc"
            -ns-prefix always
            -in "${arg_METADATA}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_work}"
            "-DDESTINATION=${_generated}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected_file}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_work}/inc"
            "-DDESTINATION=${_public_headers}"
            "-DMANIFEST=${_public_manifest}"
            "-DEXPECTED=${_public_file}"
            "-DFILES=${_public_file}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            "${arg_METADATA}"
            ${_sdk_projection_inputs}
            ${_ixp_metadata}
            WinUI::WinMdIdl
            WinUI::Abi
            "${_expected_file}"
            "${_public_file}"
            "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        VERBATIM
    )

    set(_target "IxpProjection-${arg_NAME}")
    add_custom_target("${_target}" DEPENDS
        ${_outputs}
        ${_public_outputs}
        "${_manifest}"
        "${_public_manifest}"
    )
    add_custom_target("${_target}-inputs" DEPENDS
        "${_expected_file}"
        "${_public_file}"
    )
    add_dependencies("${_target}" "${_target}-inputs")

    set(
        _package_projection_outputs
        ${_package_projection_outputs}
        ${_outputs}
        ${_public_outputs}
        PARENT_SCOPE
    )
    set(
        _ixp_projection_targets
        ${_ixp_projection_targets}
        "${_target}"
        PARENT_SCOPE
    )
endfunction()

winui_add_ixp_projection(
    NAME foundation
    METADATA "${WINUI_IxpMetadataRoot}/Microsoft.Foundation.winmd"
    NAMESPACES
        Microsoft.Foundation
    PUBLIC_NAMESPACES
        Microsoft.Foundation
)
winui_add_ixp_projection(
    NAME graphics
    METADATA "${WINUI_IxpMetadataRoot}/Microsoft.Graphics.winmd"
    NAMESPACES
        Microsoft.Graphics.DirectX
        Microsoft.Graphics.Display
    PUBLIC_NAMESPACES
        Microsoft.Graphics.DirectX
)
winui_add_ixp_projection(
    NAME ui
    METADATA "${WINUI_IxpMetadataRoot}/Microsoft.UI.winmd"
    NAMESPACES
        Microsoft.UI
        Microsoft.UI.Composition
        Microsoft.UI.Composition.Core
        Microsoft.UI.Composition.Diagnostics
        Microsoft.UI.Composition.Effects
        Microsoft.UI.Composition.Experimental
        Microsoft.UI.Composition.Interactions
        Microsoft.UI.Composition.Scenes
        Microsoft.UI.Composition.SystemBackdrops
        Microsoft.UI.Content
        Microsoft.UI.Designer
        Microsoft.UI.Dispatching
        Microsoft.UI.Input
        Microsoft.UI.Input.DragDrop
        Microsoft.UI.Input.Experimental
        Microsoft.UI.System
        Microsoft.UI.Windowing
    PUBLIC_NAMESPACES
        Microsoft.UI
        Microsoft.UI.Composition
        Microsoft.UI.Composition.Experimental
        Microsoft.UI.Composition.SystemBackdrops
        Microsoft.UI.Content
        Microsoft.UI.Dispatching
        Microsoft.UI.Input
        Microsoft.UI.Input.DragDrop
        Microsoft.UI.Windowing
)

set(_mrt_work "${_mrt_root}/resources/working")
set(_mrt_state "${_mrt_root}/resources/state")
set(_mrt_generated "${_mrt_root}/generated")
set(_mrt_manifest "${_mrt_state}/manifest.txt")
set(_mrt_public_manifest "${_mrt_state}/public-manifest.txt")
set(_mrt_expected "${_mrt_state}/expected.txt")
set(_mrt_public "${_mrt_state}/public.txt")
set(_mrt_relative_outputs
    "idl/Microsoft.Windows.ApplicationModel.Resources.idl"
    "inc/Microsoft.Windows.ApplicationModel.Resources.h"
    "idl/Microsoft.Windows.Storage.idl"
    "inc/Microsoft.Windows.Storage.h"
)
set(_mrt_outputs
    "${_mrt_generated}/idl/Microsoft.Windows.ApplicationModel.Resources.idl"
    "${_mrt_generated}/inc/Microsoft.Windows.ApplicationModel.Resources.h"
    "${_mrt_generated}/idl/Microsoft.Windows.Storage.idl"
    "${_mrt_generated}/inc/Microsoft.Windows.Storage.h"
)
set(_mrt_public_outputs
    "${_public_headers}/Microsoft.Windows.ApplicationModel.Resources.h"
    "${_public_headers}/Microsoft.Windows.Storage.h"
)
winui_write_utf8_lines("${_mrt_expected}" ${_mrt_relative_outputs})
winui_write_utf8_lines(
    "${_mrt_public}"
    "Microsoft.Windows.ApplicationModel.Resources.h"
    "Microsoft.Windows.Storage.h"
)

add_custom_command(
    OUTPUT
        ${_mrt_outputs}
        ${_mrt_public_outputs}
        "${_mrt_manifest}"
        "${_mrt_public_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_mrt_work}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_mrt_work}/idl"
        "${_mrt_work}/inc"
    COMMAND
        WinUI::WinMdIdl
        "/metadata_dir:${_sdk_metadata}"
        "/outdir:${_mrt_work}/idl"
        "${_mrt_metadata}"
    COMMAND
        WinUI::WinMdIdl
        "/metadata_dir:${_sdk_metadata}"
        "/outdir:${_mrt_work}/idl"
        "${_storage_metadata}"
    COMMAND
        WinUI::Abi
        -ref "${_sdk_metadata}/windows.winmd"
        -out "${_mrt_work}/inc"
        -in "${_mrt_metadata}"
        -ns-prefix always
    COMMAND
        WinUI::Abi
        -ref "${_sdk_metadata}/windows.winmd"
        -out "${_mrt_work}/inc"
        -in "${_storage_metadata}"
        -ns-prefix always
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_mrt_work}"
        "-DDESTINATION=${_mrt_generated}"
        "-DMANIFEST=${_mrt_manifest}"
        "-DEXPECTED=${_mrt_expected}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_mrt_work}/inc"
        "-DDESTINATION=${_public_headers}"
        "-DMANIFEST=${_mrt_public_manifest}"
        "-DEXPECTED=${_mrt_public}"
        "-DFILES=${_mrt_public}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        "${_mrt_metadata}"
        "${_storage_metadata}"
        ${_sdk_projection_inputs}
        WinUI::WinMdIdl
        WinUI::Abi
        "${_mrt_expected}"
        "${_mrt_public}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(MrtProjection-resources DEPENDS
    ${_mrt_outputs}
    ${_mrt_public_outputs}
    "${_mrt_manifest}"
    "${_mrt_public_manifest}"
)
add_custom_target(MrtProjection-resources-inputs DEPENDS
    "${_mrt_expected}"
    "${_mrt_public}"
)
add_dependencies(MrtProjection-resources MrtProjection-resources-inputs)

list(APPEND _package_projection_outputs
    ${_mrt_outputs}
    ${_mrt_public_outputs}
)
add_custom_target(IxpProjections)
add_dependencies(IxpProjections ${_ixp_projection_targets})
add_custom_target(MrtProjections)
add_dependencies(MrtProjections MrtProjection-resources)
add_custom_target(PackageProjections)
add_dependencies(PackageProjections IxpProjections MrtProjections)

add_library(WinUIPackageProjectionUsage INTERFACE)
add_library(WinUI::PackageProjections ALIAS WinUIPackageProjectionUsage)
add_dependencies(WinUIPackageProjectionUsage PackageProjections)
target_include_directories(WinUIPackageProjectionUsage INTERFACE
    "${_public_headers}"
    "${_ixp_root}/generated/inc"
    "${_mrt_root}/generated/inc"
)

set(
    _abi_metadata
    "${WINUI_WindowsSdkContractsRoot}/ref/netstandard2.0"
)
set(_abi_winrt_source "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/winrt")
set(
    _abi_details
    "${WINUI_WinUIDetailsRoot}/build/native/include/abi"
)
set(_abi_include_directories
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
    "${_ixp_root}/generated/idl"
    "${_mrt_root}/generated/idl"
    "${_abi_winrt_source}/controls"
    "${_abi_winrt_source}/core"
    "${_abi_winrt_source}/main"
    "${_abi_details}"
    "${WINUI_WINDOWS_SDK_INCLUDE}/um"
    "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
    "${WINUI_WINDOWS_SDK_INCLUDE}/winrt"
    "${WINUI_VC_TOOLS_ROOT}/include"
)
set(_abi_tracked_inputs
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/FeatureFlags.h"
    "${_abi_winrt_source}/main/windows.foundation.declarations.idl"
    "${_abi_winrt_source}/main/microsoft.ui.xaml.idl"
    "${_abi_winrt_source}/main/microsoft.ui.xaml.private.idl"
    "${_abi_winrt_source}/main/Windows.UI.Xaml.CustomAttributes.idl"
    "${_abi_winrt_source}/controls/microsoft.ui.xaml.controls.controls.idl"
    "${_abi_winrt_source}/controls/microsoft.ui.xaml.controls.controls2.idl"
    "${_abi_winrt_source}/core/microsoft.ui.xaml.coretypes.idl"
    "${_abi_winrt_source}/core/microsoft.ui.xaml.coretypes2.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/idl/Microsoft.UI.Xaml.Phone.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/idl/Microsoft.UI.Xaml.Phone-private.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/idl/Windows.UI.Xaml.Phone.template.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.media.dxinterop.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.hosting.referencetracker.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.compositiontarget-private.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.window.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.xamlroot.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamldiagnostics/idl/XamlOM.WinUI.idl"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamldiagnostics/idl/XamlOM.WinUI.Private.idl"
)

set(_abi_contracts
    "${WINUI_REPOSITORY_ROOT}/eng/midl.props"
    "${WINUI_REPOSITORY_ROOT}/eng/midl.targets"
    "${WINUI_REPOSITORY_ROOT}/eng/folderpaths.props"
    "${WINUI_REPOSITORY_ROOT}/eng/crtstl.targets"
    "${WINUI_REPOSITORY_ROOT}/dxaml/Xaml.Cpp.props"
    "${WINUI_REPOSITORY_ROOT}/dxaml/Xaml.Cpp.targets"
    "${WINUI_REPOSITORY_ROOT}/dxaml/common.props"
    "${WINUI_REPOSITORY_ROOT}/dxaml/use-public-sdk.props"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/projectbase.props"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/project-lift.props"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/common.props"
    "${WINUI_REPOSITORY_ROOT}/dxaml/msbuild/buildsettings/MIDLOle.props"
    "${_abi_winrt_source}/Directory.Build.props"
)
set(_abi_tools
    WinUI::Midl
    "${WINUI_WINDOWS_SDK_BIN_X64}/midlc.exe"
    "${WINUI_WINDOWS_SDK_BIN_X64}/midlrt.exe"
    "${WINUI_WINDOWS_SDK_BIN_X64}/midlrtmd.dll"
    "${WINUI_MIDL_CPP_EXECUTABLE}"
    "${WINUI_MSVC_BIN}/c1.dll"
    "${WINUI_MSVC_BIN}/msvcp140.dll"
    "${WINUI_MSVC_BIN}/vcruntime140.dll"
    "${WINUI_MSVC_BIN}/vcruntime140_1.dll"
    "${WINUI_MSVC_BIN}/1033/clui.dll"
)

set(_abi_common_definitions
    _STL140_
    _MT=1
    MUX_PRERELEASE
    WINUI_PRERELEASE
    BUILD_WINDOWS
    __WRL_CONFIGURATION_LEGACY__
    _USE_DEV11_CRT
    WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION=0x70000
    NTDDI_VERSION=NTDDI_WIN10_RS5
    WINVER=_WIN32_WINNT_WIN10
    _WIN32_WINNT=_WIN32_WINNT_WIN10
    _WIN32_IE=_WIN32_IE_IE100
    REDIR_BITMAPEX_REUSE
    _CONTROL_FLOW_GUARD_SVCTAB=1
    _CONTROL_FLOW_GUARD=1
    EXECUTABLE_WRITES_SUPPORT=0
    WINBLUE_KBSPRING14
    WINUI_BUILD_VERSION=0
    MSC_NOOPT
    BUILD_UMS_ENABLED=0
    BUILD_WOW64_ENABLED=0
    _USE_DECLSPECS_FOR_SAL=1
    _WCHAR_T_DEFINED
    ENABLE_WINRT_EXPERIMENTAL_TYPES=1
    _HIDE_GLOBAL_ASYNC_STATUS
    XAML_USE_PUBLIC_SDK
    MIDL_NS_PREFIX
    __WI_LIBCPP_STD_VER=14
    _ARM_WINAPI_PARTITION_DESKTOP_SDK_AVAILABLE
)
if(WINUI_NATIVE_ARCH STREQUAL "x64")
    list(APPEND _abi_common_definitions WIN64 _WIN64 _AMD64_ AMD64)
else()
    list(APPEND _abi_common_definitions
        _ARM64_WINAPI_PARTITION_DESKTOP_SDK_AVAILABLE=1
        _ARM64_
        ARM64
    )
endif()

set(_abi_include_arguments)
foreach(_directory IN LISTS _abi_include_directories)
    cmake_path(NATIVE_PATH _directory NORMALIZE _directory_native)
    list(APPEND _abi_include_arguments "/I${_directory_native}")
endforeach()
cmake_path(NATIVE_PATH _abi_metadata NORMALIZE _abi_metadata_native)
set(_abi_common_arguments
    /nologo
    /W1
    /char unsigned
    /env "${WINUI_NATIVE_ARCH}"
    /lcid 1033
    /no_stamp
    /no_settings_comment
    /sal
    /savePP
    /Zp8
    /ms_ext
    /cpp_cmd cl.exe
    /no_def_idir
)
foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
    set("_abi_unit_targets_${_configuration}")
    set("_abi_usage_outputs_${_configuration}")
endforeach()

function(winui_add_native_abi_unit)
    cmake_parse_arguments(
        PARSE_ARGV 0
        arg
        "WINRT;PUBLIC_COPY;DIAGNOSTICS"
        "NAME;FAMILY;SOURCE;SOURCE_DIRECTORY;STAGE_SUBDIRECTORY;TARGET_SYSTEM"
        "EXTRA_ARGUMENTS"
    )
    if(arg_UNPARSED_ARGUMENTS
        OR NOT arg_NAME
        OR NOT arg_FAMILY
        OR NOT arg_SOURCE
        OR NOT arg_SOURCE_DIRECTORY
        OR NOT arg_STAGE_SUBDIRECTORY
        OR NOT arg_TARGET_SYSTEM
    )
        message(FATAL_ERROR
            "winui_add_native_abi_unit received an incomplete ABI declaration."
        )
    endif()

    set(_generated_expected "${arg_NAME}.h")
    if(arg_WINRT)
        if(NOT arg_FAMILY STREQUAL "main")
            list(APPEND _generated_expected "${arg_NAME}_winrt_p.h")
        endif()
    else()
        list(APPEND _generated_expected "${arg_NAME}_i.c" "dlldata.c")
        if(arg_DIAGNOSTICS)
            list(APPEND _generated_expected "${arg_NAME}_p.c")
        endif()
    endif()

    cmake_path(NATIVE_PATH arg_SOURCE NORMALIZE _source_native)
    cmake_path(
        NATIVE_PATH arg_SOURCE_DIRECTORY
        NORMALIZE _source_directory_native
    )

    foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
        set(
            _unit
            "${WINUI_BUILD_ROOT}/${_configuration}/abi/units/${arg_FAMILY}/${arg_NAME}"
        )
        set(_working "${_unit}/working")
        set(_generated "${_unit}/generated")
        set(_state "${_unit}/state")
        set(_manifest "${_state}/manifest.txt")
        set(_stage_manifest "${_state}/stage-manifest.txt")
        set(_expected_file "${_state}/expected.txt")
        set(_stage_file "${_state}/stage.txt")
        set(
            _stage_directory
            "${WINUI_BUILD_ROOT}/${_configuration}/${arg_STAGE_SUBDIRECTORY}"
        )
        set(
            _public_directory
            "${WINUI_BUILD_ROOT}/${_configuration}/dxaml/publicHeaders"
        )

        winui_write_utf8_lines(
            "${_expected_file}"
            ${_generated_expected}
        )
        winui_write_utf8_lines("${_stage_file}" "${arg_NAME}.h")

        set(_generated_outputs)
        foreach(_file IN LISTS _generated_expected)
            list(APPEND _generated_outputs "${_generated}/${_file}")
        endforeach()
        set(_stage_output "${_stage_directory}/${arg_NAME}.h")
        set(_outputs
            ${_generated_outputs}
            "${_stage_output}"
            "${_manifest}"
            "${_stage_manifest}"
        )

        set(_metadata_expected_file)
        set(_metadata_publish_command)
        if(
            arg_WINRT
            AND _configuration STREQUAL WINUI_METADATA_CONFIGURATION
        )
            set(
                _metadata_unit
                "${WINUI_BUILD_ROOT}/abi/${arg_FAMILY}/${arg_NAME}"
            )
            set(_metadata_generated "${_metadata_unit}/generated")
            set(_metadata_state "${_metadata_unit}/state")
            set(_metadata_manifest "${_metadata_state}/manifest.txt")
            set(_metadata_expected_file "${_metadata_state}/expected.txt")
            set(_metadata_output "${_metadata_generated}/${arg_NAME}.winmd")
            winui_write_utf8_lines(
                "${_metadata_expected_file}"
                "${arg_NAME}.winmd"
            )
            list(APPEND _outputs
                "${_metadata_output}"
                "${_metadata_manifest}"
            )
            set(_metadata_publish_command
                COMMAND
                    "${CMAKE_COMMAND}"
                    "-DSOURCE=${_working}"
                    "-DDESTINATION=${_metadata_generated}"
                    "-DMANIFEST=${_metadata_manifest}"
                    "-DEXPECTED=${_metadata_expected_file}"
                    -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            )
        endif()

        set(_public_manifest)
        set(_public_publish_command)
        if(arg_PUBLIC_COPY)
            set(_public_manifest "${_state}/public-manifest.txt")
            list(APPEND _outputs
                "${_public_directory}/${arg_NAME}.h"
                "${_public_manifest}"
            )
            set(_public_publish_command
                COMMAND
                    "${CMAKE_COMMAND}"
                    "-DSOURCE=${_working}"
                    "-DDESTINATION=${_public_directory}"
                    "-DMANIFEST=${_public_manifest}"
                    "-DEXPECTED=${_stage_file}"
                    "-DFILES=${_stage_file}"
                    -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            )
        endif()

        set(_definitions ${_abi_common_definitions})
        if(_configuration STREQUAL "chk")
            list(APPEND _definitions
                RESULT_DIAGNOSTICS_LEVEL=4
                RESULT_INCLUDE_CALLER_RETURNADDRESS=0
            )
        else()
            list(APPEND _definitions RESULT_DIAGNOSTICS_LEVEL=0)
        endif()
        set(_define_arguments)
        foreach(_definition IN LISTS _definitions)
            list(APPEND _define_arguments /D "${_definition}")
        endforeach()

        set(_working_header "${_working}/${arg_NAME}.h")
        set(_working_iid "${_working}/${arg_NAME}_i.c")
        set(_working_proxy "${_working}/${arg_NAME}_p.c")
        set(_working_dlldata "${_working}/dlldata.c")
        set(_working_tlb "${_working}/${arg_NAME}.tlb")
        cmake_path(NATIVE_PATH _working NORMALIZE _working_native)
        cmake_path(
            RELATIVE_PATH _working
            BASE_DIRECTORY "${_unit}"
            OUTPUT_VARIABLE _working_relative
        )
        cmake_path(NATIVE_PATH _working_relative NORMALIZE _working_command)
        foreach(_path IN ITEMS
            _working_header
            _working_iid
            _working_proxy
            _working_dlldata
            _working_tlb
        )
            set(_command_path "${${_path}}")
            if(arg_WINRT)
                cmake_path(
                    RELATIVE_PATH "${_path}"
                    BASE_DIRECTORY "${_unit}"
                    OUTPUT_VARIABLE _command_path
                )
            endif()
            cmake_path(NATIVE_PATH _command_path NORMALIZE _command)
            set("${_path}_command" "${_command}")
        endforeach()
        set(_arguments
            ${_abi_common_arguments}
            ${_define_arguments}
            ${_abi_include_arguments}
            ${arg_EXTRA_ARGUMENTS}
            "/I${_source_directory_native}"
            /target "${arg_TARGET_SYSTEM}"
            /out "${_working_command}"
            /h "${_working_header_command}"
            /iid "${_working_iid_command}"
            /proxy "${_working_proxy_command}"
            /dlldata "${_working_dlldata_command}"
            /tlb "${_working_tlb_command}"
        )
        if(arg_WINRT)
            set(_working_winmd "${_working}/${arg_NAME}.winmd")
            set(
                _working_winrt_header
                "${_working}/${arg_NAME}_winrt_p.h"
            )
            foreach(_path IN ITEMS _working_winmd _working_winrt_header)
                cmake_path(
                    RELATIVE_PATH "${_path}"
                    BASE_DIRECTORY "${_unit}"
                    OUTPUT_VARIABLE _relative
                )
                cmake_path(NATIVE_PATH _relative NORMALIZE _native)
                set("${_path}_command" "${_native}")
            endforeach()
            list(APPEND _arguments
                /winrt
                /metadata_dir "${_abi_metadata_native}"
                /nomidl
                /enable_true_async true
                /ns_prefix optional
                /winmd "${_working_winmd_command}"
                /winrt_header "${_working_winrt_header_command}"
            )
        endif()
        list(APPEND _arguments "${_source_native}")

        file(MAKE_DIRECTORY "${_state}")
        add_custom_command(
            OUTPUT ${_outputs}
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_working}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_working}"
            COMMAND
                "${CMAKE_COMMAND}" -E env
                "PATH=${WINUI_MIDL_ENVIRONMENT_PATH}"
                "TEMP=${_working_native}"
                "TMP=${_working_native}"
                "$<TARGET_FILE:WinUI::Midl>" ${_arguments}
            COMMAND
                "${CMAKE_COMMAND}"
                "-DSOURCE=${_working}"
                "-DDESTINATION=${_generated}"
                "-DMANIFEST=${_manifest}"
                "-DEXPECTED=${_expected_file}"
                -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            ${_metadata_publish_command}
            COMMAND
                "${CMAKE_COMMAND}"
                "-DSOURCE=${_working}"
                "-DDESTINATION=${_stage_directory}"
                "-DMANIFEST=${_stage_manifest}"
                "-DEXPECTED=${_stage_file}"
                "-DFILES=${_stage_file}"
                -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            ${_public_publish_command}
            DEPENDS
                "${arg_SOURCE}"
                ${_abi_tracked_inputs}
                ${_package_projection_outputs}
                ${_abi_contracts}
                ${_abi_tools}
                "${_expected_file}"
                "${_stage_file}"
                ${_metadata_expected_file}
                "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            WORKING_DIRECTORY "${_unit}"
            VERBATIM
        )

        set(_target "Abi-${_configuration}-${arg_NAME}")
        add_custom_target("${_target}" DEPENDS ${_outputs})
        add_custom_target("${_target}-inputs" DEPENDS
            "${_expected_file}"
            "${_stage_file}"
            ${_metadata_expected_file}
        )
        add_dependencies("${_target}" "${_target}-inputs" PackageProjections)

        set(_target_variable "_abi_unit_targets_${_configuration}")
        set(
            "${_target_variable}"
            ${${_target_variable}}
            "${_target}"
            PARENT_SCOPE
        )
        set(_usage_variable "_abi_usage_outputs_${_configuration}")
        set(
            "${_usage_variable}"
            ${${_usage_variable}}
            "${_stage_output}"
            PARENT_SCOPE
        )
    endforeach()
endfunction()

set(_abi_standard_flags
    /D CASE_SENSITIVE_COMPARE=1
    /D USE_COM_CONTEXT_DEF
    /D __WRL_STRICT__
    /D __WRL_FORCE_INSPECTABLE_CLASS_MACRO__
    /D _HAS_EXCEPTIONS=0
)

winui_add_native_abi_unit(
    NAME windows.foundation.declarations
    FAMILY main
    SOURCE "${_abi_winrt_source}/main/windows.foundation.declarations.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/main"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags}
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml
    FAMILY main
    SOURCE "${_abi_winrt_source}/main/microsoft.ui.xaml.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/main"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags}
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.private
    FAMILY main
    SOURCE "${_abi_winrt_source}/main/microsoft.ui.xaml.private.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/main"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags}
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.controls.controls
    FAMILY controls
    SOURCE "${_abi_winrt_source}/controls/microsoft.ui.xaml.controls.controls.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/controls"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noattributename
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.controls.controls2
    FAMILY controls
    SOURCE "${_abi_winrt_source}/controls/microsoft.ui.xaml.controls.controls2.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/controls"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noattributename
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.coretypes
    FAMILY core
    SOURCE "${_abi_winrt_source}/core/microsoft.ui.xaml.coretypes.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/core"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noattributename
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.coretypes2
    FAMILY core
    SOURCE "${_abi_winrt_source}/core/microsoft.ui.xaml.coretypes2.idl"
    SOURCE_DIRECTORY "${_abi_winrt_source}/core"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT100
    WINRT
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noattributename
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.phone
    FAMILY phone
    SOURCE "${WINUI_REPOSITORY_ROOT}/dxaml/phone/idl/Microsoft.UI.Xaml.Phone.idl"
    SOURCE_DIRECTORY "${WINUI_REPOSITORY_ROOT}/dxaml/phone/idl"
    STAGE_SUBDIRECTORY dxaml/publicHeaders
    TARGET_SYSTEM NT62
    WINRT
    EXTRA_ARGUMENTS
        /D __WRL_STRICT__
        /D __WRL_FORCE_INSPECTABLE_CLASS_MACRO__
        /D _WCTYPE_INLINE_DEFINED
        /D STRICT
        /D UNICODE
        /D _UNICODE
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.media.dxinterop
    FAMILY com
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.media.dxinterop.idl"
    SOURCE_DIRECTORY "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com"
    STAGE_SUBDIRECTORY abi/com/inc
    TARGET_SYSTEM NT100
    PUBLIC_COPY
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noproxy /noattributename /winrt
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.hosting.referencetracker
    FAMILY com
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.hosting.referencetracker.idl"
    SOURCE_DIRECTORY "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com"
    STAGE_SUBDIRECTORY abi/com/inc
    TARGET_SYSTEM NT100
    PUBLIC_COPY
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noproxy /noattributename /winrt
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.compositiontarget-private
    FAMILY com
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.compositiontarget-private.idl"
    SOURCE_DIRECTORY "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com"
    STAGE_SUBDIRECTORY abi/com/inc
    TARGET_SYSTEM NT100
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noproxy /noattributename /winrt
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.window
    FAMILY com
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.window.idl"
    SOURCE_DIRECTORY "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com"
    STAGE_SUBDIRECTORY abi/com/inc
    TARGET_SYSTEM NT100
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noproxy /noattributename /winrt
)
winui_add_native_abi_unit(
    NAME microsoft.ui.xaml.xamlroot
    FAMILY com
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/microsoft.ui.xaml.xamlroot.idl"
    SOURCE_DIRECTORY "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com"
    STAGE_SUBDIRECTORY abi/com/inc
    TARGET_SYSTEM NT100
    EXTRA_ARGUMENTS ${_abi_standard_flags} /noproxy /noattributename /winrt
)
winui_add_native_abi_unit(
    NAME xamlom.winui
    FAMILY diagnostics
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamldiagnostics/idl/XamlOM.WinUI.idl"
    SOURCE_DIRECTORY
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamldiagnostics/idl"
    STAGE_SUBDIRECTORY abi/diagnostics/inc
    TARGET_SYSTEM NT62
    DIAGNOSTICS
)
winui_add_native_abi_unit(
    NAME xamlom.winui.private
    FAMILY diagnostics
    SOURCE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamldiagnostics/idl/XamlOM.WinUI.Private.idl"
    SOURCE_DIRECTORY
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamldiagnostics/idl"
    STAGE_SUBDIRECTORY abi/diagnostics/inc
    TARGET_SYSTEM NT62
    DIAGNOSTICS
)

add_custom_target(NativeAbi)
foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
    set(_target "NativeAbi-${_configuration}")
    set(_target_variable "_abi_unit_targets_${_configuration}")
    add_custom_target("${_target}")
    add_dependencies("${_target}" ${${_target_variable}})
    add_dependencies(NativeAbi "${_target}")
endforeach()

add_library(WinUINativeAbiUsage INTERFACE)
add_library(WinUI::NativeAbi ALIAS WinUINativeAbiUsage)
foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
    set(_usage_variable "_abi_usage_outputs_${_configuration}")
    set(_usage_target "WinUINativeAbi-${_configuration}Usage")
    add_library("${_usage_target}" INTERFACE)
    add_dependencies("${_usage_target}" "NativeAbi-${_configuration}")
    target_sources("${_usage_target}" INTERFACE
        ${${_usage_variable}}
    )
    target_link_libraries(WinUINativeAbiUsage INTERFACE
        "$<$<CONFIG:${_configuration}>:${_usage_target}>"
    )
endforeach()
target_include_directories(WinUINativeAbiUsage INTERFACE
    "${_public_headers}"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/dxaml/publicHeaders"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/com/inc"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/diagnostics/inc"
)
set_property(TARGET WinUINativeAbiUsage PROPERTY
    WINUI_ABI_METADATA_ROOT "${WINUI_BUILD_ROOT}/abi"
)
