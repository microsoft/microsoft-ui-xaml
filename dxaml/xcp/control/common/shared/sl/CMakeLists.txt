# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ControlBase STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared/ResourceManager.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared/ControlBase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared/FrameCounter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared/AbortableAsyncDownload.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared/AsyncDownloadRequestManager.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/common/shared/DownloadRequest.cpp
)
add_library(WinUI::ControlBase ALIAS ControlBase)

winui_configure_core_product_target(ControlBase)
target_precompile_headers(ControlBase PRIVATE ../precomp.h)

set_target_properties(ControlBase PROPERTIES OUTPUT_NAME "controlBase")
winui_set_target_output_directory(ControlBase "dxaml\\xcp\\control\\common\\shared\\sl")
