# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

set(
    WINUI_GENERATE_MANAGED_REVISION_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/GenerateManagedRevision.cmake"
)
set(
    WINUI_MANAGED_COPY_FILE_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/CopyFile.cmake"
)
set(
    WINUI_RUN_MANAGED_OPTIMIZER_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/RunManagedOptimizer.cmake"
)

function(_winui_managed_require_file path description)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "${description} was not found: ${path}")
    endif()
endfunction()

function(winui_initialize_managed)
    if(NOT DEFINED ENV{VSINSTALLDIR} OR "$ENV{VSINSTALLDIR}" STREQUAL "")
        message(FATAL_ERROR
            "VSINSTALLDIR is not initialized; rerun init.cmd/init.ps1."
        )
    endif()
    if(
        NOT DEFINED ENV{WindowsSDK_ExecutablePath_x86}
        OR "$ENV{WindowsSDK_ExecutablePath_x86}" STREQUAL ""
    )
        message(FATAL_ERROR
            "WindowsSDK_ExecutablePath_x86 is not initialized; "
            "rerun init.cmd/init.ps1."
        )
    endif()

    file(TO_CMAKE_PATH "$ENV{VSINSTALLDIR}" _vs_install_directory)
    cmake_path(NORMAL_PATH _vs_install_directory)
    set(
        _roslyn_directory
        "${_vs_install_directory}/MSBuild/Current/Bin/Roslyn"
    )
    set(_compiler "${_roslyn_directory}/csc.exe")
    set(_compiler_inputs
        "${_roslyn_directory}/csc.exe.config"
        "${_roslyn_directory}/Microsoft.CodeAnalysis.dll"
        "${_roslyn_directory}/Microsoft.CodeAnalysis.CSharp.dll"
        "${_roslyn_directory}/System.Buffers.dll"
        "${_roslyn_directory}/System.Collections.Immutable.dll"
        "${_roslyn_directory}/System.Memory.dll"
        "${_roslyn_directory}/System.Numerics.Vectors.dll"
        "${_roslyn_directory}/System.Reflection.Metadata.dll"
        "${_roslyn_directory}/System.Runtime.CompilerServices.Unsafe.dll"
        "${_roslyn_directory}/System.Text.Encoding.CodePages.dll"
        "${_roslyn_directory}/System.Threading.Tasks.Extensions.dll"
    )

    file(
        TO_CMAKE_PATH
        "$ENV{WindowsSDK_ExecutablePath_x86}"
        _sdk_executable_directory
    )
    cmake_path(NORMAL_PATH _sdk_executable_directory)
    set(_resource_compiler "${_sdk_executable_directory}/ResGen.exe")
    find_program(
        _windows_powershell
        NAMES powershell.exe
        REQUIRED
        NO_CACHE
    )

    _winui_managed_require_file("${_compiler}" "Roslyn compiler")
    foreach(_input IN LISTS _compiler_inputs)
        _winui_managed_require_file("${_input}" "Roslyn compiler input")
    endforeach()
    _winui_managed_require_file(
        "${_resource_compiler}"
        "Windows SDK resource compiler"
    )

    set(WINUI_VS_INSTALL_DIR "${_vs_install_directory}" PARENT_SCOPE)
    set(WINUI_CSC_EXECUTABLE "${_compiler}" PARENT_SCOPE)
    set(WINUI_CSC_INPUTS "${_compiler_inputs}" PARENT_SCOPE)
    set(WINUI_RESGEN_EXECUTABLE "${_resource_compiler}" PARENT_SCOPE)
    set(
        WINUI_WINDOWS_POWERSHELL_EXECUTABLE
        "${_windows_powershell}"
        PARENT_SCOPE
    )
endfunction()

function(_winui_managed_expand_config output configuration)
    set(_values)
    foreach(_value IN LISTS ARGN)
        string(REPLACE "@CONFIG@" "${configuration}" _value "${_value}")
        list(APPEND _values "${_value}")
    endforeach()
    set("${output}" "${_values}" PARENT_SCOPE)
