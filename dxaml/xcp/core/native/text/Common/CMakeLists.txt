# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(NativeTextCommon STATIC
    D2DTextDrawingContext.cpp
    SharedWicBitmap.cpp
    TextHelpers.cpp
    WinTextCore.cpp
)
add_library(WinUI::NativeTextCommon ALIAS NativeTextCommon)

winui_configure_core_product_target(NativeTextCommon)
target_precompile_headers(NativeTextCommon PRIVATE precomp.h)
target_include_directories(NativeTextCommon PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/RichTextServices/xcp"
)

set_target_properties(NativeTextCommon PROPERTIES OUTPUT_NAME "Native.Text.Common")
winui_set_target_output_directory(NativeTextCommon "dxaml\\xcp\\core\\native\\text\\Common")
