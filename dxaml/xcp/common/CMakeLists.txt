# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(Common STATIC
    xuriutils.cpp
    stdlib.cpp
)
add_library(WinUI::Common ALIAS Common)

winui_configure_core_product_target(Common)
target_precompile_headers(Common PRIVATE precomp.hpp)

set_target_properties(Common PROPERTIES OUTPUT_NAME common)
winui_set_target_output_directory(Common "dxaml\\xcp\\common")
