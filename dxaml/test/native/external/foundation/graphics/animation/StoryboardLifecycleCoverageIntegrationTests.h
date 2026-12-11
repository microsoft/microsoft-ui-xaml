// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class StoryboardLifecycleCoverageIntegrationTests : public WEX::TestClass<StoryboardLifecycleCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(StoryboardLifecycleCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyNestedStoryboardRejectsControlCallsAndFollowsDelayedParent)
        TEST_METHOD_PROPERTY(L"Description", L"Begin, Pause, Resume, Seek, SeekAlignedToLastTick and Stop on a storyboard nested in another storyboard fail with an invalid-operation error without changing the parent or the nested animation, before and after the delayed parent starts it; the parent drives the nested animation once its delay has passed and stopping the parent undoes it.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyStoryboardPausedAndResumedBeforeBeginStillBegins)
        TEST_METHOD_PROPERTY(L"Description", L"Pause and Resume on a storyboard that was never begun succeed without starting it; a later Begin runs the animation to its end value.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyRunningStoryboardKeepsAdvancingAcrossPauseAndResume)
        TEST_METHOD_PROPERTY(L"Description", L"Resuming a running storyboard changes nothing, a paused one holds its dependent and independent animated values, and resuming it continues them from where they stopped to the end, where it completes once.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDispatcherTimerKeepsTickingAcrossSuspendAndResumeOfAnimations)
        TEST_METHOD_PROPERTY(L"Description", L"A running DispatcherTimer, which the time manager keeps beside the animations, is not paused or stopped by suspending and resuming the animations: it keeps raising Tick before, between and after the suspend and resume.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyFinishedStoryboardCanBePausedAndResumedAndStillBeStopped)
        TEST_METHOD_PROPERTY(L"Description", L"Pausing and resuming a storyboard that has finished and holds its end value succeed and leave it filling at the end value without completing again; stopping it then restores the start value, and it can be begun again.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBareThemeAnimationBaseFromMarkupHasNoTimelinesToBegin)
        TEST_METHOD_PROPERTY(L"Description", L"A ThemeAnimationBase created by its activation factory or from markup reports every interface it lists and its runtime class name, keeps attached property values set on it, and a storyboard that contains one cannot begin because the base class creates no timelines (Begin fails); the storyboard stays stopped.")
    END_TEST_METHOD()
};

} } } } } }
