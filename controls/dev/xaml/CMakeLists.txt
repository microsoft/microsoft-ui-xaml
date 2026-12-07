# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_controls_root "${WINUI_REPOSITORY_ROOT}/controls/dev")

set(_controls_style_pages
    "${_controls_root}/RatingControl/RatingControl.xaml"
    "${_controls_root}/InfoBadge/InfoBadge.xaml"
    "${_controls_root}/NavigationView/NavigationView.xaml"
    "${_controls_root}/NavigationView/NavigationBackButton.xaml"
    "${_controls_root}/ColorPicker/ColorPicker.xaml"
    "${_controls_root}/ColorPicker/ColorSpectrum.xaml"
    "${_controls_root}/CommandBarFlyout/CommandBarFlyout.xaml"
    "${_controls_root}/PersonPicture/PersonPicture.xaml"
    "${_controls_root}/PullToRefresh/RefreshContainer/RefreshContainer.xaml"
    "${_controls_root}/PullToRefresh/RefreshVisualizer/RefreshVisualizer.xaml"
    "${_controls_root}/MenuBar/MenuBar.xaml"
    "${_controls_root}/MenuBar/MenuBarItem.xaml"
    "${_controls_root}/TreeView/TreeView.xaml"
    "${_controls_root}/TreeView/TreeViewItem.xaml"
    "${_controls_root}/ScrollView/ScrollView.xaml"
    "${_controls_root}/ItemsView/ItemsView.xaml"
    "${_controls_root}/SwipeControl/SwipeControl.xaml"
    "${_controls_root}/TwoPaneView/TwoPaneView.xaml"
    "${_controls_root}/SplitButton/SplitButton.xaml"
    "${_controls_root}/DropDownButton/DropDownButton.xaml"
    "${_controls_root}/RadioButtons/RadioButtons.xaml"
    "${_controls_root}/RadioButtons/RadioButton.xaml"
    "${_controls_root}/TeachingTip/TeachingTip.xaml"
    "${_controls_root}/TabView/TabView.xaml"
    "${_controls_root}/ProgressBar/ProgressBar.xaml"
    "${_controls_root}/ProgressRing/ProgressRing.xaml"
    "${_controls_root}/NumberBox/NumberBox.xaml"
    "${_controls_root}/Expander/Expander.xaml"
    "${_controls_root}/PagerControl/PagerControl.xaml"
    "${_controls_root}/InfoBar/InfoBar.xaml"
    "${_controls_root}/Breadcrumb/BreadcrumbBar.xaml"
    "${_controls_root}/PipsPager/PipsPager.xaml"
    "${_controls_root}/ImageIcon/ImageIcon.xaml"
    "${_controls_root}/ItemContainer/ItemContainer.xaml"
    "${_controls_root}/AnnotatedScrollBar/AnnotatedScrollBar.xaml"
    "${_controls_root}/MapControl/MapControl.xaml"
    "${_controls_root}/SelectorBar/SelectorBar.xaml"
    "${_controls_root}/TitleBar/TitleBar.xaml"
    "${_controls_root}/InkToolbar/InkToolbar.xaml"
)

