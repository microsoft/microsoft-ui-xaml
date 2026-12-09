# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ParserRuntime STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/binaryformatobjectwriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterRuntime.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlNativeRuntime.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/xamlmanagedruntime.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlSchemaContextRuntime.cpp
)
add_library(WinUI::ParserRuntime ALIAS ParserRuntime)

winui_configure_core_product_target(
    ParserRuntime
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(ParserRuntime REUSE_FROM WinUI::ProductParserPch)

set_target_properties(ParserRuntime PROPERTIES OUTPUT_NAME "Parser.Runtime")
winui_set_target_output_directory(ParserRuntime "dxaml\\xcp\\core\\parser\\runtime")
