// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class ShapeLayoutCoverageIntegrationTests : public WEX::TestClass<ShapeLayoutCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(ShapeLayoutCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyDashedRectangleStrokeBoundsStopWhereNoDashTouchesTheSide)
        TEST_METHOD_PROPERTY(L"Description", L"The rendered bounds of a dashed rectangle outline are widened by the pen only when a dash touches every side: with dashes longer than a side, the side that falls into a gap does not widen them, while short dashes and a solid pen widen them on every side.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyRectangleAndEllipseStretchModesShapeTheHitTestArea)
        TEST_METHOD_PROPERTY(L"Description", L"A Rectangle and an Ellipse with an explicit size hit test only inside the area their Stretch mode gives them: the full size for Fill, the largest square (or circle) at the origin for Uniform, a square (or circle) of the larger side for UniformToFill, and nothing for None.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyRectangleAndEllipseUniformToFillMeasureUsesTheLargerBoundedDimension)
        TEST_METHOD_PROPERTY(L"Description", L"An unsized Rectangle or Ellipse with Stretch=UniformToFill is a square of the larger bounded dimension in a Grid cell, a square of the bounded dimension of a StackPanel, and as large as its explicit size (empty if unset) when nothing bounds it, while the other stretch modes stay empty.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPathStretchSizesInBoundedAndUnboundedContainers)
        TEST_METHOD_PROPERTY(L"Description", L"An unsized Path with Fill, Uniform, UniformToFill and None stretch takes the size its stretch mode derives from a Grid cell or from a StackPanel with one unbounded dimension, whichever of the two scale factors is larger or smaller, and is empty in a Canvas.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPathStretchTransformWhenStrokeThicknessReachesTheSize)
        TEST_METHOD_PROPERTY(L"Description", L"The stretch matrix of a Path whose stroke is as thick as or thicker than its explicit size uses the stroke thickness as the target size, and one of a Path without any size targets the geometry's own bounds inset by half the stroke.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyRectangleNegativeRadiusAndWidePenHitTest)
        TEST_METHOD_PROPERTY(L"Description", L"A negative Rectangle radius rounds the corners like the positive one while the other radius is positive and leaves them square when both are negative, and a pen wider than the rectangle (also dashed longer than it) strokes around the rectangle's full extent.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPathWithoutDataHasNoHitAreaUntilDataIsSet)
        TEST_METHOD_PROPERTY(L"Description", L"A Path without Data hit tests nowhere, even with a fill and a thick stroke; it hit tests inside the geometry once Data is set and nowhere again once Data is cleared.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyShapeFillImageBrushVirtualSurfaceReportsVisibleBounds)
        TEST_METHOD_PROPERTY(L"Description", L"A VirtualSurfaceImageSource painted by a Rectangle's Fill ImageBrush is told the part of the rectangle that is visible in the scroll viewer, which follows the scroll offset.")
    END_TEST_METHOD()
};

} } } } } }
