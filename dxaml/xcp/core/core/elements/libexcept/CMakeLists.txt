# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ElementsExcept STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Resources.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ThemeResourceExtension.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/VisualTransition.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/XamlPredicate.cpp
)
add_library(WinUI::ElementsExcept ALIAS ElementsExcept)

winui_configure_core_product_target(
    ElementsExcept
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(ElementsExcept REUSE_FROM WinUI::ElementsExceptPch)

set_target_properties(ElementsExcept PROPERTIES OUTPUT_NAME "elements.except")
winui_set_target_output_directory(ElementsExcept "dxaml\\xcp\\core\\core\\elements\\libexcept")
