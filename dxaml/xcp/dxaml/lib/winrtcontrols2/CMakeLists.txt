# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(WinrtControls2 STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewBaseItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/calendarviewitem_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewDayItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewDayItemChangingEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarView_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarView_Partial_Selection.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarView_Partial_Interaction.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarView_Partial_TimeZone.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewGeneratorHost.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewGeneratorHost_DataVirtualization.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewGeneratorMonthViewHost.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewGeneratorMonthViewHost_ContainerPhase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewGeneratorYearViewHost.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarViewGeneratorDecadeViewHost.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/InternalStringCollection.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/TrackableDateCollection.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/calendardatepicker_partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/CalendarDatePickerDateChangedEventArgs_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Hub_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Hub_Partial_DesktopOnly.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HubSection_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HubSection_Partial_DesktopOnly.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/HubSectionCollection_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Selector_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Selection.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/SelectorItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ListBoxItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBox_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBoxLightDismiss_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ComboBoxItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GroupItem_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/GroupStyle_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/UserControl_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/Panel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/StackPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VirtualizingPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/OrientedVirtualizingPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VirtualizingStackPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VariableSizedWrapGrid_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/VariableSizedWrapGrid_OccupancyMap.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BuildTreeService_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/BudgetManager_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_IICM_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_IICG2_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_ICTCP_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_IItemsLookupAndIPaginatedPanel.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_SnapPoints.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsWrapGrid_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ItemsStackPanel_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_WindowManagement_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_ViewportManagement_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_ContainerMapper_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_CacheManager_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_LayoutDataInfoProvider.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_CollectionIterator_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_Interaction_Partial.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_StickyHeaders.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_ContainerContentChangingIterator.cpp
)
add_library(WinUI::WinrtControls2 ALIAS WinrtControls2)

winui_configure_winrt_product_target(WinrtControls2)
target_precompile_headers(WinrtControls2 REUSE_FROM WinUI::WinrtPch)

set_target_properties(WinrtControls2 PROPERTIES OUTPUT_NAME "wrtdxamlcontrols2")
winui_set_target_output_directory(WinrtControls2 "dxaml\\xcp\\dxaml\\lib\\winrtcontrols2")
