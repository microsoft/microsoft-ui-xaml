# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtAutomation STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HyperlinkAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarLightDismissAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBoxLightDismissAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FrameworkElementAutomationPeer_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PasswordBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TextBlockAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RichTextBlockAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RichTextBlockOverflowAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ButtonBaseAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RepeatButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ThumbAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToggleButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToggleSwitchAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RadioButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CheckBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RangeBaseAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SliderAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SeekSliderAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollBarAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HyperlinkButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsControlAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SelectorAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlipViewAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollViewerAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListBoxItemDataAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListBoxItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseItemDataAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewItemDataAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewItemDataAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlipViewItemDataAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlipViewItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SelectorItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBoxItemDataAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBoxItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SemanticZoomAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ImageAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GroupItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AppBarToggleButtonAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MediaPlayerElementAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MediaTransportControlsAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToolTipAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PopupRootAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/PopupAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/RichEditBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FlyoutPresenterAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/DatePickerAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TimePickerAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HubAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HubSectionAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutPresenterAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/MenuFlyoutSubItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ToggleMenuFlyoutItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SplitMenuFlyoutItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GridViewHeaderItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewBaseHeaderItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListViewHeaderItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FaceplateContentPresenterAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AutoSuggestBoxAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarScrollViewerAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewBaseItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewDayItemAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AutomationAnnotation_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AutomationPeerAnnotation_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SplitViewPaneAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SplitViewLightDismissAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/LandmarkTargetAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarDatePickerAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/FullWindowMediaRootAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ScrollItemAdapter_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/NamedContainerAutomationPeer_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/AccessKeyStringBuilder.cpp
)
add_library(WinUI::WinrtAutomation ALIAS WinrtAutomation)

winui_configure_winrt_product_target(WinrtAutomation)
target_precompile_headers(WinrtAutomation REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtAutomation PROPERTIES OUTPUT_NAME "wrtdxamlautomation")
winui_set_target_output_directory(WinrtAutomation "dxaml\\xcp\\dxaml\\lib\\winrtautomation")
