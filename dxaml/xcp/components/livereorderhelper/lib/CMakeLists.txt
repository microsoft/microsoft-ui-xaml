# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(LiveReorderHelper
    OUTPUT_NAME Microsoft.UI.Xaml.LiveReorderHelper
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/livereorderhelper/inc"
    SOURCES
        LiveReorderHelper.cpp
)
