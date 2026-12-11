# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(GenXbf SHARED
    AccessKeyExportStub.cpp
    CFocusManagerStub.cpp
    comTemplateLibraryStub.cpp
    ContentRootCoordinatorStub.cpp
    CoreServicesStub.cpp
    DependsStub.cpp
    DumpAdapterMetadataProvider.cpp
    DumpHelper.cpp
    FxCallbacksStub.cpp
    InputManagerStub.cpp
    Main.cpp
    MetadataAPIStub.cpp
    ObjectWriterRuntimeFactory.cpp
    PInvokesStub.cpp
    PlatformStub.cpp
    VisualTreeStub.cpp
    XamlManagedRuntimeStub.cpp
    XamlMetadataProviderStub.cpp
    XamlNativeRuntimeStub.cpp
    XbfCoreServices.cpp
    XbfPal.cpp
    XbfParserErrorService.cpp
    GenXbf.def
    genxbf.rc
    precomp.h
)
add_library(WinUI::GenXbf ALIAS GenXbf)

winui_configure_core_bootstrap_target(GenXbf)
target_link_libraries(GenXbf PRIVATE WinUI::SourceRevision)
target_precompile_headers(
    GenXbf
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/precomp.h"
)
target_compile_definitions(GenXbf PRIVATE
    _WINDLL
    UNLOADABLE_DELAYLOAD_IMPLEMENTATION
    "$<$<AND:$<COMPILE_LANGUAGE:RC>,$<CONFIG:chk>>:DEBUG>"
)
target_compile_options(GenXbf PRIVATE
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/bigobj>"
)

target_link_libraries(GenXbf PRIVATE
    WinUI::LegacyStdioFloatRounding
    WinUI::ProductionPch
    WinUI::Base
    WinUI::DependencyLocator
    WinUI::Math
    WinUI::Allocation
    WinUI::Instrumentation
    WinUI::TerminateProcessOnOOM
    WinUI::RuntimeEnabledFeatures
    WinUI::CriticalSection
    WinUI::Deferral
    WinUI::DependencyObjectMin
    WinUI::XString
    WinUI::Legacy
    WinUI::StaticPal
    WinUI::Com
    WinUI::Metadata
    WinUI::DynamicMetadataStorage
    WinUI::CValue
    WinUI::Colors
    WinUI::NameScope
    WinUI::Flyweight
    WinUI::SimpleProperties
    WinUI::ParserStaticPchLibrary
    WinUI::ParserCoreStatic
    WinUI::HostPalPlatMisc
    WinUI::PALDebug
    WinUI::XamlInternal
    kernel32
    user32
    gdi32
    winspool
    comdlg32
    advapi32
    shell32
    ole32
    oleaut32
    uuid
    odbc32
    odbccp32
    WinUI::XamlInternal2
    runtimeobject
    oleaut32
    xmllite
    dbghelp
    CoreMessaging
    Shlwapi
)

target_link_options(GenXbf PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/INCREMENTAL:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NATVIS:${WINUI_WilRoot}/natvis/wil.natvis>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SECTION:.idata,R>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEBUG:FULL>"
    "$<$<AND:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>>:/OPT:REF;/OPT:ICF>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/STACK:0x40000,0x1000>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/TLBID:1>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/RELEASE>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DYNAMICBASE>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NXCOMPAT>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/guard:cf>"
)
winui_set_dxaml_dll_link_metadata(GenXbf)

set_target_properties(GenXbf PROPERTIES
    ARCHIVE_OUTPUT_NAME GenXbf
    COMPILE_PDB_NAME GenXbf
    LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY
    OUTPUT_NAME GenXbf
    PDB_NAME GenXbf
)
winui_set_target_output_directory(GenXbf dxaml/xcp/tools/GenXbfDLL)

set(_product_genxbf_root
    "${WINUI_BUILD_ROOT}/$<CONFIG>/product/tools/GenXbf"
)
set(_product_genxbf_dll
    "${_product_genxbf_root}/${WINUI_NATIVE_ARCH}/GenXbf.dll"
)
add_custom_command(
    OUTPUT "${_product_genxbf_dll}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=$<TARGET_FILE:GenXbf>"
        "-DDESTINATION=${_product_genxbf_dll}"
        -P "${WINUI_COPY_FILE_SCRIPT}"
    DEPENDS
        GenXbf
        "${WINUI_COPY_FILE_SCRIPT}"
    VERBATIM
)
add_custom_target(ProductGenXbf DEPENDS "${_product_genxbf_dll}")
add_dependencies(ProductGenXbf GenXbf)
set(_product_genxbf_dlls "${_product_genxbf_dll}")

