# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

set(
    WINUI_STAGE_FILES_SCRIPT
    "${CMAKE_CURRENT_LIST_DIR}/scripts/StageFiles.cmake"
)

function(winui_add_file_stage target)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "DESTINATION"
        "FILES;TARGET_ARTIFACTS;TARGET_DEPENDS"
    )

    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "winui_add_file_stage received unknown arguments: "
            "${arg_UNPARSED_ARGUMENTS}"
        )
    endif()
    if(NOT arg_DESTINATION OR
        (NOT arg_FILES AND NOT arg_TARGET_ARTIFACTS))
        message(FATAL_ERROR
            "winui_add_file_stage requires DESTINATION and staged files."
        )
    endif()

    set(_ownership_manifest
        "${CMAKE_CURRENT_BINARY_DIR}/${target}.$<CONFIG>.files"
    )
    set(_state "${CMAKE_CURRENT_BINARY_DIR}/${target}.$<CONFIG>.state")
    set(_content)
    set(_entries)
    set(_sources)
    set(_target_artifact_targets)
    foreach(_entry IN LISTS arg_FILES)
        if(NOT _entry MATCHES "^(.+)\\|([^|]+)$")
            message(FATAL_ERROR
                "Invalid ${target} stage entry '${_entry}'. "
                "Expected source|relative-destination."
            )
        endif()
        set(_source "${CMAKE_MATCH_1}")
        set(_relative "${CMAKE_MATCH_2}")
        cmake_path(APPEND arg_DESTINATION "${_relative}" OUTPUT_VARIABLE _output)
        string(APPEND _content "${_source}|${_output}\n")
        list(APPEND _entries "${_source}|${_output}")
        list(APPEND _sources "${_source}")
    endforeach()
    foreach(_entry IN LISTS arg_TARGET_ARTIFACTS)
        if(NOT _entry MATCHES "^([^|]+)\\|([^|]+)\\|([^|]+)$")
            message(FATAL_ERROR
                "Invalid ${target} target artifact '${_entry}'. "
                "Expected target|source|relative-destination."
            )
        endif()
        set(_owner "${CMAKE_MATCH_1}")
        set(_source "${CMAKE_MATCH_2}")
        set(_relative "${CMAKE_MATCH_3}")
        if(NOT TARGET "${_owner}")
            message(FATAL_ERROR
                "Unknown ${target} target artifact owner '${_owner}'."
            )
        endif()
        cmake_path(APPEND arg_DESTINATION "${_relative}" OUTPUT_VARIABLE _output)
        string(APPEND _content "${_source}|${_output}\n")
        list(APPEND _entries "${_source}|${_output}")
        list(APPEND _target_artifact_targets "${_owner}")
    endforeach()
    list(REMOVE_DUPLICATES _target_artifact_targets)

    file(GENERATE OUTPUT "${_ownership_manifest}" CONTENT "${_content}")

    # Keep generator-emitted output checks below the Windows command-line limit.
    set(_output_path_budget 16384)
    set(_batch 1)
    set(_batch_cost 0)
    foreach(_entry IN LISTS _entries)
        if(NOT _entry MATCHES "^(.+)\\|([^|]+)$")
            message(FATAL_ERROR "Invalid stage entry: ${_entry}")
        endif()
        set(_output "${CMAKE_MATCH_2}")
        string(LENGTH "${_output}" _output_length)
        math(EXPR _entry_cost "${_output_length} + 3")
        math(EXPR _next_batch_cost "${_batch_cost} + ${_entry_cost}")
        if(_batch_cost GREATER 0
                AND _next_batch_cost GREATER _output_path_budget)
            math(EXPR _batch "${_batch} + 1")
            set(_batch_cost 0)
            set(_next_batch_cost "${_entry_cost}")
        endif()
        set(_batch_entries_var "_batch_${_batch}_entries")
        list(APPEND "${_batch_entries_var}" "${_entry}")
        set(_batch_cost "${_next_batch_cost}")
    endforeach()

    set(_stamps)
    set(_outputs)
    foreach(_index RANGE 1 "${_batch}")
        set(_batch_entries_var "_batch_${_index}_entries")
        set(_batch_entries "${${_batch_entries_var}}")
        string(JOIN "\n" _batch_content ${_batch_entries})
        string(APPEND _batch_content "\n")
        set(_batch_manifest
            "${CMAKE_CURRENT_BINARY_DIR}/${target}.$<CONFIG>.batch-${_index}.files"
        )
        file(GENERATE
            OUTPUT "${_batch_manifest}"
            CONTENT "${_batch_content}"
        )

        if(_index EQUAL 1)
            set(_batch_stamp
                "${CMAKE_CURRENT_BINARY_DIR}/${target}.$<CONFIG>.stamp"
            )
            set(_ownership_arguments
                "-DOWNERSHIP_MANIFEST=${_ownership_manifest}"
                "-DOWNERSHIP_STATE=${_state}"
            )
            set(_byproducts BYPRODUCTS "${_state}")
        else()
            set(_batch_stamp
                "${CMAKE_CURRENT_BINARY_DIR}/${target}.$<CONFIG>.batch-${_index}.stamp"
            )
            set(_ownership_arguments)
            set(_byproducts)
        endif()

        set(_batch_outputs)
        foreach(_entry IN LISTS _batch_entries)
            if(NOT _entry MATCHES "^(.+)\\|([^|]+)$")
                message(FATAL_ERROR "Invalid stage entry: ${_entry}")
            endif()
            list(APPEND _batch_outputs "${CMAKE_MATCH_2}")
        endforeach()

        # Cross-directory generated inputs need both file dependencies for
        # rebuilds and owner targets for ordering on every generator.
        add_custom_command(
            OUTPUT "${_batch_stamp}" ${_batch_outputs}
            ${_byproducts}
            COMMAND
                "${CMAKE_COMMAND}"
                "-DMANIFEST=${_batch_manifest}"
                "-DSTAMP=${_batch_stamp}"
                ${_ownership_arguments}
                -P "${WINUI_STAGE_FILES_SCRIPT}"
            DEPENDS
                ${_sources}
                ${_target_artifact_targets}
                ${arg_TARGET_DEPENDS}
                "${_batch_manifest}"
                "${_ownership_manifest}"
                "${WINUI_STAGE_FILES_SCRIPT}"
            VERBATIM
        )
        list(APPEND _stamps "${_batch_stamp}")
        list(APPEND _outputs ${_batch_outputs})
    endforeach()

    add_custom_target("${target}" DEPENDS ${_stamps} ${_outputs})
    if(_target_artifact_targets)
        add_dependencies("${target}" ${_target_artifact_targets})
    endif()
    set_property(TARGET "${target}" PROPERTY
        WINUI_STAGE_OUTPUTS "${_outputs}"
    )
    if(arg_TARGET_DEPENDS)
        add_dependencies("${target}" ${arg_TARGET_DEPENDS})
    endif()
