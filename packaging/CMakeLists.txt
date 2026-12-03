# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

foreach(_target IN ITEMS
    GenXbf
    MicrosoftUIXaml
    MicrosoftUIXamlMui
    MicrosoftUIXamlControls
    MicrosoftUIXamlPhone
    MicrosoftUIXamlPhoneMui
    MicrosoftUIXamlControlsTabular
    MuxSplitXaml
    ProductGenXbf
    ProductMetadata
    ProductProjection
    ProductResourcesCommon
    ProductResources19H1
    ProductResourcesControlsPri
    ProductResourcesTabularPri
    ProductXaml
    ProductXbf
    WinUIProductMetadataUsage
    WinUIProductProjectionUsage
    WinUIProductXamlUsage
    XamlCompiler
)
    if(NOT TARGET "${_target}")
        message(FATAL_ERROR "Product layout requires ${_target}.")
    endif()
endforeach()

function(_winui_product_get_property output target property)
    get_target_property(_value "${target}" "${property}")
    if(
        NOT DEFINED _value
        OR "${_value}" STREQUAL ""
        OR "${_value}" MATCHES "-NOTFOUND$"
    )
        message(FATAL_ERROR "${target} did not publish ${property}.")
    endif()
    set("${output}" "${_value}" PARENT_SCOPE)
endfunction()

function(_winui_product_append_flat output destination)
    set(_entries ${${output}})
    foreach(_source IN LISTS ARGN)
        cmake_path(GET _source FILENAME _name)
        list(APPEND _entries "${_source}|${destination}/${_name}")
    endforeach()
    set("${output}" "${_entries}" PARENT_SCOPE)
endfunction()

function(_winui_product_append_tree output destination)
    set(_entries ${${output}})
    foreach(_entry IN LISTS ARGN)
        if(NOT _entry MATCHES "^(.+)\\|([^|]+)$")
            message(FATAL_ERROR "Invalid Product tree entry: ${_entry}")
        endif()
        list(APPEND _entries
            "${CMAKE_MATCH_1}|${destination}/${CMAKE_MATCH_2}"
        )
    endforeach()
    set("${output}" "${_entries}" PARENT_SCOPE)
endfunction()

_winui_product_get_property(
    _metadata_public
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PUBLIC_OUTPUTS
)
_winui_product_get_property(
    _metadata_public_registration
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PUBLIC_REGISTRATION
)
_winui_product_get_property(
    _metadata_mrt
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_MRT
)
_winui_product_get_property(
    _metadata_text
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_TEXT
)
_winui_product_get_property(
    _metadata_private_registration
    WinUIProductMetadataUsage
    WINUI_PRODUCT_METADATA_PRIVATE_REGISTRATION
)
_winui_product_get_property(
    _projection_assembly
    WinUIProductProjectionUsage
    WINUI_PROJECTION_ASSEMBLY
)
_winui_product_get_property(
    _projection_root
    WinUIProductProjectionUsage
    WINUI_PROJECTION_ROOT
)
_winui_product_get_property(
    _package_xaml
    WinUIProductXamlUsage
    WINUI_PRODUCT_XAML_PACKAGE_OUTPUT
)
_winui_product_get_property(
    _mux_split_xaml
    MuxSplitXaml
    WINUI_MUX_XAML_OUTPUTS
)
_winui_product_get_property(
    _genxbf_dll
    ProductGenXbf
    WINUI_GENXBF_DLL
)
_winui_product_get_property(
    _genxbf_dlls
    ProductGenXbf
    WINUI_GENXBF_DLLS
)
_winui_product_get_property(
    _compiler_obj
    XamlCompiler
    WINUI_XAML_COMPILER_OBJECT_ROOT
)
_winui_product_get_property(
    _compiler_stage
    XamlCompiler
    WINUI_XAML_COMPILER_STAGE_ROOT
)
_winui_product_get_property(
    _controls_pri
    ProductResourcesControlsPri
    WINUI_PRODUCT_PRI_OUTPUT
)
_winui_product_get_property(
    _tabular_pri
    ProductResourcesTabularPri
    WINUI_PRODUCT_PRI_OUTPUT
)
set(_metadata_layout
    ${_metadata_public}
    "${_metadata_mrt}"
    "${_metadata_text}"
)

