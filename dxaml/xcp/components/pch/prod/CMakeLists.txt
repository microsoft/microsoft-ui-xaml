# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUI::NativeHeaders)
    message(FATAL_ERROR "ProductionPch requires WinUI::NativeHeaders.")
endif()

add_library(ComponentCompileContext INTERFACE)
add_library(WinUI::ComponentCompileContext ALIAS ComponentCompileContext)

target_link_libraries(ComponentCompileContext INTERFACE
    WinUI::NativeHeaders
    WinUI::ProductVersion
)
set(_xcp "${WINUI_REPOSITORY_ROOT}/dxaml/xcp")
set(_details "${WINUI_WinUIDetailsRoot}/build/native/include")
add_library(ComponentIncludeContext INTERFACE)
target_include_directories(ComponentIncludeContext INTERFACE
    "${_details}"
    "${_details}/abi"
    "${_details}/Ptls6"
    "${_details}/ColorHelper"
    "${_details}/OrientationSupportedLegacy"
    "${_details}/Misc"
    "${WINUI_WilRoot}/include"
    "${WINUI_IxpRoot}/include"
    "${_details}/LiftedIXP"
    "${WINUI_FrameworkUdkRoot}/include"
    "${WINUI_FrameworkUdkRoot}/include/FrameworkUdk"
    "${WINUI_REPOSITORY_ROOT}/external/inc"
    "${_xcp}/components/xamldiagnostics/idl"
    "${_xcp}/components"
    "${_xcp}/components/pch"
    "${_xcp}/components/base/inc"
    "${_xcp}/components/brushes/inc"
    "${_xcp}/components/criticalsection/inc"
    "${_xcp}/components/focus/inc"
    "${_xcp}/components/FocusRect/inc"
    "${_xcp}/components/com/inc"
    "${_xcp}/components/common/inc"
    "${_xcp}/components/deferral/inc"
    "${_xcp}/components/metadata/inc"
    "${_xcp}/components/xstring/inc"
    "${_xcp}/components/legacy/inc"
    "${_xcp}/components/primitiveDependencyObjects/inc"
    "${_xcp}/components/dependencyLocator/inc"
    "${_xcp}/components/lifetime/inc"
    "${_xcp}/components/DependencyObject/inc"
    "${_xcp}/components/associative/inc"
    "${_xcp}/components/flyweight/inc"
    "${_xcp}/components/simple/inc"
    "${_xcp}/components/runtimeEnabledFeatures/inc"
    "${_xcp}/components/accesskeys/inc"
    "${_xcp}/components/allocation/inc"
    "${_xcp}/components/moco/inc"
    "${_xcp}/components/mrt/inc"
    "${_xcp}/components/animation/inc"
    "${_xcp}/components/math/inc"
    "${_xcp}/components/ContentRoot/inc"
    "${_xcp}/components/gestures/inc"
    "${_xcp}/components/collection/inc"
    "${_xcp}/components/scaling/inc"
    "${_xcp}/components/Switcher/inc"
    "${_xcp}/components/imaging/inc"
    "${_xcp}/components/resources/inc"
    "${_xcp}/inc"
    "${_xcp}/core/compositor"
    "${_xcp}/core/hw"
    "${_xcp}/core/inc"
    "${_xcp}/core/text/RichTextServices/inc"
    "${_xcp}/core/imaging/ImagingProvider"
    "${_xcp}/pal/inc"
    "${_xcp}/win/inc"
)
target_compile_definitions(ComponentCompileContext INTERFACE
    CASE_SENSITIVE_COMPARE=1
    CONDITION_HANDLING=1
    DEVL=1
    ENABLE_WINRT_EXPERIMENTAL_TYPES=1
    EXECUTABLE_WRITES_SUPPORT=0
    MIDL_NS_PREFIX
    MUX_PRERELEASE
    NTDDI_VERSION=NTDDI_WIN10_RS5
    NT_INST=0
    NT_UP=1
    REDIR_BITMAPEX_REUSE
    RPC_USE_NATIVE_WCHAR
    UNICODE
    USE_COM_CONTEXT_DEF
    WIL_SUPPRESS_PRIVATE_API_USE
    WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION=0x70000
    WINBLUE_KBSPRING14
    WINNT=1
    WINUI_PRERELEASE
    WINVER=_WIN32_WINNT_WIN10
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:WIN32=100>"
    WIN32_LEAN_AND_MEAN=1
    WINRT_LEAN_AND_MEAN
    XAML_USE_PUBLIC_SDK
    _ARM_WINAPI_PARTITION_DESKTOP_SDK_AVAILABLE
    _CONST_RETURN=
    _CONTROL_FLOW_GUARD=1
    _CONTROL_FLOW_GUARD_SVCTAB=1
    _ENFORCE_MATCHING_ALLOCATORS=0
    _FULL_IOBUF
    _HAS_FUNCTION_ALLOCATOR_SUPPORT=1
    _HAS_STD_BYTE=0
    _HIDE_GLOBAL_ASYNC_STATUS
    _NT1X_=100
    _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
    _SILENCE_IDENTITY_STRUCT_DEPRECATION_WARNING
    _SILENCE_STDEXT_ALLOCATORS_DEPRECATION_WARNING
    _SILENCE_STDEXT_HASH_DEPRECATION_WARNINGS
    _SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING
    _SILENCE_TR2_SYS_NAMESPACE_DEPRECATION_WARNING
    _STL_EXTRA_DISABLED_WARNINGS=4239
    _UNICODE
    _USE_DECLSPECS_FOR_SAL=1
    _USE_DEV11_CRT
    _WIN32_IE=_WIN32_IE_IE100
    _WIN32_WINNT=_WIN32_WINNT_WIN10
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:__WI_LIBCPP_STD_VER=14>"
    __WRL_FORCE_INSPECTABLE_CLASS_MACRO__
    __WRL_STRICT__
)
target_compile_options(ComponentCompileContext INTERFACE
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Wv:19.28.30000.0>"
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:lambda>"
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:noexceptTypes->"
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:externConstexpr>"
)

