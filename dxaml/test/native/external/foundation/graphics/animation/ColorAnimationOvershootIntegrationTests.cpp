// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ColorAnimationOvershootIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    namespace
    {
        ::Windows::UI::Color MakeColor(unsigned char a, unsigned char r, unsigned char g, unsigned char b)
        {
            ::Windows::UI::Color color;
            color.A = a;
            color.R = r;
            color.G = g;
            color.B = b;
            return color;
        }

        wf::TimeSpan Milliseconds(long long milliseconds)
        {
            wf::TimeSpan time;
            time.Duration = milliseconds * 10000;
            return time;
        }

        void LogColor(const wchar_t* label, ::Windows::UI::Color color)
        {
            LOG_OUTPUT(L"%s: A=%u R=%u G=%u B=%u", label, color.A, color.R, color.G, color.B);
        }

        // Creates a paused one-second ColorAnimation from 'from' to 'to' on the brush's Color, eased by a BackEase
        // with the given mode, and returns its storyboard. Must be called on the UI thread.
        xaml_animation::Storyboard^ CreatePausedColorAnimation(
            xaml_media::SolidColorBrush^ brush,
            ::Windows::UI::Color from,
            ::Windows::UI::Color to,
            xaml_animation::EasingMode easingMode)
        {
            auto ease = ref new xaml_animation::BackEase();
            ease->Amplitude = 1.0;
            ease->EasingMode = easingMode;

            auto animation = ref new xaml_animation::ColorAnimation();
            animation->From = from;
            animation->To = to;
            animation->Duration = xaml::DurationHelper::FromTimeSpan(Milliseconds(1000));
            animation->EasingFunction = ease;
            xaml_animation::Storyboard::SetTarget(animation, brush);
            xaml_animation::Storyboard::SetTargetProperty(animation, L"Color");

            auto storyboard = ref new xaml_animation::Storyboard();
            storyboard->Children->Append(animation);
            storyboard->Begin();
            storyboard->Pause();
            return storyboard;
        }
    }

    bool ColorAnimationOvershootIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ColorAnimationOvershootIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ColorAnimationOvershootIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ColorAnimationOvershootIntegrationTests::ColorAnimationOvershootSaturatesChannels()
    {
        TestCleanupWrapper cleanup;
        xaml_animation::Storyboard^ easeIn = nullptr;
        xaml_animation::Storyboard^ easeOut = nullptr;

        // From and To differ by 240 in R and B (in opposite directions) and by 100 in G; alpha is constant.
        const auto from = MakeColor(255, 10, 200, 250);
        const auto to = MakeColor(255, 250, 100, 10);
        xaml_media::SolidColorBrush^ easeInBrush = nullptr;
        xaml_media::SolidColorBrush^ easeOutBrush = nullptr;

        RunOnUIThread([&]()
        {
            // Both brushes are used by rendered elements so the animations target live, connected brushes.
            easeInBrush = ref new xaml_media::SolidColorBrush(from);
            easeOutBrush = ref new xaml_media::SolidColorBrush(from);
            auto panel = ref new xaml_controls::StackPanel();
            auto easeInRectangle = ref new xaml_shapes::Rectangle();
            easeInRectangle->Width = 50;
            easeInRectangle->Height = 50;
            easeInRectangle->Fill = easeInBrush;
            auto easeOutRectangle = ref new xaml_shapes::Rectangle();
            easeOutRectangle->Width = 50;
            easeOutRectangle->Height = 50;
            easeOutRectangle->Fill = easeOutBrush;
            panel->Children->Append(easeInRectangle);
            panel->Children->Append(easeOutRectangle);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"EaseIn: at 30%% of the duration the BackEase progress is about -0.22 (before the start).");
            easeIn = CreatePausedColorAnimation(easeInBrush, from, to, xaml_animation::EasingMode::EaseIn);
            easeIn->SeekAlignedToLastTick(Milliseconds(300));
            auto before = easeInBrush->Color;
            LogColor(L"EaseIn at 300ms", before);
            VERIFY_ARE_EQUAL(255, static_cast<int>(before.A));
            VERIFY_ARE_EQUAL(0, static_cast<int>(before.R));   // 10 - 0.22 * 240 < 0: saturates at 0
            VERIFY_ARE_EQUAL(255, static_cast<int>(before.B)); // 250 + 0.22 * 240 > 255: saturates at 255
            VERIFY_IS_TRUE(before.G > 200 && before.G < 255);  // 200 + 0.22 * 100: extrapolated, not saturated
            VERIFY_IS_TRUE(before.G >= 215 && before.G <= 228);

            LOG_OUTPUT(L"At the end of the duration the color is exactly the To color.");
            easeIn->SeekAlignedToLastTick(Milliseconds(1000));
            auto end = easeInBrush->Color;
            LogColor(L"EaseIn at 1000ms", end);
            VERIFY_ARE_EQUAL(static_cast<int>(to.A), static_cast<int>(end.A));
            VERIFY_ARE_EQUAL(static_cast<int>(to.R), static_cast<int>(end.R));
            VERIFY_ARE_EQUAL(static_cast<int>(to.G), static_cast<int>(end.G));
            VERIFY_ARE_EQUAL(static_cast<int>(to.B), static_cast<int>(end.B));

            LOG_OUTPUT(L"EaseOut: at 70%% of the duration the BackEase progress is about 1.22 (past the end).");
            easeOut = CreatePausedColorAnimation(easeOutBrush, from, to, xaml_animation::EasingMode::EaseOut);
            easeOut->SeekAlignedToLastTick(Milliseconds(700));
            auto past = easeOutBrush->Color;
            LogColor(L"EaseOut at 700ms", past);
            VERIFY_ARE_EQUAL(255, static_cast<int>(past.A));
            VERIFY_ARE_EQUAL(255, static_cast<int>(past.R)); // 10 + 1.22 * 240 > 255: saturates at 255
            VERIFY_ARE_EQUAL(0, static_cast<int>(past.B));   // 250 - 1.22 * 240 < 0: saturates at 0
            VERIFY_IS_TRUE(past.G < 100);                     // 200 - 1.22 * 100: extrapolated past To
            VERIFY_IS_TRUE(past.G >= 72 && past.G <= 85);
        });

        RunOnUIThread([&]()
        {
            // Either storyboard may be missing if an earlier verification ended the previous UI-thread lambda.
            if (easeIn != nullptr)
            {
                easeIn->Stop();
            }
            if (easeOut != nullptr)
            {
                easeOut->Stop();
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    }

} } } } } }
