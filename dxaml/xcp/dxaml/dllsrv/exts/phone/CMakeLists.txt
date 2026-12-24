# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_output_directory
    "${CMAKE_BINARY_DIR}/$<CONFIG>/dxaml/xcp/dxaml/dllsrv/exts/phone"
)
set(_resource_directory "${_output_directory}/resources")
set(_resource "${_resource_directory}/Microsoft.UI.Xaml.Phone.res")
set(_mui_resource "${_resource_directory}/Microsoft.UI.Xaml.Phone.muires")
set(_resource_source
    "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Phone.rc"
)
set(_etw_directory "${WINUI_BUILD_ROOT}/dxaml/xcp/dxaml/manifest")

if(WINUI_NATIVE_ARCH STREQUAL "x64")
    set(_sxs_architecture amd64)
elseif(WINUI_NATIVE_ARCH STREQUAL "arm64")
    set(_sxs_architecture arm64)
else()
    message(FATAL_ERROR
        "Phone does not support target architecture ${WINUI_NATIVE_ARCH}."
    )
endif()

set(_resource_include_directories
    "${WINUI_WinUIDetailsRoot}/build/native/include"
    "${WINUI_WinUIDetailsRoot}/build/native/include/ColorHelper"
    "${WINUI_WinUIDetailsRoot}/build/native/include/OrientationSupportedLegacy"
    "${WINUI_WinUIDetailsRoot}/build/native/include/Misc"
    "${WINUI_WINDOWS_SDK_INCLUDE}/um"
    "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
    "${WINUI_WINDOWS_SDK_INCLUDE}/winrt"
    "${WINUI_IxpRoot}/include"
    "${WINUI_WinUIDetailsRoot}/build/native/include/LiftedIXP"
    "${WINUI_FrameworkUdkRoot}/include"
    "${WINUI_BUILD_ROOT}/projections/ixp/generated/inc"
    "${CMAKE_CURRENT_SOURCE_DIR}/../lib"
    "${_etw_directory}"
    "${WINUI_REPOSITORY_ROOT}/external/inc"
    "${WINUI_FrameworkUdkRoot}/include/FrameworkUdk"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pch"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/base/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/SatelliteBase/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pivot/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/pal/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/lib"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/units/phone/microsoft.ui.xaml.phone/generated"
    "${WINUI_BUILD_ROOT}/Temp"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${_output_directory}"
)
set(_resource_definitions
    "WINUI_MAJOR_VERSION=${WINUI_ProductMajorVersion}"
    "WINUI_MINOR_VERSION=${WINUI_ProductMinorVersion}"
    "WINUI_BUILD_VERSION=${WINUI_ProductBuildVersion}"
    "WINUI_PATCH_VERSION=${WINUI_ProductPatchVersion}"
    BUILD_WINDOWS
    __WRL_CONFIGURATION_LEGACY__
    _USE_DEV11_CRT
    WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION=0x70000
    NTDDI_VERSION=NTDDI_WIN10_RS5
    WINVER=_WIN32_WINNT_WIN10
    _WIN32_WINNT=_WIN32_WINNT_WIN10
    _WIN32_IE=_WIN32_IE_IE100
    _ARM_WINAPI_PARTITION_DESKTOP_SDK_AVAILABLE
    "__BUILDMACHINE__=DCPP($ENV{COMPUTERNAME})($ENV{USERNAME})"
    _NT1X_=100
    _USE_DECLSPECS_FOR_SAL=1
    BUILD_UMS_ENABLED=0
    BUILD_WOW64_ENABLED=0
    CONDITION_HANDLING=1
    DEVL=1
    FPO=0
    "LSYSTEM_COMPATIBLE_ASSEMBLY_NAME=L\\\"Microsoft.Windows.SystemCompatible\\\""
    NT_INST=0
    NT_UP=1
    STD_CALL
    "SXS_ASSEMBLY_VERSION=\\\"\\\""
    "SXS_PROCESSOR_ARCHITECTURE=\\\"${_sxs_architecture}\\\""
    "SXS_TARGET=\\\"Microsoft.UI.Xaml.Phone.dll\\\""
    "SYSTEM_COMPATIBLE_ASSEMBLY_NAME=\\\"Microsoft.Windows.SystemCompatible\\\""
    WIN32=100
    WINNT=1
    "___TARGETNAME=\\\"Microsoft.UI.Xaml.Phone\\\""
    WIN32_LEAN_AND_MEAN=1
    WINRT_LEAN_AND_MEAN
)
set(_resource_arguments)
foreach(_definition IN LISTS _resource_definitions)
    list(APPEND _resource_arguments "/D${_definition}")