set(_controls_theme_pages
    "${_controls_root}/CommonStyles/Common_themeresources.xaml"
    "${_controls_root}/CommonStyles/Common_themeresources_any.xaml"
    "${_controls_root}/CommonStyles/Deprecated_themeresources_any.xaml"
    "${_controls_root}/CommonStyles/RichEditBox_themeresources.xaml"
    "${_controls_root}/CommonStyles/PasswordBox_themeresources.xaml"
    "${_controls_root}/CommonStyles/TextBox_themeresources.xaml"
    "${_controls_root}/CommonStyles/MenuFlyout_themeresources.xaml"
    "${_controls_root}/Materials/Acrylic/AcrylicBrush_themeresources.xaml"
    "${_controls_root}/Materials/Reveal/RevealBrush_themeresources.xaml"
    "${_controls_root}/CommonStyles/Deprecated_themeresources.xaml"
    "${_controls_root}/CommonStyles/Hyperlink_themeresources.xaml"
    "${_controls_root}/CommonStyles/HyperlinkButton_themeresources.xaml"
    "${_controls_root}/CommonStyles/RadioButton_themeresources.xaml"
    "${_controls_root}/CommonStyles/AppBarButton_themeresources.xaml"
    "${_controls_root}/CommonStyles/AppBarSeparator_themeresources.xaml"
    "${_controls_root}/CommonStyles/AppBarToggleButton_themeresources.xaml"
    "${_controls_root}/CommonStyles/ListBox_themeresources.xaml"
    "${_controls_root}/CommonStyles/ToggleSwitch_themeresources.xaml"
    "${_controls_root}/CommonStyles/CommandBar_themeresources.xaml"
    "${_controls_root}/CommonStyles/GridViewItem_themeresources.xaml"
    "${_controls_root}/CommonStyles/ListViewItem_themeresources.xaml"
    "${_controls_root}/CommonStyles/TextBlock_themeresources.xaml"
    "${_controls_root}/CommonStyles/TextBlock_themeresources_v2.5.xaml"
    "${_controls_root}/CommonStyles/FlyoutPresenter_themeresources.xaml"
    "${_controls_root}/CommonStyles/Button_themeresources.xaml"
    "${_controls_root}/CommonStyles/ToggleButton_themeresources.xaml"
    "${_controls_root}/CommonStyles/CornerRadius_themeresources.xaml"
    "${_controls_root}/CommonStyles/MediaTransportControls_themeresources.xaml"
    "${_controls_root}/CommonStyles/RepeatButton_themeresources.xaml"
    "${_controls_root}/CommonStyles/CalendarDatePicker_themeresources.xaml"
    "${_controls_root}/CommonStyles/CalendarView_themeresources.xaml"
    "${_controls_root}/CommonStyles/CheckBox_themeresources.xaml"
    "${_controls_root}/CommonStyles/ContentDialog_themeresources.xaml"
    "${_controls_root}/CommonStyles/DatePicker_themeresources.xaml"
    "${_controls_root}/CommonStyles/DateTimePickerFlyout_themeresources.xaml"
    "${_controls_root}/CommonStyles/FlipView_themeresources.xaml"
    "${_controls_root}/CommonStyles/FlipViewItem_themeresources.xaml"
    "${_controls_root}/CommonStyles/Pivot_themeresources.xaml"
    "${_controls_root}/CommonStyles/ScrollBar_themeresources.xaml"
    "${_controls_root}/CommonStyles/ScrollViewer_themeresources.xaml"
    "${_controls_root}/CommonStyles/Slider_themeresources.xaml"
    "${_controls_root}/CommonStyles/TimePicker_themeresources.xaml"
    "${_controls_root}/CommonStyles/ToolTip_themeresources.xaml"
    "${_controls_root}/RatingControl/RatingControl_themeresources.xaml"
    "${_controls_root}/InfoBadge/InfoBadge_themeresources.xaml"
    "${_controls_root}/NavigationView/NavigationView_themeresources.xaml"
    "${_controls_root}/NavigationView/NavigationBackButton.xaml"
    "${_controls_root}/NavigationView/NavigationBackButton_themeresources.xaml"
    "${_controls_root}/ColorPicker/ColorPicker_themeresources.xaml"
    "${_controls_root}/CommandBarFlyout/CommandBarFlyout_themeresources.xaml"
    "${_controls_root}/PersonPicture/PersonPicture_themeresources.xaml"
    "${_controls_root}/PullToRefresh/RefreshContainer/RefreshContainer_themeresources.xaml"
    "${_controls_root}/PullToRefresh/RefreshVisualizer/RefreshVisualizer_themeresources.xaml"
    "${_controls_root}/MenuBar/MenuBar_themeresources.xaml"
    "${_controls_root}/TreeView/TreeView_themeresources.xaml"
    "${_controls_root}/ScrollView/ScrollView_themeresources.xaml"
    "${_controls_root}/ItemsView/ItemsView_themeresources.xaml"
    "${_controls_root}/SwipeControl/SwipeControl_themeresources.xaml"
    "${_controls_root}/SplitButton/SplitButton_themeresources.xaml"
    "${_controls_root}/DropDownButton/DropDownButton_themeresources.xaml"
    "${_controls_root}/RadioButtons/RadioButtons_themeresources.xaml"
    "${_controls_root}/TeachingTip/TeachingTip_themeresources.xaml"
    "${_controls_root}/RadioMenuFlyoutItem/RadioMenuFlyoutItem_themeresources.xaml"
    "${_controls_root}/TabView/TabView_themeresources.xaml"
    "${_controls_root}/AutoSuggestBox/AutoSuggestBox_themeresources.xaml"
    "${_controls_root}/ComboBox/ComboBox_themeresources.xaml"
    "${_controls_root}/SplitView/SplitView_themeresources.xaml"
    "${_controls_root}/ProgressBar/ProgressBar_themeresources.xaml"
    "${_controls_root}/ProgressRing/ProgressRing_themeresources.xaml"
    "${_controls_root}/NumberBox/NumberBox_themeresources.xaml"
    "${_controls_root}/Expander/Expander_themeresources.xaml"
    "${_controls_root}/PagerControl/PagerControl_themeresources.xaml"
    "${_controls_root}/InfoBar/InfoBar_themeresources.xaml"
    "${_controls_root}/Breadcrumb/BreadcrumbBar_themeresources.xaml"
    "${_controls_root}/PipsPager/PipsPager_themeresources.xaml"
    "${_controls_root}/ImageIcon/ImageIcon_themeresources.xaml"
    "${_controls_root}/ItemContainer/ItemContainer_themeresources.xaml"
    "${_controls_root}/AnnotatedScrollBar/AnnotatedScrollBar_themeresources.xaml"
    "${_controls_root}/SelectorBar/SelectorBar_themeresources.xaml"
    "${_controls_root}/TitleBar/TitleBar_themeresources.xaml"
    "${_controls_root}/InkToolbar/InkToolbar_themeresources.xaml"
)

