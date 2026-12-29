# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

define_property(TARGET PROPERTY WINUI_CXX_EXCEPTION_POLICY
    BRIEF_DOCS "The target's C++ exception policy."
    FULL_DOCS
        "DISABLED, COMPILER_ONLY, or FULL C++ exception handling."
)

function(winui_initialize_native_policy)
    set(WINUI_TestInProductionRoot
        "$<IF:$<CXX_COMPILER_ID:Clang>,${WINUI_TestInProductionStubRoot},${WINUI_TestInProductionRoot}>"
        PARENT_SCOPE
    )
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF PARENT_SCOPE)

    if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        string(
            REGEX REPLACE
            "(^|[ \t])[-/]EHsc([ \t]|$)"
            " "
            _winui_cxx_flags
            "${CMAKE_CXX_FLAGS}"
        )
        string(REGEX REPLACE "[ \t]+" " " _winui_cxx_flags "${_winui_cxx_flags}")
        string(STRIP "${_winui_cxx_flags}" _winui_cxx_flags)
        set(CMAKE_CXX_FLAGS "${_winui_cxx_flags}" PARENT_SCOPE)
    endif()
endfunction()

function(winui_set_cxx_exception_policy target policy)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown native target: ${target}")
    endif()

    string(TOUPPER "${policy}" _winui_policy)
    set(_winui_policies DISABLED COMPILER_ONLY FULL)
    if(NOT _winui_policy IN_LIST _winui_policies)
        message(FATAL_ERROR
            "Unsupported C++ exception policy '${policy}' for ${target}."
        )
    endif()

    set_property(
        TARGET "${target}"
        PROPERTY WINUI_CXX_EXCEPTION_POLICY "${_winui_policy}"
    )
endfunction()

function(_winui_configure_native_target target)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown native target: ${target}")
    endif()

    # Hybrid CRT definitions from eng/crtstl.targets (ClCompile only).
    set(_winui_crt_definitions
        _CRTIMP2_IMPORT=
        _CRTIMP2_PURE_IMPORT=
        _CRTDATA2_IMPORT=
        _UCRT
        _CRT_SECURE_NO_WARNINGS
        _CRT_NON_CONFORMING_SWPRINTFS
        _CRT_NONSTDC_NO_WARNINGS
        _CRT_STDIO_ARBITRARY_WIDE_SPECIFIERS
        _ACRTIMP_ALT=
        _ITERATOR_DEBUG_LEVEL=0
        _STL140_
        _MT=1
    )
    target_compile_features("${target}" PRIVATE cxx_std_17)
    target_compile_definitions("${target}" PRIVATE
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:${_winui_crt_definitions}>"
        "$<$<OR:$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,DISABLED>,$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,COMPILER_ONLY>>:_HAS_EXCEPTIONS=0>"
        "$<$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,FULL>:_HAS_EXCEPTIONS=1>"
    )
    if(WINUI_NATIVE_ARCH STREQUAL "x64")
        target_compile_definitions("${target}" PRIVATE
            WIN64
            _WIN64
            _AMD64_
            AMD64
        )
    elseif(WINUI_NATIVE_ARCH STREQUAL "arm64")
        target_compile_definitions("${target}" PRIVATE
            _ARM64_WINAPI_PARTITION_DESKTOP_SDK_AVAILABLE=1
            _ARM64_
            ARM64
        )
    else()
        message(FATAL_ERROR
            "Unsupported native architecture: ${WINUI_NATIVE_ARCH}"
        )
    endif()
    target_compile_options("${target}" PRIVATE
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/guard:cf>"
        "$<$<COMPILE_LANG_AND_ID:C,MSVC>:/Qspectre>"
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Qspectre>"
        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,DISABLED>>:/EHs-c->"
        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<OR:$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,COMPILER_ONLY>,$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,FULL>>>:/EHsc>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang,IntelLLVM>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>,$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,DISABLED>>:-fno-exceptions>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang,IntelLLVM>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>,$<OR:$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,COMPILER_ONLY>,$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,FULL>>>:-fexceptions>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,Clang>,$<STREQUAL:${WINUI_NATIVE_ARCH},x64>>:/clang:-mcx16>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,Clang>,$<BOOL:${CMAKE_VS_PLATFORM_NAME}>>:/clang:-Wno-unused-parameter>"
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:/clang:-Wno-inconsistent-missing-override>"
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:/clang:-Wno-nonportable-include-path>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,Clang>,$<STREQUAL:${CMAKE_GENERATOR},FASTBuild>>:/clang:-frewrite-includes>"
    )
    target_link_options("${target}" PRIVATE
        "$<$<AND:$<LINK_LANG_AND_ID:CXX,Clang>,$<CONFIG:fre>>:/mllvm:-disable-auto-upgrade-debug-info>"
    )

    set_target_properties("${target}" PROPERTIES
        COMPILE_WARNING_AS_ERROR TRUE
        INTERPROCEDURAL_OPTIMIZATION_FRE TRUE
        MSVC_DEBUG_INFORMATION_FORMAT Embedded
        MSVC_RUNTIME_LIBRARY MultiThreaded
        WINUI_CXX_EXCEPTION_POLICY DISABLED
    )
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        file(GLOB _winui_wil_roots
            LIST_DIRECTORIES TRUE
            "${WINUI_REPOSITORY_ROOT}/packages/Microsoft.Windows.ImplementationLibrary.*"
        )
        list(SORT _winui_wil_roots)
        foreach(_winui_wil_root IN LISTS _winui_wil_roots)
            target_include_directories("${target}" SYSTEM PRIVATE
                "${_winui_wil_root}/include"
            )
        endforeach()
    endif()
