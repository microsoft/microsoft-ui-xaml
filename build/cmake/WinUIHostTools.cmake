# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

function(winui_get_host_tool_environment output)
    set(_host "${WINUI_BuildHostArchitecture}")
    set(_build_arch "${_host}")
    if(_host STREQUAL "x64")
        set(_build_arch amd64)
    elseif(_host STREQUAL "arm64")
        set(_build_arch ARM64)
    else()
        message(FATAL_ERROR "Unsupported build host architecture: ${_host}")
    endif()

    set(_bin "${WINUI_VC_TOOLS_ROOT}/bin/Host${_host}/${_host}")
    set(_libraries
        "${WINUI_HostWindowsSdkLibraryRoot}/ucrt/${_host}"
        "${WINUI_HostWindowsSdkLibraryRoot}/um/${_host}"
        "${WINUI_VC_TOOLS_ROOT}/ATLMFC/lib/${_host}"
        "${WINUI_VC_TOOLS_ROOT}/lib/${_host}"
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
        "Platform=${_host}"
        "VSCMD_ARG_HOST_ARCH=${_host}"
        "VSCMD_ARG_TGT_ARCH=${_host}"
        "_WindowsSdkArch=${_host}"
        "_WindowsSdkArchRoot=${WINUI_HostWindowsSdkLibraryRoot}"
        "LIB=${_libraries}"
        "LIBPATH=${_libraries}"
        "CMAKE_TOOLCHAIN_FILE=${_toolchain}"
        PARENT_SCOPE
    )
endfunction()
