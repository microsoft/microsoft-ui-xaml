// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TransformAnimationTargetCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include "../CoverageScenarioSharedHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>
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
    using Common::Guarded::RunOnUIThread;
    using Common::Guarded::WaitForConditionOnUIThread;

    const double c_rectWidth = 100;
    const double c_rectHeight = 40;
    const double c_rectLeft = 100;
    const double c_rectTop = 80;
    const double c_tolerance = 0.01;

    const int64 c_shortDuration = 2000000;   // 0.2 s
    const int64 c_oneSecond = 10000000;

    struct Bounds
    {
        double x = 0, y = 0, width = 0, height = 0;
    };

    bool BoundsEqual(const Bounds& left, const Bounds& right)
    {
        return std::fabs(left.x - right.x) < c_tolerance && std::fabs(left.y - right.y) < c_tolerance &&
            std::fabs(left.width - right.width) < c_tolerance && std::fabs(left.height - right.height) < c_tolerance;
    }

    void LogBounds(const wchar_t* label, const Bounds& b)
    {
        LOG_OUTPUT(L"%s bounds (%.2f, %.2f, %.2f, %.2f)", label, b.x, b.y, b.width, b.height);
    }

    // Bounds, in the panel's coordinates, of the 100x40 rectangle that is its first child. UI thread.
    Bounds BoundsOf(Canvas^ panel)
    {
        auto rect = safe_cast<UIElement^>(panel->Children->GetAt(0));
        wf::Rect bounds = rect->TransformToVisual(panel)->TransformBounds(wf::Rect(0, 0, static_cast<float>(c_rectWidth), static_cast<float>(c_rectHeight)));
        return { bounds.X, bounds.Y, bounds.Width, bounds.Height };
    }

    // A panel with a red rectangle of c_rectWidth x c_rectHeight at (c_rectLeft, c_rectTop).
    Canvas^ MakePanel(UIElement^* rectOut)
    {
        auto rect = ref new xaml_shapes::Rectangle();
        rect->Width = c_rectWidth;
        rect->Height = c_rectHeight;
        rect->Fill = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0, 0));
        Canvas::SetLeft(rect, c_rectLeft);
        Canvas::SetTop(rect, c_rectTop);
        auto panel = ref new Canvas();
        panel->Width = 300;
        panel->Height = 200;
        panel->Children->Append(rect);
        *rectOut = rect;
        return panel;
    }

    DoubleAnimation^ MakeDoubleAnimation(DependencyObject^ target, const wchar_t* property, int64 durationTicks)
    {
        auto animation = ref new DoubleAnimation();
        animation->Duration = DurationHelper::FromTimeSpan(Ticks(durationTicks));
        Storyboard::SetTarget(animation, target);
        Storyboard::SetTargetProperty(animation, ref new Platform::String(property));
        return animation;
    }

    ColorAnimation^ MakeColorAnimation(DependencyObject^ target, int64 durationTicks)
    {
        auto animation = ref new ColorAnimation();
        animation->Duration = DurationHelper::FromTimeSpan(Ticks(durationTicks));
        Storyboard::SetTarget(animation, target);
        Storyboard::SetTargetProperty(animation, L"Color");
        return animation;
    }

    ::Windows::UI::Color Argb(unsigned char a, unsigned char r, unsigned char g, unsigned char b)
    {
        return Microsoft::UI::ColorHelper::FromArgb(a, r, g, b);
    }

    bool ColorIs(::Windows::UI::Color actual, ::Windows::UI::Color expected)
    {
        return actual.A == expected.A && actual.R == expected.R && actual.G == expected.G && actual.B == expected.B;
    }

    void VerifyColor(const wchar_t* label, ::Windows::UI::Color expected, ::Windows::UI::Color actual)
    {
        LOG_OUTPUT(L"%s: expected #%02X%02X%02X%02X, actual #%02X%02X%02X%02X", label,
            expected.A, expected.R, expected.G, expected.B, actual.A, actual.R, actual.G, actual.B);
        VERIFY_IS_TRUE(ColorIs(expected, actual));
    }

    Storyboard^ MakeStoryboard(std::initializer_list<Timeline^> animations)
    {
        auto storyboard = ref new Storyboard();
        for (Timeline^ animation : animations)
        {
            storyboard->Children->Append(animation);
        }
        return storyboard;
    }

    struct TransformCase
    {
        const wchar_t* name;
        // Configures the rectangle for the given starting value and returns the animation target.
        std::function<DependencyObject^(UIElement^ rect, double value)> apply;
        const wchar_t* property;
        double from;
        double to;
        bool hasExpected;
        Bounds expectedFinal;   // The final bounds worked out from the transform math, when simple.
    };

    std::vector<TransformCase> MakeTransformCases()
    {
        std::vector<TransformCase> cases;
        cases.push_back({ L"ScaleTransform.CenterX", [](UIElement^ rect, double v) { auto t = ref new ScaleTransform(); t->ScaleX = 2; t->CenterX = v; rect->RenderTransform = t; return t; },
            L"CenterX", 0, 50, true, { 50, 80, 200, 40 } });
        cases.push_back({ L"ScaleTransform.CenterY", [](UIElement^ rect, double v) { auto t = ref new ScaleTransform(); t->ScaleY = 2; t->CenterY = v; rect->RenderTransform = t; return t; },
            L"CenterY", 0, 20, true, { 100, 60, 100, 80 } });
        cases.push_back({ L"RotateTransform.CenterX", [](UIElement^ rect, double v) { auto t = ref new RotateTransform(); t->Angle = 30; t->CenterX = v; rect->RenderTransform = t; return t; },
            L"CenterX", 0, 50, false, {} });
        cases.push_back({ L"RotateTransform.CenterY", [](UIElement^ rect, double v) { auto t = ref new RotateTransform(); t->Angle = 30; t->CenterY = v; rect->RenderTransform = t; return t; },
            L"CenterY", 0, 20, false, {} });
        cases.push_back({ L"SkewTransform.AngleX", [](UIElement^ rect, double v) { auto t = ref new SkewTransform(); t->AngleX = v; rect->RenderTransform = t; return t; },
            L"AngleX", 0, 30, false, {} });
        cases.push_back({ L"SkewTransform.AngleY", [](UIElement^ rect, double v) { auto t = ref new SkewTransform(); t->AngleY = v; rect->RenderTransform = t; return t; },
            L"AngleY", 0, 30, false, {} });
        cases.push_back({ L"SkewTransform.CenterX", [](UIElement^ rect, double v) { auto t = ref new SkewTransform(); t->AngleY = 30; t->CenterX = v; rect->RenderTransform = t; return t; },
            L"CenterX", 0, 50, false, {} });
        cases.push_back({ L"SkewTransform.CenterY", [](UIElement^ rect, double v) { auto t = ref new SkewTransform(); t->AngleX = 30; t->CenterY = v; rect->RenderTransform = t; return t; },
            L"CenterY", 0, 40, false, {} });
        cases.push_back({ L"CompositeTransform.CenterX", [](UIElement^ rect, double v) { auto t = ref new CompositeTransform(); t->Rotation = 30; t->CenterX = v; rect->RenderTransform = t; return t; },
            L"CenterX", 0, 50, false, {} });
        cases.push_back({ L"CompositeTransform.CenterY", [](UIElement^ rect, double v) { auto t = ref new CompositeTransform(); t->Rotation = 30; t->CenterY = v; rect->RenderTransform = t; return t; },
            L"CenterY", 0, 20, false, {} });
        cases.push_back({ L"PlaneProjection.LocalOffsetY", [](UIElement^ rect, double v) { auto p = ref new PlaneProjection(); p->RotationX = 40; p->LocalOffsetY = v; rect->Projection = p; return p; },
            L"LocalOffsetY", 0, 50, false, {} });
        return cases;
    }
}

