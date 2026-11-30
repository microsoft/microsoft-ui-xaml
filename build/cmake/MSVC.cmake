# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

foreach(_winui_variable IN ITEMS
    VCToolsInstallDir
    VSCMD_ARG_HOST_ARCH
    VSCMD_ARG_TGT_ARCH
)
    if(NOT DEFINED ENV{${_winui_variable}} OR "$ENV{${_winui_variable}}" STREQUAL "")
        message(FATAL_ERROR
            "${_winui_variable} is missing. Run init.cmd/init.ps1 before configuring CMake."
        )
    endif()
endforeach()

string(TOLOWER "$ENV{VSCMD_ARG_TGT_ARCH}" _winui_target_architecture)
if(_winui_target_architecture STREQUAL "x64")
    set(_winui_system_processor AMD64)
    set(_winui_generator_platform x64)
elseif(_winui_target_architecture STREQUAL "arm64")
    set(_winui_system_processor ARM64)
    set(_winui_generator_platform ARM64)
else()
    message(FATAL_ERROR
        "The initialized target architecture must be x64 or arm64."
    )
endif()

cmake_path(SET _winui_vc_tools NORMALIZE "$ENV{VCToolsInstallDir}")
set(_winui_tool_directory
    "${_winui_vc_tools}/bin/Host$ENV{VSCMD_ARG_HOST_ARCH}/${_winui_target_architecture}"
)
cmake_path(NORMAL_PATH _winui_tool_directory)

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR "${_winui_system_processor}")

if(CMAKE_GENERATOR MATCHES "^Visual Studio ")
    if(NOT DEFINED ENV{VSINSTALLDIR} OR "$ENV{VSINSTALLDIR}" STREQUAL "")
        message(FATAL_ERROR
            "VSINSTALLDIR is missing. Run init.cmd/init.ps1 before configuring CMake."
        )
    endif()

    cmake_path(SET _winui_generator_instance NORMALIZE "$ENV{VSINSTALLDIR}")
    set(CMAKE_GENERATOR_INSTANCE "${_winui_generator_instance}" CACHE PATH
        "Visual Studio instance selected by the initialized environment."
    )
    set(CMAKE_GENERATOR_PLATFORM "${_winui_generator_platform}" CACHE STRING
        "Target platform selected by the initialized environment."
    )
else()
    set(CMAKE_C_COMPILER "${_winui_tool_directory}/cl.exe" CACHE FILEPATH
        "C compiler selected by the initialized environment."
    )
    set(CMAKE_CXX_COMPILER "${_winui_tool_directory}/cl.exe" CACHE FILEPATH
        "C++ compiler selected by the initialized environment."
    )
    set(CMAKE_LINKER "${_winui_tool_directory}/link.exe" CACHE FILEPATH
        "Linker selected by the initialized environment."
    )
    set(CMAKE_AR "${_winui_tool_directory}/lib.exe" CACHE FILEPATH
        "Librarian selected by the initialized environment."
    )
endif()
