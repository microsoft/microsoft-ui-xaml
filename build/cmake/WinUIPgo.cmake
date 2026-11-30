# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

include_guard(GLOBAL)

include(CMakeParseArguments)

function(winui_initialize_pgo pgo_build_mode)
    set(_winui_pgo_default OFF)
    if(
        pgo_build_mode STREQUAL "Optimize"
        AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang"
    )
        set(_winui_pgo_default ON)
    endif()
    option(
        WINUI_ENABLE_PGO
        "Use the trained profile when linking fre product binaries."
        "${_winui_pgo_default}"
    )
endfunction()

function(winui_add_pgo)
    if(NOT WINUI_ENABLE_PGO OR NOT fre IN_LIST WINUI_BUILD_CONFIGURATIONS)
        return()
    endif()
    if(TARGET PgoSeeds)
        message(FATAL_ERROR "The PGO graph has already been created.")
    endif()

    set(_package_name Microsoft.WinUI.PGO)
    set(_package_directory "${WINUI_BUILD_ROOT}/pgo/packages")
    set(_package_root "${_package_directory}/${_package_name}")
    set(_seed_root "${WINUI_BUILD_ROOT}/pgo/seed")
    set(
        _restore_script
        "${WINUI_REPOSITORY_ROOT}/build/cmake/scripts/Restore-PgoPackage.ps1"
    )
    set(_package_archive "${_package_root}/${_package_name}.nupkg")
    add_custom_target(PgoRestore
        COMMAND
            WinUI::PowerShell
            -NoLogo
            -NoProfile
            -ExecutionPolicy Bypass
            -File "${_restore_script}"
            -OutputDirectory "${_package_directory}"
            -RepoRoot "${WINUI_REPOSITORY_ROOT}"
        BYPRODUCTS "${_package_archive}"
        DEPENDS
            "${_restore_script}"
            WinUI::Git
            WinUI::PowerShell
        WORKING_DIRECTORY "${WINUI_REPOSITORY_ROOT}"
        VERBATIM
    )

    set(_databases
        Microsoft.UI.Xaml.pgd
        Microsoft.UI.Xaml.Controls.pgd
        Microsoft.UI.Xaml.Phone.pgd
    )
    set(_seeds)
    set(_seed_commands)
    foreach(_database IN LISTS _databases)
        set(
            _source
            "${_package_root}/tools/${WINUI_NATIVE_ARCH}/${_database}"
        )
        set(_seed "${_seed_root}/${_database}")
        list(APPEND _seeds "${_seed}")
        list(APPEND _seed_commands
            COMMAND
                "${CMAKE_COMMAND}"
                "-DSOURCE=${_source}"
                "-DDESTINATION=${_seed}"
                -P "${WINUI_COPY_FILE_SCRIPT}"
        )
    endforeach()

    add_custom_target(PgoSeeds
        ${_seed_commands}
        BYPRODUCTS ${_seeds}
        DEPENDS "${WINUI_COPY_FILE_SCRIPT}"
        VERBATIM
    )
    add_dependencies(PgoSeeds PgoRestore)

    set(WINUI_PGO_SEED_ROOT "${_seed_root}" PARENT_SCOPE)
endfunction()

function(winui_enable_pgo target)
    set(_one_value DATABASE OUTPUT_DIRECTORY)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "${_one_value}" "")

    if(arg_UNPARSED_ARGUMENTS OR NOT arg_DATABASE OR NOT arg_OUTPUT_DIRECTORY)
        message(FATAL_ERROR
            "winui_enable_pgo requires DATABASE and OUTPUT_DIRECTORY."
        )
    endif()
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Unknown PGO target: ${target}")
    endif()
    if(NOT WINUI_ENABLE_PGO OR NOT fre IN_LIST WINUI_BUILD_CONFIGURATIONS)
        return()
    endif()
    if(NOT TARGET PgoSeeds OR NOT WINUI_PGO_SEED_ROOT)
        message(FATAL_ERROR "winui_add_pgo must create the PGO seed graph first.")
    endif()

    set(_seed "${WINUI_PGO_SEED_ROOT}/${arg_DATABASE}")
    set(
        _staged
        "${CMAKE_BINARY_DIR}/fre/${arg_OUTPUT_DIRECTORY}/pgo/${arg_DATABASE}"
    )
    add_custom_command(
        OUTPUT "${_staged}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DSOURCE=${_seed}"
            "-DDESTINATION=${_staged}"
            -P "${WINUI_COPY_FILE_SCRIPT}"
        DEPENDS PgoSeeds "${_seed}" "${WINUI_COPY_FILE_SCRIPT}"
        VERBATIM
    )
    add_custom_target("${target}-pgo" DEPENDS
        "$<$<CONFIG:fre>:${_staged}>"
    )
    add_dependencies("${target}" "${target}-pgo")
    set_property(
        TARGET "${target}"
        APPEND
        PROPERTY LINK_DEPENDS
        "$<$<CONFIG:fre>:${_staged}>"
    )
    target_link_options("${target}" PRIVATE
        "$<$<AND:$<CONFIG:fre>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/USEPROFILE:PGD=${_staged}>"
    )
endfunction()
