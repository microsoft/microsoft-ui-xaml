# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

include(CMakeParseArguments)

set(
    WINUI_COPY_FILE_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/CopyFile.cmake"
)
set(
    WINUI_PUBLISH_GENERATED_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/PublishGeneratedFiles.cmake"
)
set(
    WINUI_UPDATE_GENERATED_STATE_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/UpdateGeneratedState.cmake"
)

function(winui_initialize_generation)
    foreach(_name IN ITEMS
        _WindowsSdkRoot
        _WindowsSdkTargetVersion
        VCToolsInstallDir
        VSCMD_ARG_HOST_ARCH
    )
        if("$ENV{${_name}}" STREQUAL "")
            message(FATAL_ERROR
                "The initialized environment does not define ${_name}."
            )
        endif()
    endforeach()

    foreach(_name IN ITEMS
        WINUI_AbiWinRTRoot
        WINUI_CppWinRTRoot
        WINUI_MSBuildExecutable
        WINUI_MakePriExecutable
        WINUI_VCMeta32
        WINUI_VCMeta64
        WINUI_WindowsSdkContractsRoot
    )
        if(NOT DEFINED "${_name}")
            message(FATAL_ERROR "Configuration resolution did not define ${_name}.")
        endif()
    endforeach()

    file(TO_CMAKE_PATH "$ENV{_WindowsSdkRoot}" _sdk_root)
    file(TO_CMAKE_PATH "$ENV{VCToolsInstallDir}" _vc_tools_root)
    string(REGEX REPLACE
        "[/\\\\]+$"
        ""
        _sdk_version
        "$ENV{_WindowsSdkTargetVersion}"
    )
    string(TOLOWER "$ENV{VSCMD_ARG_HOST_ARCH}" _host_architecture)

    set(_sdk_bin "${_sdk_root}/bin/${_sdk_version}/x64")
    set(
        _msvc_bin
        "${_vc_tools_root}/bin/Host${_host_architecture}/${WINUI_NATIVE_ARCH}"
    )
    set(_midl_cpp "${_msvc_bin}/cl.exe")
    cmake_path(
        NATIVE_PATH _msvc_bin
        NORMALIZE _midl_environment_path
    )

    find_package(Git REQUIRED)

    set(_tools
        "${_sdk_bin}/mc.exe"
        "${_sdk_bin}/mdmerge.exe"
        "${_sdk_bin}/midl.exe"
        "${_sdk_bin}/rc.exe"
        "${_sdk_bin}/rcdll.dll"
        "${_sdk_bin}/tracewpp.exe"
        "${_sdk_bin}/winmdidl.exe"
        "${WINUI_AbiWinRTRoot}/bin/abi.exe"
        "${WINUI_CppWinRTRoot}/bin/cppwinrt.exe"
        "${WINUI_MSBuildExecutable}"
        "${WINUI_MakePriExecutable}"
        "${WINUI_VCMeta32}"
        "${WINUI_VCMeta64}"
        "${_midl_cpp}"
    )
    foreach(_tool IN LISTS _tools)
        if(NOT EXISTS "${_tool}")
            message(FATAL_ERROR "Required initialized build tool is missing: ${_tool}")
        endif()
    endforeach()

    set(WINUI_GIT_EXECUTABLE "${GIT_EXECUTABLE}" PARENT_SCOPE)
    set(
        WINUI_MSBUILD_EXECUTABLE
        "${WINUI_MSBuildExecutable}"
        PARENT_SCOPE
    )
    set(
        WINUI_MAKEPRI_EXECUTABLE
        "${WINUI_MakePriExecutable}"
        PARENT_SCOPE
    )
    set(WINUI_VCMETA32 "${WINUI_VCMeta32}" PARENT_SCOPE)
    set(WINUI_VCMETA64 "${WINUI_VCMeta64}" PARENT_SCOPE)
    set(WINUI_WINDOWS_SDK_ROOT "${_sdk_root}" PARENT_SCOPE)
    set(WINUI_WINDOWS_SDK_VERSION "${_sdk_version}" PARENT_SCOPE)
    set(WINUI_WINDOWS_SDK_BIN_X64 "${_sdk_bin}" PARENT_SCOPE)
    set(
        WINUI_WINDOWS_SDK_INCLUDE
        "${_sdk_root}/Include/${_sdk_version}"
        PARENT_SCOPE
    )
    set(
        WINUI_WINDOWS_SDK_METADATA
        "${_sdk_root}/UnionMetadata/${_sdk_version}"
        PARENT_SCOPE
    )
    set(
        WINUI_WINDOWS_SDK_REFERENCES
        "${_sdk_root}/References/${_sdk_version}"
        PARENT_SCOPE
    )
    set(
        WINUI_WINDOWS_SDK_WPP_CONFIG
        "${_sdk_root}/bin/${_sdk_version}/WppConfig/Rev1"
        PARENT_SCOPE
    )
    set(WINUI_MC_EXECUTABLE "${_sdk_bin}/mc.exe" PARENT_SCOPE)
    set(WINUI_MDMERGE_EXECUTABLE "${_sdk_bin}/mdmerge.exe" PARENT_SCOPE)
    set(WINUI_MIDL_EXECUTABLE "${_sdk_bin}/midl.exe" PARENT_SCOPE)
    set(WINUI_MIDL_CPP_EXECUTABLE "${_midl_cpp}" PARENT_SCOPE)
    set(
        WINUI_MIDL_ENVIRONMENT_PATH
        "${_midl_environment_path}"
        PARENT_SCOPE
    )
    set(WINUI_RC_EXECUTABLE "${_sdk_bin}/rc.exe" PARENT_SCOPE)
    set(WINUI_RC_DLL "${_sdk_bin}/rcdll.dll" PARENT_SCOPE)
    set(WINUI_TRACEWPP_EXECUTABLE "${_sdk_bin}/tracewpp.exe" PARENT_SCOPE)
    set(WINUI_WINMDIDL_EXECUTABLE "${_sdk_bin}/winmdidl.exe" PARENT_SCOPE)
    set(
        WINUI_ABI_EXECUTABLE
        "${WINUI_AbiWinRTRoot}/bin/abi.exe"
        PARENT_SCOPE
    )
    set(
        WINUI_CPPWINRT_EXECUTABLE
        "${WINUI_CppWinRTRoot}/bin/cppwinrt.exe"
        PARENT_SCOPE
    )
    set(WINUI_VC_TOOLS_ROOT "${_vc_tools_root}" PARENT_SCOPE)
    set(WINUI_MSVC_BIN "${_msvc_bin}" PARENT_SCOPE)
