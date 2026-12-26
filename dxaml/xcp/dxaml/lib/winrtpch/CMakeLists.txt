# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtPch STATIC
    ../ActivationAPI.cpp
)
add_library(WinUI::WinrtPch ALIAS WinrtPch)

winui_configure_winrt_product_target(WinrtPch)
target_precompile_headers(WinrtPch PRIVATE ../precomp.h)