set(_controls_style_perf2026_pages
    "${_controls_root}/RatingControl/RatingControl.xaml"
    "${_controls_root}/InfoBadge/InfoBadge.xaml"
    "${_controls_root}/NavigationView/NavigationView.xaml"
    "${_controls_root}/NavigationView/NavigationBackButton_perf2026.xaml"
    "${_controls_root}/ColorPicker/ColorPicker.xaml"
    "${_controls_root}/ColorPicker/ColorSpectrum.xaml"
    "${_controls_root}/CommandBarFlyout/CommandBarFlyout.xaml"
    "${_controls_root}/PersonPicture/PersonPicture.xaml"
    "${_controls_root}/PullToRefresh/RefreshContainer/RefreshContainer.xaml"
    "${_controls_root}/PullToRefresh/RefreshVisualizer/RefreshVisualizer.xaml"
    "${_controls_root}/MenuBar/MenuBar.xaml"
    "${_controls_root}/MenuBar/MenuBarItem.xaml"
    "${_controls_root}/TreeView/TreeView.xaml"
    "${_controls_root}/TreeView/TreeViewItem.xaml"
    "${_controls_root}/ScrollView/ScrollView_perf2026.xaml"
    "${_controls_root}/ItemsView/ItemsView.xaml"
    "${_controls_root}/SwipeControl/SwipeControl.xaml"
    "${_controls_root}/TwoPaneView/TwoPaneView.xaml"
    "${_controls_root}/SplitButton/SplitButton.xaml"
    "${_controls_root}/DropDownButton/DropDownButton_perf2026.xaml"
    "${_controls_root}/RadioButtons/RadioButtons.xaml"
    "${_controls_root}/RadioButtons/RadioButton.xaml"
    "${_controls_root}/TeachingTip/TeachingTip.xaml"
    "${_controls_root}/TabView/TabView_perf2026.xaml"
    "${_controls_root}/ProgressBar/ProgressBar.xaml"
    "${_controls_root}/ProgressRing/ProgressRing.xaml"
    "${_controls_root}/NumberBox/NumberBox_perf2026.xaml"
    "${_controls_root}/Expander/Expander_perf2026.xaml"
    "${_controls_root}/PagerControl/PagerControl.xaml"
    "${_controls_root}/InfoBar/InfoBar.xaml"
    "${_controls_root}/Breadcrumb/BreadcrumbBar_perf2026.xaml"
    "${_controls_root}/PipsPager/PipsPager.xaml"
    "${_controls_root}/ImageIcon/ImageIcon.xaml"
    "${_controls_root}/ItemContainer/ItemContainer_perf2026.xaml"
    "${_controls_root}/AnnotatedScrollBar/AnnotatedScrollBar.xaml"
    "${_controls_root}/MapControl/MapControl.xaml"
    "${_controls_root}/SelectorBar/SelectorBar_perf2026.xaml"
    "${_controls_root}/TitleBar/TitleBar.xaml"
    "${_controls_root}/InkToolbar/InkToolbar.xaml"
)