set(_product_root "${WINUI_BUILD_ROOT}/$<CONFIG>/product")
set(_native_targets
    MicrosoftUIXaml
    MicrosoftUIXamlControls
    MicrosoftUIXamlPhone
    MicrosoftUIXamlControlsTabular
    ProductResourcesCommon
    ProductResources19H1
    ProductResourcesControlsPri
    ProductResourcesTabularPri
)
set(_external_files
    "${WINUI_FoundationRoot}/${WINUI_ExternalRuntimePrefix}-${WINUI_NATIVE_ARCH}/native/Microsoft.Windows.ApplicationModel.Resources.dll"
    "${WINUI_FoundationRoot}/${WINUI_ExternalRuntimePrefix}-${WINUI_NATIVE_ARCH}/native/MRM.dll"
    "${WINUI_WinUIDetailsRoot}/runtimes/win10-${WINUI_NATIVE_ARCH}/native/Microsoft.UI.Xaml.Internal.dll"
    "${WINUI_WinUIDetailsRoot}/runtimes/win10-${WINUI_NATIVE_ARCH}/native/WinUIEdit.dll"
    "${WINUI_FrameworkUdkRoot}/runtimes/win10-${WINUI_NATIVE_ARCH}/native/Microsoft.Internal.FrameworkUdk.dll"
)
foreach(_extension IN ITEMS dll pri)
    set(_charts_file "${WINUI_WinUIDetailsRoot}/runtimes/win10-${WINUI_NATIVE_ARCH}/native/Microsoft.UI.Xaml.Controls.Charts.${_extension}")
    if(EXISTS "${_charts_file}")
        list(APPEND _external_files "${_charts_file}")
    endif()
endforeach()
set(_ixp_runtime
    "${WINUI_IxpRoot}/${WINUI_ExternalRuntimePrefix}-${WINUI_NATIVE_ARCH}/native"
)
set(_ixp_names
    CoreMessagingXP.dll
    dcompi.dll
    dwmcorei.dll
    DwmSceneI.dll
    marshal.dll
    Microsoft.DirectManipulation.dll
    Microsoft.Graphics.Display.dll
    Microsoft.InputStateManager.dll
    Microsoft.UI.Composition.OSSupport.dll
    Microsoft.UI.Designer.dll
    Microsoft.UI.dll
    Microsoft.UI.Input.dll
    Microsoft.UI.Windowing.Core.dll
    Microsoft.UI.Windowing.dll
    wuceffectsi.dll
)
set(_ixp_files)
foreach(_name IN LISTS _ixp_names)
    list(APPEND _ixp_files "${_ixp_runtime}/${_name}")
endforeach()
set(_assets
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Acrylic/Assets/NoiseAsset_256X256_PNG.png"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/MapControl/map.html"
)
winui_collect_stage_files(
    _localized_files
    "${WINUI_LocalizationRoot}/LocalizedResources/BuildOutput/Temp/localizationResources"
    RECURSE
    REQUIRED
    PATTERNS "*.mui"
)

function(winui_add_product_manifests)
    set(_root "${_product_root}/manifests")
    set(_manifest "${_root}/AppxManifest.xml")
    set(_fragment "${_root}/package.appxfragment")
    set(_script
        "${WINUI_REPOSITORY_ROOT}/build/cmake/scripts/GenerateProductManifests.ps1"
    )
    add_custom_command(
        OUTPUT "${_manifest}" "${_fragment}"
        COMMAND
            WinUI::PowerShell
            -NoLogo
            -NoProfile
            -NonInteractive
            -ExecutionPolicy Bypass
            -File "${_script}"
            -Template "${CMAKE_CURRENT_SOURCE_DIR}/AppxManifest.xml"
            -Registrations "${_metadata_public_registration}"
            -Manifest "${_manifest}"
            -Fragment "${_fragment}"
        DEPENDS
            ProductMetadata
            "${CMAKE_CURRENT_SOURCE_DIR}/AppxManifest.xml"
            "${_metadata_public_registration}"
            "${_script}"
        VERBATIM
    )
    add_custom_target(
        ProductManifests
        DEPENDS "${_manifest}" "${_fragment}"
    )
    add_dependencies(ProductManifests ProductMetadata)
    set_property(TARGET ProductManifests PROPERTY
        WINUI_PRODUCT_MANIFEST "${_manifest}"
    )
    set_property(TARGET ProductManifests PROPERTY
        WINUI_PRODUCT_APPX_FRAGMENT "${_fragment}"
    )
