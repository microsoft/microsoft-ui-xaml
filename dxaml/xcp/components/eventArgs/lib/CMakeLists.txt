# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(EventArgs
    OUTPUT_NAME Microsoft.UI.Xaml.EventArgs
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/eventArgs/inc"
    SOURCES
        ../ValidationErrorEventArgs.cpp
        ../HasValidationErrorsChangedEventArgs.cpp
)
