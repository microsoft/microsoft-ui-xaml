# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(InputPane STATIC
    ../FrameworkInputPaneOneCore.cpp
)
add_library(WinUI::InputPane ALIAS InputPane)

winui_configure_native_target(InputPane)
target_link_libraries(InputPane PRIVATE WinUI::ComponentPchContext)
target_include_directories(InputPane BEFORE PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pch"
    ../inc
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/OneCoreTransforms/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/browserdesktop"
)
target_precompile_headers(
    InputPane
    PRIVATE
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/pch/precomp.h"
)
target_compile_definitions(InputPane PRIVATE _ATL_STATIC_REGISTRY)

set_target_properties(InputPane PROPERTIES
    COMPILE_PDB_NAME Microsoft.UI.Xaml.InputPane
    OUTPUT_NAME Microsoft.UI.Xaml.InputPane
)
winui_set_target_output_directory(
    InputPane
    dxaml/xcp/components/inputpane/lib
)
