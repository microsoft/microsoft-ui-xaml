// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    class CoreServicesAnimationIntegrationTests : public WEX::TestClass<CoreServicesAnimationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CoreServicesAnimationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(MalformedTargetPropertyPathsFailBegin)
            TEST_METHOD_PROPERTY(L"Description", L"Storyboard.Begin fails and leaves the storyboard Stopped for malformed Storyboard.TargetProperty paths (missing ')' or ']', wrong closing bracket, negative index, indexer on a non-collection, non-'.' separator, trailing characters, unknown or namespace-prefixed property); no target value or tree changes. The error originated for an unknown property names the path and is a different diagnosis than for a known property of an incompatible type. The matching well-formed paths on the same elements animate.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NullIntermediatePathValuesFailBegin)
            TEST_METHOD_PROPERTY(L"Description", L"Storyboard.Begin fails for a path whose first, later or indexed intermediate value is null, without creating the missing brush or projection; after the app sets the brushes the same paths animate them.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PausedStoryboardIsInactiveWhilePublicStateStaysActive)
            TEST_METHOD_PROPERTY(L"Description", L"The IsStoryboardActive test hook reports a running storyboard active, a paused one inactive (GetCurrentState stays Active, GetCurrentTime is frozen), a resumed one active again (time advances), and a completed (Filling, Completed raised, HoldEnd value) or stopped (Stopped, base value) storyboard inactive.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ParenthesizedOwnPropertyPathAnimatesCustomControlProperty)
            TEST_METHOD_PROPERTY(L"Description", L"A TargetProperty of '(Value)' or 'Value' on a library control (ProgressRing) animates the control's own Value property, Stop restores the base value, and an unknown parenthesized name fails Begin.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WindowIsDrawnAgainAfterHandledAnimationError)
            TEST_METHOD_PROPERTY(L"Description", L"An animation that fails in the middle, because the property refuses the value of a key frame or because a property changed callback of the app throws, raises Application.UnhandledException once. When the app handles it, the rest of the storyboard goes on, and other changes are still drawn.")
            // Unhandled errors are process-wide state; the method runs in its own process.
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RefusedValueKeepsLastValuesOfOtherAnimations)
            TEST_METHOD_PROPERTY(L"Description", L"When a property refuses the value of an animation in the frame in which other animations end, those still set their last value: one of another storyboard on a library control's own property, and one that comes later in the same nested storyboard. The app gets one error for each refused animation.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WindowGetsIdleAfterErrorInLastAnimatedValue)
            TEST_METHOD_PROPERTY(L"Description", L"When a property changed callback of the app throws for the only animated value of a frame, the window still gets idle after the app has handled the error, without a call to the storyboard.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SeekWorksAgainAfterRefusedValue)
            TEST_METHOD_PROPERTY(L"Description", L"Storyboard.SeekAlignedToLastTick fails for a time at which the property refuses the value of the animation. After the app has caught that error, a seek to another time of the same storyboard sets the value of that time.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThrowingCallbacksDoNotHoldBackOtherAnimatedValues)
            TEST_METHOD_PROPERTY(L"Description", L"When property changed callbacks of the app throw for two animated values of one frame, both values are set in that frame. None stays behind in the queue, where values would pile up with every further frame.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StoryboardBegunAgainByThrowingCallbackGoesOn)
            TEST_METHOD_PROPERTY(L"Description", L"A property changed callback of the app begins the storyboard again and the frame fails, either because the same call throws, or because an earlier call has thrown and this one comes from stopping the failed animation. The new run is not stopped and sets its value.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()
    };

} } } } } }