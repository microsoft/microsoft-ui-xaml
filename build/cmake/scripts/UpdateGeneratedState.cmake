# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

foreach(_name IN ITEMS ROOT MANIFEST STATE)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR "UpdateGeneratedState.cmake requires ${_name}.")
    endif()
endforeach()

string(REPLACE "\\" "/" _root "${ROOT}")
cmake_path(ABSOLUTE_PATH _root NORMALIZE)

set(_content "missing-manifest\n")
if(EXISTS "${MANIFEST}")
    file(STRINGS "${MANIFEST}" _files ENCODING UTF-8)
    set(_missing)
    foreach(_file IN LISTS _files)
        if(NOT _file STREQUAL "")
            string(REPLACE "\\" "/" _path "${_file}")
            if(IS_ABSOLUTE "${_path}")
                cmake_path(NORMAL_PATH _path)
                cmake_path(IS_PREFIX _root "${_path}" NORMALIZE _inside_root)
                if(NOT _inside_root)
                    message(FATAL_ERROR
                        "Generated output is outside the root: ${_file}"
                    )
                endif()
                set(_absolute "${_path}")
                cmake_path(
                    RELATIVE_PATH _path
                    BASE_DIRECTORY "${_root}"
                    OUTPUT_VARIABLE _relative
                )
            else()
                cmake_path(NORMAL_PATH _path OUTPUT_VARIABLE _relative)
                if(_relative MATCHES "(^|/)\\.\\.(/|$)")
                    message(FATAL_ERROR
                        "Generated path escapes the root: ${_file}"
                    )
                endif()
                set(_absolute "${_root}/${_relative}")
            endif()
            if(NOT EXISTS "${_absolute}")
                list(APPEND _missing "${_relative}")
            endif()
        endif()
    endforeach()

    if(_missing)
        list(SORT _missing)
        string(JOIN "\n" _content ${_missing})
        string(PREPEND _content "missing\n")
        string(APPEND _content "\n")
    else()
        set(_content "complete\n")
    endif()
endif()

set(_write TRUE)
if(EXISTS "${STATE}")
    file(READ "${STATE}" _current)
    if(_current STREQUAL _content)
        set(_write FALSE)
    endif()
endif()
if(_write)
    get_filename_component(_directory "${STATE}" DIRECTORY)
    file(MAKE_DIRECTORY "${_directory}")
    file(WRITE "${STATE}" "${_content}")
endif()
