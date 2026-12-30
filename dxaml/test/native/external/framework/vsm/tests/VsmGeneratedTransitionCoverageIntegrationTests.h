// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Vsm {

    class VsmGeneratedTransitionCoverageIntegrationTests : public WEX::TestClass<VsmGeneratedTransitionCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VsmGeneratedTransitionCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionToKeyFrameStateAnimatesToFirstKeyFrame)
            TEST_METHOD_PROPERTY(L"Description", L"A generated transition into a state whose storyboard uses double, point and color key frame animations moves the properties to the first key frame value of each animation (immediately for dependent properties, gradually for independent ones), and the state's own storyboard takes over when the transition ends.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionLeavingPointAndColorAnimationsReturnsToBaseValues)
            TEST_METHOD_PROPERTY(L"Description", L"A generated transition into a state with point and color animations moves the properties toward their To values, and a transition back to a state without them moves them back to the base values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionWithPointSettersAppliesAndRestoresPointValue)
            TEST_METHOD_PROPERTY(L"Description", L"A generated transition into a state with a point setter applies the point value immediately, and a transition back to a state without the setter restores the base value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionIgnoresEmptyKeyFrameAnimation)
            TEST_METHOD_PROPERTY(L"Description", L"A generated transition into a state with a key frame animation that has no key frames succeeds and leaves the animated property at its base value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionEasingFunctionShapesIndependentAnimations)
            TEST_METHOD_PROPERTY(L"Description", L"VisualTransition.GeneratedEasingFunction shapes the generated opacity and color animations: with a strong ease-out the values are well ahead of the linear progress shortly after the transition starts.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyVisualTransitionStoryboardDurationDecidesWhetherTransitionIsInstant)
            TEST_METHOD_PROPERTY(L"Description", L"A VisualTransition whose storyboard has a zero duration (also with AutoReverse) or a repeat count of zero completes the state change synchronously; one with a non-zero Duration, AutoReverse, a RepeatBehavior of Forever, of a duration or of a huge count of a tiny duration, or a Forever Duration with an animation, does not complete synchronously.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGoToCurrentStateWithoutTransitionsStopsInfiniteStateStoryboard)
            TEST_METHOD_PROPERTY(L"Description", L"Going to the current state without transitions stops a state storyboard that repeats forever, so the animated property returns to its base value and stays there.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionRunsTransitionStoryboardIntoStateWithThemeAnimation)
            TEST_METHOD_PROPERTY(L"Description", L"A generated transition into a state whose storyboard holds a FadeOutThemeAnimation, with a VisualTransition whose own storyboard animates a color, runs the transition's color animation toward its To value and completes into the destination state.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionIgnoresStateDoubleAnimationWithoutValues)
            TEST_METHOD_PROPERTY(L"Description", L"A generated transition into a state whose storyboard has a double animation without From and To leaves the animated property at its base value during the transition, while the other animation of the state still moves toward its To value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGeneratedTransitionLeavingCompletedPointSetterStateRestoresBaseValue)
            TEST_METHOD_PROPERTY(L"Description", L"After a generated transition into a state with a point setter has completed, a generated transition back to a state without the setter moves the point property back to its base value, and the group reaches the destination state when that transition ends.")
        END_TEST_METHOD()
    };

} } } } } }
