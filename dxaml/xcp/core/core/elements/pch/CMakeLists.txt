# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ElementsPch STATIC
    ../AdaptiveTrigger.cpp
)
add_library(WinUI::ElementsPch ALIAS ElementsPch)

winui_configure_core_product_target(ElementsPch)
target_precompile_headers(ElementsPch PRIVATE precomp.h)
