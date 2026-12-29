# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(Download STATIC
    download.cpp
)
add_library(WinUI::Download ALIAS Download)

winui_configure_core_product_target(Download)
target_precompile_headers(Download PRIVATE precomp.hpp)

set_target_properties(Download PROPERTIES OUTPUT_NAME "download")
winui_set_target_output_directory(Download "dxaml\\xcp\\control\\download")
