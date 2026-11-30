# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtExceptions STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DiagnosticsInterop.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DateComparer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlPredicate_Partial.cpp
)
add_library(WinUI::WinrtExceptions ALIAS WinrtExceptions)

winui_configure_winrt_product_target(
    WinrtExceptions
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(WinrtExceptions REUSE_FROM WinUI::WinrtExceptPch)

set_target_properties(WinrtExceptions PROPERTIES OUTPUT_NAME "wrtdxamlexceptions")
winui_set_target_output_directory(WinrtExceptions "dxaml\\xcp\\dxaml\\lib\\winrtexcept")
