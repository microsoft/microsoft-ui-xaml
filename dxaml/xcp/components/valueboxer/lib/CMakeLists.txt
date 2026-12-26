# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(ValueBoxer
    OUTPUT_NAME Microsoft.UI.Xaml.ValueBoxer
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/text/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
    SOURCES
        CValueBoxer.cpp
        IValueBoxer.cpp
        Value.cpp
)