set(_controls_theme_perf2026_pages
    "${_controls_root}/CommonStyles/Common_themeresources.xaml"
    "${_controls_root}/CommonStyles/Common_themeresources_any.xaml"
    "${_controls_root}/CommonStyles/Deprecated_themeresources_any.xaml"
    "${_controls_root}/CommonStyles/RichEditBox_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/PasswordBox_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/TextBox_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/MenuFlyout_themeresources_perf2026.xaml"
    "${_controls_root}/Materials/Acrylic/AcrylicBrush_themeresources.xaml"
    "${_controls_root}/Materials/Reveal/RevealBrush_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/Deprecated_themeresources.xaml"
    "${_controls_root}/CommonStyles/Hyperlink_themeresources.xaml"
    "${_controls_root}/CommonStyles/HyperlinkButton_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/RadioButton_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/AppBarButton_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/AppBarSeparator_themeresources.xaml"
    "${_controls_root}/CommonStyles/AppBarToggleButton_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ListBox_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ToggleSwitch_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/CommandBar_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/GridViewItem_themeresources.xaml"
    "${_controls_root}/CommonStyles/ListViewItem_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/TextBlock_themeresources.xaml"
    "${_controls_root}/CommonStyles/TextBlock_themeresources_v2.5.xaml"
    "${_controls_root}/CommonStyles/FlyoutPresenter_themeresources.xaml"
    "${_controls_root}/CommonStyles/Button_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ToggleButton_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/CornerRadius_themeresources.xaml"
    "${_controls_root}/CommonStyles/MediaTransportControls_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/RepeatButton_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/CalendarDatePicker_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/CalendarView_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/CheckBox_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ContentDialog_themeresources.xaml"
    "${_controls_root}/CommonStyles/DatePicker_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/DateTimePickerFlyout_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/FlipView_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/FlipViewItem_themeresources.xaml"
    "${_controls_root}/CommonStyles/Pivot_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ScrollBar_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ScrollViewer_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/Slider_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/TimePicker_themeresources_perf2026.xaml"
    "${_controls_root}/CommonStyles/ToolTip_themeresources.xaml"
    "${_controls_root}/RatingControl/RatingControl_themeresources.xaml"
    "${_controls_root}/InfoBadge/InfoBadge_themeresources.xaml"
    "${_controls_root}/NavigationView/NavigationView_themeresources.xaml"
    "${_controls_root}/NavigationView/NavigationBackButton.xaml"
    "${_controls_root}/NavigationView/NavigationBackButton_themeresources.xaml"
    "${_controls_root}/ColorPicker/ColorPicker_themeresources.xaml"
    "${_controls_root}/CommandBarFlyout/CommandBarFlyout_themeresources_perf2026.xaml"
    "${_controls_root}/PersonPicture/PersonPicture_themeresources.xaml"
    "${_controls_root}/PullToRefresh/RefreshContainer/RefreshContainer_themeresources.xaml"
    "${_controls_root}/PullToRefresh/RefreshVisualizer/RefreshVisualizer_themeresources.xaml"
    "${_controls_root}/MenuBar/MenuBar_themeresources.xaml"
    "${_controls_root}/TreeView/TreeView_themeresources.xaml"
    "${_controls_root}/ScrollView/ScrollView_themeresources.xaml"
    "${_controls_root}/ItemsView/ItemsView_themeresources.xaml"
    "${_controls_root}/SwipeControl/SwipeControl_themeresources.xaml"
    "${_controls_root}/SplitButton/SplitButton_themeresources.xaml"
    "${_controls_root}/DropDownButton/DropDownButton_themeresources.xaml"
    "${_controls_root}/RadioButtons/RadioButtons_themeresources.xaml"
    "${_controls_root}/TeachingTip/TeachingTip_themeresources_perf2026.xaml"
    "${_controls_root}/RadioMenuFlyoutItem/RadioMenuFlyoutItem_themeresources_perf2026.xaml"
    "${_controls_root}/TabView/TabView_themeresources.xaml"
    "${_controls_root}/AutoSuggestBox/AutoSuggestBox_themeresources_perf2026.xaml"
    "${_controls_root}/ComboBox/ComboBox_themeresources_perf2026.xaml"
    "${_controls_root}/SplitView/SplitView_themeresources_perf2026.xaml"
    "${_controls_root}/ProgressBar/ProgressBar_themeresources.xaml"
    "${_controls_root}/ProgressRing/ProgressRing_themeresources.xaml"
    "${_controls_root}/NumberBox/NumberBox_themeresources.xaml"
    "${_controls_root}/Expander/Expander_themeresources_perf2026.xaml"
    "${_controls_root}/PagerControl/PagerControl_themeresources_perf2026.xaml"
    "${_controls_root}/InfoBar/InfoBar_themeresources.xaml"
    "${_controls_root}/Breadcrumb/BreadcrumbBar_themeresources.xaml"
    "${_controls_root}/PipsPager/PipsPager_themeresources_perf2026.xaml"
    "${_controls_root}/ImageIcon/ImageIcon_themeresources.xaml"
    "${_controls_root}/ItemContainer/ItemContainer_themeresources_perf2026.xaml"
    "${_controls_root}/AnnotatedScrollBar/AnnotatedScrollBar_themeresources_perf2026.xaml"
    "${_controls_root}/SelectorBar/SelectorBar_themeresources.xaml"
    "${_controls_root}/TitleBar/TitleBar_themeresources_perf2026.xaml"
    "${_controls_root}/InkToolbar/InkToolbar_themeresources.xaml"
)

