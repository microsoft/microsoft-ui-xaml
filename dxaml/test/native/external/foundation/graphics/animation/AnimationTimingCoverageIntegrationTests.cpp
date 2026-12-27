// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "AnimationTimingCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <array>
#include <cmath>
#include <functional>
#undef GetCurrentTime

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const int64 c_ticksPerSecond = 10000000LL;
    const int64 c_oneFrameTicks = 166667LL; // One 60Hz frame.
    const int c_maxPollTicks = 10;

    ::Windows::Foundation::TimeSpan Ticks(int64 ticks)
    {
        ::Windows::Foundation::TimeSpan span;
        span.Duration = ticks;
        return span;
    }

    int Sign(int value)
    {
        return (value > 0) - (value < 0);
    }

    struct ArithmeticCase
    {
        const wchar_t* name;
        Duration left;
        Duration right;
        DurationType expectedType;
        int64 expectedTicks; // Only meaningful for DurationType::TimeSpan.
    };

    void VerifyArithmeticResult(const wchar_t* operation, const ArithmeticCase& testCase, Duration actual)
    {
        LOG_OUTPUT(L"%s: %s", operation, testCase.name);
        VERIFY_ARE_EQUAL(testCase.expectedType, actual.Type);
        if (testCase.expectedType == DurationType::TimeSpan)
        {
            VERIFY_ARE_EQUAL(testCase.expectedTicks, actual.TimeSpan.Duration);
        }
    }

    bool IsTicksNear(int64 expected, int64 actual)
    {
        const int64 delta = actual > expected ? actual - expected : expected - actual;
        return delta <= c_oneFrameTicks;
    }

    void VerifyTicksNear(int64 expected, int64 actual)
    {
        LOG_OUTPUT(L"Current time %lld ticks, expected %lld +- %lld", actual, expected, c_oneFrameTicks);
        VERIFY_IS_TRUE(IsTicksNear(expected, actual));
    }

    xaml_shapes::Rectangle^ CreateRectangle(double top)
    {
        auto rect = ref new xaml_shapes::Rectangle();
        rect->Width = 0;
        rect->Height = 10;
        rect->Fill = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xff, 0, 0x80, 0));
        Canvas::SetTop(rect, top);
        return rect;
    }

    Storyboard^ CreateWidthStoryboard(xaml_shapes::Rectangle^ target, double to, int64 durationTicks)
    {
        auto animation = ref new DoubleAnimation();
        animation->To = to;
        animation->Duration = DurationHelper::FromTimeSpan(Ticks(durationTicks));
        animation->EnableDependentAnimation = true;
        Storyboard::SetTarget(animation, target);
        Storyboard::SetTargetProperty(animation, L"Width");

        auto storyboard = ref new Storyboard();
        storyboard->Duration = DurationHelper::FromTimeSpan(Ticks(durationTicks));
        storyboard->Children->Append(animation);
        return storyboard;
    }

    // Each track animates black -> red over [0s, 1s] with a SplineColorKeyFrame and red -> blue over [1s, 2s]
    // with an EasingColorKeyFrame.
    enum class SecondSegmentEasing { None, CubicEaseIn, CubicEaseOut };

    struct ColorTrack
    {
        const wchar_t* name;
        float x1, y1, x2, y2;
        SecondSegmentEasing easing;
    };

    const ColorTrack c_tracks[] =
    {
        { L"spline (0.25,0.1)-(0.25,1) then CubicEase EaseIn", 0.25f, 0.1f, 0.25f, 1.0f, SecondSegmentEasing::CubicEaseIn },
        { L"linear spline (0,0)-(1,1) then CubicEase EaseOut", 0.0f, 0.0f, 1.0f, 1.0f, SecondSegmentEasing::CubicEaseOut },
        { L"spline (0.42,0)-(0.58,1) then no easing function", 0.42f, 0.0f, 0.58f, 1.0f, SecondSegmentEasing::None },
    };
    const size_t c_trackCount = ARRAYSIZE(c_tracks);

    ColorAnimationUsingKeyFrames^ CreateTrackAnimation(SolidColorBrush^ target, const ColorTrack& track)
    {
        auto spline = ref new KeySpline();
        spline->ControlPoint1 = ::Windows::Foundation::Point(track.x1, track.y1);
        spline->ControlPoint2 = ::Windows::Foundation::Point(track.x2, track.y2);

        auto splineFrame = ref new SplineColorKeyFrame();
        splineFrame->KeyTime = KeyTimeHelper::FromTimeSpan(Ticks(c_ticksPerSecond));
        splineFrame->Value = Microsoft::UI::ColorHelper::FromArgb(0xff, 0xff, 0, 0);
        splineFrame->KeySpline = spline;

        auto easingFrame = ref new EasingColorKeyFrame();
        easingFrame->KeyTime = KeyTimeHelper::FromTimeSpan(Ticks(2 * c_ticksPerSecond));
        easingFrame->Value = Microsoft::UI::ColorHelper::FromArgb(0xff, 0, 0, 0xff);
        if (track.easing != SecondSegmentEasing::None)
        {
            auto ease = ref new CubicEase();
            ease->EasingMode = (track.easing == SecondSegmentEasing::CubicEaseIn) ? EasingMode::EaseIn : EasingMode::EaseOut;
            easingFrame->EasingFunction = ease;
        }

        auto animation = ref new ColorAnimationUsingKeyFrames();
        animation->KeyFrames->Append(splineFrame);
        animation->KeyFrames->Append(easingFrame);
        Storyboard::SetTarget(animation, target);
        Storyboard::SetTargetProperty(animation, L"Color");
        return animation;
    }

    // Cubic Bezier component with end points 0 and 1.
    double Bezier(double t, double c1, double c2)
    {
        const double u = 1.0 - t;
        return 3.0 * u * u * t * c1 + 3.0 * u * t * t * c2 + t * t * t;
    }

    // KeySpline: solve x(t) == progress (x is monotonic for control points in [0,1]) and return y(t).
    double KeySplineProgress(const ColorTrack& track, double progress)
    {
        if (progress <= 0.0 || progress >= 1.0)
        {
            return progress <= 0.0 ? 0.0 : 1.0;
        }
        double low = 0.0;
        double high = 1.0;
        for (int i = 0; i < 60; ++i)
        {
            const double mid = (low + high) / 2.0;
            if (Bezier(mid, track.x1, track.x2) < progress) { low = mid; } else { high = mid; }
        }
        return Bezier((low + high) / 2.0, track.y1, track.y2);
    }

    // CubicEase: f(p) = p^3 for EaseIn, 1 - f(1 - p) for EaseOut; no easing function is linear.
    double EasingProgress(SecondSegmentEasing easing, double progress)
    {
        switch (easing)
        {
        case SecondSegmentEasing::CubicEaseIn: return progress * progress * progress;
        case SecondSegmentEasing::CubicEaseOut: { const double q = 1.0 - progress; return 1.0 - q * q * q; }
        default: return progress;
        }
    }

    void ExpectedRedBlue(const ColorTrack& track, double seconds, double* red, double* blue)
    {
        if (seconds < 1.0)
        {
            *red = 255.0 * KeySplineProgress(track, seconds);
            *blue = 0.0;
        }
        else
        {
            const double progress = (seconds - 1.0) < 1.0 ? (seconds - 1.0) : 1.0;
            const double eased = EasingProgress(track.easing, progress);
            *red = 255.0 * (1.0 - eased);
            *blue = 255.0 * eased;
        }
    }

    // Allows one unit of 8-bit quantization error on either side of the ideal channel value.
    bool IsChannelNear(double ideal, unsigned char actual)
    {
        return actual >= std::floor(ideal) - 1.0 && actual <= std::ceil(ideal) + 1.0;
    }

    bool IsTrackColorNear(const ColorTrack& track, double seconds, ::Windows::UI::Color actual)
    {
        double red = 0.0;
        double blue = 0.0;
        ExpectedRedBlue(track, seconds, &red, &blue);
        return IsChannelNear(255.0, actual.A) && IsChannelNear(red, actual.R) && IsChannelNear(0.0, actual.G) && IsChannelNear(blue, actual.B);
    }

    void VerifyTrackColor(const ColorTrack& track, double seconds, ::Windows::UI::Color actual)
    {
        double red = 0.0;
        double blue = 0.0;
        ExpectedRedBlue(track, seconds, &red, &blue);
        LOG_OUTPUT(L"[%s] at %.3fs: actual #%02X%02X%02X%02X, expected A=255 R=%.2f G=0 B=%.2f (+-1)",
            track.name, seconds, actual.A, actual.R, actual.G, actual.B, red, blue);
        VERIFY_IS_TRUE(IsChannelNear(255.0, actual.A), L"Alpha");
        VERIFY_IS_TRUE(IsChannelNear(red, actual.R), L"Red");
        VERIFY_IS_TRUE(IsChannelNear(0.0, actual.G), L"Green");
        VERIFY_IS_TRUE(IsChannelNear(blue, actual.B), L"Blue");
    }
}

