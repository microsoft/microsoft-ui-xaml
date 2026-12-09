# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(WinUri
    OUTPUT_NAME winuri
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/winuri/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/pal/win/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/Inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/common"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/host/win/browserdesktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/UIUtils"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
    SOURCES
        WinURI.cpp
)