endfunction()

function(winui_add_product_support)
    set(_root "${_product_root}/bin")
    set(_files
        "${WINUI_VCToolsRedistDir}/vc_redist.${WINUI_NATIVE_ARCH}.exe|TestDependencies/crt/vc_redist.${WINUI_NATIVE_ARCH}.exe"
        "${WINUI_REPOSITORY_ROOT}/build/WinUITest.cer|TestDependencies/WinUITest.cer"
        "${WINUI_REPOSITORY_ROOT}/.tools/${WINUI_BUILD_ARCH}/dotnet-windowsdesktop-runtime-installer.exe|TestDependencies/dotnet-windowsdesktop-runtime-installer.exe"
        "${WINUI_TaefRoot}/lib/Microsoft.VisualStudio.TestPlatform.TestExecutor.WinRTCore.winmd|Taef/Microsoft.VisualStudio.TestPlatform.TestExecutor.WinRTCore.winmd"
    )
    foreach(_group IN ITEMS CRT OpenMP)
        winui_collect_stage_files(
            _group_files
            "${WINUI_VCToolsRedistDir}/onecore/${WINUI_NATIVE_ARCH}/${WINUI_VCToolsRedistFamily}.${_group}"
            REQUIRED
            DESTINATION "TestDependencies/crt"
            PATTERNS "*.dll"
        )
        list(APPEND _files ${_group_files})
    endforeach()
    winui_collect_stage_files(
        _taef_files
        "${WINUI_TaefRoot}/build/Binaries/${WINUI_NATIVE_ARCH}"
        REQUIRED
        DESTINATION Taef
        PATTERNS "*"
    )
    winui_collect_stage_files(
        _taef_managed_files
        "${WINUI_TaefRoot}/build/Binaries/${WINUI_NATIVE_ARCH}/NetFx4.5"
        REQUIRED
        DESTINATION "Taef/NetFx4.5"
        PATTERNS "*"
    )
    list(APPEND _files ${_taef_files} ${_taef_managed_files})

    winui_add_file_stage(ProductSupport
        DESTINATION "${_root}"
        FILES ${_files}
    )
    set_property(TARGET ProductSupport PROPERTY
        WINUI_PRODUCT_SUPPORT_ROOT "${_root}"
    )
endfunction()