endfunction()

function(_winui_managed_write_lines path)
    string(JOIN "\n" _content ${ARGN})
    string(
        REPLACE
        "__WINUI_MANAGED_SEMICOLON__"
        ";"
        _content
        "${_content}"
    )
    string(APPEND _content "\n")
    winui_write_utf8_file("${path}" "${_content}")
endfunction()

function(winui_add_managed_compilation target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "OUTPUT"
        "SOURCES;REFERENCES;OPTIONS;DEPENDS"
    )
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_OUTPUT OR NOT arg_SOURCES)
        message(FATAL_ERROR
            "winui_add_managed_compilation requires OUTPUT and SOURCES."
        )
    endif()

    foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
        _winui_managed_expand_config(
            _configuration_output
            "${_configuration}"
            "${arg_OUTPUT}"
        )
        get_filename_component(
            _output_directory
            "${_configuration_output}"
            DIRECTORY
        )
        file(MAKE_DIRECTORY "${_output_directory}")
    endforeach()

    _winui_managed_expand_config(_output "$<CONFIG>" "${arg_OUTPUT}")
    _winui_managed_expand_config(_sources "$<CONFIG>" ${arg_SOURCES})
    _winui_managed_expand_config(_references "$<CONFIG>" ${arg_REFERENCES})
    _winui_managed_expand_config(_options "$<CONFIG>" ${arg_OPTIONS})
    _winui_managed_expand_config(_depends "$<CONFIG>" ${arg_DEPENDS})

    set(_reference_options)
    foreach(_reference IN LISTS _references)
        list(APPEND _reference_options "/reference:${_reference}")
    endforeach()

    add_custom_command(
        OUTPUT "${_output}"
        COMMAND
            WinUI::Csc
            ${_options}
            "/out:${_output}"
            ${_reference_options}
            ${_sources}
        DEPENDS
            ${_sources}
            ${_references}
            ${_depends}
            WinUI::Csc
            ${WINUI_CSC_INPUTS}
        VERBATIM
        COMMAND_EXPAND_LISTS
    )
    add_custom_target("${target}" DEPENDS "${_output}")
    foreach(_dependency IN LISTS _depends)
        if(TARGET "${_dependency}")
            add_dependencies("${target}" "${_dependency}")
        endif()
    endforeach()
    set("${target}_OUTPUT" "${_output}" PARENT_SCOPE)
endfunction()

function(winui_add_managed_revision target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "OUTPUT;VERSION" "")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_OUTPUT)
        message(FATAL_ERROR
            "winui_add_managed_revision requires OUTPUT."
        )
    endif()
    if(arg_VERSION)
        set(_version "${arg_VERSION}")
    else()
        set(_version "${WINUI_ProductAssemblyFileVersion}")
    endif()

    string(REPLACE "@CONFIG@" "$<CONFIG>" _output "${arg_OUTPUT}")
    add_custom_command(
        OUTPUT "${_output}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DGIT_EXECUTABLE=$<TARGET_FILE:WinUI::Git>"
            "-DREPOSITORY_ROOT=${WINUI_REPOSITORY_ROOT}"
            "-DASSEMBLY_FILE_VERSION=${_version}"
            "-DOUTPUT=${_output}"
            -P "${WINUI_GENERATE_MANAGED_REVISION_SCRIPT}"
        DEPENDS
            WinUISourceRevisionHeader
            "${WINUI_GENERATE_MANAGED_REVISION_SCRIPT}"
            "${WINUI_SOURCE_REVISION_HEADER}"
        VERBATIM
    )
    add_custom_target("${target}" DEPENDS "${_output}")
    add_dependencies("${target}" WinUISourceRevisionHeader)
    set("${target}_OUTPUT" "${_output}" PARENT_SCOPE)
endfunction()

