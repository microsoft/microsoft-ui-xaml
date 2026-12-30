# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ProductDynamicMetadata STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/metadata/Activators.g.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/metadata/DynamicMetadata.g.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/metadata/SimplePropertiesCommon.g.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/metadata/ReflectionAPI.cpp
)
add_library(WinUI::ProductDynamicMetadata ALIAS ProductDynamicMetadata)

winui_configure_core_product_target(ProductDynamicMetadata)
target_compile_options(ProductDynamicMetadata PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/bigobj>"
)
target_precompile_headers(ProductDynamicMetadata PRIVATE precomp.h)

set_target_properties(ProductDynamicMetadata PROPERTIES OUTPUT_NAME "dynamicmetadata")
winui_set_target_output_directory(ProductDynamicMetadata "dxaml\\xcp\\core\\metadata\\dynamic")
