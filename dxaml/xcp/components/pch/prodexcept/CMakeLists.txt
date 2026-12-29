# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ProductionExceptPch STATIC
    ../../com/WeakReference.cpp
)
add_library(WinUI::ProductionExceptPch ALIAS ProductionExceptPch)

winui_configure_native_target(ProductionExceptPch)
winui_set_cxx_exception_policy(ProductionExceptPch FULL)
target_link_libraries(
    ProductionExceptPch
    PRIVATE WinUI::ComponentExceptPchContext
)
target_precompile_headers(
    ProductionExceptPch
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../precomp.h"
)
