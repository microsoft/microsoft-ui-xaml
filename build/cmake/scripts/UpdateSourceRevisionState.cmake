# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

foreach(_name IN ITEMS GIT_EXECUTABLE REPOSITORY_ROOT STATE)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR
            "UpdateSourceRevisionState.cmake requires ${_name}."
        )
    endif()
endforeach()

execute_process(
    COMMAND
        "${GIT_EXECUTABLE}"
        -C "${REPOSITORY_ROOT}"
        rev-parse HEAD
    RESULT_VARIABLE _result
    OUTPUT_VARIABLE _revision
    ERROR_VARIABLE _error
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ENCODING UTF-8
)
if(NOT _result EQUAL 0)
    string(STRIP "${_error}" _error)
    message(FATAL_ERROR "git rev-parse HEAD failed:\n${_error}")
endif()

set(_content "${_revision}\n")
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