function(winui_add_product_binplace)
    set(_root "${_product_root}/binplace")
    set(_files
        "$<TARGET_FILE:MicrosoftUIXaml>|Product/Microsoft.ui.xaml.dll"
        "$<TARGET_FILE:MicrosoftUIXamlControls>|Product/Microsoft.UI.Xaml.Controls.dll"
        "$<TARGET_FILE:MicrosoftUIXamlPhone>|Product/Microsoft.UI.Xaml.Phone.dll"
        "$<TARGET_FILE:MicrosoftUIXamlControlsTabular>|Product/Microsoft.UI.Xaml.Controls.Tabular.dll"
        "$<TARGET_FILE:ProductResourcesCommon>|Product/Microsoft.ui.xaml.resources.common.dll"
        "$<TARGET_FILE:ProductResources19H1>|Product/Microsoft.ui.xaml.resources.19h1.dll"
        "${_controls_pri}|Product/Microsoft.UI.Xaml.Controls.pri"
        "${_tabular_pri}|Product/Microsoft.UI.Xaml.Controls.Tabular.pri"
        "${_projection_root}/Microsoft.WinUI.pdb|Symbols/Product/Microsoft.WinUI.pdb"
        "$<TARGET_FILE:MicrosoftUIXamlMui>|Product/en-us/Microsoft.ui.xaml.dll.mui"
        "$<TARGET_FILE:MicrosoftUIXamlPhoneMui>|Product/en-us/Microsoft.UI.Xaml.Phone.dll.mui"
    )
    set(_target_artifacts
        "MicrosoftUIXaml|$<TARGET_PDB_FILE:MicrosoftUIXaml>|Symbols/Product/Microsoft.ui.xaml.pdb"
        "MicrosoftUIXamlControls|$<TARGET_PDB_FILE:MicrosoftUIXamlControls>|Symbols/Product/Microsoft.UI.Xaml.Controls.pdb"
        "MicrosoftUIXamlPhone|$<TARGET_PDB_FILE:MicrosoftUIXamlPhone>|Symbols/Product/Microsoft.UI.Xaml.Phone.pdb"
        "MicrosoftUIXamlControlsTabular|$<TARGET_PDB_FILE:MicrosoftUIXamlControlsTabular>|Symbols/Product/Microsoft.UI.Xaml.Controls.Tabular.pdb"
        "GenXbf|$<TARGET_PDB_FILE:GenXbf>|Symbols/Product/GenXbf.pdb"
    )
    _winui_product_append_flat(_files Product ${_external_files})
    _winui_product_append_flat(_files Product ${_ixp_files})
    _winui_product_append_tree(_files Product ${_localized_files})
    _winui_product_append_flat(_files Product ${_metadata_layout})
    cmake_path(GET _projection_assembly FILENAME _projection_name)
    list(APPEND _files
        "${_projection_assembly}|Product/${_projection_name}"
        "${_genxbf_dll}|Product/GenericXaml/GenXbf.dll"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/themes/generic.xaml|Product/GenericXaml/generic.xaml"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/themes/generic.xaml|Test/GenericXaml/generic.xaml"
    )
    foreach(_dll IN LISTS _genxbf_dlls)
        cmake_path(GET _dll PARENT_PATH _directory)
        cmake_path(GET _directory FILENAME _architecture)
        list(APPEND _files "${_dll}|GenXBF/${_architecture}/GenXbf.dll")
    endforeach()
    _winui_product_append_flat(
        _files
        "Product/Microsoft.UI.Xaml/Assets"
        ${_assets}
    )
    _winui_product_append_flat(
        _files
        "Test/GenericXaml/split"
        ${_mux_split_xaml}
    )
    list(APPEND _files
        "${_compiler_obj}/interop/Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.dll|Product/Microsoft.UI.Xaml.Markup.Compiler.Executable/Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.dll"
        "${_compiler_obj}/io/Microsoft.UI.Xaml.Markup.Compiler.IO.dll|Product/Microsoft.UI.Xaml.Markup.Compiler.Executable/Microsoft.UI.Xaml.Markup.Compiler.IO.dll"
        "${_compiler_obj}/executable/XamlCompiler.exe|Product/Microsoft.UI.Xaml.Markup.Compiler.Executable/XamlCompiler.exe"
        "${_compiler_obj}/task-net472/Microsoft.UI.Xaml.Markup.Compiler.dll|Product/Microsoft.UI.Xaml.Markup.Compiler/net472/Microsoft.UI.Xaml.Markup.Compiler.dll"
        "${_compiler_obj}/task-net8/Microsoft.UI.Xaml.Markup.Compiler.dll|Product/Microsoft.UI.Xaml.Markup.Compiler/net8.0/Microsoft.UI.Xaml.Markup.Compiler.dll"
        "${_compiler_obj}/interop/Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.pdb|Symbols/Product/Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.pdb"
        "${_compiler_obj}/io/Microsoft.UI.Xaml.Markup.Compiler.IO.pdb|Symbols/Product/Microsoft.UI.Xaml.Markup.Compiler.IO.pdb"
        "${_compiler_obj}/executable/XamlCompiler.pdb|Symbols/Product/XamlCompiler.pdb"
        "${_compiler_obj}/task-net472/Microsoft.UI.Xaml.Markup.Compiler.pdb|Symbols/Product/net472/Microsoft.UI.Xaml.Markup.Compiler.pdb"
        "${_compiler_obj}/task-net8/Microsoft.UI.Xaml.Markup.Compiler.pdb|Symbols/Product/net8.0/Microsoft.UI.Xaml.Markup.Compiler.pdb"
    )

    _winui_product_get_property(
        _support_root
        ProductSupport
        WINUI_PRODUCT_SUPPORT_ROOT
    )
    _winui_product_get_property(
        _support_outputs
        ProductSupport
        WINUI_STAGE_OUTPUTS
    )
    string(LENGTH "${_support_root}/" _support_prefix_length)
    foreach(_source IN LISTS _support_outputs)
        string(
            SUBSTRING
            "${_source}"
            "${_support_prefix_length}"
            -1
            _relative
        )
        list(APPEND _files "${_source}|${_relative}")
    endforeach()

    winui_add_file_stage(ProductBinplace
        DESTINATION "${_root}"
        FILES ${_files}
        TARGET_ARTIFACTS ${_target_artifacts}
        TARGET_DEPENDS
            ${_native_targets}
            GenXbf
            MicrosoftUIXamlMui
            MicrosoftUIXamlPhoneMui
            ProductGenXbf
            ProductMetadata
            ProductProjection
            ProductSupport
            ProductXaml
            XamlCompiler
    )