set(_component_disabled_warnings
    4061 4062 4100 4191 4201 4238 4245 4255
    4263 4264 4265 4266 4324 4355 4365 4369
    4371 4389 4435 4459 4471 4499 4514 4548
    4555 4577 4599 4619 4623 4625 4626 4643
    4668 4701 4706 4710 4711 4714 4738 4743
    4746 4755 4774 4777 4820 4826 4838 4917
    4946 4986 5026 5027 5038 5039 5045 5204
    5205 5219 5220 5246
)
foreach(_warning IN LISTS _component_disabled_warnings)
    target_compile_options(ComponentCompileContext INTERFACE
        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/wd${_warning}>"
    )
endforeach()

add_library(ComponentCommonContext INTERFACE)
target_link_libraries(ComponentCommonContext INTERFACE
    ComponentCompileContext
    ComponentIncludeContext
)

add_library(ComponentPchContext INTERFACE)
add_library(WinUI::ComponentPchContext ALIAS ComponentPchContext)
target_link_libraries(ComponentPchContext INTERFACE ComponentCommonContext)
target_compile_definitions(ComponentPchContext INTERFACE
    WIL_SUPPRESS_EXCEPTIONS=1
    _HAS_EXCEPTIONS=0
)

add_library(ComponentExceptPchContext INTERFACE)
add_library(
    WinUI::ComponentExceptPchContext
    ALIAS ComponentExceptPchContext
)
target_link_libraries(
    ComponentExceptPchContext
    INTERFACE ComponentCommonContext
)
target_compile_definitions(ComponentExceptPchContext INTERFACE
    _HAS_EXCEPTIONS=1
)

add_library(ComponentEhscPchContext INTERFACE)
add_library(
    WinUI::ComponentEhscPchContext
    ALIAS ComponentEhscPchContext
)
target_link_libraries(
    ComponentEhscPchContext
    INTERFACE ComponentCommonContext
)
target_compile_definitions(ComponentEhscPchContext INTERFACE
    _HAS_EXCEPTIONS=0
)

add_library(ProductionPch STATIC
    ../../com/WeakReference.cpp
)
add_library(WinUI::ProductionPch ALIAS ProductionPch)

winui_configure_native_target(ProductionPch)
target_link_libraries(ProductionPch PRIVATE WinUI::ComponentPchContext)
target_precompile_headers(
    ProductionPch
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../precomp.h"
)
