# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(CoreInput STATIC
    KeyboardEventArgs.cpp
    CharacterReceivedEventArgs.cpp
    DirectManipulationServiceSharedState.cpp
    DMContent.cpp
    DMViewport.cpp
    DMDeferredRelease.cpp
    InputManagerDMViewportEventHandler.cpp
    InputServices.cpp
    FrameworkInputViewHandler.cpp
    RoutedEventArgs.cpp
    BringIntoViewHandler.cpp
    PointerEventArgs.cpp
    InputPointEventArgs.cpp
    ManipulationEventArgs.cpp
    InputPaneHandler.cpp
    ParametricCurve.cpp
    FocusedElementRemovedEventArgs.cpp
    KeyTipManager.cpp
    InteractionManager.cpp
    GettingFocusEventArgs.cpp
    LosingFocusEventArgs.cpp
    NoFocusCandidateFoundEventArgs.cpp
    CKeyboardAcceleratorInvokedEventArgs.cpp
    CKeyboardAccelerator.cpp
    FocusManagerLostFocusEventArgs.cpp
    FocusManagerGotFocusEventArgs.cpp
)
add_library(WinUI::CoreInput ALIAS CoreInput)

winui_configure_core_product_target(CoreInput)
target_precompile_headers(CoreInput PRIVATE precomp.h)

set_target_properties(CoreInput PROPERTIES OUTPUT_NAME "Input")
winui_set_target_output_directory(CoreInput "dxaml\\xcp\\core\\input")
