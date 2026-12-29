# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(CoreElements STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/brush.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SolidColorBrush.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/tilebrush.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/imagebrush.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/mediabase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/imagebase.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ImageSurfaceWrapper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TiledSurface.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/panel.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/canvas.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Control.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/UIElement.g.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/depends.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DefaultValues.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ellipse.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/figure.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/framework.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/geometry.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Glyphs.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/gradient.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/line.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/path.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/perspectiveplane.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/polygon.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/polyline.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/rectangle.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TouchableRectangle.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/WriteableBitmap.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SurfaceImageSource.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/VirtualSurfaceimageSource.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RelativePanel.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RenderTargetBitmapRoot.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RenderTargetBitmap.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RenderTargetElement.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SwapChainElement.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SwapChainBackgroundPanel.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SwapChainPanel.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/segment.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/shape.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/StaggerFunctions.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/simple.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Enums.g.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Template.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Type.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TemplateContent.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TemplateBindingExtension.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Binding.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TemplateNamescope.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/transforms.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/transform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/CompositeTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/MatrixTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/RotateTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ScaleTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SkewTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TransformGroup.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TranslateTransform.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/TransitionTarget.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/uielement.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/ValidationErrorVisual.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/DeferredKeys.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/StackPanel.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/Grid.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/AccessKeyEvents.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/XamlCompositionBrush.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/SvgImageSource.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/BringIntoViewRequestedEventArgs.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/layoutelement.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/frameworkelementex.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/core/elements/panelex.cpp
)
add_library(WinUI::CoreElements ALIAS CoreElements)

winui_configure_core_product_target(CoreElements)
target_precompile_headers(CoreElements REUSE_FROM WinUI::ElementsPch)

set_target_properties(CoreElements PROPERTIES OUTPUT_NAME elements)
winui_set_target_output_directory(CoreElements "dxaml\\xcp\\core\\core\\elements\\lib")
