# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

foreach(_name IN ITEMS SOURCE DESTINATION MANIFEST EXPECTED)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR "PublishGeneratedFiles.cmake requires ${_name}.")
    endif()
endforeach()

function(normalize_relative output path)
    string(REPLACE "\\" "/" _path "${path}")
    cmake_path(NORMAL_PATH _path)
    if(IS_ABSOLUTE "${_path}" OR _path MATCHES "(^|/)\\.\\.(/|$)")
        message(FATAL_ERROR "Generated path is not relative: ${path}")
    endif()
    set("${output}" "${_path}" PARENT_SCOPE)
endfunction()

function(read_relative_file output path)
    set(_values)
    if(EXISTS "${path}")
        file(STRINGS "${path}" _lines ENCODING UTF-8)
        foreach(_line IN LISTS _lines)
            if(NOT _line STREQUAL "")
                normalize_relative(_relative "${_line}")
                list(APPEND _values "${_relative}")
            endif()
        endforeach()
    endif()
    set("${output}" "${_values}" PARENT_SCOPE)
endfunction()

function(write_if_different path content)
    set(_write TRUE)
    if(EXISTS "${path}")
        file(READ "${path}" _current)
        if(_current STREQUAL content)
            set(_write FALSE)
        endif()
    endif()
    if(_write)
        get_filename_component(_directory "${path}" DIRECTORY)
        file(MAKE_DIRECTORY "${_directory}")
        file(WRITE "${path}" "${content}")
    endif()
endfunction()

if(DEFINED FILES AND NOT FILES STREQUAL "")
    read_relative_file(_files "${FILES}")
else()
    # Tool output sets are data discovered at build time, not CMake graph inputs.
    # Inventorying them preserves stale-output cleanup and missing-file recovery.
    file(GLOB_RECURSE _files
        LIST_DIRECTORIES FALSE
        RELATIVE "${SOURCE}"
        "${SOURCE}/*"
    )
    set(_normalized_files)
    foreach(_file IN LISTS _files)
        normalize_relative(_relative "${_file}")
        list(APPEND _normalized_files "${_relative}")
    endforeach()
    set(_files "${_normalized_files}")
endif()
list(REMOVE_DUPLICATES _files)
list(SORT _files)

read_relative_file(_expected "${EXPECTED}")
foreach(_file IN LISTS _expected)
    list(FIND _files "${_file}" _index)
    if(_index EQUAL -1 OR NOT EXISTS "${SOURCE}/${_file}")
        message(FATAL_ERROR "Missing generated output: ${SOURCE}/${_file}")
    endif()
endforeach()

read_relative_file(_previous "${MANIFEST}")
foreach(_file IN LISTS _files)
    if(NOT EXISTS "${SOURCE}/${_file}")
        message(FATAL_ERROR "Missing generated file: ${SOURCE}/${_file}")
    endif()
    get_filename_component(
        _destination_directory
        "${DESTINATION}/${_file}"
        DIRECTORY
    )
    file(MAKE_DIRECTORY "${_destination_directory}")
    file(COPY_FILE
        "${SOURCE}/${_file}"
        "${DESTINATION}/${_file}"
        ONLY_IF_DIFFERENT
    )
endforeach()

foreach(_file IN LISTS _previous)
    list(FIND _files "${_file}" _index)
    if(_index EQUAL -1)
        file(REMOVE "${DESTINATION}/${_file}")
    endif()
endforeach()

if(_files)
    string(JOIN "\n" _manifest ${_files})
    string(APPEND _manifest "\n")
else()
    set(_manifest "")
endif()
write_if_different("${MANIFEST}" "${_manifest}")

if(DEFINED STATE AND NOT STATE STREQUAL "")
    write_if_different("${STATE}" "complete\n")
endif()