endfunction()

function(_winui_configure_core_target target)
    target_compile_definitions("${target}" PRIVATE
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:__cpp_impl_coroutine=201902L>"
        "$<$<CONFIG:chk>:DBG=1>"
        "$<$<CONFIG:chk>:MSC_NOOPT>"
        "$<$<CONFIG:chk>:RESULT_DIAGNOSTICS_LEVEL=4>"
        "$<$<CONFIG:chk>:RESULT_INCLUDE_CALLER_RETURNADDRESS=0>"
        "$<$<CONFIG:chk>:XAMLPROFILER_ENABLED=1>"
        "$<$<CONFIG:fre>:NDEBUG>"
        "$<$<CONFIG:fre>:RESULT_DIAGNOSTICS_LEVEL=0>"
    )
    target_compile_options("${target}" PRIVATE
        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/GR->"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/Gy;/Gw;/sdl;/Brepro;/ZH:SHA_256>"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_ID:MSVC>>:/GF>"
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:/clang:-Xclang>"
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:/clang:-fcoroutines>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,Clang>,$<BOOL:${CMAKE_VS_PLATFORM_NAME}>>:/clang:-Wno-reorder-ctor;/clang:-Wno-missing-braces;/clang:-Wno-overloaded-virtual;/clang:-Wno-unknown-pragmas;/clang:-Wno-unused-function;/clang:-Wno-unused-local-typedef>"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:chk>>:/Od;/Oi>"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>,$<STREQUAL:${WINUI_NATIVE_ARCH},x64>>:/Ox;/Os>"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>,$<STREQUAL:${WINUI_NATIVE_ARCH},arm64>>:/O2;/Os>"
    )
endfunction()

function(winui_configure_native_target target)
    _winui_configure_native_target("${target}")
    _winui_configure_core_target("${target}")
endfunction()

function(winui_set_dxaml_dll_link_metadata target)
    # Match the PE versions from ModuleLink.props and its linker defaults.
    set_property(TARGET "${target}" PROPERTY VERSION 10.0)
    set(_subsystem_version 6.00)
    if(WINUI_NATIVE_ARCH STREQUAL "arm64")
        set(_subsystem_version 6.02)
    endif()
    target_link_options("${target}" PRIVATE
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/OSVERSION:10.0>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SUBSYSTEM:WINDOWS,${_subsystem_version}>"
    )
endfunction()

function(winui_configure_dxaml_code_dll_link_options target)
    target_link_options("${target}" PRIVATE
        "$<$<LINK_LANG_AND_ID:CXX,MSVC>:/GUARD:CF;/guard:export;/guard:exportsuppress;/guard:longjmp;/guard:mixed;/merge:.gfids=.rdata;/Brepro;/NOVCFEATURE;/pdbcompress;/exportpadmin:5>"
        "$<$<LINK_LANG_AND_ID:CXX,Clang>:/guard:cf,longjmp;/merge:.gfids=.rdata;/Brepro>"
    )