endfunction()

function(winui_add_product_package_layout)
    _winui_product_get_property(
        _manifest
        ProductManifests
        WINUI_PRODUCT_MANIFEST
    )
    _winui_product_get_property(
        _fragment
        ProductManifests
        WINUI_PRODUCT_APPX_FRAGMENT
    )

    set(_root "${_product_root}/PackageRoot")
    set(_files)
    foreach(_runtime IN ITEMS
        "runtimes/win10-${WINUI_NATIVE_ARCH}/native"
        "runtimes-framework/win-${WINUI_NATIVE_ARCH}/native"
    )
        list(APPEND _files
            "$<TARGET_FILE:MicrosoftUIXaml>|${_runtime}/Microsoft.ui.xaml.dll"
            "$<TARGET_FILE:MicrosoftUIXamlControls>|${_runtime}/Microsoft.UI.Xaml.Controls.dll"
            "$<TARGET_FILE:MicrosoftUIXamlPhone>|${_runtime}/Microsoft.UI.Xaml.Phone.dll"
            "$<TARGET_FILE:MicrosoftUIXamlControlsTabular>|${_runtime}/Microsoft.UI.Xaml.Controls.Tabular.dll"
            "$<TARGET_FILE:ProductResourcesCommon>|${_runtime}/Microsoft.ui.xaml.resources.common.dll"
            "$<TARGET_FILE:ProductResources19H1>|${_runtime}/Microsoft.ui.xaml.resources.19h1.dll"
            "${_controls_pri}|${_runtime}/Microsoft.UI.Xaml.Controls.pri"
            "${_tabular_pri}|${_runtime}/Microsoft.UI.Xaml.Controls.Tabular.pri"
            "$<TARGET_FILE:MicrosoftUIXamlMui>|${_runtime}/en-us/Microsoft.ui.xaml.dll.mui"
            "$<TARGET_FILE:MicrosoftUIXamlPhoneMui>|${_runtime}/en-us/Microsoft.UI.Xaml.Phone.dll.mui"
        )
        _winui_product_append_flat(_files "${_runtime}" ${_external_files})
        _winui_product_append_flat(_files "${_runtime}" ${_ixp_files})
        _winui_product_append_tree(
            _files
            "${_runtime}"
            ${_localized_files}
        )
        _winui_product_append_flat(
            _files
            "${_runtime}/Microsoft.UI.Xaml/Assets"
            ${_assets}
        )
    endforeach()

    _winui_product_append_flat(_files "lib/uap10.0" ${_metadata_layout})
    cmake_path(GET _projection_assembly FILENAME _projection_name)
    list(APPEND _files
        "${_projection_assembly}|lib/${WINUI_WindowsAppSdkTargetFrameworkMoniker}/${_projection_name}"
        "${_package_xaml}|lib/uap10.0/Microsoft.UI/Themes/generic.xaml"
        "${_package_xaml}|lib/${WINUI_WindowsAppSdkTargetFrameworkMoniker}/Microsoft.WinUI/Themes/generic.xaml"
    )
    winui_collect_stage_files(
        _mrt_projection
        "${WINUI_FoundationRoot}/lib/${WINUI_WindowsAppSdkTargetFrameworkMoniker}"
        REQUIRED
        PATTERNS "*.dll"
    )
    _winui_product_append_tree(
        _files
        "lib/${WINUI_WindowsAppSdkTargetFrameworkMoniker}"
        ${_mrt_projection}
    )

    foreach(_name IN ITEMS
        microsoft.ui.xaml.hosting.referencetracker
        microsoft.ui.xaml.media.dxinterop
        microsoft.ui.xaml.window
    )
        list(APPEND _files
            "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/com/inc/${_name}.h|include/${_name}.h"
            "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/idl/com/${_name}.idl|include/${_name}.idl"
        )
    endforeach()
    list(APPEND _files
        "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/diagnostics/inc/xamlom.winui.h|include/xamlom.winui.h"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/xamlDiagnostics/idl/XamlOM.WinUI.idl|include/XamlOM.WinUI.idl"
        "${_manifest}|AppxManifest.xml"
        "${_fragment}|package.appxfragment"
        "${_metadata_private_registration}|build/LiftedWinRTClassRegistrations.xml"
    )
    foreach(_dll IN LISTS _genxbf_dlls)
        cmake_path(GET _dll PARENT_PATH _directory)
        cmake_path(GET _directory FILENAME _architecture)
        list(APPEND _files "${_dll}|tools/${_architecture}/GenXbf.dll")
    endforeach()
    set(_compiler_net472
        Microsoft.UI.Xaml.Markup.Compiler.dll
        Microsoft.UI.Xaml.Markup.Compiler.IO.dll
        Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.dll
        XamlCompiler.exe
        XamlCompiler.exe.config
        Microsoft.Build.dll
        Microsoft.Build.Framework.dll
        Microsoft.Build.Utilities.Core.dll
        Microsoft.Bcl.AsyncInterfaces.dll
        System.Buffers.dll
        System.Collections.Immutable.dll
        System.Memory.dll
        System.Numerics.Vectors.dll
        System.Reflection.Metadata.dll
        System.Runtime.CompilerServices.Unsafe.dll
        System.Text.Encodings.Web.dll
        System.Text.Json.dll
        System.Threading.Tasks.Dataflow.dll
        System.Threading.Tasks.Extensions.dll
    )
    foreach(_name IN LISTS _compiler_net472)
        list(APPEND _files
            "${_compiler_stage}/net472/${_name}|tools/net472/${_name}"
        )
    endforeach()
    set(_compiler_net8
        Microsoft.UI.Xaml.Markup.Compiler.dll
        Microsoft.UI.Xaml.Markup.Compiler.IO.dll
        Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.dll
        System.Text.Json.dll
        Microsoft.Bcl.AsyncInterfaces.dll
        System.Text.Encodings.Web.dll
        System.Runtime.CompilerServices.Unsafe.dll
    )
    foreach(_name IN LISTS _compiler_net8)
        list(APPEND _files
            "${_compiler_stage}/net8.0/${_name}|tools/net8.0/${_name}"
        )
    endforeach()
    list(APPEND _files
        "${WINUI_REPOSITORY_ROOT}/src/XamlCompiler/Exe/NOTICE.txt|tools/NOTICE.txt"
    )

    winui_collect_stage_files(
        _compiler_targets
        "${WINUI_REPOSITORY_ROOT}/src/XamlCompiler/Targets"
        REQUIRED
        PATTERNS "*"
    )
    _winui_product_append_tree(_files build ${_compiler_targets})
    foreach(_folder IN ITEMS "" native cmake)
        set(_source "${CMAKE_CURRENT_SOURCE_DIR}/build")
        set(_destination build)
        if(_folder)
            cmake_path(APPEND _source "${_folder}")
            cmake_path(APPEND _destination "${_folder}")
        endif()
        winui_collect_stage_files(
            _build_files
            "${_source}"
            REQUIRED
            PATTERNS "*"
        )
        _winui_product_append_tree(
            _files
            "${_destination}"
            ${_build_files}
        )
    endforeach()
    winui_collect_stage_files(
        _mrt_targets
        "${WINUI_FoundationRoot}/build"
        REQUIRED
        PATTERNS "*.targets"
    )
    _winui_product_append_tree(_files build ${_mrt_targets})

    foreach(_name IN ITEMS Microsoft.WinUI Microsoft.UI.Text Microsoft.UI.Xaml)
        list(APPEND _files
            "${CMAKE_CURRENT_SOURCE_DIR}/Intellisense/generated/${_name}.xml|Intellisense/${_name}.xml"
        )
    endforeach()
    list(APPEND _files
        "${CMAKE_CURRENT_SOURCE_DIR}/license.txt|license.txt"
        "${WINUI_ProductComponentLicense}|ComponentNuGet/license.txt"
        "${WINUI_REPOSITORY_ROOT}/build/nuspecs/NOTICE.txt|ComponentNuGet/NOTICE.txt"
    )

    winui_add_file_stage(ProductPackageLayout
        DESTINATION "${_root}"
        FILES ${_files}
        TARGET_DEPENDS
            ${_native_targets}
            MicrosoftUIXamlMui
            MicrosoftUIXamlPhoneMui
            ProductGenXbf
            ProductManifests
            ProductMetadata
            ProductProjection
            ProductXaml
            XamlCompiler
    )
    set_property(TARGET ProductPackageLayout PROPERTY
        WINUI_PRODUCT_PACKAGE_ROOT "${_root}"
    )
