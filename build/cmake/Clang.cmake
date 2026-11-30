# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

foreach(_winui_variable IN ITEMS
    VSINSTALLDIR
    VSCMD_ARG_HOST_ARCH
    VSCMD_ARG_TGT_ARCH
)
    if(NOT DEFINED ENV{${_winui_variable}} OR "$ENV{${_winui_variable}}" STREQUAL "")
        message(FATAL_ERROR
            "${_winui_variable} is missing. Run init.cmd/init.ps1 before configuring CMake."
        )
    endif()
endforeach()

string(TOLOWER "$ENV{VSCMD_ARG_HOST_ARCH}" _winui_host_architecture)
string(TOLOWER "$ENV{VSCMD_ARG_TGT_ARCH}" _winui_target_architecture)

if(_winui_target_architecture STREQUAL "x64")
    set(_winui_system_processor AMD64)
    set(_winui_compiler_target amd64-pc-windows-msvc)
elseif(_winui_target_architecture STREQUAL "arm64")
    set(_winui_system_processor ARM64)
    set(_winui_compiler_target arm64-pc-windows-msvc)
else()
    message(FATAL_ERROR
        "The initialized target architecture must be x64 or arm64."
    )
endif()

cmake_path(SET _winui_vs_installation NORMALIZE "$ENV{VSINSTALLDIR}")
set(_winui_llvm_root "${_winui_vs_installation}/VC/Tools/Llvm")
if(_winui_host_architecture STREQUAL "arm64")
    string(APPEND _winui_llvm_root "/ARM64")
elseif(_winui_host_architecture STREQUAL "x64")
    string(APPEND _winui_llvm_root "/x64")
else()
    message(FATAL_ERROR
        "The initialized host architecture must be x64 or arm64."
    )
endif()
set(_winui_llvm_bin "${_winui_llvm_root}/bin")

find_program(_winui_clang
    NAMES clang-cl.exe
    PATHS "${_winui_llvm_bin}"
    NO_DEFAULT_PATH
    NO_CACHE
    REQUIRED
)
find_program(_winui_librarian
    NAMES llvm-lib.exe
    PATHS "${_winui_llvm_bin}"
    NO_DEFAULT_PATH
    NO_CACHE
    REQUIRED
)
find_program(_winui_linker
    NAMES lld-link.exe
    PATHS "${_winui_llvm_bin}"
    NO_DEFAULT_PATH
    NO_CACHE
    REQUIRED
)
find_program(_winui_resource_compiler
    NAMES llvm-rc.exe
    PATHS "${_winui_llvm_bin}"
    NO_DEFAULT_PATH
    NO_CACHE
    REQUIRED
)

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR "${_winui_system_processor}")
set(CMAKE_C_COMPILER "${_winui_clang}" CACHE FILEPATH
    "C compiler selected from the initialized Visual Studio instance."
)
set(CMAKE_CXX_COMPILER "${_winui_clang}" CACHE FILEPATH
    "C++ compiler selected from the initialized Visual Studio instance."
)
set(CMAKE_C_COMPILER_TARGET "${_winui_compiler_target}" CACHE STRING
    "C target selected by the initialized environment."
)
set(CMAKE_CXX_COMPILER_TARGET "${_winui_compiler_target}" CACHE STRING
    "C++ target selected by the initialized environment."
)
set(CMAKE_LINKER "${_winui_linker}" CACHE FILEPATH
    "Linker selected from the initialized Visual Studio instance."
)
set(CMAKE_AR "${_winui_librarian}" CACHE FILEPATH
    "Librarian selected from the initialized Visual Studio instance."
)
set(CMAKE_RC_COMPILER "${_winui_resource_compiler}" CACHE FILEPATH
    "Resource compiler selected from the initialized Visual Studio instance."
)