endfunction()

function(winui_configure_controls_target target)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown Controls target: ${target}")
    endif()

    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        "DISABLE_CODE_ANALYSIS"
        ""
        ""
    )
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "winui_configure_controls_target received unknown arguments: "
            "${arg_UNPARSED_ARGUMENTS}"
        )
    endif()

    _winui_configure_native_target("${target}")
    winui_set_cxx_exception_policy("${target}" FULL)
    target_compile_features("${target}" PRIVATE cxx_std_20)
    target_compile_definitions("${target}" PRIVATE
        _ALLOW_RUNTIME_LIBRARY_MISMATCH
        "$<$<CONFIG:chk>:DEBUG;DBG>"
        DISABLE_WINRT_DEPRECATION
        _ALLOW_COROUTINE_ABI_MISMATCH
        _UNICODE
        UNICODE
        _WINDLL
        MUX_PRERELEASE
        WINUI_PRERELEASE
        __WRL_NO_DEFAULT_LIB__
        "$<$<CONFIG:fre>:_HAS_STATIC_RTTI=0>"
    )
    target_compile_options("${target}" PRIVATE
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/W4>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/sdl>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/Gy>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/Zc:inline>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/GR->"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/permissive->"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd28112>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4505>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4100>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4189>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4467>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4702>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd6326>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd6285>"
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Wv:18>"
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:lambda>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/bigobj>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/FS>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/FC>"
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/ZH:SHA_256>"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:chk>>:/Od;/Oi;/Oy->"
        "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>>:/O1;/Oi;/Oy-;/GF;/Gw>"
        "$<$<AND:$<COMPILE_LANG_AND_ID:CXX,MSVC>,$<CONFIG:fre>>:/d2FH4>"
    )
    if(arg_DISABLE_CODE_ANALYSIS)
        target_compile_options("${target}" PRIVATE
            "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_ID:MSVC>>:/analyze->"
        )
    else()
        target_compile_options("${target}" PRIVATE
            "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_ID:MSVC>,$<CONFIG:chk>>:/analyze->"
            "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<CXX_COMPILER_ID:MSVC>,$<CONFIG:fre>>:/analyze:external-;/analyze>"
        )
    endif()
    set_target_properties("${target}" PROPERTIES
        CXX_EXTENSIONS FALSE
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED TRUE
        MSVC_DEBUG_INFORMATION_FORMAT ProgramDatabase
        MSVC_RUNTIME_LIBRARY MultiThreaded
    )
endfunction()

function(winui_set_target_output_directory target relative_directory)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown output target: ${target}")
    endif()

    set(_winui_output_directory
        "${CMAKE_BINARY_DIR}/$<CONFIG>/${relative_directory}"
    )
    set_target_properties("${target}" PROPERTIES
        ARCHIVE_OUTPUT_DIRECTORY "${_winui_output_directory}"
        COMPILE_PDB_OUTPUT_DIRECTORY "${_winui_output_directory}"
        LIBRARY_OUTPUT_DIRECTORY "${_winui_output_directory}"
        PDB_OUTPUT_DIRECTORY "${_winui_output_directory}"
        RUNTIME_OUTPUT_DIRECTORY "${_winui_output_directory}"
    )
endfunction()