set(_controls_compact_pages
    ${_controls_theme_pages}
    "${_controls_root}/dll/DensityStyles/Compact.xaml"
)

set(_tabular_style_pages
    "${_controls_root}/ResizeGripper/ResizeGripper.xaml"
    "${_controls_root}/SortIndicator/SortIndicator.xaml"
    "${_controls_root}/TableView/TableView.xaml"
)
set(_tabular_theme_pages
    "${_controls_root}/CommonStyles/TabularSurfaces_themeresources.xaml"
    "${_controls_root}/ResizeGripper/ResizeGripper_themeresources.xaml"
    "${_controls_root}/SortIndicator/SortIndicator_themeresources.xaml"
    "${_controls_root}/TableView/TableView_themeresources.xaml"
)
set(_tabular_style_perf2026_pages
    "${_controls_root}/ResizeGripper/ResizeGripper.xaml"
    "${_controls_root}/SortIndicator/SortIndicator.xaml"
)
set(_tabular_theme_perf2026_pages
    "${_controls_root}/SortIndicator/SortIndicator_themeresources.xaml"
)

file(TO_CMAKE_PATH "${WINUI_MuxCustomBuildTasksRoot}" _task_root)
set(_task_directory "${_task_root}/build")
file(GLOB _task_inputs
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES FALSE
    "${_task_directory}/*.dll"
)
if(NOT _task_inputs)
    message(FATAL_ERROR
        "Product XAML task directory contains no assemblies: ${_task_directory}"
    )
endif()

set(
    _merge_runner
    "${WINUI_REPOSITORY_ROOT}/build/cmake/scripts/Invoke-ProductXamlMerge.ps1"
)
set(_xaml_root "${WINUI_BUILD_ROOT}/product/xaml")
set(_controls_output "${_xaml_root}/controls")
set(_tabular_output "${_xaml_root}/tabular")

