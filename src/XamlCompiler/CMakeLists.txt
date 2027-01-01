# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_compiler_artifacts "${WINUI_BUILD_ROOT}/$<CONFIG>/product/tools/compiler")
set(_compiler_flavor "${WINUI_BUILD_ARCH}$<CONFIG>")
set(_compiler_bin_root "${_compiler_artifacts}/bin/${_compiler_flavor}")
set(_stage_root "${WINUI_BUILD_ROOT}/$<CONFIG>/product/tools")

set(_restore_source_root "${WINUI_BUILD_ARTIFACTS_DIR}/obj/${WINUI_FLAVOR}/src/XamlCompiler")
set(_restore_dest_root "${_compiler_artifacts}/obj/${_compiler_flavor}/src/XamlCompiler")

set(_tasks_project "${CMAKE_CURRENT_SOURCE_DIR}/Tasks/Microsoft.UI.Xaml.Markup.Compiler.Tasks.csproj")
set(_proxy_project "${CMAKE_CURRENT_SOURCE_DIR}/Exe/Microsoft.UI.Xaml.Markup.Compiler.ProxyTypes/Microsoft.UI.Xaml.Markup.Compiler.ProxyTypes.csproj")
set(_tasks_dll "${_compiler_bin_root}/Product/Microsoft.UI.Xaml.Markup.Compiler/Microsoft.UI.Xaml.Markup.Compiler.Tasks.dll")
set(_tasks_pdb "${_compiler_bin_root}/Symbols/Product/Microsoft.UI.Xaml.Markup.Compiler.Tasks.pdb")
set(_exe_x64 "${_compiler_bin_root}/Product/Microsoft.UI.Xaml.Markup.Compiler.Executable/win-x64/XamlCompiler.exe")
set(_exe_x64_pdb "${_compiler_bin_root}/Symbols/Product/Executable/win-x64/XamlCompiler.pdb")

set(_compiler_outputs
    "${_tasks_dll}"
    "${_tasks_pdb}"
    "${_exe_x64}"
    "${_exe_x64_pdb}"
)
if(WINUI_NATIVE_ARCH STREQUAL "arm64")
    set(_exe_arm64 "${_compiler_bin_root}/Product/Microsoft.UI.Xaml.Markup.Compiler.Executable/win-arm64/XamlCompiler.exe")
    set(_exe_arm64_pdb "${_compiler_bin_root}/Symbols/Product/Executable/win-arm64/XamlCompiler.pdb")
    list(APPEND _compiler_outputs
        "${_exe_arm64}"
        "${_exe_arm64_pdb}"
    )
endif()

set(_restore_copy_commands)
set(_restore_inputs)
foreach(_restore_entry IN ITEMS
    "Tasks|Microsoft.UI.Xaml.Markup.Compiler.Tasks.csproj"
    "Exe|Microsoft.UI.Xaml.Markup.Compiler.Executable.csproj"
)
    string(REPLACE "|" ";" _entry_parts "${_restore_entry}")
    list(GET _entry_parts 0 _subpath)
    list(GET _entry_parts 1 _project_name)
    set(_src_dir "${_restore_source_root}/${_subpath}")
    set(_dst_dir "${_restore_dest_root}/${_subpath}")
    list(APPEND _restore_copy_commands
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dst_dir}"
    )
    foreach(_file IN ITEMS
        project.assets.json
        project.nuget.cache
        "${_project_name}.nuget.dgspec.json"
        "${_project_name}.nuget.g.props"
        "${_project_name}.nuget.g.targets"
    )
        list(APPEND _restore_copy_commands
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_src_dir}/${_file}" "${_dst_dir}/${_file}"
        )
        list(APPEND _restore_inputs "${_src_dir}/${_file}")
    endforeach()
endforeach()

