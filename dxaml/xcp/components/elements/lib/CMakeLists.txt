# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Elements
    OUTPUT_NAME Microsoft.UI.Xaml.Elements
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/winrtgeneratedclasses"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/Telemetry/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/valueboxer/inc"
    SOURCES
        ../PropertySetListener.cpp
        ../FacadeAnimationHelper.cpp
        ../FacadeStorage.cpp
        ../FacadeReferenceWrapper.cpp
        ../UIElement.cpp
        ../FrameworkElement.cpp
        ../UIElementRenderWalk.cpp
        ../UIElementLayout.cpp
        ../UIElementHitTesting.cpp
        ../TransitionTarget.cpp
        ../LayoutTransitionElement.cpp
        ../PopupRoot.cpp
        ../Popup.cpp
        ../UIElementSimplePropertiesCallbacks.g.cpp
)