function(winui_add_component_library target)
    set(_one_value OUTPUT_NAME)
    set(_multi_value INCLUDE_DIRECTORIES SOURCES)
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        ""
        "${_one_value}"
        "${_multi_value}"
    )

    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "winui_add_component_library received unknown arguments: "
            "${arg_UNPARSED_ARGUMENTS}"
        )
    endif()
    if(NOT arg_OUTPUT_NAME)
        message(FATAL_ERROR
            "winui_add_component_library requires OUTPUT_NAME."
        )
    endif()
    if(NOT arg_SOURCES)
        message(FATAL_ERROR
            "winui_add_component_library requires SOURCES."
        )
    endif()
    if(NOT TARGET WinUI::ComponentPchContext OR NOT TARGET ProductionPch)
        message(FATAL_ERROR
            "winui_add_component_library requires the production component PCH."
        )
    endif()

    add_library("${target}" STATIC ${arg_SOURCES})
    add_library("WinUI::${target}" ALIAS "${target}")

    winui_configure_native_target("${target}")
    target_link_libraries("${target}" PRIVATE WinUI::ComponentPchContext)
    target_precompile_headers("${target}" REUSE_FROM ProductionPch)
    target_include_directories("${target}" BEFORE PRIVATE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pch"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        ${arg_INCLUDE_DIRECTORIES}
    )

    set_target_properties("${target}" PROPERTIES
        OUTPUT_NAME "${arg_OUTPUT_NAME}"
    )

    file(
        RELATIVE_PATH
        _output_directory
        "${WINUI_REPOSITORY_ROOT}"
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    winui_set_target_output_directory("${target}" "${_output_directory}")
endfunction()

function(winui_configure_core_bootstrap_target target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "EXCEPTION_POLICY" "")

    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "winui_configure_core_bootstrap_target received unknown arguments: "
            "${arg_UNPARSED_ARGUMENTS}"
        )
    endif()
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown core bootstrap target: ${target}")
    endif()
    if(
        NOT TARGET WinUI::ComponentPchContext
        OR NOT TARGET WinUI::ComponentExceptPchContext
        OR NOT TARGET WinUI::ComponentEhscPchContext
    )
        message(FATAL_ERROR
            "winui_configure_core_bootstrap_target requires "
            "the component compile contexts."
        )
    endif()

    winui_configure_native_target("${target}")
    if(arg_EXCEPTION_POLICY)
        set(_winui_exception_policy "${arg_EXCEPTION_POLICY}")
    else()
        set(_winui_exception_policy DISABLED)
    endif()
    string(TOUPPER
        "${_winui_exception_policy}"
        _winui_exception_policy
    )
    winui_set_cxx_exception_policy(
        "${target}"
        "${_winui_exception_policy}"
    )

    if(_winui_exception_policy STREQUAL "DISABLED")
        target_link_libraries(
            "${target}"
            PRIVATE WinUI::ComponentPchContext
        )
    elseif(_winui_exception_policy STREQUAL "COMPILER_ONLY")
        target_link_libraries(
            "${target}"
            PRIVATE WinUI::ComponentEhscPchContext
        )
    elseif(_winui_exception_policy STREQUAL "FULL")
        target_link_libraries(
            "${target}"
            PRIVATE WinUI::ComponentExceptPchContext
        )
    endif()

    set(_xcp "${WINUI_REPOSITORY_ROOT}/dxaml/xcp")
    target_include_directories("${target}" PRIVATE
        "${_xcp}"
        "${_xcp}/components/collection/inc"
        "${_xcp}/components/controls/lightdismissoverlay/inc"
        "${_xcp}/components/telemetry/inc"
        "${_xcp}/components/objectWriter/inc"
        "${_xcp}/components/vsm/inc"
        "${_xcp}/components/style/inc"
        "${_xcp}/components/relativepanel/inc"
        "${_xcp}/components/qualifiers/inc"
        "${_xcp}/components/input/inc"
        "${_xcp}/components/parser/inc"
        "${_xcp}/components/colors/inc"
        "${_xcp}/components/theming/inc"
        "${_xcp}/components/theminginterop/inc"
        "${_xcp}/components/graphics/inc"
        "${_xcp}/components/offerableheap/inc"
        "${_xcp}/components/threading/inc"
        "${_xcp}/components/XboxUtility/inc"
        "${_xcp}/components/text/inc"
        "${_xcp}/components/ValueBoxer/inc"
        "${_xcp}/components/winuri/inc"
        "${_xcp}/components/terminateProcessOnOOM/inc"
        "${_xcp}/components/inputpane/inc"
        "${_xcp}/pal/win/inc"
        "${_xcp}/plat/win/common"
        "${_xcp}/plat/win/browser"
        "${_xcp}/plat/win/browserdesktop"
        "${_xcp}/plat/win/desktop"
        "${_xcp}/host/win/browser"
        "${_xcp}/host/win/browserdesktop"
        "${_xcp}/win/UIUtils"
        "${_xcp}/control/common/shared"
        "${_xcp}/control/inc"
        "${_xcp}/core/common"
        "${_xcp}/core/controls/generated"
        "${_xcp}/core/dll"
        "${_xcp}/core/Parser"
        "${_xcp}/core/Parser/pch"
        "${_xcp}/core/sw"
        "${_xcp}/core/text/inc"
        "${_xcp}/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/phone/inc"
    )
    target_compile_definitions("${target}" PRIVATE
        BUILD_ON_WINDOWS=1
        BUILD_ON_WIN8
        _WCTYPE_INLINE_DEFINED
    )
