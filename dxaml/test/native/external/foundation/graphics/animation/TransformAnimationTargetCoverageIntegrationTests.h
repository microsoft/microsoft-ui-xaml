// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class TransformAnimationTargetCoverageIntegrationTests : public WEX::TestClass<TransformAnimationTargetCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(TransformAnimationTargetCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyTransformAnimationsRenderMidwayLikeTheStaticMidValue)
        TEST_METHOD_PROPERTY(L"Description", L"An animation of a transform center, skew angle, rotation center or projection offset that is sought to its middle and paused renders exactly like the same element with the halfway value set statically, and differently from the starting value.")
    END_TEST_METHOD()
    BEGIN_TEST_METHOD(VerifyRunningTransformAnimationsRenderProgressInComposition)
        TEST_METHOD_PROPERTY(L"Description", L"A long animation of the center of a scale transform and of the horizontal angle of a skew transform, neither paused nor sought, makes the render differ visibly from the starting one while the animation is still in its active period.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyEasingCurvesRenderedInCompositionFollowTheirCurves)
        TEST_METHOD_PROPERTY(L"Description", L"A scale animation with each easing function in each easing mode, sought to 50% and to 75% and paused, renders at the width the curve gives, as captured from the composition.")
    END_TEST_METHOD()
    BEGIN_TEST_METHOD(VerifyTransformCenterSkewAndProjectionAnimationsReachFinalState)
        TEST_METHOD_PROPERTY(L"Description", L"Animating the center points of scale, rotate, skew and composite transforms, the skew angles and PlaneProjection.LocalOffsetY ends with the same element bounds as setting the final value directly, and different bounds from the starting value.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDoubleAndColorAnimationByAddsToStartValue)
        TEST_METHOD_PROPERTY(L"Description", L"A DoubleAnimation or ColorAnimation with By but no To ends at the current value plus By, or at From plus By when From is set; color channels add per channel and saturate at 255.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPolynomialPowerAndSineEasingFollowTheirCurves)
        TEST_METHOD_PROPERTY(L"Description", L"Quadratic, Quartic, Quintic, Power and Sine easing functions in EaseIn, EaseOut and EaseInOut modes put an animated transform at the value of their easing curve at a quarter and at half of the animation.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBrushColorAnimationWithResourceParentAndOwnForegroundDescendant)
        TEST_METHOD_PROPERTY(L"Description", L"A ColorAnimation of a brush that is also stored in a ResourceDictionary, and of a Foreground brush whose descendant uses its own Foreground brush, reaches its end color on the animated brush and leaves the descendant's brush unchanged.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDoubleAnimationWithoutFromTakesOverFromAnObjectAnimationOfADoubleProperty)
        TEST_METHOD_PROPERTY(L"Description", L"A DoubleAnimation without From that starts while an object animation holds a double value on ProgressBar.Value continues from that value to its To; stopping both animations gives the property back its own value.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyColorAnimationOfAnotherColorAnimationsToRunsToCompletion)
        TEST_METHOD_PROPERTY(L"Description", L"A ColorAnimation that animates the To value of another ColorAnimation (one with a To value set in code, one with a To value given as a Color object element in markup, and one without) begins and completes, and stopping it gives the animated animation back its own To value (or none).")
    END_TEST_METHOD()
};

} } } } } }
