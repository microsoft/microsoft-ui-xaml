// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class EllipseCoverageIntegrationTests : public WEX::TestClass<EllipseCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(EllipseCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(UniformToFillEllipseMeasuresAgainstEveryAvailableSizeShape)
        TEST_METHOD_PROPERTY(L"Description", L"An Ellipse with Stretch=UniformToFill is zero sized with unbounded space, square with the smaller bound when one axis is unbounded, and sized by the larger bound (then clipped to the available size) when both are bounded.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(UniformToFillEllipseMeasuredOutsideTheTreeWithOneUnboundedSideIsASquare)
        TEST_METHOD_PROPERTY(L"Description", L"A UniformToFill Ellipse in a StackPanel that is not in the tree, measured by the panel with one side unbounded, measures without an error to a square of the bounded side, for an unbounded width (horizontal panel) and for an unbounded height (vertical panel).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EllipseGeometryBoundsFollowScaleTranslateAndRotateTransforms)
        TEST_METHOD_PROPERTY(L"Description", L"EllipseGeometry.Bounds is the ellipse extent, mapped through scale and translate transforms directly and through the general path for rotations, regardless of the sign of the radii.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EllipseGeometryNegativeRadiiRenderLikePositiveRadii)
        TEST_METHOD_PROPERTY(L"Description", L"A dashed stroke around an EllipseGeometry renders pixel for pixel the same with a negative RadiusX, a negative RadiusY or both negative as with positive radii, so the sign of a radius changes neither the shape nor where the dashes start.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EllipseGeometryDashedStrokeHitTestingIgnoresTheSignOfTheRadii)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a dashed stroke around an EllipseGeometry finds the single dash at the same place, starting at the right end and running along the same way, whatever the signs of the radii are.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EllipseGeometryFillHitTestingHonorsRadiiAndTransforms)
        TEST_METHOD_PROPERTY(L"Description", L"A filled Path with an EllipseGeometry is hit only inside the ellipse; a zero radius, or a non-invertible geometry transform, is never hit; translated and scaled geometry transforms move and stretch the hit area.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(StrokedEllipseGeometryWithoutFillAreaIsHitOnlyOnItsStroke)
        TEST_METHOD_PROPERTY(L"Description", L"A filled and stroked Path whose EllipseGeometry has no fill area (a zero RadiusX, or a geometry transform that collapses the x axis) is hit on the stroke around the collapsed outline and not where the fill of the ellipse would be.")
    END_TEST_METHOD()
};

} } } } } }
