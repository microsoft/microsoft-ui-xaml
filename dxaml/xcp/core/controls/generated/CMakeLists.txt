# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(CoreControlsGenerated STATIC
    GeneratedClasses.g.cpp
)
add_library(WinUI::CoreControlsGenerated ALIAS CoreControlsGenerated)

winui_configure_core_product_target(CoreControlsGenerated)
target_precompile_headers(CoreControlsGenerated PRIVATE precomp.h)

set_target_properties(CoreControlsGenerated PROPERTIES OUTPUT_NAME "CoreControlsGenerated")
winui_set_target_output_directory(CoreControlsGenerated "dxaml\\xcp\\core\\controls\\generated")