winui_add_product_xaml_merge(ProductMergeXaml-controls
    OUTPUT_DIRECTORY "${_controls_output}"
    OUTPUT_VARIABLE _controls_outputs
    TASK_DIRECTORY "${_task_directory}"
    RUNNER "${_merge_runner}"
    STYLE_PAGES ${_controls_style_pages}
    THEME_PAGES ${_controls_theme_pages}
    STYLE_PERF2026_PAGES ${_controls_style_perf2026_pages}
    THEME_PERF2026_PAGES ${_controls_theme_perf2026_pages}
    COMPACT_PAGES ${_controls_compact_pages}
    TASK_INPUTS ${_task_inputs}
)

winui_add_product_xaml_merge(ProductMergeXaml-tabular
    OUTPUT_DIRECTORY "${_tabular_output}"
    OUTPUT_VARIABLE _tabular_outputs
    TASK_DIRECTORY "${_task_directory}"
    RUNNER "${_merge_runner}"
    REMAP_SCRIPT
        "${_controls_root}/dll-tabular/RemapTabularXamlNamespaces.ps1"
    STYLE_PAGES ${_tabular_style_pages}
    THEME_PAGES ${_tabular_theme_pages}
    STYLE_PERF2026_PAGES ${_tabular_style_perf2026_pages}
    THEME_PERF2026_PAGES ${_tabular_theme_perf2026_pages}
    COMPACT_PAGES ${_tabular_theme_pages}
    TASK_INPUTS ${_task_inputs}
)

add_custom_target(ProductMergeXaml)
add_dependencies(
    ProductMergeXaml
    ProductMergeXaml-controls
    ProductMergeXaml-tabular
)

set(_mux_generic
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/themes/generic.xaml"
)
set(_package_directory "${_xaml_root}/package")
set(_package_output "${_package_directory}/generic.xaml")
set(_package_runner
    "${WINUI_REPOSITORY_ROOT}/controls/tools/GenerateMergedXaml.ps1"
)
set(_package_runner_module
    "${WINUI_REPOSITORY_ROOT}/controls/tools/Utils.psm1"
)
set(_controls_generic "${_controls_output}/generic.xaml")
set(_controls_theme "${_controls_output}/themeresources.xaml")
string(JOIN ";" _package_inputs
    "${_mux_generic}"
    "${_controls_generic}"
    "${_controls_theme}"
)

add_custom_command(
    OUTPUT "${_package_output}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory "${_package_directory}"
    COMMAND
        WinUI::PowerShell
        -NoLogo
        -NoProfile
        -NonInteractive
        -ExecutionPolicy Bypass
        -File "${_package_runner}"
        -XamlFileList "${_package_inputs}"
        -MergedXamlFilePath "${_package_output}"
    DEPENDS
        "${_mux_generic}"
        "${_controls_generic}"
        "${_controls_theme}"
        "${_package_runner}"
        "${_package_runner_module}"
    VERBATIM
)
add_custom_target(ProductPackageXaml DEPENDS "${_package_output}")
add_dependencies(ProductPackageXaml ProductMergeXaml-controls)

add_custom_target(ProductXaml)
add_dependencies(
    ProductXaml
    MuxSplitXaml
    ProductMergeXaml
    ProductPackageXaml
)

add_library(WinUIProductXamlUsage INTERFACE)
add_library(WinUI::ProductXaml ALIAS WinUIProductXamlUsage)
add_dependencies(WinUIProductXamlUsage ProductXaml)
set_property(TARGET WinUIProductXamlUsage PROPERTY
    WINUI_PRODUCT_XAML_ROOT "${_xaml_root}"
)
set_property(TARGET WinUIProductXamlUsage PROPERTY
    WINUI_PRODUCT_XAML_CONTROLS_OUTPUTS "${_controls_outputs}"
)
set_property(TARGET WinUIProductXamlUsage PROPERTY
    WINUI_PRODUCT_XAML_TABULAR_OUTPUTS "${_tabular_outputs}"
)
set_property(TARGET WinUIProductXamlUsage PROPERTY
    WINUI_PRODUCT_XAML_PACKAGE_OUTPUT "${_package_output}"
)
