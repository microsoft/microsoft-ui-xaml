# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(ContentRoot
    OUTPUT_NAME Microsoft.UI.Xaml.ContentRoot
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/XboxUtility/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/input/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/KeyboardAccelerator/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/qualifiers/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/OneCoreTransforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/native/text/Controls"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/controls/generated"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
    SOURCES
        ../ContentRootCoordinator.cpp
        ../ContentRoot.cpp
        ../InputManager.cpp
        ../KeyboardInputProcessor.cpp
        ../PointerInputProcessor.cpp
        ../InputPaneProcessor.cpp
        ../InputDeviceCache.cpp
        ../ActivationManager.cpp
        ../FocusAdapter.cpp
        ../FocusManagerCoreWindowAdapter.cpp
        ../FocusManagerXamlIslandAdapter.cpp
        ../ContentRootEventListener.cpp
        ../ContextMenuProcessor.cpp
        ../DragDropProcessor.cpp
)
