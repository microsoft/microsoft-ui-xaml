# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

include(CMakeParseArguments)

function(_winui_xml_escape output value)
    set(_value "${value}")
    string(REPLACE "&" "&amp;" _value "${_value}")
    string(REPLACE "<" "&lt;" _value "${_value}")
    string(REPLACE ">" "&gt;" _value "${_value}")
    string(REPLACE "\"" "&quot;" _value "${_value}")
    string(REPLACE "'" "&apos;" _value "${_value}")
    set("${output}" "${_value}" PARENT_SCOPE)
endfunction()

function(winui_set_generated_external_objects)
    if(ARGC EQUAL 0 OR NOT WINUI_BUILD_CONFIGURATIONS)
        message(FATAL_ERROR
            "winui_set_generated_external_objects requires sources and "
            "initialized WinUI configurations."
        )
    endif()

    foreach(_source IN LISTS ARGN)
        foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
            string(REPLACE
                "$<CONFIG>"
                "${_configuration}"
                _configured_source
                "${_source}"
            )
            set_source_files_properties(
                "${_configured_source}"
                PROPERTIES
                    EXTERNAL_OBJECT TRUE
                    GENERATED TRUE
            )
        endforeach()
    endforeach()
endfunction()

function(winui_configure_resource_only_dll target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "OUTPUT_DIRECTORY;OUTPUT_NAME;SXS_TARGET;TARGET_NAME"
        ""
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_OUTPUT_DIRECTORY
        OR NOT arg_OUTPUT_NAME
        OR NOT arg_SXS_TARGET
        OR NOT arg_TARGET_NAME
    )
        message(FATAL_ERROR
            "winui_configure_resource_only_dll requires "
            "OUTPUT_DIRECTORY, OUTPUT_NAME, SXS_TARGET, and TARGET_NAME."
        )
    endif()
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown resource-only DLL target: ${target}")
    endif()
    foreach(_dependency IN ITEMS
        WinUI::ProductVersion
        WinUI::SourceRevision
    )
        if(NOT TARGET "${_dependency}")
            message(FATAL_ERROR
                "${target} requires ${_dependency}."
            )
        endif()
    endforeach()

    if(WINUI_NATIVE_ARCH STREQUAL "x64")
        set(_sxs_architecture amd64)
    elseif(WINUI_NATIVE_ARCH STREQUAL "arm64")
        set(_sxs_architecture arm64)
    else()
        message(FATAL_ERROR
            "Resource-only DLLs do not support ${WINUI_NATIVE_ARCH}."
        )
    endif()

    target_link_libraries("${target}" PRIVATE
        WinUI::ProductVersion
        WinUI::SourceRevision
        WinUI::XamlInternal
        user32
        gdi32
        winspool
        comdlg32
        advapi32
        shell32
        ole32
        oleaut32
        uuid
        odbc32
        odbccp32
    )
    target_include_directories("${target}" PRIVATE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
        "${WINUI_WINDOWS_SDK_INCLUDE}/um"
        "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
        "${WINUI_BUILD_ROOT}/Temp"
    )
    target_compile_definitions("${target}" PRIVATE
        "$<$<CONFIG:chk>:DEBUG;DBG>"
        BUILD_WINDOWS
        __WRL_CONFIGURATION_LEGACY__
        _USE_DEV11_CRT
        _USE_DECLSPECS_FOR_SAL=1
        WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION=0x70000
        NTDDI_VERSION=NTDDI_WIN10_RS5
        WINVER=_WIN32_WINNT_WIN10
        _WIN32_WINNT=_WIN32_WINNT_WIN10
        _WIN32_IE=_WIN32_IE_IE100
        _ARM_WINAPI_PARTITION_DESKTOP_SDK_AVAILABLE
        "__BUILDMACHINE__=DCPP($ENV{COMPUTERNAME})($ENV{USERNAME})"
        _NT1X_=100
        BUILD_UMS_ENABLED=0
        BUILD_WOW64_ENABLED=0
        CONDITION_HANDLING=1
        DEVL=1
        FPO=0
        "LSYSTEM_COMPATIBLE_ASSEMBLY_NAME=L\"Microsoft.Windows.SystemCompatible\""
        NT_INST=0
        NT_UP=1
        STD_CALL
        "SXS_ASSEMBLY_VERSION=\"\""
        "SXS_PROCESSOR_ARCHITECTURE=\"${_sxs_architecture}\""
        "SXS_TARGET=\"${arg_SXS_TARGET}\""
        "SYSTEM_COMPATIBLE_ASSEMBLY_NAME=\"Microsoft.Windows.SystemCompatible\""
        WIN32=100
        WINNT=1
        "___TARGETNAME=\"${arg_TARGET_NAME}\""
        WIN32_LEAN_AND_MEAN=1
        WINRT_LEAN_AND_MEAN
    )
    target_compile_options("${target}" PRIVATE
        "$<$<COMPILE_LANGUAGE:RC>:/nologo;/X;/l0x0409;-zMS Sans Serif,Helv/MS Shell Dlg>"
    )
    target_link_options("${target}" PRIVATE
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/ERRORREPORT:QUEUE>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/INCREMENTAL:NO>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NOENTRY>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DYNAMICBASE>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NXCOMPAT>"
        "$<$<LINK_LANG_AND_ID:CXX,MSVC>:/GUARD:CF>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/Brepro>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SECTION:.idata,R>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/STACK:0x40000,0x1000>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NATVIS:${WINUI_WilRoot}/natvis/wil.natvis>"
    )
    winui_set_dxaml_dll_link_metadata("${target}")
    set_target_properties("${target}" PROPERTIES
        LINKER_LANGUAGE CXX
        LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY
        OUTPUT_NAME "${arg_OUTPUT_NAME}"
        PDB_NAME "${arg_OUTPUT_NAME}"
        PREFIX ""
    )
    winui_set_target_output_directory(
        "${target}"
        "${arg_OUTPUT_DIRECTORY}"
    )