bool AnimationTimingCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool AnimationTimingCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool AnimationTimingCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void AnimationTimingCoverageIntegrationTests::VerifyDurationHelperArithmeticAndComparison()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        const Duration automatic = DurationHelper::Automatic;
        const Duration forever = DurationHelper::Forever;
        const Duration zero = DurationHelper::FromTimeSpan(Ticks(0));
        const Duration oneTick = DurationHelper::FromTimeSpan(Ticks(1));
        const Duration s1 = DurationHelper::FromTimeSpan(Ticks(c_ticksPerSecond));
        const Duration s1Copy = DurationHelper::FromTimeSpan(Ticks(c_ticksPerSecond));
        const Duration s2 = DurationHelper::FromTimeSpan(Ticks(2 * c_ticksPerSecond));
        const Duration s3 = DurationHelper::FromTimeSpan(Ticks(3 * c_ticksPerSecond));

        LOG_OUTPUT(L"Construction and GetHasTimeSpan");
        VERIFY_ARE_EQUAL(DurationType::Automatic, automatic.Type);
        VERIFY_ARE_EQUAL(DurationType::Forever, forever.Type);
        VERIFY_ARE_EQUAL(DurationType::TimeSpan, zero.Type);
        VERIFY_ARE_EQUAL(0LL, zero.TimeSpan.Duration);
        VERIFY_ARE_EQUAL(DurationType::TimeSpan, oneTick.Type);
        VERIFY_ARE_EQUAL(1LL, oneTick.TimeSpan.Duration);
        VERIFY_ARE_EQUAL(c_ticksPerSecond, s1.TimeSpan.Duration);
        VERIFY_IS_TRUE(DurationHelper::GetHasTimeSpan(zero));
        VERIFY_IS_TRUE(DurationHelper::GetHasTimeSpan(s1));
        VERIFY_IS_FALSE(DurationHelper::GetHasTimeSpan(automatic));
        VERIFY_IS_FALSE(DurationHelper::GetHasTimeSpan(forever));

        LOG_OUTPUT(L"FromTimeSpan rejects a negative TimeSpan");
        VERIFY_THROWS_WINRT(DurationHelper::FromTimeSpan(Ticks(-1)), Platform::InvalidArgumentException^);

        const ArithmeticCase addCases[] =
        {
            { L"1s + 2s", s1, s2, DurationType::TimeSpan, 3 * c_ticksPerSecond },
            { L"0 + 0", zero, zero, DurationType::TimeSpan, 0 },
            { L"1 tick + 0", oneTick, zero, DurationType::TimeSpan, 1 },
            { L"Forever + 1s", forever, s1, DurationType::Forever, 0 },
            { L"1s + Forever", s1, forever, DurationType::Forever, 0 },
            { L"0 + Forever", zero, forever, DurationType::Forever, 0 },
            { L"Forever + Forever", forever, forever, DurationType::Forever, 0 },
            { L"Automatic + 1s", automatic, s1, DurationType::Automatic, 0 },
            { L"1s + Automatic", s1, automatic, DurationType::Automatic, 0 },
            { L"Automatic + Forever", automatic, forever, DurationType::Automatic, 0 },
            { L"Forever + Automatic", forever, automatic, DurationType::Automatic, 0 },
            { L"Automatic + Automatic", automatic, automatic, DurationType::Automatic, 0 },
        };
        for (const auto& testCase : addCases)
        {
            VerifyArithmeticResult(L"Add", testCase, DurationHelper::Add(testCase.left, testCase.right));
        }

        const ArithmeticCase subtractCases[] =
        {
            { L"3s - 1s", s3, s1, DurationType::TimeSpan, 2 * c_ticksPerSecond },
            { L"1s - 1s", s1, s1Copy, DurationType::TimeSpan, 0 },
            { L"1s - 0", s1, zero, DurationType::TimeSpan, c_ticksPerSecond },
            { L"1 tick - 1 tick", oneTick, oneTick, DurationType::TimeSpan, 0 },
            { L"Forever - 1s", forever, s1, DurationType::Forever, 0 },
            { L"Forever - 0", forever, zero, DurationType::Forever, 0 },
            { L"1s - Forever", s1, forever, DurationType::Automatic, 0 },
            { L"Forever - Forever", forever, forever, DurationType::Automatic, 0 },
            { L"Automatic - 1s", automatic, s1, DurationType::Automatic, 0 },
            { L"1s - Automatic", s1, automatic, DurationType::Automatic, 0 },
            { L"Forever - Automatic", forever, automatic, DurationType::Automatic, 0 },
            { L"Automatic - Forever", automatic, forever, DurationType::Automatic, 0 },
            { L"Automatic - Automatic", automatic, automatic, DurationType::Automatic, 0 },
        };
        for (const auto& testCase : subtractCases)
        {
            VerifyArithmeticResult(L"Subtract", testCase, DurationHelper::Subtract(testCase.left, testCase.right));
        }

        // Automatic sorts before everything else; Forever sorts after every TimeSpan.
        struct CompareCase { const wchar_t* name; Duration left; Duration right; int sign; bool equal; };
        const CompareCase compareCases[] =
        {
            { L"Automatic vs Automatic", automatic, automatic, 0, true },
            { L"Automatic vs 1s", automatic, s1, -1, false },
            { L"Automatic vs 0", automatic, zero, -1, false },
            { L"Automatic vs Forever", automatic, forever, -1, false },
            { L"1s vs 2s", s1, s2, -1, false },
            { L"1s vs 1s", s1, s1Copy, 0, true },
            { L"0 vs 0", zero, zero, 0, true },
            { L"0 vs 1 tick", zero, oneTick, -1, false },
            { L"1s vs Forever", s1, forever, -1, false },
            { L"0 vs Forever", zero, forever, -1, false },
            { L"Forever vs Forever", forever, forever, 0, true },
        };
        for (const auto& testCase : compareCases)
        {
            LOG_OUTPUT(L"Compare/Equals: %s", testCase.name);
            VERIFY_ARE_EQUAL(testCase.sign, Sign(DurationHelper::Compare(testCase.left, testCase.right)));
            VERIFY_ARE_EQUAL(-testCase.sign, Sign(DurationHelper::Compare(testCase.right, testCase.left)));
            VERIFY_ARE_EQUAL(testCase.equal, DurationHelper::Equals(testCase.left, testCase.right));
            VERIFY_ARE_EQUAL(testCase.equal, DurationHelper::Equals(testCase.right, testCase.left));
        }
    });
}