endfunction()

function(winui_collect_stage_files output source_directory)
    cmake_parse_arguments(
        PARSE_ARGV 2
        arg
        "RECURSE;REQUIRED"
        "DESTINATION"
        "PATTERNS"
    )

    if(arg_UNPARSED_ARGUMENTS OR NOT arg_PATTERNS)
        message(FATAL_ERROR
            "winui_collect_stage_files requires PATTERNS."
        )
    endif()

    file(TO_CMAKE_PATH "${source_directory}" source_directory)

    set(_files)
    foreach(_pattern IN LISTS arg_PATTERNS)
        if(arg_RECURSE)
            file(GLOB_RECURSE _matches
                CONFIGURE_DEPENDS
                LIST_DIRECTORIES false
                RELATIVE "${source_directory}"
                "${source_directory}/${_pattern}"
            )
        else()
            file(GLOB _matches
                CONFIGURE_DEPENDS
                LIST_DIRECTORIES false
                RELATIVE "${source_directory}"
                "${source_directory}/${_pattern}"
            )
        endif()
        list(APPEND _files ${_matches})
    endforeach()
    list(REMOVE_DUPLICATES _files)
    list(SORT _files)
    if(arg_REQUIRED AND NOT _files)
        message(FATAL_ERROR
            "No stage files matched in ${source_directory}: ${arg_PATTERNS}"
        )
    endif()

    set(_entries)
    foreach(_relative IN LISTS _files)
        set(_destination "${_relative}")
        if(arg_DESTINATION)
            cmake_path(
                APPEND arg_DESTINATION "${_relative}"
                OUTPUT_VARIABLE _destination
            )
        endif()
        list(APPEND _entries
            "${source_directory}/${_relative}|${_destination}"
        )
    endforeach()
    set("${output}" "${_entries}" PARENT_SCOPE)
endfunction()
