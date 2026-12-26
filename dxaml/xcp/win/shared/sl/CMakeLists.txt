# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(Shared STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/shared/xcpwindow.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/shared/PendingMessages.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/shared/UIAPatternProviderWrapper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/shared/UIAWindow.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/shared/UIAWrapper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/shared/UIAHostEnvironmentInfo.cpp
)
add_library(WinUI::Shared ALIAS Shared)

winui_configure_core_product_target(Shared)
target_precompile_headers(Shared PRIVATE ../precomp.h)
target_include_directories(Shared SYSTEM PRIVATE
    "${WINUI_TestInProductionRoot}/inc"
    "${WINUI_TestInProductionRoot}/inc/tip"
)
target_compile_definitions(Shared PRIVATE
    ENABLE_UIAUTOMATION
    UNLOADABLE_DELAYLOAD_IMPLEMENTATION
)

set_target_properties(Shared PROPERTIES OUTPUT_NAME "shared")
winui_set_target_output_directory(Shared "dxaml\\xcp\\win\\shared\\sl")
