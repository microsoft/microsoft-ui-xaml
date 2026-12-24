# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

function(winui_get_host_tool_environment output)
    set(_host "${WINUI_BuildHostArchitecture}")
    set(_target "${_host}")
    if(ARGC GREATER 1)
        set(_target "${ARGV1}")
    endif()
    if(ARGC GREATER 2)
        message(FATAL_ERROR "winui_get_host_tool_environment accepts at most two arguments.")
    endif()

    if(_target STREQUAL "x64")
        set(_build_arch amd64)
        set(_sdk_lib_root "${WINUI_X64WindowsSdkLibraryRoot}")
    elseif(_target STREQUAL "arm64")
        set(_build_arch ARM64)
        set(_sdk_lib_root "${WINUI_HostWindowsSdkLibraryRoot}")
    else()
        message(FATAL_ERROR "Unsupported GenXbf target architecture: ${_target}")
    endif()

    set(_vscmd_host "${_host}")
    set(_bin "${WINUI_VC_TOOLS_ROOT}/bin/Host${_vscmd_host}/${_target}")
    if(NOT EXISTS "${_bin}/cl.exe" AND _host STREQUAL "arm64" AND EXISTS "${WINUI_VC_TOOLS_ROOT}/bin/Hostx64/${_target}/cl.exe")
        set(_vscmd_host x64)
        set(_bin "${WINUI_VC_TOOLS_ROOT}/bin/Hostx64/${_target}")
    endif()

    set(_libraries
        "${_sdk_lib_root}/ucrt/${_target}"
        "${_sdk_lib_root}/um/${_target}"
        "${WINUI_VC_TOOLS_ROOT}/ATLMFC/lib/${_target}"
        "${WINUI_VC_TOOLS_ROOT}/lib/${_target}"
    )
    foreach(_path IN ITEMS
        "${_bin}/cl.exe"
        "${_bin}/link.exe"
        "${_bin}/lib.exe"
        ${_libraries}
    )
        if(NOT EXISTS "${_path}")
            message(FATAL_ERROR "Required host build input is missing: ${_path}")
        endif()
    endforeach()

    set(_toolchain "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/MSVC.cmake")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(_toolchain "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Clang.cmake")
    endif()

    cmake_path(CONVERT "${_libraries}" TO_NATIVE_PATH_LIST _libraries NORMALIZE)
    cmake_path(NATIVE_PATH _bin NORMALIZE _bin)
    # ExternalProject's LIST_SEPARATOR preserves Windows path lists as arguments.
    string(REPLACE ";" "|" _libraries "${_libraries}")

    set("${output}"
        --modify "PATH=path_list_prepend:${_bin}"
        "_BuildArch=${_build_arch}"
        "Platform=${_target}"
        "VSCMD_ARG_HOST_ARCH=${_vscmd_host}"
        "VSCMD_ARG_TGT_ARCH=${_target}"
        "_WindowsSdkArch=${_target}"
        "_WindowsSdkArchRoot=${_sdk_lib_root}"
        "LIB=${_libraries}"
        "LIBPATH=${_libraries}"
        "CMAKE_TOOLCHAIN_FILE=${_toolchain}"
        PARENT_SCOPE
    )
endfunction()
