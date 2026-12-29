# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(VisualStateMachine
    OUTPUT_NAME Microsoft.UI.Xaml.VisualStateMachine
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/objectWriter/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/qualifiers/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/theming/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/vsm/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
    SOURCES
        ../OptimizedVisualStateManagerDataSource.cpp
        ../StandardVisualStateManagerDataSource.cpp
        ../VisualStateManagerActuator.cpp
        ../VisualStateManagerDataSource.cpp
        ../VisualStateGroupContext.cpp
        ../CVisualStateManager2.cpp
        ../DynamicTransitionStoryboardGenerator.cpp
        ../DynamicTimelineHelper.cpp
        ../VisualState.cpp
        ../VisualStateSetterHelper.cpp
        ../VisualStateToken.cpp
        ../DeferredNameScopeEntry.cpp
)
