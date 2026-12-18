// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    class GeometryMathBoundaryTests : public WEX::TestClass<GeometryMathBoundaryTests>
    {
    public:
        BEGIN_TEST_CLASS(GeometryMathBoundaryTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyLayoutRoundingSaturatesHugeNegativeOffset)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with layout rounding a negative margin beyond the 32-bit range (horizontal and vertical) yields a finite offset at or below -2147483008 (no wrap toward zero or positive) while the other axis keeps its exact offset, that -1000 and a margin just inside the 32-bit range keep their (float) value, and that the same huge margin without layout rounding keeps its full -3000000000 offset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTinyDashArrayStrokeIsHitTestable)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Line whose StrokeDashArray is a sub-pixel pattern is hit along its whole length inside the stroke and not outside it, and that a 0.004 px square is hit inside a dash of the pattern scaled to the 0.1 px minimum length and not inside its gap, next to a regular dashed Line that is hit on dashes and not in gaps.")
        END_TEST_METHOD()
    };

} } } } } }
