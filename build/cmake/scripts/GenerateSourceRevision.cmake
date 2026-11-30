# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

foreach(_name IN ITEMS GIT_EXECUTABLE REPOSITORY_ROOT HEADER SOURCE_LINK)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR "GenerateSourceRevision.cmake requires ${_name}.")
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

set(_machine "$ENV{COMPUTERNAME}($ENV{USERNAME})")
set(_header
    "#define WINUI_SOURCE_REVISION_ID ${_revision}\n"
    "#define WINUI_BUILD_MACHINE ${_machine}\n"
)
string(CONCAT _header ${_header})

file(TO_NATIVE_PATH "${REPOSITORY_ROOT}" _native_root)
string(REPLACE "\\" "\\\\" _json_root "${_native_root}")
set(
    _source_link
    "{\"documents\":{\"${_json_root}\\\\*\":"
    "\"https://raw.githubusercontent.com/microsoft/microsoft-ui-xaml/"
    "${_revision}/*\"}}\n"
)
string(CONCAT _source_link ${_source_link})

write_if_different("${HEADER}" "${_header}")
write_if_different("${SOURCE_LINK}" "${_source_link}")
