# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(InputValidation
    OUTPUT_NAME Microsoft.UI.Xaml.Controls.InputValidation
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/controls/InputValidation/inc"
    SOURCES
        ../ValidationCommand.cpp
)