endforeach()
foreach(_include_directory IN LISTS _resource_include_directories)
    list(APPEND _resource_arguments "/I${_include_directory}")
endforeach()

add_custom_command(
    OUTPUT "${_resource}" "${_mui_resource}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_resource_directory}"
    COMMAND
        WinUI::Rc
        ${_resource_arguments}
        "$<$<CONFIG:chk>:/DDEBUG;/DDBG=1;/DXAMLPROFILER_ENABLED=1>"
        "$<$<CONFIG:fre>:/DNDEBUG>"
        /l0x0409
        "-zMS Sans Serif,Helv/MS Shell Dlg"
        /fm "${_mui_resource}"
        /q "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/mui.rcconfig"
        /fo "${_resource}"
        /X
        /nologo
        -r
        "${_resource_source}"
    DEPENDS
        "${_resource_source}"
        "${CMAKE_CURRENT_SOURCE_DIR}/XamlTypeInfo.g.rc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WinUIrc.ver"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/mui.rcconfig"
        "${WINUI_REPOSITORY_ROOT}/dxaml/phone/inc/RuntimeErrorCodes.h"
        "${WINUI_REPOSITORY_ROOT}/dxaml/phone/lib/PhoneResource.h"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/SatelliteBase/inc/XamlTypeInfo.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/XamlTypeInfo.g.h"
        "${WINUI_PRODUCT_INFO_HEADER}"
        "${WINUI_SOURCE_REVISION_HEADER}"
        WinUI::Rc
        "${WINUI_RC_DLL}"
        WinUISourceRevisionHeader
        XamlEtwHeader
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)

add_custom_target(MicrosoftUIXamlPhoneResources DEPENDS
    "${_resource}"
    "${_mui_resource}"
)
add_dependencies(MicrosoftUIXamlPhoneResources
    WinUISourceRevisionHeader
    XamlEtwHeader
)

winui_set_generated_external_objects(
    "${_resource}"
    "${_mui_resource}"
)

add_library(MicrosoftUIXamlPhone SHARED
    exports.cpp
    XamlTypeInfo.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../module.cpp"
    Microsoft.UI.Xaml.Phone.def
    "${_resource}"
)
add_library(WinUI::MicrosoftUIXamlPhone ALIAS MicrosoftUIXamlPhone)
add_dependencies(MicrosoftUIXamlPhone MicrosoftUIXamlPhoneResources)

