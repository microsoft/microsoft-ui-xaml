// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VsmGeneratedTransitionCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Vsm {

    namespace
    {
        using Common::Guarded::RunOnUIThread;
        using Common::Guarded::WaitForConditionOnUIThread;

        // Each UI tick is about one frame; the longest wait is a transition of about three seconds plus the state's
        // own storyboard of one second.
        const int c_longPollTicks = 1500;

        // A template with one visual state group, a rectangle and its fill brush. The properties the tests watch are
        // the rectangle's Width and RenderTransformOrigin (dependent: values change right away), and its Opacity and
        // the fill color (independent: values change gradually over the transition).
        std::wstring BuildMarkup(const std::wstring& transitions, const std::wstring& states)
        {
            return
                L"<ContentControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"                Width='300' Height='300'>"
                L"  <ContentControl.Template>"
                L"    <ControlTemplate TargetType='ContentControl'>"
                L"      <Grid x:Name='templateRoot'>"
                L"        <VisualStateManager.VisualStateGroups>"
                L"          <VisualStateGroup x:Name='TestStates'>"
                L"            <VisualStateGroup.Transitions>" + transitions + L"</VisualStateGroup.Transitions>"
                + states +
                L"          </VisualStateGroup>"
                L"        </VisualStateManager.VisualStateGroups>"
                L"        <Rectangle x:Name='target' Width='50' Height='50' Opacity='1'>"
                L"          <Rectangle.Fill><SolidColorBrush x:Name='brush' Color='#FF808080'/></Rectangle.Fill>"
                L"        </Rectangle>"
                L"      </Grid>"
                L"    </ControlTemplate>"
                L"  </ContentControl.Template>"
                L"</ContentControl>";
        }

        const wchar_t c_generatedTransition[] = L"<VisualTransition GeneratedDuration='0:0:3'/>";

        const wchar_t c_baseState[] = L"<VisualState x:Name='Base'/>";

        const wchar_t c_keyFramesState[] =
            L"<VisualState x:Name='KeyFrames'>"
            L"  <Storyboard>"
            L"    <DoubleAnimationUsingKeyFrames Storyboard.TargetName='target' Storyboard.TargetProperty='Width' EnableDependentAnimation='True'>"
            L"      <LinearDoubleKeyFrame KeyTime='0:0:0' Value='120'/>"
            L"      <LinearDoubleKeyFrame KeyTime='0:0:1' Value='200'/>"
            L"    </DoubleAnimationUsingKeyFrames>"
            L"    <PointAnimationUsingKeyFrames Storyboard.TargetName='target' Storyboard.TargetProperty='RenderTransformOrigin' EnableDependentAnimation='True'>"
            L"      <LinearPointKeyFrame KeyTime='0:0:0' Value='1,1'/>"
            L"      <LinearPointKeyFrame KeyTime='0:0:1' Value='0.5,0.5'/>"
            L"    </PointAnimationUsingKeyFrames>"
            L"    <ColorAnimationUsingKeyFrames Storyboard.TargetName='brush' Storyboard.TargetProperty='Color'>"
            L"      <LinearColorKeyFrame KeyTime='0:0:0' Value='#FF0000FF'/>"
            L"      <LinearColorKeyFrame KeyTime='0:0:1' Value='#FF008000'/>"
            L"    </ColorAnimationUsingKeyFrames>"
            L"    <DoubleAnimationUsingKeyFrames Storyboard.TargetName='target' Storyboard.TargetProperty='Opacity'>"
            L"      <LinearDoubleKeyFrame KeyTime='0:0:0' Value='0.25'/>"
            L"      <LinearDoubleKeyFrame KeyTime='0:0:1' Value='0.75'/>"
            L"    </DoubleAnimationUsingKeyFrames>"
            L"  </Storyboard>"
            L"</VisualState>";

        const wchar_t c_plainState[] =
            L"<VisualState x:Name='Plain'>"
            L"  <Storyboard>"
            L"    <PointAnimation Storyboard.TargetName='target' Storyboard.TargetProperty='RenderTransformOrigin' To='0,1' Duration='0:0:1' EnableDependentAnimation='True'/>"
            L"    <ColorAnimation Storyboard.TargetName='brush' Storyboard.TargetProperty='Color' To='#FFFF0000' Duration='0:0:1'/>"
            L"  </Storyboard>"
            L"</VisualState>";

        const wchar_t c_pointSetterState[] =
            L"<VisualState x:Name='PointSetter'>"
            L"  <VisualState.Setters><Setter Target='target.RenderTransformOrigin' Value='1,0.5'/></VisualState.Setters>"
            L"</VisualState>";

        const wchar_t c_emptyKeyFramesState[] =
            L"<VisualState x:Name='EmptyKeyFrames'>"
            L"  <Storyboard>"
            L"    <DoubleAnimationUsingKeyFrames Storyboard.TargetName='target' Storyboard.TargetProperty='Opacity'/>"
            L"  </Storyboard>"
            L"</VisualState>";

        struct Harness
        {
            xaml_controls::ContentControl^ control = nullptr;
            xaml_shapes::Rectangle^ target = nullptr;
            xaml_media::SolidColorBrush^ brush = nullptr;
            xaml::VisualStateGroup^ group = nullptr;
            std::shared_ptr<std::atomic<int>> changedCount = std::make_shared<std::atomic<int>>(0);
        };

        struct Sample
        {
            double width = 0;
            double originX = 0;
            double originY = 0;
            double opacity = 0;
            ::Windows::UI::Color color;
        };

        // Finds the parts of the template of h.control and watches the group. Test thread, after the control is laid out.
        void Bind(Harness& h)
        {
            unsigned int groupCount = 0;
            RunOnUIThread([&]()
            {
                auto templateRoot = safe_cast<xaml_controls::Grid^>(xaml_media::VisualTreeHelper::GetChild(h.control, 0));
                h.target = safe_cast<xaml_shapes::Rectangle^>(templateRoot->FindName(L"target"));
                h.brush = safe_cast<xaml_media::SolidColorBrush^>(templateRoot->FindName(L"brush"));
                auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
                groupCount = groups->Size;
                if (groupCount > 0)
                {
                    h.group = groups->GetAt(0);
                    auto changedCount = h.changedCount;
                    h.group->CurrentStateChanged += ref new xaml::VisualStateChangedEventHandler(
                        [changedCount](Platform::Object^, xaml::VisualStateChangedEventArgs^) { ++*changedCount; });
                }
            });
            VERIFY_ARE_EQUAL(1u, groupCount);
            VERIFY_IS_NOT_NULL(h.group);
            VERIFY_IS_NOT_NULL(h.target);
            VERIFY_IS_NOT_NULL(h.brush);
        }

        void Load(Harness& h, const std::wstring& markup)
        {
            RunOnUIThread([&]()
            {
                h.control = safe_cast<xaml_controls::ContentControl^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                TestServices::WindowHelper->WindowContent = h.control;
            });
            TestServices::WindowHelper->WaitForIdle();
            Bind(h);
        }

        // Shows two controls built from the markups one above the other; a and b get the first and the second.
        void LoadPair(Harness& a, Harness& b, const std::wstring& markupA, const std::wstring& markupB)
        {
            RunOnUIThread([&]()
            {
                auto panel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(ref new Platform::String(
                    (L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + markupA + markupB + L"</StackPanel>").c_str())));
                a.control = safe_cast<xaml_controls::ContentControl^>(panel->Children->GetAt(0));
                b.control = safe_cast<xaml_controls::ContentControl^>(panel->Children->GetAt(1));
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();
            Bind(a);
            Bind(b);
        }

        // The name of the current state of the group, empty while it has none. UI thread.
        std::wstring CurrentStateName(const Harness& h)
        {
            auto state = h.group->CurrentState;
            return state != nullptr ? std::wstring(state->Name->Data()) : std::wstring();
        }

        // Stops whatever transition or storyboard is running and releases the objects. Never throws.
        void Release(Harness& h, const wchar_t* idleState)
        {
            try
            {
                RunOnUIThread([&]()
                {
                    try
                    {
                        if (h.control != nullptr)
                        {
                            xaml::VisualStateManager::GoToState(h.control, ref new Platform::String(idleState), false);
                        }
                    }
                    catch (Platform::Exception^) {}
                    h.control = nullptr;
                    h.target = nullptr;
                    h.brush = nullptr;
                    h.group = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the test objects failed.");
            }
        }

        // UI thread.
        Sample Read(const Harness& h)
        {
            Sample s;
            s.width = h.target->Width;
            s.originX = h.target->RenderTransformOrigin.X;
            s.originY = h.target->RenderTransformOrigin.Y;
            s.opacity = h.target->Opacity;
            s.color = h.brush->Color;
            return s;
        }

        Sample ReadOnUIThread(const Harness& h)
        {
            Sample s;
            RunOnUIThread([&]() { s = Read(h); });
            return s;
        }

        void GoToState(Harness& h, const wchar_t* state, bool useTransitions)
        {
            bool succeeded = false;
            RunOnUIThread([&]()
            {
                succeeded = xaml::VisualStateManager::GoToState(h.control, ref new Platform::String(state), useTransitions);
            });
            LOG_OUTPUT(L"GoToState(%s, %d) returned %d", state, useTransitions ? 1 : 0, succeeded ? 1 : 0);
            VERIFY_IS_TRUE(succeeded);
        }

        bool IsColor(::Windows::UI::Color color, unsigned char r, unsigned char g, unsigned char b)
        {
            return color.A == 0xFF && color.R == r && color.G == g && color.B == b;
        }

        void LogSample(const wchar_t* label, const Sample& s)
        {
            LOG_OUTPUT(L"%s: width %.2f, origin (%.3f, %.3f), opacity %.3f, color #%02X%02X%02X%02X", label,
                s.width, s.originX, s.originY, s.opacity, s.color.A, s.color.R, s.color.G, s.color.B);
        }
    }

    bool VsmGeneratedTransitionCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VsmGeneratedTransitionCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool VsmGeneratedTransitionCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionToKeyFrameStateAnimatesToFirstKeyFrame()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        Load(h, BuildMarkup(c_generatedTransition, std::wstring(c_baseState) + c_keyFramesState));
        auto initial = ReadOnUIThread(h);
        LogSample(L"Initial", initial);
        VERIFY_ARE_EQUAL(50.0, initial.width);
        VERIFY_ARE_EQUAL(0.0, initial.originX);
        VERIFY_ARE_EQUAL(0.0, initial.originY);
        VERIFY_ARE_EQUAL(1.0, initial.opacity);
        VERIFY_IS_TRUE(IsColor(initial.color, 0x80, 0x80, 0x80));

        GoToState(h, L"KeyFrames", true);

        LOG_OUTPUT(L"The dependent properties take the first key frame value right away, not the last one.");
        const bool dependentApplied = WaitForConditionOnUIThread([&]()
        {
            auto s = Read(h);
            return s.width == 120.0 && s.originX == 1.0 && s.originY == 1.0;
        });
        VERIFY_IS_TRUE(dependentApplied);

        LOG_OUTPUT(L"The independent properties start moving toward the first key frame values.");
        Sample first;
        const bool moving = WaitForConditionOnUIThread([&]()
        {
            first = Read(h);
            return first.opacity < 0.95 && first.color.G < 0x78;
        });
        LogSample(L"First", first);
        VERIFY_IS_TRUE(moving);

        Sample second;
        const bool movedFurther = WaitForConditionOnUIThread([&]()
        {
            second = Read(h);
            return second.opacity < first.opacity && second.color.G < first.color.G;
        });
        LogSample(L"Second", second);
        VERIFY_IS_TRUE(movedFurther);
        VERIFY_IS_TRUE(second.opacity > 0.25 && first.opacity < 1.0);
        // From gray toward the first key frame color (blue): green and red fall, blue rises. Toward the last one
        // (green) the green channel would not fall.
        VERIFY_IS_TRUE(first.color.G < 0x80 && second.color.G < first.color.G);
        VERIFY_IS_TRUE(first.color.R < 0x80 && second.color.R < first.color.R);
        VERIFY_IS_TRUE(first.color.B > 0x80 && second.color.B >= first.color.B);

        LOG_OUTPUT(L"When the transition ends the state's own storyboard runs to its last key frames.");
        Sample last;
        const bool ended = WaitForConditionOnUIThread([&]()
        {
            last = Read(h);
            return last.width == 200.0 && last.originX == 0.5 && last.originY == 0.5 && last.opacity == 0.75
                && IsColor(last.color, 0x00, 0x80, 0x00);
        }, c_longPollTicks);
        LogSample(L"Last", last);
        VERIFY_IS_TRUE(ended);
        std::wstring currentName;
        RunOnUIThread([&]() { currentName = CurrentStateName(h); });
        VERIFY_ARE_EQUAL(std::wstring(L"KeyFrames"), currentName);
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionLeavingPointAndColorAnimationsReturnsToBaseValues()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        Load(h, BuildMarkup(c_generatedTransition, std::wstring(c_baseState) + c_plainState));

        GoToState(h, L"Plain", true);
        LOG_OUTPUT(L"Into the state: the point jumps to its To value; the color moves toward its To value (red).");
        const bool pointApplied = WaitForConditionOnUIThread([&]()
        {
            auto s = Read(h);
            return s.originX == 0.0 && s.originY == 1.0;
        });
        VERIFY_IS_TRUE(pointApplied);
        Sample toward;
        const bool towardRed = WaitForConditionOnUIThread([&]()
        {
            toward = Read(h);
            return toward.color.R > 0x90;
        });
        LogSample(L"Toward the state's color", toward);
        VERIFY_IS_TRUE(towardRed);
        VERIFY_IS_TRUE(toward.color.G < 0x80 && toward.color.B < 0x80);
        VERIFY_ARE_EQUAL(50.0, toward.width);
        VERIFY_ARE_EQUAL(1.0, toward.opacity);

        LOG_OUTPUT(L"Back to the state without them: the point returns to its base value right away and the color heads back to gray.");
        Sample atRed;
        const bool reachedRed = WaitForConditionOnUIThread([&]()
        {
            atRed = Read(h);
            return IsColor(atRed.color, 0xFF, 0x00, 0x00);
        }, c_longPollTicks);
        LogSample(L"State reached", atRed);
        VERIFY_IS_TRUE(reachedRed);
        GoToState(h, L"Base", true);
        const bool pointRestored = WaitForConditionOnUIThread([&]()
        {
            auto s = Read(h);
            return s.originX == 0.0 && s.originY == 0.0;
        });
        VERIFY_IS_TRUE(pointRestored);
        Sample back;
        const bool towardGray = WaitForConditionOnUIThread([&]()
        {
            back = Read(h);
            return back.color.R < 0xF0 && back.color.G > 0x10;
        });
        LogSample(L"Heading back", back);
        VERIFY_IS_TRUE(towardGray);
        VERIFY_IS_TRUE(back.color.R >= 0x80 && back.color.G <= 0x80 && back.color.B <= 0x80);

        Sample gray;
        const bool restored = WaitForConditionOnUIThread([&]()
        {
            gray = Read(h);
            return IsColor(gray.color, 0x80, 0x80, 0x80);
        }, c_longPollTicks);
        LogSample(L"Base state reached", gray);
        VERIFY_IS_TRUE(restored);
        VERIFY_ARE_EQUAL(0.0, gray.originX);
        VERIFY_ARE_EQUAL(0.0, gray.originY);
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionWithPointSettersAppliesAndRestoresPointValue()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        Load(h, BuildMarkup(c_generatedTransition, std::wstring(c_baseState) + c_pointSetterState));

        GoToState(h, L"PointSetter", true);
        const bool applied = WaitForConditionOnUIThread([&]()
        {
            auto s = Read(h);
            return s.originX == 1.0 && s.originY == 0.5;
        });
        VERIFY_IS_TRUE(applied);
        VERIFY_ARE_EQUAL(0, h.changedCount->load());

        GoToState(h, L"Base", true);
        const bool restored = WaitForConditionOnUIThread([&]()
        {
            auto s = Read(h);
            return s.originX == 0.0 && s.originY == 0.0;
        });
        VERIFY_IS_TRUE(restored);
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionIgnoresEmptyKeyFrameAnimation()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        Load(h, BuildMarkup(c_generatedTransition, std::wstring(c_baseState) + c_emptyKeyFramesState));

        GoToState(h, L"EmptyKeyFrames", true);

        // The transition runs for three seconds, and nothing is animated, so every value stays at its base value while it runs.
        // The group has no current state yet, so it still has none while the transition runs.
        std::wstring duringTransition = L"unset";
        RunOnUIThread([&]() { duringTransition = CurrentStateName(h); });
        VERIFY_ARE_EQUAL(std::wstring(), duringTransition);
        std::vector<Sample> samples;
        const ULONGLONG observeStart = GetTickCount64();
        while (GetTickCount64() - observeStart < 500)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            samples.push_back(ReadOnUIThread(h));
        }
        VERIFY_IS_TRUE(samples.size() > 1);
        for (const Sample& s : samples)
        {
            VERIFY_ARE_EQUAL(1.0, s.opacity);
            VERIFY_ARE_EQUAL(50.0, s.width);
            VERIFY_ARE_EQUAL(0.0, s.originX);
            VERIFY_ARE_EQUAL(0.0, s.originY);
            VERIFY_IS_TRUE(IsColor(s.color, 0x80, 0x80, 0x80));
        }
        VERIFY_ARE_EQUAL(0, h.changedCount->load());

        LOG_OUTPUT(L"The transition completes into the state, and still nothing was animated.");
        const bool reachedState = WaitForConditionOnUIThread([&]() { return CurrentStateName(h) == L"EmptyKeyFrames"; }, c_longPollTicks);
        VERIFY_IS_TRUE(reachedState);
        auto last = ReadOnUIThread(h);
        LogSample(L"After the transition", last);
        VERIFY_ARE_EQUAL(1.0, last.opacity);
        VERIFY_ARE_EQUAL(50.0, last.width);
        VERIFY_IS_TRUE(IsColor(last.color, 0x80, 0x80, 0x80));
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionEasingFunctionShapesIndependentAnimations()
    {
        TestCleanupWrapper cleanup;
        Harness eased;
        Harness linear;
        auto releaseEased = wil::scope_exit([&]() { Release(eased, L"Base"); });
        auto releaseLinear = wil::scope_exit([&]() { Release(linear, L"Base"); });

        // Two identical controls, one with a strong ease-out on its generated transition and one without easing, make the
        // same transition at the same time. Whatever the elapsed time, the eased progress is a fixed function of the
        // linear progress, so the comparison does not depend on the clock.
        const std::wstring easedTransition =
            L"<VisualTransition GeneratedDuration='0:0:20'>"
            L"  <VisualTransition.GeneratedEasingFunction><PowerEase Power='8' EasingMode='EaseOut'/></VisualTransition.GeneratedEasingFunction>"
            L"</VisualTransition>";
        const std::wstring linearTransition = L"<VisualTransition GeneratedDuration='0:0:20'/>";
        const std::wstring states = std::wstring(c_baseState) + c_keyFramesState;
        LoadPair(eased, linear, BuildMarkup(easedTransition, states), BuildMarkup(linearTransition, states));

        bool succeeded[2] = {};
        RunOnUIThread([&]()
        {
            succeeded[0] = xaml::VisualStateManager::GoToState(eased.control, L"KeyFrames", true);
            succeeded[1] = xaml::VisualStateManager::GoToState(linear.control, L"KeyFrames", true);
        });
        VERIFY_IS_TRUE(succeeded[0]);
        VERIFY_IS_TRUE(succeeded[1]);

        // The generated opacity animation goes from 1 to 0.25 and the color animation from gray (0x80) to blue, whose
        // green channel is 0. Both are sampled in the same UI thread call once the linear one has made some progress.
        Sample easedSample;
        Sample linearSample;
        const bool progressed = WaitForConditionOnUIThread([&]()
        {
            easedSample = Read(eased);
            linearSample = Read(linear);
            return (1.0 - linearSample.opacity) / 0.75 >= 0.05;
        }, c_longPollTicks);
        VERIFY_IS_TRUE(progressed);
        LogSample(L"Eased", easedSample);
        LogSample(L"Linear", linearSample);

        const double linearOpacityProgress = (1.0 - linearSample.opacity) / 0.75;
        const double easedOpacityProgress = (1.0 - easedSample.opacity) / 0.75;
        const double linearColorProgress = (128.0 - linearSample.color.G) / 128.0;
        const double easedColorProgress = (128.0 - easedSample.color.G) / 128.0;
        LOG_OUTPUT(L"Progress: linear opacity %.3f, color %.3f; eased opacity %.3f, color %.3f",
            linearOpacityProgress, linearColorProgress, easedOpacityProgress, easedColorProgress);

        // The linear animation is early in its 20 s, where the eased one is far ahead: 1 - (1 - f)^8 for a linear progress f.
        VERIFY_IS_TRUE(linearOpacityProgress >= 0.05 && linearOpacityProgress < 0.6);
        const double expectedEasedFromOpacity = 1.0 - std::pow(1.0 - linearOpacityProgress, 8.0);
        VERIFY_IS_TRUE(easedOpacityProgress > linearOpacityProgress + 0.1);
        VERIFY_IS_TRUE(std::fabs(easedOpacityProgress - expectedEasedFromOpacity) < 0.04);
        // The color animation is eased in the same way, within the resolution of a color channel (1/128).
        const double expectedEasedFromColor = 1.0 - std::pow(1.0 - linearColorProgress, 8.0);
        VERIFY_IS_TRUE(easedColorProgress > linearColorProgress + 0.1);
        VERIFY_IS_TRUE(std::fabs(easedColorProgress - expectedEasedFromColor) < 0.08);
        VERIFY_IS_TRUE(std::fabs(easedColorProgress - easedOpacityProgress) < 0.04);
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyVisualTransitionStoryboardDurationDecidesWhetherTransitionIsInstant()
    {
        TestCleanupWrapper cleanup;
        // With animations off, a transition that repeats forever is skipped, so force them on.
        RuntimeEnabledFeatureOverride enableGlobalAnimations(
            RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Start"); });

        struct Case
        {
            const wchar_t* state;
            const wchar_t* storyboardAttributes;
            const wchar_t* storyboardChildren;
            bool instant;
        };
        const Case cases[] =
        {
            { L"ZeroDuration", L"Duration='0:0:0'", L"", true },
            { L"ZeroDurationAutoReverse", L"Duration='0:0:0' AutoReverse='True'", L"", true },
            { L"TwoSeconds", L"Duration='0:0:2'", L"", false },
            { L"AutoReverse", L"Duration='0:0:1' AutoReverse='True'", L"", false },
            { L"RepeatForever", L"Duration='0:0:1' RepeatBehavior='Forever'", L"", false },
            { L"RepeatDuration", L"Duration='0:0:1' RepeatBehavior='0:0:2'", L"", false },
            // A repeat count of zero makes the storyboard last no time at all.
            { L"RepeatZeroCount", L"Duration='0:0:1' RepeatBehavior='0x'", L"", true },
            // The total length is the iteration length times the repeat count: the shortest representable duration repeated a
            // huge number of times is far from zero, where dividing by the count would make it vanish.
            { L"RepeatHugeCount", L"Duration='0:0:0.0000001' RepeatBehavior='300000000000000000000000000000000000000x'", L"", false },
            // An empty storyboard of unlimited duration may be completed at once; one with an animation is not.
            { L"DurationForever", L"Duration='Forever'",
                L"<DoubleAnimation Storyboard.TargetName='target' Storyboard.TargetProperty='Opacity' To='0.9' Duration='0:0:1'/>", false },
        };

        std::wstring transitions;
        std::wstring states = L"<VisualState x:Name='Start'/>";
        for (const Case& c : cases)
        {
            transitions += std::wstring(L"<VisualTransition From='Start' To='") + c.state + L"'><Storyboard " + c.storyboardAttributes + L">"
                + c.storyboardChildren + L"</Storyboard></VisualTransition>";
            states += std::wstring(L"<VisualState x:Name='") + c.state + L"'/>";
        }
        Load(h, BuildMarkup(transitions, states));
        GoToState(h, L"Start", false);

        for (const Case& c : cases)
        {
            LOG_OUTPUT(L"Transition storyboard %s: %s", c.state, c.storyboardAttributes);
            // The destination becomes the current state when the transition completes: during GoToState for an
            // instant one; a longer transition leaves the group in the state it came from. The state is read in the
            // same UI-thread call so that no frame can complete the transition in between.
            bool succeeded = false;
            std::wstring current;
            RunOnUIThread([&]()
            {
                succeeded = xaml::VisualStateManager::GoToState(h.control, ref new Platform::String(c.state), true);
                current = CurrentStateName(h);
            });
            LOG_OUTPUT(L"GoToState(%s, 1) returned %d", c.state, succeeded ? 1 : 0);
            VERIFY_IS_TRUE(succeeded);
            LOG_OUTPUT(L"Current state after GoToState: %s", current.c_str());
            VERIFY_ARE_EQUAL(std::wstring(c.instant ? c.state : L"Start"), current);

            if (wcscmp(c.state, L"TwoSeconds") == 0)
            {
                LOG_OUTPUT(L"A finite transition completes when its storyboard ends.");
                const bool completed = WaitForConditionOnUIThread([&]()
                {
                    return CurrentStateName(h) == c.state;
                }, c_longPollTicks);
                VERIFY_IS_TRUE(completed);
            }

            // Interrupt whatever is still running by going back without transitions.
            GoToState(h, L"Start", false);
            TestServices::WindowHelper->SynchronouslyTickUIThread(3);
        }
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGoToCurrentStateWithoutTransitionsStopsInfiniteStateStoryboard()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        const std::wstring states = std::wstring(c_baseState) +
            L"<VisualState x:Name='Pulsing'>"
            L"  <Storyboard RepeatBehavior='Forever'>"
            L"    <DoubleAnimation Storyboard.TargetName='target' Storyboard.TargetProperty='Opacity' From='0.2' To='0.4' Duration='0:0:1'/>"
            L"  </Storyboard>"
            L"</VisualState>";
        Load(h, BuildMarkup(L"", states));

        GoToState(h, L"Pulsing", false);
        LOG_OUTPUT(L"The storyboard is running: the opacity is in the animated range.");
        Sample running;
        const bool isRunning = WaitForConditionOnUIThread([&]()
        {
            running = Read(h);
            return running.opacity >= 0.2 && running.opacity <= 0.4;
        });
        LogSample(L"Running", running);
        VERIFY_IS_TRUE(isRunning);

        LOG_OUTPUT(L"Going to the current state again without transitions stops the infinite storyboard.");
        GoToState(h, L"Pulsing", false);
        const bool stopped = WaitForConditionOnUIThread([&]() { return Read(h).opacity == 1.0; });
        VERIFY_IS_TRUE(stopped);
        // The storyboard stays stopped for longer than one of its repeats (1 s) of wall-clock time.
        std::vector<double> opacities;
        const ULONGLONG observeStart = GetTickCount64();
        while (GetTickCount64() - observeStart < 1200)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            opacities.push_back(ReadOnUIThread(h).opacity);
        }
        VERIFY_IS_TRUE(opacities.size() > 1);
        for (double opacity : opacities)
        {
            VERIFY_ARE_EQUAL(1.0, opacity);
        }
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionRunsTransitionStoryboardIntoStateWithThemeAnimation()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        // The transition's own storyboard animates the brush color; the destination state fades the target out with a theme animation.
        const std::wstring transitions =
            L"<VisualTransition To='Faded' GeneratedDuration='0:0:1'>"
            L"  <Storyboard>"
            L"    <ColorAnimation Storyboard.TargetName='brush' Storyboard.TargetProperty='Color' To='#FF0000FF' Duration='0:0:1'/>"
            L"  </Storyboard>"
            L"</VisualTransition>";
        const std::wstring fadedState =
            L"<VisualState x:Name='Faded'>"
            L"  <Storyboard><FadeOutThemeAnimation TargetName='target'/></Storyboard>"
            L"</VisualState>";
        Load(h, BuildMarkup(transitions, std::wstring(c_baseState) + fadedState));
        GoToState(h, L"Base", false);

        GoToState(h, L"Faded", true);
        std::wstring duringTransition;
        RunOnUIThread([&]() { duringTransition = CurrentStateName(h); });
        VERIFY_ARE_EQUAL(std::wstring(L"Base"), duringTransition);

        LOG_OUTPUT(L"The color animation of the transition storyboard runs toward blue.");
        Sample toward;
        const bool towardBlue = WaitForConditionOnUIThread([&]()
        {
            toward = Read(h);
            return toward.color.R < 0x70 && toward.color.B > 0x90;
        });
        LogSample(L"Toward blue", toward);
        VERIFY_IS_TRUE(towardBlue);
        VERIFY_ARE_EQUAL(50.0, toward.width);

        LOG_OUTPUT(L"The transition completes into the state.");
        const bool reachedState = WaitForConditionOnUIThread([&]() { return CurrentStateName(h) == L"Faded"; }, c_longPollTicks);
        VERIFY_IS_TRUE(reachedState);
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionIgnoresStateDoubleAnimationWithoutValues()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        const std::wstring noValuesState =
            L"<VisualState x:Name='NoValues'>"
            L"  <Storyboard>"
            L"    <DoubleAnimation Storyboard.TargetName='target' Storyboard.TargetProperty='Opacity' Duration='0:0:1'/>"
            L"    <ColorAnimation Storyboard.TargetName='brush' Storyboard.TargetProperty='Color' To='#FFFF0000' Duration='0:0:1'/>"
            L"  </Storyboard>"
            L"</VisualState>";
        Load(h, BuildMarkup(L"<VisualTransition GeneratedDuration='0:0:2'/>", std::wstring(c_baseState) + noValuesState));
        GoToState(h, L"Base", false);

        GoToState(h, L"NoValues", true);

        LOG_OUTPUT(L"The color animation with a To value moves toward red; the animation without values changes nothing.");
        std::vector<Sample> samples;
        Sample toward;
        const bool towardRed = WaitForConditionOnUIThread([&]()
        {
            toward = Read(h);
            samples.push_back(toward);
            return toward.color.R > 0xA0;
        });
        LogSample(L"Toward red", toward);
        VERIFY_IS_TRUE(towardRed);
        VERIFY_IS_TRUE(toward.color.G < 0x80 && toward.color.B < 0x80);
        VERIFY_IS_TRUE(samples.size() > 1);
        for (const Sample& s : samples)
        {
            VERIFY_ARE_EQUAL(1.0, s.opacity);
            VERIFY_ARE_EQUAL(50.0, s.width);
        }
        std::wstring duringTransition;
        RunOnUIThread([&]() { duringTransition = CurrentStateName(h); });
        VERIFY_ARE_EQUAL(std::wstring(L"Base"), duringTransition);

        LOG_OUTPUT(L"The transition completes into the state; the color animation of the state reaches red and the opacity is unchanged.");
        const bool reachedState = WaitForConditionOnUIThread([&]() { return CurrentStateName(h) == L"NoValues"; }, c_longPollTicks);
        VERIFY_IS_TRUE(reachedState);
        Sample last;
        const bool reachedRed = WaitForConditionOnUIThread([&]()
        {
            last = Read(h);
            return IsColor(last.color, 0xFF, 0x00, 0x00);
        }, c_longPollTicks);
        LogSample(L"State storyboard end", last);
        VERIFY_IS_TRUE(reachedRed);
        VERIFY_ARE_EQUAL(1.0, last.opacity);
    }

    void VsmGeneratedTransitionCoverageIntegrationTests::VerifyGeneratedTransitionLeavingCompletedPointSetterStateRestoresBaseValue()
    {
        TestCleanupWrapper cleanup;
        Harness h;
        auto release = wil::scope_exit([&]() { Release(h, L"Base"); });

        Load(h, BuildMarkup(L"<VisualTransition GeneratedDuration='0:0:1'/>", std::wstring(c_baseState) + c_pointSetterState));

        GoToState(h, L"PointSetter", true);
        LOG_OUTPUT(L"Wait until the transition into the setter state has completed, so its setter is the active one.");
        const bool entered = WaitForConditionOnUIThread([&]() { return CurrentStateName(h) == L"PointSetter"; }, c_longPollTicks);
        VERIFY_IS_TRUE(entered);
        auto inState = ReadOnUIThread(h);
        LogSample(L"In the setter state", inState);
        VERIFY_ARE_EQUAL(1.0, inState.originX);
        VERIFY_ARE_EQUAL(0.5, inState.originY);

        GoToState(h, L"Base", true);
        std::wstring duringTransition;
        RunOnUIThread([&]() { duringTransition = CurrentStateName(h); });
        VERIFY_ARE_EQUAL(std::wstring(L"PointSetter"), duringTransition);

        LOG_OUTPUT(L"The point returns to its base value.");
        const bool restored = WaitForConditionOnUIThread([&]()
        {
            auto s = Read(h);
            return s.originX == 0.0 && s.originY == 0.0;
        });
        VERIFY_IS_TRUE(restored);

        const bool reachedBase = WaitForConditionOnUIThread([&]() { return CurrentStateName(h) == L"Base"; }, c_longPollTicks);
        VERIFY_IS_TRUE(reachedBase);
        auto last = ReadOnUIThread(h);
        VERIFY_ARE_EQUAL(0.0, last.originX);
        VERIFY_ARE_EQUAL(0.0, last.originY);
    }

} } } } } }
