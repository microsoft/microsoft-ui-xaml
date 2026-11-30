# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

function(_winui_require_import path)
    if(NOT IS_ABSOLUTE "${path}" OR NOT EXISTS "${path}")
        message(FATAL_ERROR "Required imported artifact is missing: ${path}")
    endif()
endfunction()

function(winui_add_imported_shared_library target import_library runtime)
    if(NOT ARGC EQUAL 3 OR TARGET "${target}")
        message(FATAL_ERROR
            "winui_add_imported_shared_library requires a new target, "
            "an import library, and a runtime."
        )
    endif()

    _winui_require_import("${import_library}")
    _winui_require_import("${runtime}")
    add_library("${target}" SHARED IMPORTED GLOBAL)
    set_target_properties("${target}" PROPERTIES
        IMPORTED_CONFIGURATIONS "Debug;Release"
        IMPORTED_IMPLIB_DEBUG "${import_library}"
        IMPORTED_IMPLIB_RELEASE "${import_library}"
        IMPORTED_LOCATION_DEBUG "${runtime}"
        IMPORTED_LOCATION_RELEASE "${runtime}"
    )
endfunction()

function(winui_add_imported_static_library target library)
    if(NOT ARGC EQUAL 2 OR TARGET "${target}")
        message(FATAL_ERROR
            "winui_add_imported_static_library requires a new target "
            "and a static library."
        )
    endif()

    _winui_require_import("${library}")
    add_library("${target}" STATIC IMPORTED GLOBAL)
    set_target_properties("${target}" PROPERTIES
        IMPORTED_CONFIGURATIONS "Debug;Release"
        IMPORTED_LOCATION_DEBUG "${library}"
        IMPORTED_LOCATION_RELEASE "${library}"
    )
endfunction()

function(winui_add_imported_library target library)
    if(NOT ARGC EQUAL 2 OR TARGET "${target}")
        message(FATAL_ERROR
            "winui_add_imported_library requires a new target and a library."
        )
    endif()

    _winui_require_import("${library}")
    add_library("${target}" UNKNOWN IMPORTED GLOBAL)
    set_target_properties("${target}" PROPERTIES
        IMPORTED_CONFIGURATIONS "Debug;Release"
        IMPORTED_LOCATION_DEBUG "${library}"
        IMPORTED_LOCATION_RELEASE "${library}"
    )
endfunction()

function(winui_add_imported_object_library target object)
    if(NOT ARGC EQUAL 2 OR TARGET "${target}")
        message(FATAL_ERROR
            "winui_add_imported_object_library requires a new target "
            "and an object file."
        )
    endif()

    _winui_require_import("${object}")
    add_library("${target}" OBJECT IMPORTED GLOBAL)
    set_target_properties("${target}" PROPERTIES
        IMPORTED_CONFIGURATIONS "Debug;Release"
        IMPORTED_OBJECTS_DEBUG "${object}"
        IMPORTED_OBJECTS_RELEASE "${object}"
    )
endfunction()

function(winui_add_imported_executable target executable)
    if(NOT ARGC EQUAL 2 OR TARGET "${target}")
        message(FATAL_ERROR
            "winui_add_imported_executable requires a new target "
            "and an executable."
        )
    endif()

    _winui_require_import("${executable}")
    add_executable("${target}" IMPORTED GLOBAL)
    set_target_properties("${target}" PROPERTIES
        IMPORTED_CONFIGURATIONS "Debug;Release"
        IMPORTED_LOCATION "${executable}"
        IMPORTED_LOCATION_DEBUG "${executable}"
        IMPORTED_LOCATION_RELEASE "${executable}"
    )
endfunction()

function(winui_link_clang_legacy_stdio_definitions target)
    if(NOT ARGC EQUAL 1 OR NOT TARGET "${target}")
        message(FATAL_ERROR
            "winui_link_clang_legacy_stdio_definitions requires one target."
        )
    endif()

    set(
        _library
        "${WINUI_VC_TOOLS_ROOT}/lib/spectre/${WINUI_NATIVE_ARCH}/legacy_stdio_definitions.lib"
    )
    _winui_require_import("${_library}")
    target_link_libraries("${target}" PRIVATE
        "$<$<LINK_LANG_AND_ID:CXX,Clang>:${_library}>"
    )
endfunction()