bool TransformAnimationTargetCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool TransformAnimationTargetCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool TransformAnimationTargetCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void TransformAnimationTargetCoverageIntegrationTests::VerifyTransformCenterSkewAndProjectionAnimationsReachFinalState()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    for (const TransformCase& testCase : MakeTransformCases())
    {
        LOG_OUTPUT(L"Animating %s from %.0f to %.0f", testCase.name, testCase.from, testCase.to);

        Canvas^ initialPanel = nullptr;      // Static starting value.
        Canvas^ finalPanel = nullptr;        // Static final value.
        Canvas^ animatedPanel = nullptr;     // Starts like initialPanel and is animated to the final value.
        Storyboard^ storyboard = nullptr;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUIThread([&]()
            {
                if (storyboard != nullptr)
                {
                    storyboard->Stop();
                }
                storyboard = nullptr;
                initialPanel = finalPanel = animatedPanel = nullptr;
            });
        });

        DependencyObject^ target = nullptr;
        RunOnUIThread([&]()
        {
            UIElement^ rect = nullptr;
            initialPanel = MakePanel(&rect);
            testCase.apply(rect, testCase.from);
            finalPanel = MakePanel(&rect);
            testCase.apply(rect, testCase.to);
            animatedPanel = MakePanel(&rect);
            target = testCase.apply(rect, testCase.from);

            auto root = ref new StackPanel();
            root->Orientation = Orientation::Horizontal;
            root->Children->Append(initialPanel);
            root->Children->Append(finalPanel);
            root->Children->Append(animatedPanel);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();
        VERIFY_IS_NOT_NULL(animatedPanel);
        VERIFY_IS_NOT_NULL(target);

        Bounds initial, expectedFinal;
        RunOnUIThread([&]()
        {
            initial = BoundsOf(initialPanel);
            expectedFinal = BoundsOf(finalPanel);
            VERIFY_IS_TRUE(BoundsEqual(initial, BoundsOf(animatedPanel)));

            auto animation = MakeDoubleAnimation(target, testCase.property, c_shortDuration);
            animation->To = testCase.to;
            storyboard = MakeStoryboard({ animation });
            storyboard->Begin();
        });
        LogBounds(L"Starting", initial);
        LogBounds(L"Expected final", expectedFinal);

        Bounds animated;
        const bool reachedFinal = WaitForConditionOnUIThread([&]()
        {
            animated = BoundsOf(animatedPanel);
            return BoundsEqual(animated, expectedFinal);
        });
        LogBounds(L"Animated", animated);
        VERIFY_IS_TRUE(reachedFinal);

        // The animation moved the element: the final bounds differ from the starting ones.
        VERIFY_IS_FALSE(BoundsEqual(initial, expectedFinal));
        if (testCase.hasExpected)
        {
            VERIFY_IS_TRUE(BoundsEqual(testCase.expectedFinal, animated));
        }
    }
}

