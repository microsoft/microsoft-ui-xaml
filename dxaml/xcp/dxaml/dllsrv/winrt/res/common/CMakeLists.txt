# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_resource "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Resources.rc")
set_property(SOURCE "${_resource}" APPEND PROPERTY OBJECT_DEPENDS
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WinUIrc.ver"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/nonLocalizedResource.h"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/xcperrorresource.h"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/mediaresource.h"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/agcore.debug/CommonErrors.rc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/images/NineGridFocusGlow.png"
    "${WINUI_PRODUCT_INFO_HEADER}"
    "${WINUI_SOURCE_REVISION_HEADER}"
)

add_library(ProductResourcesCommon MODULE "${_resource}")
target_include_directories(ProductResourcesCommon PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/win/agcore.debug"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
)
winui_configure_resource_only_dll(ProductResourcesCommon
    OUTPUT_DIRECTORY product/resources/common
    OUTPUT_NAME Microsoft.ui.xaml.resources.common
    SXS_TARGET Microsoft.ui.xaml.resources.common.dll
    TARGET_NAME Microsoft.ui.xaml.resources.common
)
add_dependencies(ProductResourcesCommon WinUISourceRevisionHeader)
set_property(TARGET ProductResourcesCommon PROPERTY
    WINUI_PRODUCT_RESOURCE_DLL "$<TARGET_FILE:ProductResourcesCommon>"
)