endfunction()

function(winui_add_product_pri target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "CONFIG_TEMPLATE;NAMESPACE;OUTPUT_DIRECTORY;OUTPUT_NAME;OUTPUT_VARIABLE"
        "COPY_FILES;EMBED_FILES;LAYOUT_FILES;STRING_DIRECTORIES;TARGET_DEPENDS"
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_CONFIG_TEMPLATE
        OR NOT arg_NAMESPACE
        OR NOT arg_OUTPUT_DIRECTORY
        OR NOT arg_OUTPUT_NAME
        OR NOT arg_OUTPUT_VARIABLE
        OR NOT arg_EMBED_FILES
        OR NOT arg_LAYOUT_FILES
        OR NOT arg_STRING_DIRECTORIES
    )
        message(FATAL_ERROR
            "winui_add_product_pri requires CONFIG_TEMPLATE, NAMESPACE, "
            "OUTPUT_DIRECTORY, OUTPUT_NAME, OUTPUT_VARIABLE, EMBED_FILES, "
            "LAYOUT_FILES, and STRING_DIRECTORIES."
        )
    endif()
    foreach(_input IN ITEMS
        "${arg_CONFIG_TEMPLATE}"
        "${WINUI_COPY_FILE_SCRIPT}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    )
        if(NOT EXISTS "${_input}")
            message(FATAL_ERROR "Product PRI input is missing: ${_input}")
        endif()
    endforeach()

    file(MAKE_DIRECTORY
        "${arg_OUTPUT_DIRECTORY}"
        "${arg_OUTPUT_DIRECTORY}/state"
    )
    set(_layout "${arg_OUTPUT_DIRECTORY}/filtered.layout.resfiles")
    set(_references "${arg_OUTPUT_DIRECTORY}/pri.resfiles")
    set(_resources "${arg_OUTPUT_DIRECTORY}/resources.resfiles")
    set(_embed_manifest
        "${arg_OUTPUT_DIRECTORY}/embed/embed.resfiles"
    )
    set(_config "${arg_OUTPUT_DIRECTORY}/priconfig.xml")
    set(_expected "${arg_OUTPUT_DIRECTORY}/state/expected.txt")
    set(_manifest "${arg_OUTPUT_DIRECTORY}/state/manifest.txt")
    set(_working "${arg_OUTPUT_DIRECTORY}/working")
    set(_working_output "${_working}/${arg_OUTPUT_NAME}.pri")
    set(_output "${arg_OUTPUT_DIRECTORY}/${arg_OUTPUT_NAME}.pri")

    winui_write_utf8_lines("${_layout}" ${arg_LAYOUT_FILES})
    winui_write_utf8_lines(
        "${_references}"
        "// No referenced PRI files."
    )

    set(_resw_inputs)
    foreach(_directory IN LISTS arg_STRING_DIRECTORIES)
        file(TO_CMAKE_PATH "${_directory}" _directory)
        if(NOT IS_DIRECTORY "${_directory}")
            message(FATAL_ERROR
                "Product PRI string directory is missing: ${_directory}"
            )
        endif()
        file(GLOB_RECURSE _directory_resw
            CONFIGURE_DEPENDS
            LIST_DIRECTORIES FALSE
            "${_directory}/Resources.resw"
        )
        list(APPEND _resw_inputs ${_directory_resw})
    endforeach()
    if(NOT _resw_inputs)
        message(FATAL_ERROR
            "Product PRI has no Resources.resw inputs: ${target}"
        )
    endif()
    list(SORT _resw_inputs)
    set(_resw_lines)
    foreach(_resw IN LISTS _resw_inputs)
        cmake_path(NATIVE_PATH _resw NORMALIZE _resw_native)
        list(APPEND _resw_lines "${_resw_native}")
    endforeach()
    winui_write_utf8_lines("${_resources}" ${_resw_lines})

    set(_copy_outputs)
    set(_embed_lines)
    foreach(_entry IN LISTS arg_EMBED_FILES)
        if(NOT _entry MATCHES "^([^|]+)\\|(.+)$")
            message(FATAL_ERROR
                "Product PRI embed entry must be source|relative: ${_entry}"
            )
        endif()
        set(_source "${CMAKE_MATCH_1}")
        set(_relative "${CMAKE_MATCH_2}")
        set(_destination
            "${arg_OUTPUT_DIRECTORY}/embed/${arg_NAMESPACE}/${_relative}"
        )
        add_custom_command(
            OUTPUT "${_destination}"
            COMMAND
                "${CMAKE_COMMAND}"
                "-DSOURCE=${_source}"
                "-DDESTINATION=${_destination}"
                -P "${WINUI_COPY_FILE_SCRIPT}"
            DEPENDS
                ${arg_TARGET_DEPENDS}
                "${_source}"
                "${WINUI_COPY_FILE_SCRIPT}"
            VERBATIM
        )
        list(APPEND _copy_outputs "${_destination}")
        string(REPLACE "/" "\\" _relative_native "${_relative}")
        list(APPEND _embed_lines
            "${arg_NAMESPACE}\\${_relative_native}"
        )
    endforeach()
    winui_write_utf8_lines("${_embed_manifest}" ${_embed_lines})

    foreach(_entry IN LISTS arg_COPY_FILES)
        if(NOT _entry MATCHES "^([^|]+)\\|(.+)$")
            message(FATAL_ERROR
                "Product PRI copy entry must be source|relative: ${_entry}"
            )
        endif()
        set(_source "${CMAKE_MATCH_1}")
        set(_relative "${CMAKE_MATCH_2}")
        set(_destination "${arg_OUTPUT_DIRECTORY}/${_relative}")
        add_custom_command(
            OUTPUT "${_destination}"
            COMMAND
                "${CMAKE_COMMAND}"
                "-DSOURCE=${_source}"
                "-DDESTINATION=${_destination}"
                -P "${WINUI_COPY_FILE_SCRIPT}"
            DEPENDS
                ${arg_TARGET_DEPENDS}
                "${_source}"
                "${WINUI_COPY_FILE_SCRIPT}"
            VERBATIM
        )
        list(APPEND _copy_outputs "${_destination}")
    endforeach()

    cmake_path(NATIVE_PATH _layout NORMALIZE WINUI_PRI_LAYOUT_FILE)
    cmake_path(NATIVE_PATH _resources NORMALIZE WINUI_PRI_RESW_FILE)
    cmake_path(
        NATIVE_PATH _references
        NORMALIZE WINUI_PRI_REFERENCES_FILE
    )
    set(_embed_root "${arg_OUTPUT_DIRECTORY}/embed")
    cmake_path(NATIVE_PATH _embed_root NORMALIZE WINUI_PRI_EMBED_ROOT)
    set(WINUI_PRI_NAMESPACE "${arg_NAMESPACE}")
    foreach(_value IN ITEMS
        WINUI_PRI_LAYOUT_FILE
        WINUI_PRI_RESW_FILE
        WINUI_PRI_REFERENCES_FILE
        WINUI_PRI_EMBED_ROOT
        WINUI_PRI_NAMESPACE
    )
        _winui_xml_escape("${_value}" "${${_value}}")
    endforeach()
    configure_file("${arg_CONFIG_TEMPLATE}" "${_config}" @ONLY)
    winui_write_utf8_lines("${_expected}" "${arg_OUTPUT_NAME}.pri")

    get_target_property(
        _makepri_executable
        WinUI::MakePri
        IMPORTED_LOCATION
    )
    get_filename_component(
        _makepri_directory
        "${_makepri_executable}"
        DIRECTORY
    )
    file(GLOB_RECURSE _makepri_inputs
        CONFIGURE_DEPENDS
        LIST_DIRECTORIES FALSE
        "${_makepri_directory}/*.dll"
    )

    add_custom_command(
        OUTPUT "${_output}" "${_manifest}"
        BYPRODUCTS "${_working_output}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_working}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_working}"
        COMMAND
            WinUI::MakePri
            New
            /ProjectRoot "${arg_OUTPUT_DIRECTORY}"
            /ConfigXml "${_config}"
            /OutputFile "${_working_output}"
            /IndexName "${arg_NAMESPACE}"
            /Overwrite
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_working}"
            "-DDESTINATION=${arg_OUTPUT_DIRECTORY}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected}"
            "-DFILES=${_expected}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            "${_config}"
            "${_embed_manifest}"
            "${_layout}"
            "${_references}"
            "${_resources}"
            "${_expected}"
            WinUI::MakePri
            "${WINUI_PUBLISH_GENERATED_SCRIPT}"
            ${_copy_outputs}
            ${_resw_inputs}
            ${_makepri_inputs}
        WORKING_DIRECTORY "${arg_OUTPUT_DIRECTORY}"
        VERBATIM
    )
    add_custom_target("${target}" DEPENDS "${_output}" "${_manifest}")
    add_custom_target("${target}-inputs" DEPENDS
        "${_layout}"
        "${_references}"
        "${_resources}"
        "${_embed_manifest}"
        "${_expected}"
        ${_copy_outputs}
    )
    add_dependencies("${target}" "${target}-inputs")
    if(arg_TARGET_DEPENDS)
        add_dependencies("${target}-inputs" ${arg_TARGET_DEPENDS})
    endif()
    set_property(TARGET "${target}" PROPERTY
        WINUI_PRODUCT_PRI_OUTPUT "${_output}"
    )
    set("${arg_OUTPUT_VARIABLE}" "${_output}" PARENT_SCOPE)
endfunction()