void TransformAnimationTargetCoverageIntegrationTests::VerifyDoubleAndColorAnimationByAddsToStartValue()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    TranslateTransform^ translate = nullptr;
    SolidColorBrush^ currentPlusBy = nullptr;
    SolidColorBrush^ fromPlusBy = nullptr;
    Canvas^ panel = nullptr;
    Storyboard^ storyboard = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (storyboard != nullptr)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            translate = nullptr;
            currentPlusBy = fromPlusBy = nullptr;
            panel = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        UIElement^ rect = nullptr;
        panel = MakePanel(&rect);
        translate = ref new TranslateTransform();
        translate->X = 10;
        rect->RenderTransform = translate;

        currentPlusBy = ref new SolidColorBrush(Argb(0xFF, 10, 20, 30));
        fromPlusBy = ref new SolidColorBrush(Argb(0x80, 1, 2, 3));
        for (SolidColorBrush^ brush : { currentPlusBy, fromPlusBy })
        {
            auto swatch = ref new xaml_shapes::Rectangle();
            swatch->Width = 20;
            swatch->Height = 20;
            swatch->Fill = brush;
            panel->Children->Append(swatch);
        }
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(panel);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"X animates by 30 from its current value 10; Y animates from 5 by 20.");
        auto byOnly = MakeDoubleAnimation(translate, L"X", c_shortDuration);
        byOnly->By = 30.0;
        auto fromAndBy = MakeDoubleAnimation(translate, L"Y", c_shortDuration);
        fromAndBy->From = 5.0;
        fromAndBy->By = 20.0;

        LOG_OUTPUT(L"One brush animates by (0, 50, 60, 70) from its current color; the other from 80,C8,1E,.. by saturating channels.");
        auto colorByOnly = MakeColorAnimation(currentPlusBy, c_shortDuration);
        colorByOnly->By = Argb(0, 50, 60, 70);
        auto colorFromAndBy = MakeColorAnimation(fromPlusBy, c_shortDuration);
        colorFromAndBy->From = Argb(0x80, 10, 200, 30);
        colorFromAndBy->By = Argb(0x40, 50, 100, 70);

        storyboard = MakeStoryboard({ byOnly, fromAndBy, colorByOnly, colorFromAndBy });
        storyboard->Begin();
    });

    const auto expectedByOnly = Argb(0xFF, 60, 80, 100);
    const auto expectedFromAndBy = Argb(0xC0, 60, 255, 100);   // Green: 200 + 100 saturates at 255.
    const bool finished = WaitForConditionOnUIThread([&]()
    {
        return ColorIs(currentPlusBy->Color, expectedByOnly) && ColorIs(fromPlusBy->Color, expectedFromAndBy)
            && translate->X == 40 && translate->Y == 25;
    });
    VERIFY_IS_TRUE(finished);

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(40.0, translate->X);
        VERIFY_ARE_EQUAL(25.0, translate->Y);
        VerifyColor(L"current color + By", expectedByOnly, currentPlusBy->Color);
        VerifyColor(L"From + By", expectedFromAndBy, fromPlusBy->Color);

        Bounds bounds = BoundsOf(panel);
        LogBounds(L"Animated rectangle", bounds);
        VERIFY_IS_TRUE(std::fabs(bounds.x - (c_rectLeft + 40)) < c_tolerance);
        VERIFY_IS_TRUE(std::fabs(bounds.y - (c_rectTop + 25)) < c_tolerance);
    });
}

