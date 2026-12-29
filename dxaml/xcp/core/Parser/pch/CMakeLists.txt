# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ProductParserPch STATIC
    ../parser.cpp
)
add_library(WinUI::ProductParserPch ALIAS ProductParserPch)

winui_configure_core_product_target(
    ProductParserPch
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(ProductParserPch PRIVATE precomp.h)
