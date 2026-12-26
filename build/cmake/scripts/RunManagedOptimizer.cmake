# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

foreach(_name IN ITEMS
    EXECUTABLE
    RESPONSE
    OPTIMIZER_OUTPUT_DIRECTORY
    OPTIMIZED_ASSEMBLY
    OPTIMIZED_PDB
    RAW_ASSEMBLY
    RAW_PDB
    OUTPUT_ASSEMBLY
    OUTPUT_PDB
)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR "RunManagedOptimizer.cmake requires ${_name}.")
    endif()
endforeach()

foreach(_input IN ITEMS
    "${EXECUTABLE}"
    "${RESPONSE}"
    "${RAW_ASSEMBLY}"
    "${RAW_PDB}"
)
    if(NOT EXISTS "${_input}")
        message(FATAL_ERROR "Managed optimizer input does not exist: ${_input}")
    endif()
endforeach()

file(REMOVE_RECURSE "${OPTIMIZER_OUTPUT_DIRECTORY}")
file(MAKE_DIRECTORY "${OPTIMIZER_OUTPUT_DIRECTORY}")
execute_process(
    COMMAND "${EXECUTABLE}" "@${RESPONSE}"
    RESULT_VARIABLE _result
)

if("${_result}" STREQUAL "0")
    set(_assembly "${OPTIMIZED_ASSEMBLY}")
    set(_pdb "${OPTIMIZED_PDB}")
else()
    set(_assembly "${RAW_ASSEMBLY}")
    set(_pdb "${RAW_PDB}")
endif()

foreach(_input IN ITEMS "${_assembly}" "${_pdb}")
    if(NOT EXISTS "${_input}")
        message(FATAL_ERROR "Managed optimizer output does not exist: ${_input}")
    endif()
endforeach()

get_filename_component(_output_directory "${OUTPUT_ASSEMBLY}" DIRECTORY)
file(MAKE_DIRECTORY "${_output_directory}")
file(COPY_FILE "${_assembly}" "${OUTPUT_ASSEMBLY}" ONLY_IF_DIFFERENT)
file(COPY_FILE "${_pdb}" "${OUTPUT_PDB}" ONLY_IF_DIFFERENT)