void TransformAnimationTargetCoverageIntegrationTests::VerifyPolynomialPowerAndSineEasingFollowTheirCurves()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    const double c_distance = 100;
    const double c_cellWidth = 120;
    const double c_cellHeight = 30;
    const EasingMode modes[] = { EasingMode::EaseIn, EasingMode::EaseOut, EasingMode::EaseInOut };

    struct Curve
    {
        const wchar_t* name;
        std::function<EasingFunctionBase^()> make;
        std::function<double(double)> easeIn;    // The curve in EaseIn mode for t in [0, 1].
    };
    auto power = [](double n) { return [n](double t) { return std::pow(t, n); }; };
    const Curve curves[] =
    {
        { L"QuadraticEase", []() { return ref new QuadraticEase(); }, power(2) },
        { L"QuarticEase", []() { return ref new QuarticEase(); }, power(4) },
        { L"QuinticEase", []() { return ref new QuinticEase(); }, power(5) },
        { L"PowerEase(3)", []() { auto e = ref new PowerEase(); e->Power = 3; return e; }, power(3) },
        { L"SineEase", []() { return ref new SineEase(); }, [](double t) { return 1.0 - std::cos(t * 3.14159265358979323846 / 2.0); } },
    };
    const size_t curveCount = ARRAYSIZE(curves);
    const size_t modeCount = ARRAYSIZE(modes);

    auto expectedProgress = [](const Curve& curve, EasingMode mode, double t)
    {
        switch (mode)
        {
        case EasingMode::EaseIn: return curve.easeIn(t);
        case EasingMode::EaseOut: return 1.0 - curve.easeIn(1.0 - t);
        default: return t < 0.5 ? curve.easeIn(2.0 * t) / 2.0 : 1.0 - curve.easeIn(2.0 * (1.0 - t)) / 2.0;
        }
    };

    Canvas^ panel = nullptr;
    std::vector<TranslateTransform^> transforms;
    Storyboard^ storyboard = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (storyboard != nullptr)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            transforms.clear();
            panel = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        panel = ref new Canvas();
        panel->Width = 400;
        panel->Height = 300;
        std::vector<Timeline^> animations;
        for (size_t c = 0; c < curveCount; ++c)
        {
            for (size_t m = 0; m < modeCount; ++m)
            {
                auto transform = ref new TranslateTransform();
                transforms.push_back(transform);
                auto rect = ref new xaml_shapes::Rectangle();
                rect->Width = 30;
                rect->Height = 20;
                rect->Fill = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0, 0));
                rect->RenderTransform = transform;
                Canvas::SetLeft(rect, c_cellWidth * m);
                Canvas::SetTop(rect, c_cellHeight * c);
                panel->Children->Append(rect);

                auto animation = MakeDoubleAnimation(transform, L"X", 4 * c_oneSecond);
                animation->To = c_distance;
                auto easing = curves[c].make();
                easing->EasingMode = modes[m];
                animation->EasingFunction = easing;
                animations.push_back(animation);
            }
        }
        storyboard = ref new Storyboard();
        for (Timeline^ animation : animations)
        {
            storyboard->Children->Append(animation);
        }
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(storyboard);

    RunOnUIThread([&]()
    {
        storyboard->Begin();
        storyboard->Pause();
    });

    // Paused animations hold the position they are sought to, so each sample is checked after one seek.
    for (const double progress : { 0.25, 0.5 })
    {
        LOG_OUTPUT(L"Seeking to %.2f of the animation", progress);
        RunOnUIThread([&]()
        {
            storyboard->Seek(Ticks(static_cast<int64>(progress * 4 * c_oneSecond)));
        });

        auto sampledX = [&](size_t index)
        {
            auto rect = safe_cast<UIElement^>(panel->Children->GetAt(static_cast<unsigned int>(index)));
            return rect->TransformToVisual(panel)->TransformBounds(wf::Rect(0, 0, 30, 20)).X
                - static_cast<float>(c_cellWidth * (index % modeCount));
        };
        auto expectedX = [&](size_t index)
        {
            return c_distance * expectedProgress(curves[index / modeCount], modes[index % modeCount], progress);
        };

        const bool reached = WaitForConditionOnUIThread([&]()
        {
            for (size_t i = 0; i < transforms.size(); ++i)
            {
                if (std::fabs(sampledX(i) - expectedX(i)) > 0.05)
                {
                    return false;
                }
            }
            return true;
        });

        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < transforms.size(); ++i)
            {
                LOG_OUTPUT(L"%s mode %d: x offset %.3f, expected %.3f", curves[i / modeCount].name,
                    static_cast<int>(modes[i % modeCount]), sampledX(i), expectedX(i));
                VERIFY_IS_TRUE(std::fabs(sampledX(i) - expectedX(i)) <= 0.05);
            }
        });
        VERIFY_IS_TRUE(reached);
    }
}