if(NOT WINUI_NATIVE_ARCH STREQUAL WINUI_BuildHostArchitecture)
    include(ExternalProject)
    include(WinUIHostTools)
    winui_get_host_tool_environment(_winui_host_environment)

    # ExternalProject's directory options cannot contain generator expressions.
    set(_winui_host_build_root
        "${WINUI_BUILD_ROOT}/host/GenXbf-${WINUI_BuildHostArchitecture}"
    )
    set(_winui_host_build "${_winui_host_build_root}/$<CONFIG>")
    if(WINUI_IS_MULTI_CONFIG)
        set(_winui_host_config_args
            "-DCMAKE_CONFIGURATION_TYPES=$<CONFIG>"
        )
    else()
        set(_winui_host_config_args "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
    endif()
    set(_winui_host_generator_args)
    if(CMAKE_GENERATOR MATCHES "^Visual Studio ")
        set(_winui_host_generator_args
            -A "${WINUI_BuildHostArchitecture}"
            "-DCMAKE_GENERATOR_INSTANCE=${CMAKE_GENERATOR_INSTANCE}"
        )
        if(CMAKE_GENERATOR_TOOLSET)
            list(APPEND _winui_host_generator_args -T "${CMAKE_GENERATOR_TOOLSET}")
        endif()
    else()
        set(_winui_host_make_program "${CMAKE_MAKE_PROGRAM}")
        if(CMAKE_GENERATOR STREQUAL "NMake Makefiles")
            set(_winui_host_make_program
                "${WINUI_VC_TOOLS_ROOT}/bin/Host${WINUI_BuildHostArchitecture}/${WINUI_BuildHostArchitecture}/nmake.exe"
            )
        endif()
        set(_winui_host_generator_args
            "-DCMAKE_MAKE_PROGRAM=${_winui_host_make_program}"
        )
    endif()
    set(_product_genxbf_dll
        "${_product_genxbf_root}/${WINUI_BuildHostArchitecture}/GenXbf.dll"
    )
    set(_winui_host_genxbf_dll
        "${_winui_host_build}/$<CONFIG>/product/tools/GenXbf/${WINUI_BuildHostArchitecture}/GenXbf.dll"
    )
    ExternalProject_Add(HostGenXbf
        SOURCE_DIR "${WINUI_REPOSITORY_ROOT}/dxaml/xcp"
        BINARY_DIR "${_winui_host_build_root}"
        PREFIX "${WINUI_BUILD_ROOT}/host/GenXbf-prefix"
        LIST_SEPARATOR "|"
        DOWNLOAD_COMMAND ""
        CONFIGURE_COMMAND
            "${CMAKE_COMMAND}" -E env ${_winui_host_environment}
            "${CMAKE_COMMAND}"
            -S <SOURCE_DIR> -B "${_winui_host_build}" -G "${CMAKE_GENERATOR}"
            ${_winui_host_generator_args}
            ${_winui_host_config_args}
            "-DWINUI_RESTORE_FLAVOR=${WINUI_FLAVOR}"
        BUILD_COMMAND
            "${CMAKE_COMMAND}" -E env ${_winui_host_environment}
            "${CMAKE_COMMAND}" --build "${_winui_host_build}"
            --config $<CONFIG> --target ProductGenXbf
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_winui_host_genxbf_dll}"
            "-DDESTINATION=${_product_genxbf_dll}"
            -P "${WINUI_COPY_FILE_SCRIPT}"
        BUILD_BYPRODUCTS "${_product_genxbf_dll}"
        BUILD_ALWAYS TRUE
        INSTALL_COMMAND ""
        USES_TERMINAL_CONFIGURE TRUE
        USES_TERMINAL_BUILD TRUE
    )
    add_dependencies(ProductGenXbf HostGenXbf)
    list(APPEND _product_genxbf_dlls "${_product_genxbf_dll}")
endif()

set_property(TARGET ProductGenXbf PROPERTY
    WINUI_GENXBF_ROOT "${_product_genxbf_root}"
)
set_property(TARGET ProductGenXbf PROPERTY
    WINUI_GENXBF_DLL "${_product_genxbf_dll}"
)
set_property(TARGET ProductGenXbf PROPERTY
    WINUI_GENXBF_DLLS "${_product_genxbf_dlls}"
)
