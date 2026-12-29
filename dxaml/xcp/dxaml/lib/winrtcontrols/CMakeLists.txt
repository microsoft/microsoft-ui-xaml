# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtControls STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarLightDismiss_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBar_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BringIntoViewOptions_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CommandBar_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CommandBarOverflowPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ApplicationBarService_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarButton_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarToggleButton_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarSeparator_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SymbolIcon_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Flyout_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlyoutBase_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlyoutMetadata.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlyoutPresenter_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlipView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlipViewItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyout_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutItemBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutItemBaseCollection_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToggleMenuFlyoutItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SplitMenuFlyoutItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutSubItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContentControl_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Control_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContentPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DatePicker_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Button_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ButtonBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CheckBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HyperLinkButton_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Popup_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PopupRoot_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RangeBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RepeatButton_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PasswordBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RichEditBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextBoxView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToggleButton_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LayoutTransition_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StaggerFunctionBase_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Thumb_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Transform_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/InternalTransform_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RadioButton_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Slider_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TimelineTimer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TimePicker_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Storyboard_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollContentPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RootScrollViewer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollData.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollBar_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsPresenter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsPresenter_IManipulationDataProvider.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsPresenter_IScrollInfo.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsPresenter_ISnapPointsInfo.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsPresenter_IScrollOwner.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsControl_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemCollection_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemContainerGenerator_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DragStartedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DragDeltaEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DragCompletedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SelectionChangedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FullWindowMediaRoot_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextBoxPlaceholderTextHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarLayoutStrategy_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/WrappingLayoutStrategy_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StackingLayoutStrategy_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ContextMenuEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ElevationHelper.cpp
)
add_library(WinUI::WinrtControls ALIAS WinrtControls)

winui_configure_winrt_product_target(WinrtControls)
target_precompile_headers(WinrtControls REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtControls PROPERTIES OUTPUT_NAME "wrtdxamlcontrols")
winui_set_target_output_directory(WinrtControls "dxaml\\xcp\\dxaml\\lib\\winrtcontrols")