void AnimationTimingCoverageIntegrationTests::VerifyStoryboardGetCurrentTime()
{
    TestCleanupWrapper cleanup;

    Canvas^ root = nullptr;
    xaml_shapes::Rectangle^ rect = nullptr;
    xaml_shapes::Rectangle^ zeroRect = nullptr;
    Storyboard^ storyboard = nullptr;
    Storyboard^ zeroStoryboard = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (storyboard) { storyboard->Stop(); }
            if (zeroStoryboard) { zeroStoryboard->Stop(); }
            storyboard = nullptr;
            zeroStoryboard = nullptr;
            rect = nullptr;
            zeroRect = nullptr;
            root = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        rect = CreateRectangle(0);
        zeroRect = CreateRectangle(20);
        root->Children->Append(rect);
        root->Children->Append(zeroRect);
        TestServices::WindowHelper->WindowContent = root;

        storyboard = CreateWidthStoryboard(rect, 100.0, 2 * c_ticksPerSecond);
        zeroStoryboard = CreateWidthStoryboard(zeroRect, 30.0, 0);

        LOG_OUTPUT(L"Before Begin the current time is zero");
        VERIFY_ARE_EQUAL(0LL, storyboard->GetCurrentTime().Duration);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]() { if (storyboard) { storyboard->Begin(); } });
    TestServices::WindowHelper->SynchronouslyTickUIThread(1);

    RunOnUIThread([&]()
    {
        if (!storyboard) { return; }
        LOG_OUTPUT(L"Pause + SeekAlignedToLastTick(1s) updates the current time synchronously");
        storyboard->Pause();
        storyboard->SeekAlignedToLastTick(Ticks(c_ticksPerSecond));
        VERIFY_ARE_EQUAL(ClockState::Active, storyboard->GetCurrentState());
        VerifyTicksNear(c_ticksPerSecond, storyboard->GetCurrentTime().Duration);
        LOG_OUTPUT(L"Width %f", rect->Width);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(rect->Width - 50.0), 1.0);
    });

    LOG_OUTPUT(L"Seek(0.5s) on the paused storyboard");
    const int64 halfSecond = c_ticksPerSecond / 2;
    RunOnUIThread([&]() { if (storyboard) { storyboard->Seek(Ticks(halfSecond)); } });
    int64 currentTicks = -1;
    for (int attempt = 0; attempt < c_maxPollTicks && !IsTicksNear(halfSecond, currentTicks); ++attempt)
    {
        TestServices::WindowHelper->SynchronouslyTickUIThread(1);
        RunOnUIThread([&]() { if (storyboard) { currentTicks = storyboard->GetCurrentTime().Duration; } });
    }
    VerifyTicksNear(halfSecond, currentTicks);

    LOG_OUTPUT(L"The paused time holds across further ticks");
    TestServices::WindowHelper->SynchronouslyTickUIThread(2);
    RunOnUIThread([&]()
    {
        if (!storyboard) { return; }
        VerifyTicksNear(halfSecond, storyboard->GetCurrentTime().Duration);
        LOG_OUTPUT(L"Width %f", rect->Width);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(rect->Width - 25.0), 1.0);

        LOG_OUTPUT(L"SkipToFill moves to the end and fills");
        storyboard->Resume();
        storyboard->SkipToFill();
        VERIFY_ARE_EQUAL(ClockState::Filling, storyboard->GetCurrentState());
        VerifyTicksNear(2 * c_ticksPerSecond, storyboard->GetCurrentTime().Duration);
        VERIFY_ARE_EQUAL(100.0, rect->Width);
    });

    LOG_OUTPUT(L"Zero-duration storyboard");
    RunOnUIThread([&]() { if (zeroStoryboard) { zeroStoryboard->Begin(); } });
    ClockState zeroState = ClockState::Active;
    for (int attempt = 0; attempt < c_maxPollTicks && zeroState != ClockState::Filling; ++attempt)
    {
        TestServices::WindowHelper->SynchronouslyTickUIThread(1);
        RunOnUIThread([&]() { if (zeroStoryboard) { zeroState = zeroStoryboard->GetCurrentState(); } });
    }
    RunOnUIThread([&]()
    {
        if (!zeroStoryboard) { return; }
        VERIFY_ARE_EQUAL(ClockState::Filling, zeroStoryboard->GetCurrentState());
        VERIFY_ARE_EQUAL(0LL, zeroStoryboard->GetCurrentTime().Duration);
        VERIFY_ARE_EQUAL(30.0, zeroRect->Width);

        LOG_OUTPUT(L"Seeking past the end of a zero-duration storyboard keeps the current time at zero");
        zeroStoryboard->SeekAlignedToLastTick(Ticks(c_ticksPerSecond));
        VERIFY_ARE_EQUAL(ClockState::Filling, zeroStoryboard->GetCurrentState());
        VERIFY_ARE_EQUAL(0LL, zeroStoryboard->GetCurrentTime().Duration);
    });
}

