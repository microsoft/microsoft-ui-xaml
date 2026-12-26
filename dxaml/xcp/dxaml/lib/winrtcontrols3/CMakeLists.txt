# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtControls3 STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContainerContentChangingEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StickyHeaderWrapper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextBlock_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RichTextBlock_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RichTextBlockOverflow_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextPointer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextElement_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HyperLink_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/IRawElementProviderSimple_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_Selection.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_Interaction.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_Reorder.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_DataVirtualization.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_SemanticZoomInformation.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_UIAProperties.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_ContainerPhase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBase_Partial_Serialization.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Brush_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SemanticZoom_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewHeaderItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewHeaderItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/WrapGrid_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CurrentChangingEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BitmapImage_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LinearGradientBrush_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SolidColorBrush_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToggleSwitch_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlIslandRoot_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DesktopWindowXamlSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/WindowsXamlManager_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlSourceFocusNavigationRequest_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlSourceFocusNavigationResult_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TickBar_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToolTip_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToolTipService_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MediaTransportControls_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MediaTransportControlsMPE_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MediaPlayerElement_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MediaPlayerPresenter_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Image_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Shape_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CarouselPanel_Interfaces_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CarouselPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GeneratorPosition_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseHeaderItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseItemPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewItemPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewItemPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/EventCallbacks.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContentDialog_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContentDialogMetadata.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewPersistenceHelper_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemIndexRange_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SplitView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ReversedVector.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ElementSoundPlayer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ElementSoundPlayerService_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlCompositionBrushBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LoadedImageSurface_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/IconSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlUICommand_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StandardUICommand_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CommandingHelpers.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ThemeShadow_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ThemeShadowFactory_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CommandingContainer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarElementContainer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CascadingMenuHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlyoutShowOptions_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CaretBrowsingDialog.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DisplayOrientationHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BitmapIconSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FontIconSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PathIconSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SymbolIconSource_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SystemBackdrop_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/XamlIsland_Partial.cpp
)
add_library(WinUI::WinrtControls3 ALIAS WinrtControls3)

winui_configure_winrt_product_target(WinrtControls3)
target_precompile_headers(WinrtControls3 REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtControls3 PROPERTIES OUTPUT_NAME "wrtdxamlcontrols3")
winui_set_target_output_directory(WinrtControls3 "dxaml\\xcp\\dxaml\\lib\\winrtcontrols3")
