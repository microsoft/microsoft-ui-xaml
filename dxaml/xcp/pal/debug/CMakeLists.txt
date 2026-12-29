# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(PALDebug STATIC
    memory.cpp
    monitor.cpp
    precomp.h
)
add_library(WinUI::PALDebug ALIAS PALDebug)

winui_configure_core_bootstrap_target(PALDebug)
target_precompile_headers(
    PALDebug
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/precomp.h"
)

set_target_properties(PALDebug PROPERTIES
    COMPILE_PDB_NAME PALDebug
    OUTPUT_NAME PALDebug
)
winui_set_target_output_directory(PALDebug dxaml/xcp/pal/debug)
