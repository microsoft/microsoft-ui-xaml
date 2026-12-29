# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ElementsExceptPch STATIC
    ../AdaptiveTrigger.cpp
)
add_library(WinUI::ElementsExceptPch ALIAS ElementsExceptPch)

winui_configure_core_product_target(
    ElementsExceptPch
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(ElementsExceptPch PRIVATE precomp.h)
