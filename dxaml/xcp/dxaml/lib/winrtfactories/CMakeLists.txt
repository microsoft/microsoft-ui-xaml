# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtFactories STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Factories.g.cpp
)
add_library(WinUI::WinrtFactories ALIAS WinrtFactories)

winui_configure_winrt_product_target(WinrtFactories)
target_precompile_headers(WinrtFactories REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtFactories PROPERTIES OUTPUT_NAME "wrtdxamlfactories")
winui_set_target_output_directory(WinrtFactories "dxaml\\xcp\\dxaml\\lib\\winrtfactories")