function(winui_add_managed_resource target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "INPUT;OUTPUT" "")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_INPUT OR NOT arg_OUTPUT)
        message(FATAL_ERROR
            "winui_add_managed_resource requires INPUT and OUTPUT."
        )
    endif()

    foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
        string(
            REPLACE
            "@CONFIG@"
            "${_configuration}"
            _configuration_output
            "${arg_OUTPUT}"
        )
        get_filename_component(
            _output_directory
            "${_configuration_output}"
            DIRECTORY
        )
        file(MAKE_DIRECTORY "${_output_directory}")
    endforeach()

    string(REPLACE "@CONFIG@" "$<CONFIG>" _output "${arg_OUTPUT}")
    add_custom_command(
        OUTPUT "${_output}"
        COMMAND
            WinUI::ResGen
            /useSourcePath
            "${arg_INPUT}"
            "${_output}"
        DEPENDS
            "${arg_INPUT}"
            WinUI::ResGen
        VERBATIM
    )
    add_custom_target("${target}" DEPENDS "${_output}")
    set("${target}_OUTPUT" "${_output}" PARENT_SCOPE)
endfunction()

function(winui_add_managed_assembly target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "OUTPUT;PDB;RESPONSE;ASSEMBLY_INFO;FRAMEWORK_INFO;EDITOR_CONFIG"
        "ADDITIONAL_OUTPUTS;SOURCES;RESPONSE_SOURCES;TRAILING_SOURCES;REFERENCES;ANALYZERS;OPTIONS;TRAILING_OPTIONS;CHK_OPTIONS;FRE_OPTIONS;INPUTS;CHK_INPUTS;FRE_INPUTS;DEPENDS;ASSEMBLY_ATTRIBUTES;FRAMEWORK_ATTRIBUTES;EDITOR_CONFIG_LINES"
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_OUTPUT
        OR NOT arg_PDB
        OR NOT arg_RESPONSE
        OR NOT arg_ASSEMBLY_INFO
        OR NOT arg_FRAMEWORK_INFO
        OR NOT arg_EDITOR_CONFIG
        OR NOT arg_SOURCES
        OR NOT arg_REFERENCES
        OR NOT arg_ASSEMBLY_ATTRIBUTES
        OR NOT arg_FRAMEWORK_ATTRIBUTES
        OR NOT arg_EDITOR_CONFIG_LINES
    )
        message(FATAL_ERROR
            "winui_add_managed_assembly requires output paths, sources, "
            "references, and generated compiler inputs."
        )
    endif()

    set(_generated_inputs)
    foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
        if(_configuration STREQUAL "chk")
            set(_build_configuration Debug)
            set(_configuration_options ${arg_CHK_OPTIONS})
            set(_configuration_inputs ${arg_CHK_INPUTS})
        else()
            set(_build_configuration Release)
            set(_configuration_options ${arg_FRE_OPTIONS})
            set(_configuration_inputs ${arg_FRE_INPUTS})
        endif()

        _winui_managed_expand_config(
            _output
            "${_configuration}"
            "${arg_OUTPUT}"
        )
        _winui_managed_expand_config(
            _pdb
            "${_configuration}"
            "${arg_PDB}"
        )
        _winui_managed_expand_config(
            _response
            "${_configuration}"
            "${arg_RESPONSE}"
        )
        _winui_managed_expand_config(
            _assembly_info
            "${_configuration}"
            "${arg_ASSEMBLY_INFO}"
        )
        _winui_managed_expand_config(
            _framework_info
            "${_configuration}"
            "${arg_FRAMEWORK_INFO}"
        )
        _winui_managed_expand_config(
            _editor_config
            "${_configuration}"
            "${arg_EDITOR_CONFIG}"
        )
        _winui_managed_expand_config(
            _additional_outputs
            "${_configuration}"
            ${arg_ADDITIONAL_OUTPUTS}
        )
        _winui_managed_expand_config(
            _sources
            "${_configuration}"
            ${arg_SOURCES}
        )
        _winui_managed_expand_config(
            _response_sources
            "${_configuration}"
            ${arg_RESPONSE_SOURCES}
        )
        _winui_managed_expand_config(
            _trailing_sources
            "${_configuration}"
            ${arg_TRAILING_SOURCES}
        )
        _winui_managed_expand_config(
            _references
            "${_configuration}"
            ${arg_REFERENCES}
        )
        _winui_managed_expand_config(
            _analyzers
            "${_configuration}"
            ${arg_ANALYZERS}
        )
        _winui_managed_expand_config(
            _options
            "${_configuration}"
            ${arg_OPTIONS}
            ${_configuration_options}
        )
        _winui_managed_expand_config(
            _trailing_options
            "${_configuration}"
            ${arg_TRAILING_OPTIONS}
        )
        _winui_managed_expand_config(
            _inputs
            "${_configuration}"
            ${arg_INPUTS}
            ${_configuration_inputs}
        )

        set(_assembly_attributes)
        foreach(_line IN LISTS arg_ASSEMBLY_ATTRIBUTES)
            string(
                REPLACE
                "@BUILD_CONFIGURATION@"
                "${_build_configuration}"
                _line
                "${_line}"
            )
            list(APPEND _assembly_attributes "${_line}")
        endforeach()

        get_filename_component(_output_directory "${_output}" DIRECTORY)
        file(MAKE_DIRECTORY "${_output_directory}")
        get_filename_component(_response_directory "${_response}" DIRECTORY)
        file(MAKE_DIRECTORY "${_response_directory}")

        _winui_managed_write_lines(
            "${_assembly_info}"
            ${_assembly_attributes}
        )
        _winui_managed_write_lines(
            "${_framework_info}"
            ${arg_FRAMEWORK_ATTRIBUTES}
        )
        _winui_managed_write_lines(
            "${_editor_config}"
            ${arg_EDITOR_CONFIG_LINES}
        )

        set(_response_sources
            ${_sources}
            ${_response_sources}
            "${_framework_info}"
            "${_assembly_info}"
            ${_trailing_sources}
        )
        set(_response_lines ${_options})
        foreach(_reference IN LISTS _references)
            list(APPEND _response_lines "/reference:\"${_reference}\"")
        endforeach()
        foreach(_analyzer IN LISTS _analyzers)
            list(APPEND _response_lines "/analyzer:\"${_analyzer}\"")
        endforeach()
        foreach(_source IN LISTS _response_sources)
            list(APPEND _response_lines "\"${_source}\"")
        endforeach()
        list(APPEND _response_lines ${_trailing_options})
        _winui_managed_write_lines("${_response}" ${_response_lines})
        foreach(_input IN ITEMS
            "${_assembly_info}"
            "${_framework_info}"
            "${_editor_config}"
            "${_response}"
        )
            list(APPEND _generated_inputs
                "$<$<CONFIG:${_configuration}>:${_input}>"
            )
        endforeach()
    endforeach()

    _winui_managed_expand_config(
        _output
        "$<CONFIG>"
        "${arg_OUTPUT}"
    )
    _winui_managed_expand_config(
        _pdb
        "$<CONFIG>"
        "${arg_PDB}"
    )
    _winui_managed_expand_config(
        _response
        "$<CONFIG>"
        "${arg_RESPONSE}"
    )
    _winui_managed_expand_config(
        _assembly_info
        "$<CONFIG>"
        "${arg_ASSEMBLY_INFO}"
    )
    _winui_managed_expand_config(
        _framework_info
        "$<CONFIG>"
        "${arg_FRAMEWORK_INFO}"
    )
    _winui_managed_expand_config(
        _editor_config
        "$<CONFIG>"
        "${arg_EDITOR_CONFIG}"
    )
    _winui_managed_expand_config(
        _additional_outputs
        "$<CONFIG>"
        ${arg_ADDITIONAL_OUTPUTS}
    )
    _winui_managed_expand_config(
        _sources
        "$<CONFIG>"
        ${arg_SOURCES}
    )
    _winui_managed_expand_config(
        _trailing_sources
        "$<CONFIG>"
        ${arg_TRAILING_SOURCES}
    )
    _winui_managed_expand_config(
        _references
        "$<CONFIG>"
        ${arg_REFERENCES}
    )
    _winui_managed_expand_config(
        _analyzers
        "$<CONFIG>"
        ${arg_ANALYZERS}
    )
    _winui_managed_expand_config(
        _inputs
        "$<CONFIG>"
        ${arg_INPUTS}
    )
    foreach(_configuration IN ITEMS chk fre)
        string(TOUPPER "${_configuration}" _configuration_upper)
        _winui_managed_expand_config(
            _configuration_inputs
            "$<CONFIG>"
            ${arg_${_configuration_upper}_INPUTS}
        )
        foreach(_input IN LISTS _configuration_inputs)
            list(
                APPEND
                _inputs
                "$<$<CONFIG:${_configuration}>:${_input}>"
            )
        endforeach()
    endforeach()

    set(
        _outputs
        "${_output}"
        "${_pdb}"
        ${_additional_outputs}
    )
    add_custom_command(
        OUTPUT ${_outputs}
        COMMAND
            WinUI::Csc
            /nologo
            /noconfig
            "/out:${_output}"
            "@${_response}"
        DEPENDS
            ${_sources}
            ${_trailing_sources}
            ${_references}
            ${_analyzers}
            ${_inputs}
            ${arg_DEPENDS}
            "${_assembly_info}"
            "${_framework_info}"
            "${_editor_config}"
            "${_response}"
            WinUI::Csc
            ${WINUI_CSC_INPUTS}
        WORKING_DIRECTORY "${WINUI_REPOSITORY_ROOT}"
        VERBATIM
        COMMAND_EXPAND_LISTS
    )
    add_custom_target("${target}" DEPENDS ${_outputs})
    add_custom_target("${target}-inputs" DEPENDS ${_generated_inputs})
    add_dependencies("${target}" "${target}-inputs")
    foreach(_dependency IN LISTS arg_DEPENDS)
        if(TARGET "${_dependency}")
            add_dependencies("${target}" "${_dependency}")
        endif()
    endforeach()

    set("${target}_OUTPUT" "${_output}" PARENT_SCOPE)
    set("${target}_PDB" "${_pdb}" PARENT_SCOPE)
    set(
        "${target}_ADDITIONAL_OUTPUTS"
        "${_additional_outputs}"
        PARENT_SCOPE
    )
