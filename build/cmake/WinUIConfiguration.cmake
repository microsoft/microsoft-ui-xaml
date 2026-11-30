# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

function(winui_resolve_configuration output_prefix)
    if(NOT ARGC EQUAL 1 OR NOT output_prefix MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
        message(FATAL_ERROR "winui_resolve_configuration requires one variable-prefix argument.")
    endif()

    find_program(
        _winui_powershell
        NAMES pwsh.exe powershell.exe
        REQUIRED
        NO_CACHE
    )

    set(_resolver_script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/scripts/Resolve-Configuration.ps1")
    set(_shared_resolver "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/scripts/Resolve-WinUIBuildConfiguration.ps1")
    set(_resolver_arguments)
    if(DEFINED WINUI_RESTORE_FLAVOR)
        list(APPEND _resolver_arguments -RestoreFlavor "${WINUI_RESTORE_FLAVOR}")
    endif()
    execute_process(
        COMMAND
            "${_winui_powershell}"
            -NoLogo
            -NoProfile
            -ExecutionPolicy Bypass
            -File "${_resolver_script}"
            ${_resolver_arguments}
        RESULT_VARIABLE _result
        OUTPUT_VARIABLE _json
        ERROR_VARIABLE _error
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ENCODING UTF-8
    )
    if(NOT _result EQUAL 0)
        string(STRIP "${_error}" _error)
        message(FATAL_ERROR "WinUI configuration resolution failed:\n${_error}")
    endif()

    string(JSON _schema_version GET "${_json}" schemaVersion)
    if(NOT _schema_version EQUAL 2)
        message(FATAL_ERROR "Unsupported WinUI configuration schema: ${_schema_version}")
    endif()

    foreach(_property IN ITEMS
        repositoryRoot
        buildArtifactsDir
    )
        string(JSON _value GET "${_json}" "${_property}")
        cmake_path(
            CONVERT "${_value}"
            TO_CMAKE_PATH_LIST _value
            NORMALIZE
        )
        set("${output_prefix}_${_property}" "${_value}" PARENT_SCOPE)
    endforeach()

    foreach(_property IN ITEMS
        flavor
        pgoBuildMode
    )
        string(JSON _value GET "${_json}" "${_property}")
        set("${output_prefix}_${_property}" "${_value}" PARENT_SCOPE)
    endforeach()

    set(_path_value_names)
    string(JSON _path_value_count LENGTH "${_json}" pathValueNames)
    if(_path_value_count GREATER 0)
        math(EXPR _last_path_value "${_path_value_count} - 1")
        foreach(_index RANGE 0 "${_last_path_value}")
            string(
                JSON _path_value_name
                GET "${_json}" pathValueNames "${_index}"
            )
            list(APPEND _path_value_names "${_path_value_name}")
        endforeach()
    endif()

    set(_value_names)
    string(JSON _value_count LENGTH "${_json}" values)
    if(_value_count GREATER 0)
        math(EXPR _last_value "${_value_count} - 1")
        foreach(_index RANGE 0 "${_last_value}")
            string(JSON _name MEMBER "${_json}" values "${_index}")
            string(JSON _value GET "${_json}" values "${_name}")
            if(_name IN_LIST _path_value_names)
                cmake_path(
                    CONVERT "${_value}"
                    TO_CMAKE_PATH_LIST _value
                    NORMALIZE
                )
            endif()
            list(APPEND _value_names "${_name}")
            set("${output_prefix}_${_name}" "${_value}" PARENT_SCOPE)
        endforeach()
    endif()

    set(_inputs)
    string(JSON _input_count LENGTH "${_json}" inputs)
    if(_input_count GREATER 0)
        math(EXPR _last_input "${_input_count} - 1")
        foreach(_index RANGE 0 "${_last_input}")
            string(JSON _input GET "${_json}" inputs "${_index}")
            cmake_path(
                CONVERT "${_input}"
                TO_CMAKE_PATH_LIST _input
                NORMALIZE
            )
            list(APPEND _inputs "${_input}")
        endforeach()
    endif()

    set_property(
        DIRECTORY
        APPEND
        PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${_resolver_script}"
        "${_shared_resolver}"
        ${_inputs}
    )
    set("${output_prefix}_ValueNames" "${_value_names}" PARENT_SCOPE)
    set("${output_prefix}_Inputs" "${_inputs}" PARENT_SCOPE)
endfunction()
