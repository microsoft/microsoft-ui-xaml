# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

include(CMakeParseArguments)

set(
    WINUI_COMPILE_XAML_PROJECT
    "${CMAKE_CURRENT_LIST_DIR}/CompileXaml.proj"
)
set(
    WINUI_COMPILE_XAML_INPUTS_TEMPLATE
    "${CMAKE_CURRENT_LIST_DIR}/CompileXamlInputs.props.in"
)

function(_winui_xbf_xml_escape output value)
    string(REPLACE "$<CONFIG>" "@WINUI_CONFIG@" _value "${value}")
    string(REPLACE "&" "&amp;" _value "${_value}")
    string(REPLACE "<" "&lt;" _value "${_value}")
    string(REPLACE ">" "&gt;" _value "${_value}")
    string(REPLACE "\"" "&quot;" _value "${_value}")
    string(REPLACE "'" "&apos;" _value "${_value}")
    string(REPLACE "@WINUI_CONFIG@" "$<CONFIG>" _value "${_value}")
    set("${output}" "${_value}" PARENT_SCOPE)
endfunction()

function(winui_add_xbf_context target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "OUTPUT_DIRECTORY;OUTPUT_VARIABLE;LANGUAGE;LANGUAGE_SOURCE_EXTENSION;ROOT_NAMESPACE;PROJECT_NAME;TARGET_PLATFORM_MIN_VERSION;LOCAL_ASSEMBLY;PRECOMPILED_HEADER;SUPPRESS_WARNINGS;TASK_ASSEMBLY;XAML_COMPILER_EXE;GENXBF_ROOT;GENXBF_DLL"
        "PAGES;REFERENCES;SYSTEM_REFERENCES;REFERENCE_PATHS;EXPECTED_OUTPUTS;DEPENDS;TARGET_DEPENDS"
    )
    if(
        arg_UNPARSED_ARGUMENTS
        OR NOT arg_OUTPUT_DIRECTORY
        OR NOT arg_LANGUAGE
        OR NOT arg_LANGUAGE_SOURCE_EXTENSION
        OR NOT arg_ROOT_NAMESPACE
        OR NOT arg_PROJECT_NAME
        OR NOT arg_TARGET_PLATFORM_MIN_VERSION
        OR NOT arg_LOCAL_ASSEMBLY
        OR NOT arg_TASK_ASSEMBLY
        OR NOT arg_XAML_COMPILER_EXE
        OR NOT arg_GENXBF_ROOT
        OR NOT arg_GENXBF_DLL
        OR NOT arg_PAGES
        OR NOT arg_REFERENCES
        OR NOT arg_EXPECTED_OUTPUTS
    )
        message(FATAL_ERROR
            "winui_add_xbf_context requires OUTPUT_DIRECTORY, LANGUAGE, "
            "LANGUAGE_SOURCE_EXTENSION, ROOT_NAMESPACE, PROJECT_NAME, "
            "TARGET_PLATFORM_MIN_VERSION, LOCAL_ASSEMBLY, TASK_ASSEMBLY, "
            "XAML_COMPILER_EXE, GENXBF_ROOT, GENXBF_DLL, PAGES, REFERENCES, "
            "and EXPECTED_OUTPUTS."
        )
    endif()
    foreach(_dependency IN LISTS arg_TARGET_DEPENDS)
        if(NOT TARGET "${_dependency}")
            message(FATAL_ERROR
                "XBF dependency target does not exist: ${_dependency}"
            )
        endif()
    endforeach()

    _winui_xbf_xml_escape(WINUI_XBF_LANGUAGE "${arg_LANGUAGE}")
    _winui_xbf_xml_escape(
        WINUI_XBF_LANGUAGE_SOURCE_EXTENSION
        "${arg_LANGUAGE_SOURCE_EXTENSION}"
    )
    _winui_xbf_xml_escape(
        WINUI_XBF_ROOT_NAMESPACE
        "${arg_ROOT_NAMESPACE}"
    )
    _winui_xbf_xml_escape(WINUI_XBF_PROJECT_NAME "${arg_PROJECT_NAME}")
    _winui_xbf_xml_escape(
        WINUI_XBF_TARGET_PLATFORM_MIN_VERSION
        "${arg_TARGET_PLATFORM_MIN_VERSION}"
    )
    _winui_xbf_xml_escape(
        WINUI_XBF_WINDOWS_SDK_PATH
        "${WINUI_WINDOWS_SDK_ROOT}"
    )
    _winui_xbf_xml_escape(WINUI_XBF_VCMETA32 "${WINUI_VCMETA32}")
    _winui_xbf_xml_escape(WINUI_XBF_VCMETA64 "${WINUI_VCMETA64}")
    _winui_xbf_xml_escape(
        WINUI_XBF_PRECOMPILED_HEADER
        "${arg_PRECOMPILED_HEADER}"
    )
    _winui_xbf_xml_escape(
        WINUI_XBF_SUPPRESS_WARNINGS
        "${arg_SUPPRESS_WARNINGS}"
    )
    _winui_xbf_xml_escape(
        WINUI_XBF_COMPILER_EXE
        "${arg_XAML_COMPILER_EXE}"
    )

    set(WINUI_XBF_PAGE_ITEMS "  <ItemGroup>\n")
    set(_inputs)
    foreach(_page IN LISTS arg_PAGES)
        string(FIND "${_page}" "|" _separator)
        if(_separator LESS 1)
            message(FATAL_ERROR
                "XBF page must be SOURCE|LINK: ${_page}"
            )
        endif()
        string(SUBSTRING "${_page}" 0 "${_separator}" _source)
        math(EXPR _link_start "${_separator} + 1")
        string(SUBSTRING "${_page}" "${_link_start}" -1 _link)
        _winui_xbf_xml_escape(_source_xml "${_source}")
        _winui_xbf_xml_escape(_link_xml "${_link}")
        string(APPEND WINUI_XBF_PAGE_ITEMS
            "    <WinUIXbfPage Include=\"${_source_xml}\">\n"
            "      <Link>${_link_xml}</Link>\n"
            "    </WinUIXbfPage>\n"
        )
        list(APPEND _inputs "${_source}")
    endforeach()
    string(APPEND WINUI_XBF_PAGE_ITEMS "  </ItemGroup>")

    set(WINUI_XBF_REFERENCE_ITEMS "  <ItemGroup>\n")
    set(_all_references ${arg_REFERENCES} ${arg_SYSTEM_REFERENCES})
    foreach(_reference IN LISTS arg_REFERENCES)
        _winui_xbf_xml_escape(_reference_xml "${_reference}")
        string(APPEND WINUI_XBF_REFERENCE_ITEMS
            "    <WinUIXbfReference Include=\"${_reference_xml}\" />\n"
        )
    endforeach()
    foreach(_reference IN LISTS arg_SYSTEM_REFERENCES)
        _winui_xbf_xml_escape(_reference_xml "${_reference}")
        string(APPEND WINUI_XBF_REFERENCE_ITEMS
            "    <WinUIXbfReference Include=\"${_reference_xml}\">\n"
            "      <IsSystemReference>true</IsSystemReference>\n"
            "    </WinUIXbfReference>\n"
        )
    endforeach()
    string(APPEND WINUI_XBF_REFERENCE_ITEMS "  </ItemGroup>")

    set(_reference_paths ${arg_REFERENCE_PATHS})
    foreach(_reference IN LISTS _all_references)
        get_filename_component(_reference_path "${_reference}" DIRECTORY)
        list(APPEND _reference_paths "${_reference_path}")
    endforeach()
    list(REMOVE_DUPLICATES _reference_paths)
    set(WINUI_XBF_REFERENCE_PATH_ITEMS "  <ItemGroup>\n")
    set(WINUI_XBF_FINGERPRINT_ITEMS "  <ItemGroup>\n")
    foreach(_reference_path IN LISTS _reference_paths)
        _winui_xbf_xml_escape(_reference_path_xml "${_reference_path}")
        string(APPEND WINUI_XBF_REFERENCE_PATH_ITEMS
            "    <WinUIXbfReferencePath Include=\"${_reference_path_xml}\" />\n"
        )
        string(APPEND WINUI_XBF_FINGERPRINT_ITEMS
            "    <WinUIXbfFingerprintIgnorePath Include=\"${_reference_path_xml}\" />\n"
        )
    endforeach()
    string(APPEND WINUI_XBF_REFERENCE_PATH_ITEMS "  </ItemGroup>")
    string(APPEND WINUI_XBF_FINGERPRINT_ITEMS "  </ItemGroup>")

    _winui_xbf_xml_escape(_local_assembly_xml "${arg_LOCAL_ASSEMBLY}")
    string(CONCAT WINUI_XBF_LOCAL_ASSEMBLY_ITEM
        "  <ItemGroup>\n"
        "    <WinUIXbfLocalAssembly Include=\"${_local_assembly_xml}\" />\n"
        "  </ItemGroup>"
    )

    set(_input_seed "${CMAKE_CURRENT_BINARY_DIR}/${target}.props.in")
    set(_input_file "${CMAKE_CURRENT_BINARY_DIR}/${target}.$<CONFIG>.props")
    configure_file(
        "${WINUI_COMPILE_XAML_INPUTS_TEMPLATE}"
        "${_input_seed}"
        @ONLY
    )
    file(GENERATE OUTPUT "${_input_file}" INPUT "${_input_seed}")

    set(_expected_file
        "${CMAKE_CURRENT_BINARY_DIR}/${target}.expected.txt"
    )
    winui_write_utf8_lines("${_expected_file}" ${arg_EXPECTED_OUTPUTS})

    set(_outputs)
    foreach(_relative_output IN LISTS arg_EXPECTED_OUTPUTS)
        string(REPLACE "\\" "/" _relative_output "${_relative_output}")
        cmake_path(NORMAL_PATH _relative_output)
        if(
            IS_ABSOLUTE "${_relative_output}"
            OR _relative_output MATCHES "(^|/)\\.\\.(/|$)"
        )
            message(FATAL_ERROR
                "XBF output must be relative: ${_relative_output}"
            )
        endif()
        list(APPEND _outputs
            "${arg_OUTPUT_DIRECTORY}/${_relative_output}"
        )
    endforeach()

    set(_working
        "${CMAKE_CURRENT_BINARY_DIR}/${target}/$<CONFIG>"
    )
    set(_manifest "${arg_OUTPUT_DIRECTORY}/manifest.txt")
    add_custom_command(
        OUTPUT ${_outputs} "${_manifest}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_working}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_working}"
        COMMAND
            WinUI::MSBuild
            "${WINUI_COMPILE_XAML_PROJECT}"
            /nologo
            /verbosity:quiet
            /nr:false
            /t:Compile
            "/p:WinUIXbfInputs=${_input_file}"
            "/p:WinUIXbfTaskAssembly=${arg_TASK_ASSEMBLY}"
            "/p:WinUIXbfGenXbfRoot=${arg_GENXBF_ROOT}"
            "/p:WinUIXbfOutputPath=${_working}"
            "/p:WinUIXbfSavedStateFile=${_working}/XamlSaveStateFile.xml"
            "/p:WinUIXbfBuildConfiguration=$<CONFIG>"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_working}"
            "-DDESTINATION=${arg_OUTPUT_DIRECTORY}"
            "-DMANIFEST=${_manifest}"
            "-DEXPECTED=${_expected_file}"
            "-DFILES=${_expected_file}"
            -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        DEPENDS
            ${arg_TARGET_DEPENDS}
            "${WINUI_COMPILE_XAML_PROJECT}"
            "${WINUI_COMPILE_XAML_INPUTS_TEMPLATE}"
            "${_input_file}"
            "${_expected_file}"
            "${arg_TASK_ASSEMBLY}"
            "${arg_XAML_COMPILER_EXE}"
            "${arg_GENXBF_DLL}"
            "${arg_LOCAL_ASSEMBLY}"
            ${_inputs}
            ${_all_references}
            ${arg_DEPENDS}
        VERBATIM
    )
    add_custom_target("${target}" DEPENDS ${_outputs} "${_manifest}")
    add_custom_target("${target}-inputs" DEPENDS "${_expected_file}")
    add_dependencies("${target}" "${target}-inputs")
    if(arg_TARGET_DEPENDS)
        add_dependencies("${target}" ${arg_TARGET_DEPENDS})
    endif()

    if(arg_OUTPUT_VARIABLE)
        set("${arg_OUTPUT_VARIABLE}" "${_outputs}" PARENT_SCOPE)
    endif()
endfunction()
