# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtExceptPch STATIC
    pch.cpp
)
add_library(WinUI::WinrtExceptPch ALIAS WinrtExceptPch)

winui_configure_winrt_product_target(
    WinrtExceptPch
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(WinrtExceptPch PRIVATE ../precomp.h)

set_target_properties(WinrtExceptPch PROPERTIES OUTPUT_NAME "wrtdxamlpch.excep")
winui_set_target_output_directory(WinrtExceptPch "dxaml\\xcp\\dxaml\\lib\\winrtpchexcept")
