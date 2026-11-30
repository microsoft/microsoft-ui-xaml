# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtFoundationLightupObjects OBJECT
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DXamlCoreLightup.cpp
)
winui_configure_winrt_product_target(WinrtFoundationLightupObjects)
target_include_directories(WinrtFoundationLightupObjects BEFORE PRIVATE
    "${WINUI_WINDOWS_SDK_INCLUDE}/um"
    "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
    "${WINUI_WINDOWS_SDK_INCLUDE}/winrt"
    "${WINUI_WINDOWS_SDK_INCLUDE}/ucrt"
)
set_target_properties(WinrtFoundationLightupObjects PROPERTIES
    COMPILE_PDB_NAME "wrtdxamlfoundation"
)
winui_set_target_output_directory(
    WinrtFoundationLightupObjects
    "dxaml\\xcp\\dxaml\\lib\\winrtfoundation"
)

add_library(WinrtFoundation STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/JupiterControl.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/JupiterWindow.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/InputSiteAdapter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DXamlInstanceStorage.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/JoltClasses.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/JoltCollections.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyChangedParamsHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CustomProperty.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/UIAffinityReleaseQueue.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DXamlCore.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlOptionalChanges_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlBinaryWriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DependencyObject.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DependencyObjectAbstractionHelpers.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DependencyPropertyHandle.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FrameworkEventArgs.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyPathStep.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyPath.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DependencyObjectPropertyAccess.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/IndexerPropertyAccess.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/IntIndexerPathStep.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MapPropertyAccess.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyAccessPathStep.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/INPCListenerBase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyProviderPropertyAccess.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SourceAccessPathStep.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StringIndexerPathStep.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BindingExpression_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StaticStore.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/xbfxamltypewrapper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MetadataAPI.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ActivationAPI.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ResourceDictionary_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DirectUIXamlQualifiedObject.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlParserCallbacks.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VisualTreeHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlReader.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LayoutInformation.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TemplateBindingExpression.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DirectSourceBindingExpression.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ThemeResourceExpression.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/KeyboardNavigation.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DefaultStyles.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/EffectiveValueEntry.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FrameworkApplication_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/visualstate.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DataTemplateKey_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VisualStateManager_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VisualStateGroup_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StateTriggerBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Window_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/WindowChrome_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/UWPWindowImpl.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DesktopWindowImpl.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/WindowPlacement.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FrameworkViewSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FrameworkView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DependencyPropertyChangedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyMetadata_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DispatcherTimer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Duration_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FontFamily_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ColorDisplayNameHelper_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ThemeGenerator.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FrameworkElement_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ThemeAnimations.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/comModule.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/comTemplateLibrary.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ExternalObjectReference_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/UIElement_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/UIElement_Partial_DragDrop.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Binding_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DefaultValueConverter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DynamicValueConverter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DependencyPropertyProxy_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Setter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Style_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RoutedEvent_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Matrix_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Matrix3D_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/KeyTime_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DebugOutput.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PLMIntegration.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DXamlServices.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TouchHitTestingHandler.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContentManager.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CoreWindowWrapper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/dispatcher.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CollectionViewGroup_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/incrementalloading.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyPathStepDescriptor.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyPathParser.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PropertyPathCommonNames.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Point_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Rect_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Size_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridLength_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PointerRoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PointerPointTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Transition_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ManipulationStartedRoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ManipulationDeltaRoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ManipulationCompletedRoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ManipulationInertiaStartingRoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/KeyRoutedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CharacterReceivedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FocusManager.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CollectionViewSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CollectionView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VectorCollectionView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/IterableCollectionView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CollectionViewManager.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GroupedDataCollectionView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VectorViewCollectionView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Timeline_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BitmapSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AccessKeyManager_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ConnectedAnimationService_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ConnectedAnimation_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ConnectedAnimationConfiguration_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GravityConnectedAnimationConfiguration_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DirectConnectedAnimationConfiguration_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FxCallbacks.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SVGImageSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlIslandRoot_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/KeyboardAccelerator_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GettingFocusEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LosingFocusEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DxamlCoreTestHooks_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextControlFlyoutHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlRoot_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Launcher.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LayoutBoundsChangedHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/WindowedPopupInputSiteAdapter.cpp
    "$<TARGET_OBJECTS:WinrtFoundationLightupObjects>"
)
add_library(WinUI::WinrtFoundation ALIAS WinrtFoundation)

winui_configure_winrt_product_target(WinrtFoundation)
target_precompile_headers(WinrtFoundation REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtFoundation PROPERTIES
    OUTPUT_NAME "wrtdxamlfoundation"
)
winui_set_target_output_directory(WinrtFoundation "dxaml\\xcp\\dxaml\\lib\\winrtfoundation")