void AnimationTimingCoverageIntegrationTests::VerifyColorKeyFrameSplineAndEasingInterpolation()
{
    TestCleanupWrapper cleanup;

    Canvas^ root = nullptr;
    Storyboard^ storyboard = nullptr;
    std::array<SolidColorBrush^, c_trackCount> brushes;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (storyboard) { storyboard->Stop(); }
            storyboard = nullptr;
            for (auto& brush : brushes) { brush = nullptr; }
            root = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        storyboard = ref new Storyboard();
        for (size_t i = 0; i < c_trackCount; ++i)
        {
            auto brush = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xff, 0, 0, 0));
            auto panel = ref new Canvas();
            panel->Width = 50;
            panel->Height = 20;
            panel->Background = brush;
            Canvas::SetTop(panel, 30.0 * i);
            root->Children->Append(panel);
            storyboard->Children->Append(CreateTrackAnimation(brush, c_tracks[i]));
            brushes[i] = brush;
        }
        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]() { if (storyboard) { storyboard->Begin(); } });
    TestServices::WindowHelper->SynchronouslyTickUIThread(1);
    RunOnUIThread([&]() { if (storyboard) { storyboard->Pause(); } });

    // Values apply on the tick after a seek; poll with a bound.
    auto verifyColorsAt = [&](double seconds)
    {
        std::array<::Windows::UI::Color, c_trackCount> colors = {};
        bool allNear = false;
        for (int attempt = 0; attempt < c_maxPollTicks && !allNear; ++attempt)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            RunOnUIThread([&]()
            {
                for (size_t i = 0; i < c_trackCount; ++i)
                {
                    if (brushes[i]) { colors[i] = brushes[i]->Color; }
                }
            });
            allNear = true;
            for (size_t i = 0; i < c_trackCount; ++i)
            {
                allNear = allNear && IsTrackColorNear(c_tracks[i], seconds, colors[i]);
            }
        }
        for (size_t i = 0; i < c_trackCount; ++i)
        {
            VerifyTrackColor(c_tracks[i], seconds, colors[i]);
        }
    };

    // 0s: start of the spline segment; 1s: exactly at the first KeyTime; 1.5s/1.75s: easing segment.
    const double sampleSeconds[] = { 0.0, 0.25, 0.5, 1.0, 1.5, 1.75 };
    for (const double seconds : sampleSeconds)
    {
        LOG_OUTPUT(L"Seek to %.2fs while paused", seconds);
        const int64 seekTicks = static_cast<int64>(seconds * c_ticksPerSecond);
        RunOnUIThread([&]() { if (storyboard) { storyboard->Seek(Ticks(seekTicks)); } });
        verifyColorsAt(seconds);
    }

    LOG_OUTPUT(L"SkipToFill holds the last key frame value");
    RunOnUIThread([&]() { if (storyboard) { storyboard->SkipToFill(); } });
    verifyColorsAt(2.0);
}