endfunction()

function(winui_add_product_version)
    foreach(_name IN ITEMS
        ProductMajorVersion
        ProductMinorVersion
        ProductPatchVersion
        ProductBuildVersion
    )
        if(NOT DEFINED "WINUI_${_name}")
            message(FATAL_ERROR
                "Configuration resolution did not define ${_name}."
            )
        endif()
    endforeach()

    set(_output_directory "${WINUI_BUILD_ROOT}/Temp")
    set(_header "${_output_directory}/WindowsAppSdk-ProductInfo.h")
    file(MAKE_DIRECTORY "${_output_directory}")
    configure_file(
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WindowsAppSDK-ProductInfo.h"
        "${_header}"
        COPYONLY
    )

    add_library(WinUIProductVersionUsage INTERFACE)
    add_library(WinUI::ProductVersion ALIAS WinUIProductVersionUsage)
    target_include_directories(
        WinUIProductVersionUsage
        INTERFACE "${_output_directory}"
    )
    target_compile_definitions(WinUIProductVersionUsage INTERFACE
        "WINUI_MAJOR_VERSION=${WINUI_ProductMajorVersion}"
        "WINUI_MINOR_VERSION=${WINUI_ProductMinorVersion}"
        "WINUI_PATCH_VERSION=${WINUI_ProductPatchVersion}"
        "WINUI_BUILD_VERSION=${WINUI_ProductBuildVersion}"
    )

    set(WINUI_PRODUCT_INFO_HEADER "${_header}" PARENT_SCOPE)
