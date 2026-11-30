# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(UIUtils STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/UIUtils/BrowserDesktopUIUtils.cpp
)
add_library(WinUI::UIUtils ALIAS UIUtils)

winui_configure_winrt_product_target(UIUtils)

set_target_properties(UIUtils PROPERTIES OUTPUT_NAME "uiutils")
winui_set_target_output_directory(UIUtils "dxaml\\xcp\\win\\UIUtils\\winrt")