winui_configure_core_product_target(MicrosoftUIXamlPhone)
target_link_libraries(MicrosoftUIXamlPhone PRIVATE
    WinUI::ProductVersion
    WinUI::XamlEtw
)
target_precompile_headers(MicrosoftUIXamlPhone PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pch/precomp.h"
)
target_include_directories(MicrosoftUIXamlPhone BEFORE PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/SatelliteBase/inc"
)
target_include_directories(MicrosoftUIXamlPhone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../lib"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/lib"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pivot/inc"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/units/phone/microsoft.ui.xaml.phone/generated"
    "${WINUI_FrameworkUdkRoot}/include/FrameworkUdk"
)
target_compile_definitions(MicrosoftUIXamlPhone PRIVATE
    _WINDLL
    WUX_EXT_FULLNAME__=Microsoft.UI.Xaml.Phone.dll
    WUX_EXT_NAME__=Microsoft.UI.Xaml.Phone
    UNLOADABLE_DELAYLOAD_IMPLEMENTATION
)
target_compile_options(MicrosoftUIXamlPhone PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4481>"
)
set(_phone_archives
    ProductionPch
    Base
    DependencyLocator
    CriticalSection
    RuntimeEnabledFeatures
    Math
    PhoneAllocationStubs
    TerminateProcessOnOOM
    PhoneSatelliteBase
    PhoneSignatureControls
    ProductionExceptPch
    PhonePivot
    StaticPal
    Common
    XboxUtility
    FocusSelection
    Instrumentation
    OneCoreTransforms
    Allocation
)
set(_phone_external_libraries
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
    onecoreuap
    dbghelp
    muiload
    ntdll
    WinUI::FrameworkUdk
    dloadhelper
)
set(_phone_runtime_libraries
    ucrt
    "$<TARGET_FILE:WinUI::SpectreLibCmt>"
    "$<TARGET_FILE:WinUI::SpectreLibCpmt>"
    "$<TARGET_FILE:WinUI::SpectreLibVcruntime>"
)
target_link_libraries(MicrosoftUIXamlPhone PRIVATE
    WinUI::SpectreLegacyStdioFloatRounding
    ${_phone_external_libraries}
    ${_phone_archives}
    ${_phone_runtime_libraries}
)
winui_link_clang_legacy_stdio_definitions(MicrosoftUIXamlPhone)
target_link_options(MicrosoftUIXamlPhone PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEBUG:FULL>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:api-ms-win-rtcore-ntuser-private-l1-*.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/INCREMENTAL:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libucrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcmt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcmtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcpmt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcpmtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:ucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:ucrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcprt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcprtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:vccorlib.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:vccorlibd.lib>"
    "$<$<AND:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>>:/OPT:REF;/OPT:ICF>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/RELEASE>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SECTION:.idata,R>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/STACK:0x40000,0x1000>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/TLBID:1>"
)
winui_configure_dxaml_code_dll_link_options(MicrosoftUIXamlPhone)
winui_set_dxaml_dll_link_metadata(MicrosoftUIXamlPhone)
set_target_properties(MicrosoftUIXamlPhone PROPERTIES
    COMPILE_PDB_NAME Microsoft.UI.Xaml.Phone
    COMPILE_WARNING_AS_ERROR FALSE
    LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY
    OUTPUT_NAME Microsoft.UI.Xaml.Phone
    PDB_NAME Microsoft.UI.Xaml.Phone
    PREFIX ""
)
winui_set_target_output_directory(
    MicrosoftUIXamlPhone
    dxaml/xcp/dxaml/dllsrv/exts/phone
)
winui_enable_pgo(
    MicrosoftUIXamlPhone
    DATABASE Microsoft.UI.Xaml.Phone.pgd
    OUTPUT_DIRECTORY dxaml/xcp/dxaml/dllsrv/exts/phone
)

add_library(MicrosoftUIXamlPhoneMui MODULE "${_mui_resource}")
add_library(WinUI::MicrosoftUIXamlPhoneMui ALIAS MicrosoftUIXamlPhoneMui)
add_dependencies(MicrosoftUIXamlPhoneMui MicrosoftUIXamlPhoneResources)
target_link_options(MicrosoftUIXamlPhoneMui PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NOENTRY>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB>"
)
winui_set_dxaml_dll_link_metadata(MicrosoftUIXamlPhoneMui)
set_target_properties(MicrosoftUIXamlPhoneMui PROPERTIES
    LINKER_LANGUAGE CXX
    OUTPUT_NAME Microsoft.UI.Xaml.Phone.dll
    PREFIX ""
    SUFFIX .mui
)
winui_set_target_output_directory(
    MicrosoftUIXamlPhoneMui
    dxaml/xcp/dxaml/dllsrv/exts/phone
)

add_custom_target(Phone)
add_dependencies(Phone MicrosoftUIXamlPhone MicrosoftUIXamlPhoneMui)
