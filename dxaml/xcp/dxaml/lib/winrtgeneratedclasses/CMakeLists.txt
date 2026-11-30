# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtGeneratedClasses STATIC
    Boxes.g.cpp
    Aggregate.g.cpp
)
add_library(WinUI::WinrtGeneratedClasses ALIAS WinrtGeneratedClasses)

winui_configure_winrt_product_target(WinrtGeneratedClasses)
target_precompile_headers(WinrtGeneratedClasses REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtGeneratedClasses PROPERTIES OUTPUT_NAME "wrtdxamlgeneratedclasses")
winui_set_target_output_directory(WinrtGeneratedClasses "dxaml\\xcp\\dxaml\\lib\\winrtgeneratedclasses")
