// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class GeometryCoverageIntegrationTests : public WEX::TestClass<GeometryCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(GeometryCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyPathDataMiniLanguageBoundsAndParseErrors)
        TEST_METHOD_PROPERTY(L"Description", L"Path data strings with Q/T/S curves, relative and implicit commands and commands after Z produce the expected figures and bounds; malformed strings and commands before M fail to load.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyTransformedGeometryBoundsForEverySegmentType)
        TEST_METHOD_PROPERTY(L"Description", L"Geometry.Bounds of path geometries with every segment type (including multi-batch poly segments and degenerate arcs) and of a LineGeometry follow the translated and rotated Geometry.Transform.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyShapeStretchTransformAndStrokeHitTesting)
        TEST_METHOD_PROPERTY(L"Description", L"Shape.GeometryTransform maps the natural bounds into the stroke-inset size for every Stretch mode and aspect ratio; stretched strokes and zero-thickness strokes hit-test correctly.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyGeneralTransformBetweenSiblingsAndProjections)
        TEST_METHOD_PROPERTY(L"Description", L"TransformToVisual between siblings through a PlaneProjection maps points and round-trips through Inverse; a singular render transform under a projection and points beyond the projection horizon give finite results.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPathArcRadiiNumberFormats)
        TEST_METHOD_PROPERTY(L"Description", L"Arc radii in path data accept decimals, signed exponents, three digit exponents and more than nine integer or fraction digits, and keep the parsed sizes; a signed radius fails to load.")
    END_TEST_METHOD()
};

} } } } } }