endfunction()

function(winui_configure_core_product_target target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "EXCEPTION_POLICY" "")

    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "winui_configure_core_product_target received unknown arguments: "
            "${arg_UNPARSED_ARGUMENTS}"
        )
    endif()

    if(arg_EXCEPTION_POLICY)
        winui_configure_core_bootstrap_target(
            "${target}"
            EXCEPTION_POLICY "${arg_EXCEPTION_POLICY}"
        )
    else()
        winui_configure_core_bootstrap_target("${target}")
    endif()

    set(_xcp "${WINUI_REPOSITORY_ROOT}/dxaml/xcp")
    target_include_directories("${target}" PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${_xcp}/components/common/inc"
        "${_xcp}/components/transforms/inc"
        "${_xcp}/components/elements/inc"
        "${_xcp}/components/eventArgs/inc"
        "${_xcp}/components/comphelper/inc"
        "${_xcp}/components/comptree/inc"
        "${_xcp}/components/moco/inc"
        "${_xcp}/components/DependencyObject/inc"
        "${_xcp}/components/primitiveDependencyObjects/inc"
        "${_xcp}/components/itemindexrangehelper/inc"
        "${_xcp}/components/visualstateshelper/inc"
        "${_xcp}/components/livereorderhelper/inc"
        "${_xcp}/components/themeanimationshelper/inc"
        "${_xcp}/components/controls/keydownup/inc"
        "${_xcp}/components/controls/inputValidation/inc"
        "${_xcp}/components/diagnosticsInterop/inc"
        "${_xcp}/components/KeyboardAccelerator/inc"
        "${_xcp}/components/OneCoreTransforms/inc"
        "${_xcp}/components/ExtMetadataProvider/inc"
        "${_xcp}/components/experimental/inc"
        "${_xcp}/components/desktoputility/inc"
        "${_xcp}/components/UIBridgeFocus/inc"
        "${_xcp}/components/WindowChrome/inc"
        "${_xcp}/core"
        "${_xcp}/core/animation"
        "${_xcp}/core/common"
        "${_xcp}/core/compositor"
        "${_xcp}/core/dll"
        "${_xcp}/core/hw"
        "${_xcp}/core/input"
        "${_xcp}/core/native/inc"
        "${_xcp}/core/native/text/Common"
        "${_xcp}/core/native/text/Controls"
        "${_xcp}/core/sw"
        "${_xcp}/core/text"
        "${_xcp}/core/text/inc"
        "${_xcp}/core/text/RichTextServices/inc"
        "${_xcp}/dxaml/lib/winrtgeneratedclasses"
        "${_xcp}/dxaml/tools/xamldiagnostics/inc"
        "${_xcp}/host/win/browserdesktop"
        "${_xcp}/win/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/phone/inc"
    )
endfunction()

function(winui_configure_winrt_product_target target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "EXCEPTION_POLICY" "")

    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
            "winui_configure_winrt_product_target received unknown arguments: "
            "${arg_UNPARSED_ARGUMENTS}"
        )
    endif()

    if(arg_EXCEPTION_POLICY)
        winui_configure_core_product_target(
            "${target}"
            EXCEPTION_POLICY "${arg_EXCEPTION_POLICY}"
        )
    else()
        winui_configure_core_product_target("${target}")
    endif()

    set(_xcp "${WINUI_REPOSITORY_ROOT}/dxaml/xcp")
    target_include_directories("${target}" PRIVATE
        "${_xcp}/dxaml/lib"
        "${_xcp}/dxaml/tools/xamldiagnostics/lib"
        "${_xcp}/components/xamldiagnostics/inc"
    )
    target_include_directories("${target}" SYSTEM PRIVATE
        "${WINUI_TestInProductionRoot}/inc"
        "${WINUI_TestInProductionRoot}/inc/tip"
    )
    target_compile_definitions("${target}" PRIVATE
        WIN32_LEAN_AND_MEAN=1
        WINRT_LEAN_AND_MEAN
        _OLE32_
    )
    target_compile_options("${target}" PRIVATE
        "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/bigobj>"
    )
endfunction()
