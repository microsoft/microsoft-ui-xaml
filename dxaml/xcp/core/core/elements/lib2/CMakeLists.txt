# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(Elements2 STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/GridLength.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/GridDefinitions.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/imagesource.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ImageDecodeBoundsFinder.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ItemsControl.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Popup.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ItemsPresenter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ContentControl.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ScrollContentControl.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ContentPresenter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RootVisual.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DependencyPropertyProxy.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Style.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Setter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Viewbox.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Border.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/AutomationEventsHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/AutomationPeer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/UIAPatternProvider.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/FrameworkElementAutomationPeer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TextBlockAutomationPeer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RichTextBlockAutomationPeer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RichTextBlockOverflowAutomationPeer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/VisualState.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/VisualStateGroup.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/LayoutTransition.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/VisualStateManager.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ImageAutomationPeer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/cachemode.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TransitionRoot.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/NullExtension.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DragEventArgs.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SizeChangedEventArgs.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/GeometryGroupSink.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/HitTestHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/PointHitTestHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/PolygonHitTestHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/HitTestingGeometrySink.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/PointHitTestGeometrySink.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/PolygonHitTestGeometrySink.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TransformGeometrySink.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/GeometryBoundsHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/BoundsGeometrySink.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/InputScope.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/FlyoutBase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Flyout.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/MenuFlyout.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/MenuFlyoutSubItem.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SplitMenuFlyoutItem.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/CommandBar.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Button.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/icon.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/FullWindowMediaRoot.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ListViewBaseItemChrome.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ListViewBaseItemSecondaryChrome.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/CalendarView.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/CalendarViewBaseItemChrome.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SizeUtil.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/MultiParentShareableDependencyObject.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/NoParentShareableDependencyObject.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DependencyProperty.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/visualtransitioncompleteddata.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SplitView.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DeferredMapping.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TargetPropertyPath.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/StateTriggerBase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/StateTrigger.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/AdaptiveTrigger.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SoftwareBitmapSource.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SemanticZoom.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ScrollViewer.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ConnectedAnimationRoot.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RenderTargetBitmapWaitExecutor.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/XamlIslandRoot.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/XamlIslandRootCollection.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RangeBase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DeferredElement.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/CWindow.cpp
)
add_library(WinUI::Elements2 ALIAS Elements2)

winui_configure_core_product_target(Elements2)
target_precompile_headers(Elements2 REUSE_FROM WinUI::ElementsPch)

set_target_properties(Elements2 PROPERTIES OUTPUT_NAME elements2)
winui_set_target_output_directory(Elements2 "dxaml\\xcp\\core\\core\\elements\\lib2")
