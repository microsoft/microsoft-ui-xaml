# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

foreach(_name IN ITEMS SOURCE DESTINATION)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR "CopyFile.cmake requires ${_name}.")
    endif()
endforeach()

if(NOT EXISTS "${SOURCE}")
    message(FATAL_ERROR "Copy source does not exist: ${SOURCE}")
endif()

get_filename_component(_directory "${DESTINATION}" DIRECTORY)
file(MAKE_DIRECTORY "${_directory}")
file(COPY_FILE "${SOURCE}" "${DESTINATION}" ONLY_IF_DIFFERENT)