endfunction()

function(winui_add_product)
    add_custom_target(ProductLayout)
    add_dependencies(
        ProductLayout
        ProductBinplace
        ProductPackageLayout
        ProductMetadata
        ProductProjection
        ProductXaml
        ProductXbf
        XamlCompiler
    )

    _winui_product_get_property(
        _package_root
        ProductPackageLayout
        WINUI_PRODUCT_PACKAGE_ROOT
    )
    cmake_path(NATIVE_PATH _package_root _package_root)
    set(_script
        "${WINUI_REPOSITORY_ROOT}/build/nuspecs/build-nupkg.ps1"
    )
    set(_arguments
        -Nuspec Microsoft.WindowsAppSDK.WinUI.nuspec
        -VersionOverride "${WINUI_ProductPackageVersion}"
        -PackageRoot "${_package_root}"
        -OutputDir "${WINUI_REPOSITORY_ROOT}/PackageStore"
        -InstallPackage
    )
    list(APPEND _arguments -UseDependencyOverrides)

    add_custom_target(ProductPackageInstall
        COMMAND
            "${CMAKE_COMMAND}" -E env --unset=PSModulePath
            "$<TARGET_FILE:WinUI::PowerShell>"
            -NoLogo
            -NoProfile
            -NonInteractive
            -ExecutionPolicy Bypass
            -File "${_script}"
            ${_arguments}
        DEPENDS
            "${_script}"
            "${WINUI_REPOSITORY_ROOT}/build/nuspecs/Microsoft.WindowsAppSDK.WinUI.nuspec"
            "${WINUI_REPOSITORY_ROOT}/eng/versions.props"
            "${WINUI_REPOSITORY_ROOT}/NuGet.config"
        WORKING_DIRECTORY "${WINUI_REPOSITORY_ROOT}"
        VERBATIM
    )
    add_dependencies(ProductPackageInstall ProductLayout)

    add_custom_target(Product ALL)
    add_dependencies(Product ProductPackageInstall)
endfunction()

winui_add_product_manifests()
winui_add_product_support()
winui_add_product_binplace()
winui_add_product_package_layout()
winui_add_product()
