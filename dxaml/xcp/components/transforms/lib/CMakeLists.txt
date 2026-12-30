# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Transforms
    OUTPUT_NAME Microsoft.UI.Xaml.Transforms
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
    SOURCES
        ../WinRTExpressionConversionContext.cpp
        ../Transform.cpp
        ../TranslateTransform.cpp
        ../RotateTransform.cpp
        ../ScaleTransform.cpp
        ../SkewTransform.cpp
        ../MatrixTransform.cpp
        ../CompositeTransform.cpp
        ../TransformGroup.cpp
        ../XamlLocalTransformBuilder.cpp
        ../WinRTLocalExpressionBuilder.cpp
        ../HitTestParams.cpp
        ../Projection.cpp
        ../PlaneProjection.cpp
        ../Matrix3DProjection.cpp
        ../Transform3D.cpp
        ../PerspectiveTransform3D.cpp
        ../CompositeTransform3D.cpp
        ../TransformCollection.cpp
)