endfunction()

function(winui_get_midl_tool_files output)
    set(_files
        "${WINUI_WINDOWS_SDK_BIN_X64}/midlc.exe"
        "${WINUI_WINDOWS_SDK_BIN_X64}/midlrt.exe"
        "${WINUI_WINDOWS_SDK_BIN_X64}/midlrtmd.dll"
        "${WINUI_MIDL_CPP_EXECUTABLE}"
        "${WINUI_MSVC_BIN}/c1.dll"
        "${WINUI_MSVC_BIN}/msvcp140.dll"
        "${WINUI_MSVC_BIN}/vcruntime140.dll"
        "${WINUI_MSVC_BIN}/1033/clui.dll"
    )
    if(EXISTS "${WINUI_MSVC_BIN}/vcruntime140_1.dll")
        list(APPEND _files "${WINUI_MSVC_BIN}/vcruntime140_1.dll")
    endif()
    foreach(_file IN LISTS _files)
        if(NOT EXISTS "${_file}")
            message(FATAL_ERROR "Required MIDL tool file is missing: ${_file}")
        endif()
    endforeach()
    set("${output}" WinUI::Midl ${_files} PARENT_SCOPE)
endfunction()

function(winui_write_utf8_file output content)
    get_filename_component(_directory "${output}" DIRECTORY)
    file(MAKE_DIRECTORY "${_directory}")

    string(SHA256 _seed_name "${output}")
    set(
        _seed_directory
        "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/WinUIGeneration"
    )
    set(_seed "${_seed_directory}/${_seed_name}.txt")
    file(MAKE_DIRECTORY "${_seed_directory}")
    file(CONFIGURE
        OUTPUT "${output}"
        CONTENT "${content}"
        @ONLY
        NEWLINE_STYLE LF
    )
    file(CONFIGURE
        OUTPUT "${_seed}"
        CONTENT "${content}"
        @ONLY
        NEWLINE_STYLE LF
    )
    # Configure owns content changes; this rule only restores a deleted output.
    add_custom_command(
        OUTPUT "${output}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_seed}"
            "-DDESTINATION=${output}"
            -P "${WINUI_COPY_FILE_SCRIPT}"
        VERBATIM
    )
endfunction()

function(winui_write_utf8_lines output)
    if(ARGN)
        string(JOIN "\n" _content ${ARGN})
        string(APPEND _content "\n")
    else()
        set(_content "")
    endif()
    winui_write_utf8_file("${output}" "${_content}")
endfunction()

