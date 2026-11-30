# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

include(WinUIConfiguration)
include(WinUIPgo)

function(winui_initialize_configurations)
    if(
        NOT DEFINED ENV{_BuildType}
        OR NOT "$ENV{_BuildType}" MATCHES "^(chk|fre)$"
    )
        message(FATAL_ERROR
            "_BuildType must be chk or fre; rerun init.cmd/init.ps1."
        )
    endif()

    set(_winui_default_configuration "$ENV{_BuildType}")
    get_property(
        _winui_is_multi_config
        GLOBAL
        PROPERTY GENERATOR_IS_MULTI_CONFIG
    )

    if(_winui_is_multi_config)
        if(CMAKE_CONFIGURATION_TYPES)
            set(_winui_configurations ${CMAKE_CONFIGURATION_TYPES})
        else()
            set(_winui_configurations chk fre)
        endif()
    elseif(CMAKE_BUILD_TYPE)
        set(_winui_configurations "${CMAKE_BUILD_TYPE}")
    else()
        set(_winui_configurations "${_winui_default_configuration}")
    endif()

    foreach(_winui_configuration IN LISTS _winui_configurations)
        if(NOT _winui_configuration MATCHES "^(chk|fre)$")
            message(FATAL_ERROR
                "Unsupported CMake configuration '${_winui_configuration}'. "
                "Use chk or fre."
            )
        endif()
    endforeach()
    list(REMOVE_DUPLICATES _winui_configurations)
    if(fre IN_LIST _winui_configurations)
        set(_winui_metadata_configuration fre)
    else()
        list(GET _winui_configurations 0 _winui_metadata_configuration)
    endif()

    if(_winui_is_multi_config)
        set(
            CMAKE_CONFIGURATION_TYPES
            "${_winui_configurations}"
            CACHE STRING "Supported WinUI build configurations." FORCE
        )
    else()
        list(GET _winui_configurations 0 _winui_configuration)
        set(
            CMAKE_BUILD_TYPE
            "${_winui_configuration}"
            CACHE STRING "WinUI build configuration." FORCE
        )
        set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS chk fre)
    endif()

    set_property(GLOBAL PROPERTY DEBUG_CONFIGURATIONS chk)
    set(CMAKE_MAP_IMPORTED_CONFIG_CHK Debug PARENT_SCOPE)
    set(CMAKE_MAP_IMPORTED_CONFIG_FRE Release PARENT_SCOPE)
    set(
        WINUI_BUILD_CONFIGURATIONS
        "${_winui_configurations}"
        PARENT_SCOPE
    )
    set(
        WINUI_DEFAULT_CONFIGURATION
        "${_winui_default_configuration}"
        PARENT_SCOPE
    )
    set(WINUI_IS_MULTI_CONFIG "${_winui_is_multi_config}" PARENT_SCOPE)
    set(
        WINUI_METADATA_CONFIGURATION
        "${_winui_metadata_configuration}"
        PARENT_SCOPE
    )
endfunction()

function(_winui_initialize_configuration_flag variable)
    set(
        "${variable}"
        ""
        CACHE STRING "WinUI ${variable} flags." FORCE
    )
    mark_as_advanced("${variable}")
endfunction()

function(winui_initialize_configuration_flags)
    foreach(_winui_language C CXX RC)
        _winui_initialize_configuration_flag(
            "CMAKE_${_winui_language}_FLAGS_CHK"
        )
        _winui_initialize_configuration_flag(
            "CMAKE_${_winui_language}_FLAGS_FRE"
        )
    endforeach()

    # CMake seeds RC with -DWIN32, which collides with the WIN32=100 definition.
    _winui_initialize_configuration_flag("CMAKE_RC_FLAGS")

    foreach(_winui_kind EXE SHARED MODULE STATIC)
        _winui_initialize_configuration_flag(
            "CMAKE_${_winui_kind}_LINKER_FLAGS_CHK"
        )
        _winui_initialize_configuration_flag(
            "CMAKE_${_winui_kind}_LINKER_FLAGS_FRE"
        )
    endforeach()
endfunction()

function(winui_initialize_build)
    if(NOT WINUI_BUILD_CONFIGURATIONS)
        message(FATAL_ERROR
            "winui_initialize_configurations() must run before project()."
        )
    endif()

    winui_resolve_configuration(_winui_configuration)

    winui_initialize_pgo("${_winui_configuration_pgoBuildMode}")

    if(_winui_configuration_flavor MATCHES "^(amd64|ARM64)(chk|fre)$")
        set(_winui_build_arch "${CMAKE_MATCH_1}")
        set(_winui_build_type "${CMAKE_MATCH_2}")
    else()
        message(FATAL_ERROR
            "Unsupported initialized WinUI flavor: ${_winui_configuration_flavor}"
        )
    endif()

    if(_winui_build_arch STREQUAL "amd64")
        set(_winui_architecture x64)
        set(_winui_native_arch x64)
    else()
        set(_winui_architecture ARM64)
        set(_winui_native_arch arm64)
    endif()

    if(CMAKE_GENERATOR_PLATFORM)
        string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" _winui_generator_arch)
        string(TOLOWER "${_winui_architecture}" _winui_expected_arch)
        if(NOT _winui_generator_arch STREQUAL _winui_expected_arch)
            message(FATAL_ERROR
                "Generator platform ${CMAKE_GENERATOR_PLATFORM} does not match "
                "${_winui_configuration_flavor}."
            )
        endif()
    endif()

    if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
        string(TOLOWER "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}" _winui_compiler_arch)
        if(NOT _winui_compiler_arch STREQUAL _winui_native_arch)
            message(FATAL_ERROR
                "Compiler architecture ${CMAKE_CXX_COMPILER_ARCHITECTURE_ID} does not match "
                "${_winui_configuration_flavor}."
            )
        endif()
    endif()

    winui_initialize_configuration_flags()

    foreach(_winui_name IN LISTS _winui_configuration_ValueNames)
        set(
            "WINUI_${_winui_name}"
            "${_winui_configuration_${_winui_name}}"
            PARENT_SCOPE
        )
    endforeach()

    set(WINUI_REPOSITORY_ROOT "${_winui_configuration_repositoryRoot}" PARENT_SCOPE)
    set(WINUI_BUILD_ARTIFACTS_DIR "${_winui_configuration_buildArtifactsDir}" PARENT_SCOPE)
    set(WINUI_BUILD_ROOT "${CMAKE_BINARY_DIR}" PARENT_SCOPE)
    set(WINUI_FLAVOR "${_winui_configuration_flavor}" PARENT_SCOPE)
    set(WINUI_BUILD_ARCH "${_winui_build_arch}" PARENT_SCOPE)
    set(WINUI_ARCHITECTURE "${_winui_architecture}" PARENT_SCOPE)
    set(WINUI_NATIVE_ARCH "${_winui_native_arch}" PARENT_SCOPE)

    message(STATUS
        "WinUI initialized flavor: ${_winui_configuration_flavor}; "
        "configurations: ${WINUI_BUILD_CONFIGURATIONS}"
    )
endfunction()
