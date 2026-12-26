# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(ItemIndexRangeHelper
    OUTPUT_NAME Microsoft.UI.Xaml.ItemIndexRangeHelper
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/ItemIndexRangeHelper/inc"
    SOURCES
        ItemIndexRangeHelper.cpp
)