function(winui_add_xaml_split target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "SOURCE;TOOL;TOOL_TARGET;OUTPUT_DIRECTORY;STYLE_OUTPUT;THEME_OUTPUT"
        ""
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_SOURCE
        OR NOT arg_TOOL
        OR NOT arg_TOOL_TARGET
        OR NOT arg_OUTPUT_DIRECTORY
        OR NOT arg_STYLE_OUTPUT
        OR NOT arg_THEME_OUTPUT
    )
        message(FATAL_ERROR
            "winui_add_xaml_split requires SOURCE, TOOL, TOOL_TARGET, "
            "OUTPUT_DIRECTORY, STYLE_OUTPUT, and THEME_OUTPUT."
        )
    endif()
    if(NOT TARGET "${arg_TOOL_TARGET}")
        message(FATAL_ERROR
            "XAML split tool target does not exist: ${arg_TOOL_TARGET}"
        )
    endif()

    set(_working "${arg_OUTPUT_DIRECTORY}/working")
    set(_destination "${arg_OUTPUT_DIRECTORY}/split")
    set(_state "${arg_OUTPUT_DIRECTORY}/state")
    set(_manifest "${_state}/manifest.txt")
    set(_expected "${_state}/expected.txt")
    set(_style_output "${_destination}/${arg_STYLE_OUTPUT}")
    set(_theme_output "${_destination}/${arg_THEME_OUTPUT}")
    set(_working_style "${_working}/${arg_STYLE_OUTPUT}")
    set(_working_theme "${_working}/${arg_THEME_OUTPUT}")

    get_filename_component(_source_name "${arg_SOURCE}" NAME)
    string(REGEX REPLACE "\\.xaml$" ".g.xaml" _generated_theme
        "${arg_THEME_OUTPUT}"
    )
    set(_copied_source "${arg_OUTPUT_DIRECTORY}/${_source_name}")
    set(_generated_theme "${arg_OUTPUT_DIRECTORY}/${_generated_theme}")

    winui_write_utf8_lines(
        "${_expected}"
        "${arg_STYLE_OUTPUT}"
        "${arg_THEME_OUTPUT}"
    )
    add_custom_command(
        OUTPUT "${_style_output}" "${_theme_output}" "${_manifest}"
        BYPRODUCTS
            "${_working_style}"
            "${_working_theme}"
            "${_copied_source}"
            "${_generated_theme}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_working}"
        COMMAND "${arg_TOOL}" "${arg_SOURCE}" "${_working}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_working}"
            "-DDESTINATION=${_destination}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            "${arg_TOOL_TARGET}"
            "${arg_TOOL}"
            "${arg_SOURCE}"
            "${_expected}"
            "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        VERBATIM
    )
    add_custom_target("${target}" DEPENDS
        "${_style_output}"
        "${_theme_output}"
        "${_manifest}"
    )
    add_custom_target("${target}-inputs" DEPENDS "${_expected}")
    add_dependencies("${target}" "${target}-inputs" "${arg_TOOL_TARGET}")
endfunction()