file(GLOB_RECURSE _compiler_sources
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${CMAKE_CURRENT_SOURCE_DIR}/BuildTasks/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/Contracts/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/Exe/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/Properties/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/Tasks/*"
)

add_custom_command(
    OUTPUT ${_compiler_outputs}
    ${_restore_copy_commands}
    COMMAND
        WinUI::MSBuild
        "${_proxy_project}"
        /nologo
        /verbosity:quiet
        /nr:false
        /t:Restore
        "/p:RestoreSources="
        "/p:Configuration=$<IF:$<CONFIG:chk>,Debug,Release>"
        /p:Platform=AnyCPU
        "/p:_BuildArch=${WINUI_BUILD_ARCH}"
        "/p:ArtifactsRoot=${_compiler_artifacts}/"
        "/p:CurrentEnvironmentSubDir=${_compiler_flavor}"
    COMMAND
        WinUI::MSBuild
        "${_tasks_project}"
        /nologo
        /verbosity:quiet
        /nr:false
        /m:1
        "/p:Configuration=$<IF:$<CONFIG:chk>,Debug,Release>"
        /p:Platform=AnyCPU
        "/p:_BuildArch=${WINUI_BUILD_ARCH}"
        "/p:ArtifactsRoot=${_compiler_artifacts}/"
        "/p:CurrentEnvironmentSubDir=${_compiler_flavor}"
        "/p:WinUIVersion=${WINUI_ProductPackageVersion}"
        "/p:ProductMajorVersion=${WINUI_ProductMajorVersion}"
        "/p:ProductMinorVersion=${WINUI_ProductMinorVersion}"
        "/p:ProductPatchVersion=${WINUI_ProductPatchVersion}"
        "/p:ProductBuildVersion=${WINUI_ProductBuildVersion}"
        "$<$<BOOL:${WINUI_IlcHostPackageRoot}>:/p:IlcHostPackagePath=${WINUI_IlcHostPackageRoot}>"
    DEPENDS
        WinUI::MSBuild
        WinUISourceLink
        "${CMAKE_CURRENT_SOURCE_DIR}/Directory.Build.props"
        "${WINUI_REPOSITORY_ROOT}/eng/key.snk"
        "${WINUI_SOURCE_LINK_FILE}"
        ${_restore_inputs}
        ${_compiler_sources}
    WORKING_DIRECTORY "${WINUI_REPOSITORY_ROOT}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)

add_custom_target(XamlCompilerBuild DEPENDS ${_compiler_outputs})
add_dependencies(XamlCompilerBuild WinUISourceLink)

winui_add_managed_stage(XamlCompilerStageTasks
    DESTINATION "${_stage_root}"
    SOURCES "${_tasks_dll}"
    DEPENDS XamlCompilerBuild
)

winui_add_managed_stage(XamlCompilerStageExeX64
    DESTINATION "${_stage_root}/win-x64"
    SOURCES "${_exe_x64}"
    DEPENDS XamlCompilerBuild
)

set(_compiler_stage_targets
    XamlCompilerStageTasks
    XamlCompilerStageExeX64
)
if(WINUI_NATIVE_ARCH STREQUAL "arm64")
    winui_add_managed_stage(XamlCompilerStageExeArm64
        DESTINATION "${_stage_root}/win-arm64"
        SOURCES "${_exe_arm64}"
        DEPENDS XamlCompilerBuild
    )
    list(APPEND _compiler_stage_targets XamlCompilerStageExeArm64)
endif()

winui_add_managed_stage(XamlCompilerNotice
    DESTINATION "${_stage_root}"
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Exe/NOTICE.txt"
)

set(_compiler_targets
    "${CMAKE_CURRENT_SOURCE_DIR}/Targets/Microsoft.UI.Xaml.Markup.Compiler.BeforeCommon.targets"
    "${CMAKE_CURRENT_SOURCE_DIR}/Targets/Microsoft.UI.Xaml.Markup.Compiler.interop.targets"
    "${CMAKE_CURRENT_SOURCE_DIR}/Targets/Microsoft.UI.Xaml.Markup.Compiler.props"
    "${CMAKE_CURRENT_SOURCE_DIR}/Targets/Microsoft.UI.Xaml.Markup.Compiler.targets"
    "${CMAKE_CURRENT_SOURCE_DIR}/Targets/Microsoft.WinUI.NET.Markup.Compiler.targets"
)
winui_add_managed_stage(XamlCompilerTargets
    DESTINATION "${WINUI_BUILD_ROOT}/@CONFIG@/product/build"
    SOURCES ${_compiler_targets}
)

set(_host_compiler_rid "win-x64")
if(WINUI_BuildHostArchitecture STREQUAL "arm64" AND WINUI_NATIVE_ARCH STREQUAL "arm64")
    set(_host_compiler_rid "win-arm64")
endif()

set(_task_host_assembly "${_stage_root}/Microsoft.UI.Xaml.Markup.Compiler.Tasks.dll")
set(_task_host_exe "${_stage_root}/${_host_compiler_rid}/XamlCompiler.exe")

add_custom_target(XamlCompilerTaskHost)
add_dependencies(XamlCompilerTaskHost ${_compiler_stage_targets})
set_property(TARGET XamlCompilerTaskHost PROPERTY
    WINUI_XAML_COMPILER_TASK_ASSEMBLY "${_task_host_assembly}"
)
set_property(TARGET XamlCompilerTaskHost PROPERTY
    WINUI_XAML_COMPILER_EXE "${_task_host_exe}"
)
set_property(TARGET XamlCompilerTaskHost PROPERTY
    WINUI_XAML_COMPILER_TASK_INPUTS
        "${_task_host_assembly}"
        "${_task_host_exe}"
)

add_custom_target(XamlCompiler)
add_dependencies(XamlCompiler
    XamlCompilerTaskHost
    XamlCompilerNotice
    XamlCompilerTargets
)
set_property(TARGET XamlCompiler PROPERTY
    WINUI_XAML_COMPILER_BIN_ROOT "${_compiler_bin_root}"
)
set_property(TARGET XamlCompiler PROPERTY
    WINUI_XAML_COMPILER_STAGE_ROOT "${_stage_root}"
)

add_subdirectory(ProductXbf)
