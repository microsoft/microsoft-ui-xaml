// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class AnimationTimingCoverageIntegrationTests : public WEX::TestClass<AnimationTimingCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(AnimationTimingCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyDurationHelperArithmeticAndComparison)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies DurationHelper Add, Subtract, Compare, Equals, GetHasTimeSpan and FromTimeSpan over Automatic, Forever and TimeSpan operands, including equal, zero and one-tick TimeSpans.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyStoryboardGetCurrentTime)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies Storyboard.GetCurrentTime before Begin, after paused SeekAlignedToLastTick and Seek, after SkipToFill, and for a zero-duration storyboard.")
        TEST_METHOD_PROPERTY(L"BVT", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyColorKeyFrameSplineAndEasingInterpolation)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies brush colors animated by SplineColorKeyFrame and EasingColorKeyFrame (cubic EaseIn, EaseOut and no easing) match the key spline and easing formulas at seeked times.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifySplineColorKeyFrameWithoutKeySpline)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies a SplineColorKeyFrame whose KeySpline is cleared stays between its neighbouring key frame values inside its segment, reaches its own value at its KeyTime and holds the last key frame value at the end.")
    END_TEST_METHOD()
};

} } } } } }