function(winui_add_product_xaml_merge target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "OUTPUT_DIRECTORY;OUTPUT_VARIABLE;TASK_DIRECTORY;RUNNER;REMAP_SCRIPT"
        "STYLE_PAGES;THEME_PAGES;STYLE_PERF2026_PAGES;THEME_PERF2026_PAGES;COMPACT_PAGES;TASK_INPUTS"
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_OUTPUT_DIRECTORY
        OR NOT arg_OUTPUT_VARIABLE
        OR NOT arg_TASK_DIRECTORY
        OR NOT arg_RUNNER
        OR NOT arg_STYLE_PAGES
        OR NOT arg_THEME_PAGES
        OR NOT arg_STYLE_PERF2026_PAGES
        OR NOT arg_THEME_PERF2026_PAGES
        OR NOT arg_COMPACT_PAGES
        OR NOT arg_TASK_INPUTS
    )
        message(FATAL_ERROR
            "winui_add_product_xaml_merge requires OUTPUT_DIRECTORY, "
            "OUTPUT_VARIABLE, TASK_DIRECTORY, RUNNER, STYLE_PAGES, "
            "THEME_PAGES, STYLE_PERF2026_PAGES, THEME_PERF2026_PAGES, "
            "COMPACT_PAGES, and TASK_INPUTS."
        )
    endif()

    set(_inputs
        "${arg_RUNNER}"
        ${arg_TASK_INPUTS}
        ${arg_STYLE_PAGES}
        ${arg_THEME_PAGES}
        ${arg_STYLE_PERF2026_PAGES}
        ${arg_THEME_PERF2026_PAGES}
        ${arg_COMPACT_PAGES}
    )
    if(arg_REMAP_SCRIPT)
        list(APPEND _inputs "${arg_REMAP_SCRIPT}")
        set(_remap_arguments -RemapScript "${arg_REMAP_SCRIPT}")
    else()
        set(_remap_arguments)
    endif()
    foreach(_input IN LISTS _inputs)
        if(NOT EXISTS "${_input}")
            message(FATAL_ERROR "XAML merge input is missing: ${_input}")
        endif()
    endforeach()

    set(_names
        generic.xaml
        themeresources.xaml
        compact_themeresources.xaml
        generic_perf2026.xaml
        themeresources_perf2026.xaml
    )
    set(_working "${arg_OUTPUT_DIRECTORY}/working")
    set(_state_directory "${arg_OUTPUT_DIRECTORY}/state")
    set(_manifest "${_state_directory}/manifest.txt")
    set(_expected "${_state_directory}/expected.txt")
    set(_state "${_state_directory}/outputs.state")
    set(_outputs)
    set(_byproducts)
    foreach(_name IN LISTS _names)
        list(APPEND _outputs "${arg_OUTPUT_DIRECTORY}/${_name}")
        list(APPEND _byproducts
            "${arg_OUTPUT_DIRECTORY}/${_name}.read.tlog"
            "${arg_OUTPUT_DIRECTORY}/${_name}.write.tlog"
            "${_working}/${_name}"
            "${_working}/${_name}.read.tlog"
            "${_working}/${_name}.write.tlog"
        )
    endforeach()

    winui_write_utf8_lines("${_expected}" ${_names})
    winui_add_generated_state(
        "${target}-state"
        ROOT "${arg_OUTPUT_DIRECTORY}"
        MANIFEST "${_manifest}"
        STATE "${_state}"
    )

    string(JOIN ";" _style_pages ${arg_STYLE_PAGES})
    string(JOIN ";" _theme_pages ${arg_THEME_PAGES})
    string(JOIN ";" _style_perf2026_pages ${arg_STYLE_PERF2026_PAGES})
    string(JOIN ";" _theme_perf2026_pages ${arg_THEME_PERF2026_PAGES})
    string(JOIN ";" _compact_pages ${arg_COMPACT_PAGES})

    add_custom_command(
        OUTPUT ${_outputs} "${_manifest}"
        BYPRODUCTS ${_byproducts}
        COMMAND
            WinUI::PowerShell
            -NoLogo
            -NoProfile
            -NonInteractive
            -ExecutionPolicy Bypass
            -File "${arg_RUNNER}"
            -TaskDirectory "${arg_TASK_DIRECTORY}"
            -OutputDirectory "${arg_OUTPUT_DIRECTORY}"
            -StylePages "${_style_pages}"
            -ThemeResourcePages "${_theme_pages}"
            -StylePagesPerf2026 "${_style_perf2026_pages}"
            -ThemeResourcePagesPerf2026 "${_theme_perf2026_pages}"
            -CompactPages "${_compact_pages}"
            ${_remap_arguments}
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_working}"
            "-DDESTINATION=${arg_OUTPUT_DIRECTORY}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            "${_state}"
            ${_inputs}
            "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            "${_expected}"
        VERBATIM
    )
    add_custom_target("${target}" DEPENDS ${_outputs} "${_manifest}")
    add_custom_target("${target}-inputs" DEPENDS "${_expected}")
    add_dependencies("${target}" "${target}-inputs" "${target}-state")

    set("${arg_OUTPUT_VARIABLE}" "${_outputs}" PARENT_SCOPE)
endfunction()

function(winui_add_generated_state target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "ROOT;MANIFEST;STATE"
        ""
    )
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_ROOT OR NOT arg_MANIFEST OR NOT arg_STATE)
        message(FATAL_ERROR
            "winui_add_generated_state requires ROOT, MANIFEST, and STATE."
        )
    endif()

    add_custom_target("${target}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DROOT=${arg_ROOT}"
            "-DMANIFEST=${arg_MANIFEST}"
            "-DSTATE=${arg_STATE}"
            -P "${WINUI_UPDATE_GENERATED_STATE_SCRIPT}"
        BYPRODUCTS "${arg_STATE}"
        VERBATIM
    )
endfunction()

