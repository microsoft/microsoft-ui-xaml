# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

cmake_minimum_required(VERSION 3.31.6)

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/build/cmake")

include(WinUIBuild)
winui_initialize_configurations()

project(WinUI LANGUAGES C CXX RC)

include(WinUIGeneration)
include(WinUIImports)
include(WinUIManaged)
include(WinUINative)
include(WinUIPgo)
include(WinUIResources)
include(WinUILayout)

winui_initialize_build()
winui_initialize_native_policy()
winui_initialize_generation()
winui_initialize_imported_dependencies()
winui_initialize_imported_generation_tools()
winui_initialize_managed()
winui_initialize_imported_managed_tools()
winui_add_product_version()
winui_add_source_revision()
winui_add_pgo()

add_subdirectory(dxaml)
add_subdirectory(controls)
add_subdirectory(MergedWinMD)
add_subdirectory(src)
add_subdirectory(dxaml/xcp/dxaml/dllsrv/winrt/res)
add_subdirectory(controls/dev/dll/ProductResources)
add_subdirectory(controls/dev/dll-tabular/ProductResources)
add_subdirectory(packaging)

add_custom_target(NativeProduct DEPENDS Mux Phone Muxc Tabular)
add_custom_target(ProductResources DEPENDS
    ProductResourcesCommon
    ProductResources19H1
    ProductResourcesControlsPri
    ProductResourcesTabularPri
)