void TransformAnimationTargetCoverageIntegrationTests::VerifyBrushColorAnimationWithResourceParentAndOwnForegroundDescendant()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    const auto c_start = Argb(0xFF, 10, 20, 30);
    const auto c_sharedEnd = Argb(0xFF, 200, 100, 50);
    const auto c_foregroundEnd = Argb(0xFF, 5, 150, 250);
    const auto c_ownColor = Argb(0xFF, 90, 91, 92);

    Border^ host = nullptr;
    xaml_shapes::Rectangle^ swatch = nullptr;
    SolidColorBrush^ shared = nullptr;
    SolidColorBrush^ foreground = nullptr;
    SolidColorBrush^ own = nullptr;
    Button^ button = nullptr;
    Storyboard^ storyboard = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (storyboard != nullptr)
            {
                storyboard->Stop();
            }
            storyboard = nullptr;
            host = nullptr;
            swatch = nullptr;
            shared = foreground = own = nullptr;
            button = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        // The brush has two parents: the dictionary that stores it and the rectangle it paints.
        shared = ref new SolidColorBrush(c_start);
        swatch = ref new xaml_shapes::Rectangle();
        swatch->Width = 40;
        swatch->Height = 40;
        swatch->Fill = shared;
        host = ref new Border();
        host->Resources->Insert(L"SharedBrush", shared);
        host->Child = swatch;

        // The button's Foreground is animated; the TextBlock inside it has its own Foreground brush.
        foreground = ref new SolidColorBrush(c_start);
        own = ref new SolidColorBrush(c_ownColor);
        auto text = ref new TextBlock();
        text->Text = L"Text";
        text->Foreground = own;
        button = ref new Button();
        button->Foreground = foreground;
        button->Content = text;

        auto root = ref new StackPanel();
        root->Children->Append(host);
        root->Children->Append(button);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(button);

    RunOnUIThread([&]()
    {
        auto sharedAnimation = MakeColorAnimation(shared, c_shortDuration);
        sharedAnimation->To = c_sharedEnd;
        auto foregroundAnimation = MakeColorAnimation(foreground, c_shortDuration);
        foregroundAnimation->To = c_foregroundEnd;
        storyboard = MakeStoryboard({ sharedAnimation, foregroundAnimation });
        storyboard->Begin();
    });

    const bool finished = WaitForConditionOnUIThread([&]()
    {
        return ColorIs(shared->Color, c_sharedEnd) && ColorIs(foreground->Color, c_foregroundEnd);
    });
    VERIFY_IS_TRUE(finished);

    RunOnUIThread([&]()
    {
        VerifyColor(L"brush in the dictionary", c_sharedEnd, shared->Color);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, host->Resources->Lookup(L"SharedBrush")));
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, swatch->Fill));
        VerifyColor(L"button Foreground", c_foregroundEnd, foreground->Color);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(foreground, button->Foreground));
        VerifyColor(L"descendant's own Foreground", c_ownColor, own->Color);
    });
}

} } } } } }