function(winui_add_source_revision)
    get_target_property(
        _git_executable
        WinUI::Git
        IMPORTED_LOCATION
    )
    execute_process(
        COMMAND
            "${_git_executable}"
            -C "${WINUI_REPOSITORY_ROOT}"
            rev-parse --absolute-git-dir
        RESULT_VARIABLE _git_result
        OUTPUT_VARIABLE _git_directory
        ERROR_VARIABLE _git_error
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ENCODING UTF-8
    )
    if(NOT _git_result EQUAL 0)
        string(STRIP "${_git_error}" _git_error)
        message(FATAL_ERROR "Unable to resolve the Git directory:\n${_git_error}")
    endif()
    file(TO_CMAKE_PATH "${_git_directory}" _git_directory)

    execute_process(
        COMMAND
            "${_git_executable}"
            -C "${WINUI_REPOSITORY_ROOT}"
            rev-parse --path-format=absolute --git-common-dir
        RESULT_VARIABLE _git_common_result
        OUTPUT_VARIABLE _git_common_directory
        ERROR_VARIABLE _git_common_error
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ENCODING UTF-8
    )
    if(NOT _git_common_result EQUAL 0)
        string(STRIP "${_git_common_error}" _git_common_error)
        message(FATAL_ERROR
            "Unable to resolve the common Git directory:\n${_git_common_error}"
        )
    endif()
    file(TO_CMAKE_PATH "${_git_common_directory}" _git_common_directory)

    set(_git_inputs "${_git_directory}/HEAD")
    set_property(
        DIRECTORY
        APPEND
        PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${_git_directory}/HEAD"
    )
    file(READ "${_git_directory}/HEAD" _git_head)
    string(STRIP "${_git_head}" _git_head)
    if(_git_head MATCHES "^ref: (.+)$")
        set(_git_ref "${_git_common_directory}/${CMAKE_MATCH_1}")
        cmake_path(NORMAL_PATH _git_ref)
        if(EXISTS "${_git_ref}")
            list(APPEND _git_inputs "${_git_ref}")
        endif()
    endif()
    set(_packed_refs "${_git_common_directory}/packed-refs")
    if(EXISTS "${_packed_refs}")
        list(APPEND _git_inputs "${_packed_refs}")
    endif()

    set(_output_directory "${WINUI_BUILD_ROOT}/Temp")
    set(_header "${_output_directory}/WinUISourceRevision.h")
    set(_source_link "${_output_directory}/WinUISourceLink.json")
    set(_state "${_output_directory}/WinUISourceRevision.state")
    set(
        _script
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/scripts/GenerateSourceRevision.cmake"
    )
    set(
        _state_script
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/scripts/UpdateSourceRevisionState.cmake"
    )

    add_custom_target(WinUISourceRevisionState
        COMMAND
            "${CMAKE_COMMAND}"
            "-DGIT_EXECUTABLE=$<TARGET_FILE:WinUI::Git>"
            "-DREPOSITORY_ROOT=${WINUI_REPOSITORY_ROOT}"
            "-DSTATE=${_state}"
            -P "${_state_script}"
        DEPENDS WinUI::Git "${_state_script}"
        BYPRODUCTS "${_state}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${_header}" "${_source_link}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DGIT_EXECUTABLE=$<TARGET_FILE:WinUI::Git>"
            "-DREPOSITORY_ROOT=${WINUI_REPOSITORY_ROOT}"
            "-DHEADER=${_header}"
            "-DSOURCE_LINK=${_source_link}"
            -P "${_script}"
        DEPENDS WinUI::Git "${_script}" "${_state}" ${_git_inputs}
        VERBATIM
    )

    add_custom_target(WinUISourceRevisionHeader DEPENDS
        "${_header}"
        "${_source_link}"
    )
    add_dependencies(WinUISourceRevisionHeader WinUISourceRevisionState)
    add_custom_target(WinUISourceLink)
    add_dependencies(WinUISourceLink WinUISourceRevisionHeader)

    add_library(WinUISourceRevisionUsage INTERFACE)
    add_library(WinUI::SourceRevision ALIAS WinUISourceRevisionUsage)
    add_dependencies(
        WinUISourceRevisionUsage
        WinUISourceRevisionHeader
        WinUISourceLink
    )
    target_include_directories(
        WinUISourceRevisionUsage
        INTERFACE "${_output_directory}"
    )

    set(WINUI_SOURCE_REVISION_HEADER "${_header}" PARENT_SCOPE)
    set(WINUI_SOURCE_LINK_FILE "${_source_link}" PARENT_SCOPE)
endfunction()