//------------------------------------------------------------------------
//
// Black -> red over [0s, 1s] and red -> blue over [1s, 2s], both with SplineColorKeyFrames whose KeySpline is
// cleared. Without a key spline the progress inside a segment is not specified here, so the checks only use what
// holds for any progress in [0, 1]: inside a segment the color stays between the two key frame values, and each key
// frame value is reached at its KeyTime.
//
//------------------------------------------------------------------------
void AnimationTimingCoverageIntegrationTests::VerifySplineColorKeyFrameWithoutKeySpline()
{
    TestCleanupWrapper cleanup;

    Canvas^ root = nullptr;
    Storyboard^ storyboard = nullptr;
    SolidColorBrush^ brush = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (storyboard) { storyboard->Stop(); }
            storyboard = nullptr;
            brush = nullptr;
            root = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        brush = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xff, 0, 0, 0));
        auto panel = ref new Canvas();
        panel->Width = 50;
        panel->Height = 20;
        panel->Background = brush;
        root = ref new Canvas();
        root->Children->Append(panel);

        auto toRed = ref new SplineColorKeyFrame();
        toRed->KeyTime = KeyTimeHelper::FromTimeSpan(Ticks(c_ticksPerSecond));
        toRed->Value = Microsoft::UI::ColorHelper::FromArgb(0xff, 0xff, 0, 0);
        toRed->KeySpline = nullptr;
        VERIFY_IS_NULL(toRed->KeySpline);

        auto toBlue = ref new SplineColorKeyFrame();
        toBlue->KeyTime = KeyTimeHelper::FromTimeSpan(Ticks(2 * c_ticksPerSecond));
        toBlue->Value = Microsoft::UI::ColorHelper::FromArgb(0xff, 0, 0, 0xff);
        toBlue->KeySpline = nullptr;

        auto animation = ref new ColorAnimationUsingKeyFrames();
        animation->KeyFrames->Append(toRed);
        animation->KeyFrames->Append(toBlue);
        Storyboard::SetTarget(animation, brush);
        Storyboard::SetTargetProperty(animation, L"Color");
        storyboard = ref new Storyboard();
        storyboard->Children->Append(animation);
        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]() { if (storyboard) { storyboard->Begin(); } });
    TestServices::WindowHelper->SynchronouslyTickUIThread(1);
    RunOnUIThread([&]() { if (storyboard) { storyboard->Pause(); } });

    // Values apply on the tick after a seek; poll with a bound until the color satisfies the check.
    auto readColorWhen = [&](const std::function<bool(::Windows::UI::Color)>& accept)
    {
        ::Windows::UI::Color color = {};
        for (int attempt = 0; attempt < c_maxPollTicks; ++attempt)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            RunOnUIThread([&]() { if (brush) { color = brush->Color; } });
            if (accept(color))
            {
                break;
            }
        }
        LOG_OUTPUT(L"Color #%02X%02X%02X%02X", color.A, color.R, color.G, color.B);
        return color;
    };
    auto seek = [&](double seconds)
    {
        LOG_OUTPUT(L"Seek to %.2fs while paused", seconds);
        const int64 seekTicks = static_cast<int64>(seconds * c_ticksPerSecond);
        RunOnUIThread([&]() { if (storyboard) { storyboard->Seek(Ticks(seekTicks)); } });

        // The color checks inside a segment also hold for the value before the seek, so first make sure the seek
        // was applied, then let one more tick apply the animated value.
        int64 currentTicks = -1;
        for (int attempt = 0; attempt < c_maxPollTicks && !IsTicksNear(seekTicks, currentTicks); ++attempt)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            RunOnUIThread([&]() { if (storyboard) { currentTicks = storyboard->GetCurrentTime().Duration; } });
        }
        VerifyTicksNear(seekTicks, currentTicks);
        TestServices::WindowHelper->SynchronouslyTickUIThread(1);
    };
    // Black -> red: only the red channel may change. Red -> blue: red and blue move in opposite directions.
    auto isBlackToRed = [](::Windows::UI::Color c) { return c.A == 0xff && c.G == 0 && c.B == 0; };
    auto isRedToBlue = [](::Windows::UI::Color c) { return c.A == 0xff && c.G == 0 && c.R + c.B >= 254 && c.R + c.B <= 256; };
    auto isColor = [](unsigned char r, unsigned char b) { return [r, b](::Windows::UI::Color c) { return c.A == 0xff && c.R == r && c.G == 0 && c.B == b; }; };

    seek(0.5);
    VERIFY_IS_TRUE(isBlackToRed(readColorWhen(isBlackToRed)), L"Inside the first segment the color is between black and red");

    seek(1.0);
    VERIFY_IS_TRUE(isColor(0xff, 0)(readColorWhen(isColor(0xff, 0))), L"The first key frame value is reached at its KeyTime");

    seek(1.5);
    VERIFY_IS_TRUE(isRedToBlue(readColorWhen(isRedToBlue)), L"Inside the second segment the color is between red and blue");

    LOG_OUTPUT(L"SkipToFill holds the last key frame value");
    RunOnUIThread([&]() { if (storyboard) { storyboard->SkipToFill(); } });
    VERIFY_IS_TRUE(isColor(0, 0xff)(readColorWhen(isColor(0, 0xff))), L"The last key frame value is held");
}

} } } } } }