function(winui_initialize_imported_dependencies)
    foreach(_name IN ITEMS
        ExternalRuntimePrefix
        FrameworkUdkRoot
        IxpRoot
        WebView2Root
        WinUIDetailsRoot
    )
        if(NOT DEFINED "WINUI_${_name}" OR "${WINUI_${_name}}" STREQUAL "")
            message(FATAL_ERROR
                "Configuration resolution did not define ${_name}."
            )
        endif()
    endforeach()
    if(NOT WINUI_VC_TOOLS_ROOT)
        message(FATAL_ERROR
            "winui_initialize_generation() must run before "
            "winui_initialize_imported_dependencies()."
        )
    endif()

    set(_framework_udk
        "${WINUI_FrameworkUdkRoot}"
    )
    set(_ixp
        "${WINUI_IxpRoot}"
    )
    set(_webview2
        "${WINUI_WebView2Root}/build/native/${WINUI_NATIVE_ARCH}"
    )
    set(_winui_details
        "${WINUI_WinUIDetailsRoot}/runtimes/win10-${WINUI_NATIVE_ARCH}/native"
    )
    set(_spectre
        "${WINUI_VC_TOOLS_ROOT}/lib/spectre/${WINUI_NATIVE_ARCH}"
    )

    winui_add_imported_shared_library(
        WinUI::FrameworkUdk
        "${_framework_udk}/lib/native/win10-${WINUI_NATIVE_ARCH}/Microsoft.Internal.FrameworkUdk.lib"
        "${_framework_udk}/runtimes/win10-${WINUI_NATIVE_ARCH}/native/Microsoft.Internal.FrameworkUdk.dll"
    )
    winui_add_imported_shared_library(
        WinUI::XamlInternal
        "${_winui_details}/Microsoft.UI.Xaml.Internal.lib"
        "${_winui_details}/Microsoft.UI.Xaml.Internal.dll"
    )
    winui_add_imported_library(
        WinUI::XamlInternal2
        "${_winui_details}/Microsoft.UI.Xaml.Internal2.lib"
    )
    winui_add_imported_shared_library(
        WinUI::IxpDispatching
        "${_ixp}/lib/native/${WINUI_NATIVE_ARCH}/Microsoft.UI.Dispatching.lib"
        "${_ixp}/${WINUI_ExternalRuntimePrefix}-${WINUI_NATIVE_ARCH}/native/Microsoft.UI.dll"
    )
    winui_add_imported_shared_library(
        WinUI::WebView2Loader
        "${_webview2}/WebView2Loader.dll.lib"
        "${_webview2}/WebView2Loader.dll"
    )

    winui_add_imported_static_library(
        WinUI::SpectreAtl
        "${WINUI_VC_TOOLS_ROOT}/atlmfc/lib/spectre/${WINUI_NATIVE_ARCH}/atls.lib"
    )
    winui_add_imported_static_library(
        WinUI::SpectreLibCmt
        "${_spectre}/libcmt.lib"
    )
    winui_add_imported_static_library(
        WinUI::SpectreLibCpmt
        "${_spectre}/libcpmt.lib"
    )
    winui_add_imported_static_library(
        WinUI::SpectreLibVcruntime
        "${_spectre}/libvcruntime.lib"
    )
    winui_add_imported_object_library(
        WinUI::LegacyStdioFloatRounding
        "${WINUI_VC_TOOLS_ROOT}/lib/${WINUI_NATIVE_ARCH}/legacy_stdio_float_rounding.obj"
    )
    winui_add_imported_object_library(
        WinUI::SpectreLegacyStdioFloatRounding
        "${_spectre}/legacy_stdio_float_rounding.obj"
    )
endfunction()

function(winui_initialize_imported_generation_tools)
    winui_add_imported_executable(
        WinUI::Git
        "${WINUI_GIT_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::MSBuild
        "${WINUI_MSBUILD_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::MakePri
        "${WINUI_MAKEPRI_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::Mc
        "${WINUI_MC_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::MdMerge
        "${WINUI_MDMERGE_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::Midl
        "${WINUI_MIDL_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::Rc
        "${WINUI_RC_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::TraceWpp
        "${WINUI_TRACEWPP_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::WinMdIdl
        "${WINUI_WINMDIDL_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::Abi
        "${WINUI_ABI_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::CppWinRT
        "${WINUI_CPPWINRT_EXECUTABLE}"
    )
endfunction()

function(winui_initialize_imported_managed_tools)
    winui_add_imported_executable(
        WinUI::Csc
        "${WINUI_CSC_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::ResGen
        "${WINUI_RESGEN_EXECUTABLE}"
    )
    winui_add_imported_executable(
        WinUI::PowerShell
        "${WINUI_WINDOWS_POWERSHELL_EXECUTABLE}"
    )
endfunction()
