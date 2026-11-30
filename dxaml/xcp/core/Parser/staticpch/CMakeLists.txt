# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ParserStaticPchLibrary STATIC
    ../Parser.cpp
)
add_library(WinUI::ParserStaticPchLibrary ALIAS ParserStaticPchLibrary)

winui_configure_core_bootstrap_target(
    ParserStaticPchLibrary
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(
    ParserStaticPchLibrary
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/precomp.h"
)