endfunction()

function(winui_add_managed_stage target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "DESTINATION"
        "SOURCES;DEPENDS"
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_DESTINATION
        OR NOT arg_SOURCES
    )
        message(FATAL_ERROR
            "winui_add_managed_stage requires DESTINATION and SOURCES."
        )
    endif()

    string(
        REPLACE
        "@CONFIG@"
        "$<CONFIG>"
        _destination
        "${arg_DESTINATION}"
    )
    set(_outputs)
    foreach(_source_pattern IN LISTS arg_SOURCES)
        string(
            REPLACE
            "@CONFIG@"
            "$<CONFIG>"
            _source
            "${_source_pattern}"
        )
        get_filename_component(_name "${_source_pattern}" NAME)
        set(_output "${_destination}/${_name}")
        add_custom_command(
            OUTPUT "${_output}"
            COMMAND
                "${CMAKE_COMMAND}"
                "-DSOURCE=${_source}"
                "-DDESTINATION=${_output}"
                -P "${WINUI_MANAGED_COPY_FILE_SCRIPT}"
            DEPENDS
                "${_source}"
                ${arg_DEPENDS}
                "${WINUI_MANAGED_COPY_FILE_SCRIPT}"
            VERBATIM
        )
        list(APPEND _outputs "${_output}")
    endforeach()

    add_custom_target("${target}" DEPENDS ${_outputs})
    foreach(_dependency IN LISTS arg_DEPENDS)
        if(TARGET "${_dependency}")
            add_dependencies("${target}" "${_dependency}")
        endif()
    endforeach()
    set("${target}_OUTPUTS" "${_outputs}" PARENT_SCOPE)
endfunction()
